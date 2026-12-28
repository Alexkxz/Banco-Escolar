#include "storage_bench.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <dirent.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "../storage/bank_littlefs.h"
#include "../storage/sd_manager.h"
#include "../storage/storage_manager.h"
#include "../storage/history_mirror.h"

extern StorageManager storage_manager;

namespace {

constexpr char FLASH_DIR[] = "/bench_banco";
constexpr char FLASH_ACCOUNTS[] = "/bench_banco/a.ndjson";
constexpr char FLASH_MOVEMENTS[] = "/bench_banco/m.ndjson";
constexpr char FLASH_TXN[] = "/bench_banco/t.json";
constexpr char SD_DIR[] = "/sdcard/bench_banco";
constexpr char SD_ACCOUNTS[] = "/sdcard/bench_banco/a.ndjson";
constexpr char SD_MOVEMENTS[] = "/sdcard/bench_banco/m.ndjson";
constexpr size_t BLOCK = 4096;
constexpr uint32_t TARGET_STUDENT = 7;

int account_line(char *out, size_t cap, uint32_t i)
{
    return snprintf(out, cap, "{\"schema_version\":1,\"record\":\"account\",\"student_id\":%u,\"balance\":%lu}\n",
                    static_cast<unsigned>(i % 13U + 1U), static_cast<unsigned long>(100U + i));
}

int movement_line(char *out, size_t cap, uint32_t i)
{
    return snprintf(out, cap,
        "{\"schema_version\":1,\"record\":\"movement\",\"id\":%lu,\"student_id\":%u,\"amount\":%d,"
        "\"type\":\"entry\",\"reason\":\"Prueba de medicion\",\"timestamp\":%lu,\"origin\":\"terminal\",\"synced\":false}\n",
        static_cast<unsigned long>(i + 1U), static_cast<unsigned>(i % 13U + 1U), static_cast<int>(5 + i % 20U),
        static_cast<unsigned long>(1790000000UL + i * 60UL));
}

// Analiza una línea como lo hace la app (ArduinoJson por línea). Devuelve el saldo si es del alumno.
bool parse_line(const char *line, int32_t &balance)
{
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc, line) != DeserializationError::Ok) return false;
    if ((doc["student_id"] | 0U) != TARGET_STUDENT) return false;
    balance = doc["balance"] | 0;
    return true;
}

struct Scan { uint32_t lines = 0; int32_t balance = -1; };

void feed(Scan &scan, char *line, size_t &length, char c)
{
    if (c == '\n') {
        line[length] = 0;
        int32_t b;
        if (length && parse_line(line, b)) scan.balance = b;
        ++scan.lines;
        length = 0;
    } else if (length + 1 < 256) {
        line[length++] = c;
    }
}

// Exactamente el patrón de readLatestAccount(): byte a byte con file.available()/file.read().
uint32_t flash_scan_bytewise(const char *path, Scan &scan)
{
    const uint32_t t0 = micros();
    File f = bank_littlefs.open(path, FILE_READ);
    char line[256];
    size_t length = 0;
    if (f) {
        while (f.available()) {
            const int v = f.read();
            if (v < 0) break;
            feed(scan, line, length, static_cast<char>(v));
        }
        f.close();
    }
    return micros() - t0;
}

uint32_t flash_scan_block(const char *path, uint8_t *buffer, Scan &scan)
{
    const uint32_t t0 = micros();
    File f = bank_littlefs.open(path, FILE_READ);
    char line[256];
    size_t length = 0;
    if (f) {
        for (;;) {
            const size_t n = f.read(buffer, BLOCK);
            if (n == 0) break;
            for (size_t i = 0; i < n; ++i) feed(scan, line, length, static_cast<char>(buffer[i]));
        }
        f.close();
    }
    return micros() - t0;
}

uint32_t sd_scan_block(const char *path, uint8_t *buffer, Scan &scan)
{
    const uint32_t t0 = micros();
    FILE *f = fopen(path, "rb");
    char line[256];
    size_t length = 0;
    if (f) {
        for (;;) {
            const size_t n = fread(buffer, 1, BLOCK, f);
            if (n == 0) break;
            for (size_t i = 0; i < n; ++i) feed(scan, line, length, static_cast<char>(buffer[i]));
        }
        fclose(f);
    }
    return micros() - t0;
}

// Últimos movimientos: lee solo el final del archivo (lo que haría un historial mensual en la SD).
uint32_t sd_tail_read(const char *path, uint8_t *buffer, Scan &scan)
{
    const uint32_t t0 = micros();
    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        const long size = ftell(f);
        const long start = size > static_cast<long>(BLOCK) ? size - static_cast<long>(BLOCK) : 0;
        fseek(f, start, SEEK_SET);
        const size_t n = fread(buffer, 1, BLOCK, f);
        fclose(f);
        char line[256];
        size_t length = 0;
        for (size_t i = 0; i < n; ++i) feed(scan, line, length, static_cast<char>(buffer[i]));
    }
    return micros() - t0;
}

bool flash_generate(uint32_t n, uint8_t *buffer)
{
    for (int which = 0; which < 2; ++which) {
        File f = bank_littlefs.open(which ? FLASH_MOVEMENTS : FLASH_ACCOUNTS, FILE_WRITE);
        if (!f) return false;
        size_t fill = 0;
        for (uint32_t i = 0; i < n; ++i) {
            char line[256];
            const int len = which ? movement_line(line, sizeof(line), i) : account_line(line, sizeof(line), i);
            if (fill + len > BLOCK) { f.write(buffer, fill); fill = 0; }
            memcpy(buffer + fill, line, len);
            fill += len;
        }
        if (fill) f.write(buffer, fill);
        f.close();
    }
    return true;
}

bool sd_generate(uint32_t n, uint8_t *buffer)
{
    for (int which = 0; which < 2; ++which) {
        FILE *f = fopen(which ? SD_MOVEMENTS : SD_ACCOUNTS, "wb");
        if (!f) return false;
        size_t fill = 0;
        for (uint32_t i = 0; i < n; ++i) {
            char line[256];
            const int len = which ? movement_line(line, sizeof(line), i) : account_line(line, sizeof(line), i);
            if (fill + len > BLOCK) { fwrite(buffer, 1, fill, f); fill = 0; }
            memcpy(buffer + fill, line, len);
            fill += len;
        }
        if (fill) fwrite(buffer, 1, fill, f);
        fclose(f);
    }
    return true;
}

// Los 5 pasos de flash que hace hoy applyAccountMovement (+2 consultas de espacio usado).
uint32_t flash_today_movement_ops(uint32_t seq)
{
    const uint32_t t0 = micros();
    {
        Preferences p;
        if (p.begin("bench_tmp", false)) { p.putULong64("next", seq); p.end(); }
    }
    {
        File f = bank_littlefs.open(FLASH_TXN, FILE_WRITE);
        if (f) { f.print("{\"txn\":1,\"student_id\":7,\"amount\":5}"); f.flush(); f.close(); }
    }
    char line[256];
    const int len = movement_line(line, sizeof(line), seq);
    {
        File f = bank_littlefs.open(FLASH_MOVEMENTS, FILE_APPEND);
        if (f) { f.write(reinterpret_cast<const uint8_t *>(line), len); f.flush(); f.close(); }
    }
    bank_littlefs.usedBytes();
    {
        const int alen = account_line(line, sizeof(line), seq);
        File f = bank_littlefs.open(FLASH_ACCOUNTS, FILE_APPEND);
        if (f) { f.write(reinterpret_cast<const uint8_t *>(line), alen); f.flush(); f.close(); }
    }
    bank_littlefs.usedBytes();
    bank_littlefs.remove(FLASH_TXN);
    return micros() - t0;
}

uint32_t sd_append_movement(uint32_t seq)
{
    const uint32_t t0 = micros();
    char line[256];
    const int len = movement_line(line, sizeof(line), seq);
    FILE *f = fopen(SD_MOVEMENTS, "ab");
    if (f) { fwrite(line, 1, len, f); fclose(f); }
    return micros() - t0;
}

void cleanup()
{
    bank_littlefs.remove(FLASH_ACCOUNTS);
    bank_littlefs.remove(FLASH_MOVEMENTS);
    bank_littlefs.remove(FLASH_TXN);
    bank_littlefs.rmdir(FLASH_DIR);
    remove(SD_ACCOUNTS);
    remove(SD_MOVEMENTS);
    rmdir(SD_DIR);
    Preferences p;
    if (p.begin("bench_tmp", false)) { p.clear(); p.end(); }
}

unsigned ms(uint32_t us) { return static_cast<unsigned>((us + 500U) / 1000U); }

}  // namespace

void storage_bench_run()
{
    if (!bank_littlefs.isMounted() || !sd_manager.isReady()) {
        Serial.println("[BENCH] ABORTADO: hace falta la memoria interna y la microSD listas.");
        return;
    }
    uint8_t *buffer = static_cast<uint8_t *>(heap_caps_malloc(BLOCK, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buffer) { Serial.println("[BENCH] ABORTADO: sin PSRAM."); return; }
    if (!sd_manager.beginDiagnosticExclusive(10000)) {
        Serial.println("[BENCH] ABORTADO: microSD ocupada.");
        heap_caps_free(buffer);
        return;
    }
    cleanup();
    bank_littlefs.mkdir(FLASH_DIR);
    mkdir(SD_DIR, 0777);

    const size_t flash_free = bank_littlefs.totalBytes() - bank_littlefs.usedBytes();
    Serial.printf("[BENCH] Flash interna libre: %u KB. Datos sintéticos; no se tocan las cuentas reales.\n",
                  static_cast<unsigned>(flash_free / 1024U));
    {
        const uint32_t t0 = micros();
        const size_t used = bank_littlefs.usedBytes();
        Serial.printf("[BENCH] usedBytes() de LittleFS: %u us (usado %u KB)\n", static_cast<unsigned>(micros() - t0),
                      static_cast<unsigned>(used / 1024U));
    }
    static const uint32_t SIZES[] = {200, 1000, 3000};
    for (const uint32_t n : SIZES) {
        const size_t need = static_cast<size_t>(n) * (70U + 190U) + 300U * 1024U;
        if (flash_free < need) {
            Serial.printf("[BENCH] N=%lu OMITIDO: faltan %u KB libres en la flash.\n", static_cast<unsigned long>(n),
                          static_cast<unsigned>((need - flash_free) / 1024U));
            continue;
        }
        const uint32_t g0 = micros();
        const bool ok_flash = flash_generate(n, buffer);
        const uint32_t g1 = micros();
        const bool ok_sd = sd_generate(n, buffer);
        const uint32_t g2 = micros();
        if (!ok_flash || !ok_sd) { Serial.println("[BENCH] FALLO al crear los archivos de prueba."); break; }
        File fa = bank_littlefs.open(FLASH_ACCOUNTS, FILE_READ);
        File fm = bank_littlefs.open(FLASH_MOVEMENTS, FILE_READ);
        const unsigned a_kb = fa ? static_cast<unsigned>(fa.size() / 1024U) : 0;
        const unsigned m_kb = fm ? static_cast<unsigned>(fm.size() / 1024U) : 0;
        if (fa) fa.close();
        if (fm) fm.close();
        Serial.printf("[BENCH] === N=%lu líneas: cuentas %u KB, movimientos %u KB (crear: flash %u ms, SD %u ms) ===\n",
                      static_cast<unsigned long>(n), a_kb, m_kb, ms(g1 - g0), ms(g2 - g1));

        Scan s1, s2, s3;
        const uint32_t t_fb = flash_scan_bytewise(FLASH_ACCOUNTS, s1);
        const uint32_t t_fk = flash_scan_block(FLASH_ACCOUNTS, buffer, s2);
        const uint32_t t_sd = sd_scan_block(SD_ACCOUNTS, buffer, s3);
        Serial.printf("[BENCH] saldo de un alumno (leer archivo de cuentas completo): hoy flash byte a byte %u ms | flash por bloques %u ms | SD por bloques %u ms (saldo %ld/%ld/%ld)\n",
                      ms(t_fb), ms(t_fk), ms(t_sd), static_cast<long>(s1.balance), static_cast<long>(s2.balance),
                      static_cast<long>(s3.balance));

        Scan m1, m2;
        const uint32_t t_mf = flash_scan_bytewise(FLASH_MOVEMENTS, m1);
        const uint32_t t_ms = sd_tail_read(SD_MOVEMENTS, buffer, m2);
        Serial.printf("[BENCH] últimos movimientos: hoy flash (recorre todo el archivo) %u ms | SD (solo el final, 4 KB) %u ms\n",
                      ms(t_mf), ms(t_ms));

        uint32_t flash_ops = 0, sd_app = 0;
        constexpr int REPS = 5;
        for (int r = 0; r < REPS; ++r) flash_ops += flash_today_movement_ops(n + r);
        for (int r = 0; r < REPS; ++r) sd_app += sd_append_movement(n + r);
        Serial.printf("[BENCH] guardar 1 movimiento: hoy flash (5 operaciones) %u ms + leer saldo %u ms = %u ms | SD (1 agregado) %u ms\n",
                      ms(flash_ops / REPS), ms(t_fb), ms(flash_ops / REPS + t_fb), ms(sd_app / REPS));
        delay(500);
    }
    cleanup();
    sd_manager.endDiagnosticExclusive();
    heap_caps_free(buffer);
    Serial.println("[BENCH] FIN: archivos de prueba eliminados.");
}

namespace {

struct DirSum { uint64_t bytes = 0; uint32_t files = 0; uint32_t dirs = 0; };

void sum_sd_dir(const String &path, DirSum &sum, int depth)
{
    std::vector<SdFileInfo> entries;
    if (!sd_manager.listDirectory(path.c_str(), entries).ok()) return;
    for (const SdFileInfo &e : entries) {
        if (e.is_directory) {
            ++sum.dirs;
            if (depth < 3) sum_sd_dir(path + "/" + e.name, sum, depth + 1);
        } else {
            ++sum.files;
            sum.bytes += e.size_bytes;
        }
    }
}

}  // namespace

void storage_info_run()
{
    Serial.println("[INFO] SOLO LECTURA: no se modifica ningún dato.");
    uint8_t *buffer = static_cast<uint8_t *>(heap_caps_malloc(BLOCK, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buffer) { Serial.println("[INFO] ABORTADO: sin PSRAM."); return; }
    static const char *const FILES[] = {"/data/accounts.ndjson", "/data/movements.ndjson", "/data/activities.ndjson",
                                        "/data/activity_claims.ndjson", "/data/pending_transaction.json"};
    if (bank_littlefs.isMounted()) {
        const size_t total = bank_littlefs.totalBytes();
        const uint32_t t0 = micros();
        const size_t used = bank_littlefs.usedBytes();
        Serial.printf("[INFO] LittleFS: total %u KB, usado %u KB, libre %u KB (consulta %u us)\n",
                      static_cast<unsigned>(total / 1024U), static_cast<unsigned>(used / 1024U),
                      static_cast<unsigned>((total - used) / 1024U), static_cast<unsigned>(micros() - t0));
        for (const char *path : FILES) {
            if (!bank_littlefs.exists(path)) { Serial.printf("[INFO]   %s: no existe\n", path); continue; }
            File f = bank_littlefs.open(path, FILE_READ);
            if (!f) { Serial.printf("[INFO]   %s: no se pudo abrir\n", path); continue; }
            const size_t size = f.size();
            uint32_t lines = 0;
            const uint32_t t1 = micros();
            for (;;) {
                const size_t n = f.read(buffer, BLOCK);
                if (n == 0) break;
                for (size_t i = 0; i < n; ++i) if (buffer[i] == '\n') ++lines;
            }
            f.close();
            Serial.printf("[INFO]   %s: %u bytes, %lu líneas (contar: %u ms)\n", path, static_cast<unsigned>(size),
                          static_cast<unsigned long>(lines), ms(micros() - t1));
        }
    } else {
        Serial.println("[INFO] LittleFS no montado.");
    }
    if (storage_manager.isReady()) {
        uint32_t found = 0, max_us = 0, sum_us = 0;
        for (uint16_t id = 1; id <= 40; ++id) {
            StudentAccount account = {};
            const uint32_t t0 = micros();
            const StorageResult r = storage_manager.getStudentAccount(id, account);
            const uint32_t dt = micros() - t0;
            if (r == StorageResult::STORAGE_OK) {
                ++found;
                sum_us += dt;
                if (dt > max_us) max_us = dt;
            }
        }
        Serial.printf("[INFO] cuentas con saldo: %lu (ids 1-40 probados). Leer un saldo HOY: promedio %u ms, máximo %u ms\n",
                      static_cast<unsigned long>(found), found ? ms(sum_us / found) : 0U, ms(max_us));
        // Verificación independiente: último saldo de cada alumno leyendo el archivo aquí mismo vs lo que devuelve la app.
        struct Pair { uint16_t id; int64_t balance; };
        std::vector<Pair> file_balances;
        File af = bank_littlefs.open("/data/accounts.ndjson", FILE_READ);
        if (af) {
            char line[256];
            size_t length = 0;
            for (;;) {
                const size_t n = af.read(buffer, BLOCK);
                if (n == 0) break;
                for (size_t i = 0; i < n; ++i) {
                    const char c = static_cast<char>(buffer[i]);
                    if (c == '\n') {
                        line[length] = 0;
                        StaticJsonDocument<256> doc;
                        if (deserializeJson(doc, line) == DeserializationError::Ok) {
                            const uint16_t id = doc["student_id"] | 0;
                            const int64_t bal = doc["balance"] | 0;
                            bool replaced = false;
                            for (Pair &p : file_balances) if (p.id == id) { p.balance = bal; replaced = true; }
                            if (!replaced) file_balances.push_back({id, bal});
                        }
                        length = 0;
                    } else if (length + 1 < sizeof(line)) {
                        line[length++] = c;
                    }
                }
            }
            af.close();
        }
        uint32_t mismatches = 0;
        int64_t sum_app = 0, sum_file = 0;
        for (const Pair &p : file_balances) {
            StudentAccount account = {};
            sum_file += p.balance;
            if (storage_manager.getStudentAccount(p.id, account) != StorageResult::STORAGE_OK || account.balance != p.balance) ++mismatches;
            else sum_app += account.balance;
        }
        Serial.printf("[INFO] verificación de saldos: %u alumnos en el archivo, %lu diferencias entre la app y el archivo (suma archivo=%lld, suma app=%lld) -> %s\n",
                      static_cast<unsigned>(file_balances.size()), static_cast<unsigned long>(mismatches),
                      static_cast<long long>(sum_file), static_cast<long long>(sum_app), mismatches == 0 ? "IGUAL" : "DIFERENTE");
    }
    if (sd_manager.isReady()) {
        Serial.printf("[INFO] microSD: capacidad %llu MB\n", static_cast<unsigned long long>(sd_manager.cardCapacityBytes() / (1024ULL * 1024ULL)));
        static const char *const DIRS[] = {"banco_escolar", "respaldos", "Imagenes", "historial"};
        for (const char *dir : DIRS) {
            DirSum sum;
            sum_sd_dir(dir, sum, 0);
            Serial.printf("[INFO]   SD %s/: %lu archivos, %lu carpetas, %llu bytes\n", dir, static_cast<unsigned long>(sum.files),
                          static_cast<unsigned long>(sum.dirs), static_cast<unsigned long long>(sum.bytes));
        }
    }
    if (sd_manager.isReady()) {
        std::vector<SdFileInfo> months;
        size_t flash_lines = storage_manager.isReady() ? storage_manager.getMovementCount() : 0;
        size_t sd_lines = 0;
        if (sd_manager.listDirectory("historial", months).ok()) {
            for (const SdFileInfo &m : months) {
                if (m.is_directory) continue;
                String path = String("/sdcard/historial/") + m.name;
                FILE *f = fopen(path.c_str(), "rb");
                size_t lines = 0;
                if (f) {
                    for (;;) {
                        const size_t n = fread(buffer, 1, BLOCK, f);
                        if (n == 0) break;
                        for (size_t i = 0; i < n; ++i) if (buffer[i] == '\n') ++lines;
                    }
                    fclose(f);
                }
                sd_lines += lines;
                Serial.printf("[INFO]   historial/%s: %llu bytes, %u movimientos\n", m.name.c_str(),
                              static_cast<unsigned long long>(m.size_bytes), static_cast<unsigned>(lines));
            }
        }
        Serial.printf("[INFO] espejo del historial: flash %u movimientos, microSD %u, procesados %u, trabajo pendiente: %s -> %s\n",
                      static_cast<unsigned>(flash_lines), static_cast<unsigned>(sd_lines), history_mirror::processed_count(),
                      history_mirror::pending() ? "sí" : "no", flash_lines == sd_lines ? "IGUAL" : "DIFERENTE");
    }
    Serial.printf("[INFO] RAM interna libre: %u KB (bloque mayor %u KB); PSRAM libre: %u KB\n",
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024U),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024U),
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024U));
    heap_caps_free(buffer);
    Serial.println("[INFO] FIN.");
}
