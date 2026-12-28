#include "history_mirror.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <atomic>
#include <ctime>
#include <string.h>
#include <vector>
#include <esp_heap_caps.h>

#include "ota_maintenance_gate.h"
#include "sd_manager.h"
#include "storage_manager.h"
#include "../services/notice_log.h"

extern StorageManager storage_manager;

namespace history_mirror {
namespace {

constexpr char HISTORY_DIR[] = "historial";
constexpr size_t MAX_PER_CALL = 6;
constexpr uint32_t RETRY_MS = 5000;
constexpr size_t TAIL_BYTES = 1024;
constexpr size_t MAX_MONTH_BYTES = 1024U * 1024U;
constexpr uint32_t VERIFY_AFTER_BOOT_MS = 45000;

std::atomic<bool> g_dirty{true};  // true al arrancar: completa lo que falte en la SD
size_t g_next_offset = 0;
uint32_t g_next_try_ms = 0;
bool g_failure_logged = false;
bool g_dir_ready = false;
bool g_verify_needed = true;  // revisar la copia completa tras arrancar y tras cualquier fallo de la SD

// Buffers de trabajo en PSRAM (la pila del ciclo principal es pequeña y la revisión baja hasta la SD).
struct Work {
    MovementRecord chunk[6];
    char line[512];
};
Work *g_work = nullptr;
Work *work()
{
    if (g_work == nullptr)
        g_work = static_cast<Work *>(heap_caps_malloc(sizeof(Work), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return g_work;
}

struct MonthState {
    char key[8];       // "AAAA-MM"
    uint64_t last_id;  // mayor id ya copiado a ese mes
};
std::vector<MonthState> g_months;

bool month_key(int64_t timestamp, char *out, size_t capacity)
{
    time_t t = static_cast<time_t>(timestamp);
    struct tm local = {};
    if (localtime_r(&t, &local) == nullptr || local.tm_year < 120) return false;
    snprintf(out, capacity, "%04d-%02d", local.tm_year + 1900, local.tm_mon + 1);
    return true;
}

// Mayor id que ya hay en el archivo del mes: se lee solo el final (última línea completa).
bool read_month_last_id(const char *key, uint64_t &last_id, bool &damaged)
{
    last_id = 0;
    damaged = false;
    char path[40];
    snprintf(path, sizeof(path), "%s/%s.ndjson", HISTORY_DIR, key);
    static uint8_t tail[TAIL_BYTES];
    size_t length = 0;
    uint64_t file_size = 0;
    const SdFileResult result = sd_manager.readFileTail(path, tail, sizeof(tail), length, file_size);
    if (!result.ok()) return result.error == SdFileError::NOT_FOUND;  // no existe aún = vacío
    if (length > 0 && tail[length - 1] != '\n') damaged = true;  // la última línea quedó cortada
    // Recorre las líneas completas (terminadas en '\n'); la primera puede venir cortada: se ignora si no parsea.
    size_t start = 0;
    for (size_t i = 0; i < length; ++i) {
        if (tail[i] != '\n') continue;
        const size_t line_length = i - start;
        if (line_length > 0 && line_length < 400) {
            static char line[400];
            memcpy(line, tail + start, line_length);
            line[line_length] = '\0';
            static StaticJsonDocument<512> doc;
            doc.clear();
            if (deserializeJson(doc, line) == DeserializationError::Ok && doc["id"].is<uint64_t>()) {
                const uint64_t id = doc["id"].as<uint64_t>();
                if (id > last_id) last_id = id;
            } else if (start > 0 || file_size <= length) {
                damaged = true;  // una línea completa que no se puede leer (la primera del tramo puede venir cortada)
            }
        }
        start = i + 1;
    }
    if (file_size > 0 && last_id == 0) damaged = true;
    return true;
}

MonthState *month_state(const char *key)
{
    for (MonthState &m : g_months)
        if (strcmp(m.key, key) == 0) return &m;
    MonthState fresh = {};
    snprintf(fresh.key, sizeof(fresh.key), "%s", key);
    bool damaged = false;
    if (!read_month_last_id(key, fresh.last_id, damaged)) return nullptr;
    if (damaged) {
        // La copia de este mes está dañada: no se le agrega nada encima; la revisión la reconstruye desde la flash.
        Serial.printf("[Historial] La copia de %s en la microSD está dañada; se reconstruirá desde la flash\n", key);
        g_verify_needed = true;
        return nullptr;
    }
    g_months.push_back(fresh);
    return &g_months.back();
}

// Misma línea JSON que escribe StorageManager::appendReservedMovement.
int movement_line(const MovementRecord &record, char *out, size_t capacity)
{
    static StaticJsonDocument<512> document;
    document.clear();
    document["schema_version"] = STORAGE_SCHEMA_VERSION;
    document["record"] = "movement";
    document["id"] = record.id;
    document["student_id"] = record.student_id;
    document["amount"] = record.amount;
    document["type"] = record.type == StoredMovementType::ENTRY ? "entry" : "exit";
    document["reason"] = record.reason;
    document["timestamp"] = record.timestamp;
    document["origin"] = record.origin == StoredRecordOrigin::PANEL ? "panel" : "terminal";
    document["synced"] = record.synced;
    size_t length = serializeJson(document, out, capacity - 2);
    if (length == 0 || length + 2 > capacity) return -1;
    out[length++] = '\n';
    out[length] = '\0';
    return static_cast<int>(length);
}

bool ensure_directory()
{
    if (g_dir_ready) return true;
    const SdFileResult r = sd_manager.createDirectory(HISTORY_DIR);
    if (!r.ok() && r.error != SdFileError::ALREADY_EXISTS) return false;
    g_dir_ready = true;
    return true;
}

struct CompareCtx {
    const uint8_t *expected;
    size_t expected_size;
    size_t position;
    bool equal;
};
bool compare_start(void *context, uint64_t file_size)
{
    auto *c = static_cast<CompareCtx *>(context);
    c->equal = file_size == c->expected_size;
    return true;
}
bool compare_chunk(void *context, const uint8_t *data, size_t length)
{
    auto *c = static_cast<CompareCtx *>(context);
    if (c->position + length > c->expected_size || memcmp(c->expected + c->position, data, length) != 0) c->equal = false;
    c->position += length;
    return true;
}

// Arma en PSRAM lo que debe contener el archivo del mes según la flash (y la cola pendiente).
uint8_t *build_expected(const char *key, size_t &size, uint64_t &last_id, bool &too_big)
{
    size = 0;
    last_id = 0;
    too_big = false;
    uint8_t *buffer = nullptr;
    size_t capacity = 0;
    const size_t total = storage_manager.getMovementCount();
    Work *w = work();
    if (w == nullptr) return nullptr;
    MovementRecord *chunk = w->chunk;
    for (size_t pass = 0; pass < 2; ++pass) {
        size_t written = 0;
        for (size_t offset = 0; offset < total;) {
            size_t read = 0;
            if (storage_manager.readMovements(offset, chunk, MAX_PER_CALL, read) != StorageResult::STORAGE_OK || read == 0) {
                if (buffer) heap_caps_free(buffer);
                return nullptr;
            }
            for (size_t i = 0; i < read; ++i) {
                char record_key[8];
                if (!month_key(chunk[i].timestamp, record_key, sizeof(record_key)) || strcmp(record_key, key) != 0) continue;
                char *line = w->line;
                const int length = movement_line(chunk[i], line, sizeof(w->line));
                if (length < 0) continue;
                if (pass == 1) memcpy(buffer + written, line, length);
                written += static_cast<size_t>(length);
                if (chunk[i].id > last_id) last_id = chunk[i].id;
            }
            offset += read;
        }
        if (pass == 0) {
            if (written > MAX_MONTH_BYTES) { too_big = true; return nullptr; }
            capacity = written;
            buffer = static_cast<uint8_t *>(heap_caps_malloc(capacity ? capacity : 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            if (!buffer) return nullptr;
            last_id = 0;
        } else {
            size = written;
        }
    }
    return buffer;
}

// Revisa un mes: si la copia de la SD no es idéntica a lo que dice la flash, la rehace (archivo nuevo, se verifica).
// Devuelve 1 = igual, 2 = reconstruida, 0 = no se pudo.
int verify_month(const char *key, bool verbose)
{
    size_t size = 0;
    uint64_t last_id = 0;
    bool too_big = false;
    uint8_t *expected = build_expected(key, size, last_id, too_big);
    if (too_big) { Serial.printf("[Historial] %s: demasiado grande para revisar\n", key); return 0; }
    if (expected == nullptr) return 0;
    char path[40];
    snprintf(path, sizeof(path), "%s/%s.ndjson", HISTORY_DIR, key);
    int outcome = 0;
    CompareCtx ctx = {expected, size, 0, false};
    uint64_t file_size = 0, streamed = 0;
    const SdFileResult existing = sd_manager.streamFile(path, compare_start, compare_chunk, &ctx, false, file_size, streamed);
    if (existing.ok() && ctx.equal && ctx.position == size) {
        outcome = 1;
    } else if (!existing.ok() && existing.error != SdFileError::NOT_FOUND) {
        outcome = 0;  // la SD no responde: no se toca nada
    } else if (size == 0) {
        outcome = 1;  // no hay movimientos de ese mes en la flash
    } else if (ensure_directory() && sd_manager.writeFile(path, expected, size, true).ok()) {
        CompareCtx check = {expected, size, 0, false};
        uint64_t check_size = 0, check_streamed = 0;
        const SdFileResult again = sd_manager.streamFile(path, compare_start, compare_chunk, &check, false, check_size, check_streamed);
        outcome = (again.ok() && check.equal && check.position == size) ? 2 : 0;
        if (outcome == 2) {
            for (MonthState &m : g_months) if (strcmp(m.key, key) == 0) m.last_id = last_id;
            Serial.printf("[Historial] Copia de %s reconstruida desde la flash (%u bytes)\n", key, static_cast<unsigned>(size));
            notice_log::add_now(notice_log::Type::HISTORY_REBUILT);
        } else {
            Serial.printf("[Historial] Copia de %s reconstruida pero NO verificó; se reintentará\n", key);
        }
    }
    heap_caps_free(expected);
    if (verbose) {
        Serial.printf("[Historial] Revisión %s: %s\n", key, outcome == 1 ? "IGUAL a la flash" : outcome == 2 ? "RECONSTRUIDA" : "NO SE PUDO REVISAR");
    }
    return outcome;
}

// Meses que existen en la flash (para revisarlos todos).
void collect_months(std::vector<String> &keys)
{
    const size_t total = storage_manager.getMovementCount();
    Work *w = work();
    if (w == nullptr) return;
    MovementRecord *chunk = w->chunk;
    for (size_t offset = 0; offset < total;) {
        size_t read = 0;
        if (storage_manager.readMovements(offset, chunk, MAX_PER_CALL, read) != StorageResult::STORAGE_OK || read == 0) return;
        for (size_t i = 0; i < read; ++i) {
            char key[8];
            if (!month_key(chunk[i].timestamp, key, sizeof(key))) continue;
            bool known = false;
            for (const String &k : keys) if (k == key) known = true;
            if (!known && keys.size() < 36) keys.push_back(String(key));
        }
        offset += read;
    }
}

}  // namespace

bool verify_all(bool verbose)
{
    if (ota_maintenance_active.load() || !storage_manager.isReady() || !sd_manager.isReady()) return false;
    std::vector<String> keys;
    collect_months(keys);
    bool all_ok = true;
    for (const String &key : keys) {
        if (verify_month(key.c_str(), verbose) == 0) all_ok = false;
    }
    return all_ok;
}

// Solo para pruebas: deja la última línea del mes actual cortada (como si se hubiera ido la luz al escribir).
bool damage_current_month_for_test()
{
    time_t now = time(nullptr);
    char key[8];
    if (!month_key(static_cast<int64_t>(now), key, sizeof(key))) return false;
    char path[40];
    snprintf(path, sizeof(path), "%s/%s.ndjson", HISTORY_DIR, key);
    static const char garbage[] = "{\"schema_version\":1,\"record\":\"movem";
    return sd_manager.appendFile(path, reinterpret_cast<const uint8_t *>(garbage), sizeof(garbage) - 1).ok();
}

void notify_changed() { g_dirty.store(true, std::memory_order_release); }

unsigned processed_count() { return static_cast<unsigned>(g_next_offset); }
bool pending() { return g_dirty.load(std::memory_order_acquire); }

void service()
{
    {   // Al volver la microSD (puede ser OTRA tarjeta): olvidar lo recordado y revisar toda la copia.
        static bool was_ready = false;
        const bool ready = sd_manager.isReady();
        if (ready && !was_ready) {
            g_months.clear();
            g_dir_ready = false;
            g_verify_needed = true;
            g_next_try_ms = 0;
        }
        was_ready = ready;
    }
    if (!g_dirty.load(std::memory_order_acquire)) {
        // Al día: revisar una vez tras arrancar (y tras cualquier fallo de la SD) que la copia sea idéntica.
        if (g_verify_needed && millis() > VERIFY_AFTER_BOOT_MS && millis() >= g_next_try_ms &&
            storage_manager.isReady() && sd_manager.isReady() && !ota_maintenance_active.load() &&
            storage_manager.deferredCount() == 0) {
            g_verify_needed = false;
            if (!verify_all(false)) { g_verify_needed = true; g_next_try_ms = millis() + 60000U; }
        }
        return;
    }
    if (millis() < g_next_try_ms) return;
    if (ota_maintenance_active.load() || !storage_manager.isReady() || !sd_manager.isReady()) return;

    const size_t total = storage_manager.getMovementCount();
    if (total < g_next_offset) {  // la flash se archivó o borró: empezar de nuevo
        g_next_offset = 0;
        g_months.clear();
    }
    size_t copied = 0;
    Work *w = work();
    if (w == nullptr) return;
    MovementRecord *chunk = w->chunk;
    size_t read = 0;
    if (g_next_offset < total) {
        if (storage_manager.readMovements(g_next_offset, chunk, MAX_PER_CALL, read) != StorageResult::STORAGE_OK) {
            g_next_try_ms = millis() + RETRY_MS;
            return;
        }
        for (size_t i = 0; i < read; ++i) {
            char key[8];
            if (!month_key(chunk[i].timestamp, key, sizeof(key))) { ++g_next_offset; continue; }  // fecha no válida
            if (!ensure_directory()) goto failed;
            MonthState *month = month_state(key);
            if (month == nullptr) {
                // Copia dañada: se salta este movimiento y se deja a la revisión (no se duplica ni se agrega encima).
                ++g_next_offset;
                continue;
            }
            if (chunk[i].id > month->last_id) {
                char *line = w->line;
                const int length = movement_line(chunk[i], line, sizeof(w->line));
                if (length < 0) { ++g_next_offset; continue; }
                char path[40];
                snprintf(path, sizeof(path), "%s/%s.ndjson", HISTORY_DIR, key);
                const SdFileResult result = sd_manager.appendFile(path, reinterpret_cast<const uint8_t *>(line), length);
                if (!result.ok()) goto failed;
                month->last_id = chunk[i].id;
                ++copied;
            }
            ++g_next_offset;
        }
    }
    if (copied > 0)
        Serial.printf("[Historial] %u movimiento(s) copiado(s) a la microSD (procesados %u de %u)\n",
                      static_cast<unsigned>(copied), static_cast<unsigned>(g_next_offset), static_cast<unsigned>(total));
    g_failure_logged = false;
    // Hecho: si ya se procesaron todos y no llegó aviso nuevo, no queda trabajo.
    if (g_next_offset >= total) {
        const size_t recount = storage_manager.getMovementCount();
        if (g_next_offset >= recount) g_dirty.store(false, std::memory_order_release);
    }
    return;

failed:
    g_verify_needed = true;  // tras un fallo de la SD se revisa la copia completa cuando vuelva
    if (!g_failure_logged) {
        Serial.println("[Historial] No se pudo copiar a la microSD; se reintentará (la flash conserva todo).");
        g_failure_logged = true;
    }
    g_next_try_ms = millis() + RETRY_MS;
}

}  // namespace history_mirror
