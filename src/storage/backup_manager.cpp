#include "backup_manager.h"

#include <Arduino.h>
#include <FS.h>
#include <algorithm>
#include <esp_heap_caps.h>
#include <string.h>
#include <string>
#include <vector>

#include "../time/time_manager.h"
#include "bank_littlefs.h"
#include "sd_manager.h"
#include "storage_manager.h"

extern StorageManager storage_manager;

namespace {

constexpr char BACKUP_DIR[] = "respaldos";
constexpr char BACKUP_PREFIX[] = "datos_";
constexpr char BACKUP_SUFFIX[] = ".respaldo";  // .bak/.tmp están reservados por SDManager
constexpr char BACKUP_MAGIC[] = "BANCOBK1\n";
constexpr size_t BACKUP_MAX_BYTES = 256U * 1024U;
constexpr const char *SOURCE_FILES[] = {
    "/data/accounts.ndjson", "/data/movements.ndjson", "/data/activities.ndjson",
    "/data/activity_claims.ndjson", "/data/pending_transaction.json",
};

uint32_t crc_update(uint32_t crc, const uint8_t *data, size_t length)
{
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return crc;
}

uint32_t crc32(const uint8_t *data, size_t length)
{
    return crc_update(0xFFFFFFFFU, data, length) ^ 0xFFFFFFFFU;
}

bool today_name(char *out, size_t capacity)
{
    struct tm now {};
    if (!time_manager.isSynchronized() || !time_manager.getLocalTime(now)) return false;
    if (now.tm_year < 120) return false;  // antes de 2020: hora no confiable
    snprintf(out, capacity, "%s%04d-%02d-%02d%s", BACKUP_PREFIX, now.tm_year + 1900, now.tm_mon + 1,
             now.tm_mday, BACKUP_SUFFIX);
    return true;
}

bool is_backup_name(const String &name)
{
    // datos_AAAA-MM-DD.respaldo
    const size_t expected = strlen(BACKUP_PREFIX) + 10 + strlen(BACKUP_SUFFIX);
    if (name.length() != expected) return false;
    if (!name.startsWith(BACKUP_PREFIX) || !name.endsWith(BACKUP_SUFFIX)) return false;
    const char *date = name.c_str() + strlen(BACKUP_PREFIX);
    for (int i = 0; i < 10; ++i) {
        const bool dash = (i == 4 || i == 7);
        if (dash ? date[i] != '-' : (date[i] < '0' || date[i] > '9')) return false;
    }
    return true;
}

struct ReadCtx {
    uint8_t *data = nullptr;
    size_t capacity = 0;
    size_t size = 0;
};

bool read_start(void *context, uint64_t file_size)
{
    auto *c = static_cast<ReadCtx *>(context);
    if (file_size > BACKUP_MAX_BYTES + 512U) return false;
    c->data = static_cast<uint8_t *>(heap_caps_malloc(file_size ? file_size : 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!c->data) return false;
    c->capacity = static_cast<size_t>(file_size);
    return true;
}

bool read_chunk(void *context, const uint8_t *data, size_t length)
{
    auto *c = static_cast<ReadCtx *>(context);
    if (c->size + length > c->capacity) return false;
    memcpy(c->data + c->size, data, length);
    c->size += length;
    return true;
}

// Recorre el contenedor y comprueba CRC de cada sección y el total. Devuelve nº de secciones o -1.
int validate_container(const uint8_t *data, size_t size, bool print)
{
    const size_t magic_len = strlen(BACKUP_MAGIC);
    if (size < magic_len || memcmp(data, BACKUP_MAGIC, magic_len) != 0) return -1;
    size_t pos = magic_len;
    int sections = 0;
    while (pos < size) {
        const char *line = reinterpret_cast<const char *>(data + pos);
        const char *eol = static_cast<const char *>(memchr(line, '\n', size - pos));
        if (!eol) return -1;
        const size_t line_len = static_cast<size_t>(eol - line);
        char header[128];
        if (line_len >= sizeof(header)) return -1;
        memcpy(header, line, line_len);
        header[line_len] = 0;
        const size_t body = pos + line_len + 1;
        if (strncmp(header, "#END ", 5) == 0) {
            const uint32_t expected = strtoul(header + 5, nullptr, 16);
            if (crc32(data, pos) != expected) return -1;
            return body == size ? sections : -1;
        }
        char name[64];
        unsigned long length = 0, section_crc = 0;
        if (sscanf(header, "#FILE %63s %lu %lx", name, &length, &section_crc) != 3) return -1;
        if (body + length + 1 > size || data[body + length] != '\n') return -1;
        if (crc32(data + body, length) != static_cast<uint32_t>(section_crc)) return -1;
        if (print) Serial.printf("[BACKUP]   %s %lu bytes CRC=%08lX OK\n", name, length, section_crc);
        ++sections;
        pos = body + length + 1;
    }
    return -1;  // sin #END
}

std::vector<String> list_backups()
{
    std::vector<String> names;
    std::vector<SdFileInfo> entries;
    if (!sd_manager.listDirectory(BACKUP_DIR, entries).ok()) return names;
    for (const SdFileInfo &e : entries)
        if (!e.is_directory && is_backup_name(e.name)) names.push_back(e.name);
    std::sort(names.begin(), names.end(), [](const String &a, const String &b) { return strcmp(a.c_str(), b.c_str()) < 0; });
    return names;
}

void rotate_old(bool verbose)
{
    std::vector<String> names = list_backups();
    while (names.size() > BACKUP_KEEP_COUNT) {
        char path[64];
        snprintf(path, sizeof(path), "%s/%s", BACKUP_DIR, names.front().c_str());
        const SdFileResult r = sd_manager.removeFile(path);
        if (verbose) Serial.printf("[BACKUP] rotación: borrado %s (%s)\n", names.front().c_str(), r.ok() ? "ok" : sd_file_error_name(r.error));
        if (!r.ok()) break;
        names.erase(names.begin());
    }
}

}  // namespace

const char *backup_result_name(BackupResult r)
{
    switch (r) {
        case BackupResult::OK: return "OK";
        case BackupResult::ALREADY_DONE_TODAY: return "ya existe el de hoy";
        case BackupResult::NO_TIME: return "hora sin sincronizar";
        case BackupResult::SD_NOT_READY: return "microSD no disponible";
        case BackupResult::INTERNAL_NOT_READY: return "almacenamiento interno no disponible";
        case BackupResult::TOO_LARGE: return "datos mayores al límite de 256 KB";
        case BackupResult::NO_MEMORY: return "sin memoria PSRAM";
        case BackupResult::READ_FAILED: return "falló la lectura de los datos";
        case BackupResult::WRITE_FAILED: return "falló la escritura en la SD";
        case BackupResult::VERIFY_FAILED: return "la verificación del respaldo falló";
    }
    return "?";
}

BackupResult backup_run_now(bool verbose)
{
    char name[40];
    if (!today_name(name, sizeof(name))) return BackupResult::NO_TIME;
    if (!sd_manager.isReady()) return BackupResult::SD_NOT_READY;
    if (!storage_manager.isReady() || !bank_littlefs.isMounted()) return BackupResult::INTERNAL_NOT_READY;
    if (storage_manager.hasIncompleteTransactions()) return BackupResult::READ_FAILED;

    uint8_t *buffer = static_cast<uint8_t *>(heap_caps_malloc(BACKUP_MAX_BYTES + 512U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buffer) return BackupResult::NO_MEMORY;
    size_t size = 0;
    memcpy(buffer, BACKUP_MAGIC, strlen(BACKUP_MAGIC));
    size = strlen(BACKUP_MAGIC);

    BackupResult result = BackupResult::OK;
    int included = 0;
    for (const char *source : SOURCE_FILES) {
        const BankLittleFsPathStatus status = bank_littlefs.pathStatus(source);
        if (status == BankLittleFsPathStatus::MISSING) continue;  // aún no existe: se omite
        if (status == BankLittleFsPathStatus::ERROR) { result = BackupResult::READ_FAILED; break; }
        File file = bank_littlefs.open(source, FILE_READ);
        if (!file) { result = BackupResult::READ_FAILED; break; }
        const size_t length = file.size();
        if (size + length + 160U > BACKUP_MAX_BYTES) { file.close(); result = BackupResult::TOO_LARGE; break; }
        char header[128];
        const char *short_name = strrchr(source, '/') + 1;
        // La cabecera lleva el CRC, que se conoce tras leer: se reserva el hueco y se rellena.
        uint8_t *body = buffer + size;
        const int header_len = snprintf(header, sizeof(header), "#FILE %s %lu %08lX\n", short_name,
                                        static_cast<unsigned long>(length), 0UL);
        memcpy(body, header, header_len);
        uint8_t *data = body + header_len;
        const size_t got = file.read(data, length);
        file.close();
        if (got != length) { result = BackupResult::READ_FAILED; break; }
        const uint32_t section_crc = crc32(data, length);
        snprintf(header, sizeof(header), "#FILE %s %lu %08lX\n", short_name, static_cast<unsigned long>(length),
                 static_cast<unsigned long>(section_crc));
        memcpy(body, header, header_len);
        data[length] = '\n';
        size += static_cast<size_t>(header_len) + length + 1U;
        ++included;
    }
    if (result == BackupResult::OK) {
        char trailer[32];
        const uint32_t total = crc32(buffer, size);
        const int len = snprintf(trailer, sizeof(trailer), "#END %08lX\n", static_cast<unsigned long>(total));
        memcpy(buffer + size, trailer, len);
        size += static_cast<size_t>(len);

        char path[64];
        sd_manager.createDirectory(BACKUP_DIR);  // ALREADY_EXISTS es normal
        snprintf(path, sizeof(path), "%s/%s", BACKUP_DIR, name);
        const uint32_t started = millis();
        const SdFileResult w = sd_manager.writeFile(path, buffer, size, true);
        if (!w.ok()) {
            if (verbose) Serial.printf("[BACKUP] FALLO escritura %s: %s (errno=%d)\n", path, sd_file_error_name(w.error), w.system_error);
            result = BackupResult::WRITE_FAILED;
        } else {
            ReadCtx rc;
            uint64_t file_size = 0, streamed = 0;
            const SdFileResult r = sd_manager.streamFile(path, read_start, read_chunk, &rc, false, file_size, streamed);
            const bool same = r.ok() && rc.size == size && rc.data && memcmp(rc.data, buffer, size) == 0;
            if (rc.data) heap_caps_free(rc.data);
            if (!same) {
                result = BackupResult::VERIFY_FAILED;
            } else {
                if (verbose)
                    Serial.printf("[BACKUP] OK %s: %d archivos, %u bytes, %lu ms (verificado)\n", name, included,
                                  static_cast<unsigned>(size), static_cast<unsigned long>(millis() - started));
                rotate_old(verbose);
            }
        }
    }
    heap_caps_free(buffer);
    if (verbose && result != BackupResult::OK) Serial.printf("[BACKUP] FALLO: %s\n", backup_result_name(result));
    return result;
}

BackupResult backup_run_if_due()
{
    char name[40];
    if (!today_name(name, sizeof(name))) return BackupResult::NO_TIME;
    if (!sd_manager.isReady()) return BackupResult::SD_NOT_READY;
    char path[64];
    snprintf(path, sizeof(path), "%s/%s", BACKUP_DIR, name);
    bool exists = false;
    if (sd_manager.fileExists(path, exists).ok() && exists) return BackupResult::ALREADY_DONE_TODAY;
    return backup_run_now(true);
}

void backup_list()
{
    if (!sd_manager.isReady()) { Serial.println("[BACKUP] microSD no disponible."); return; }
    std::vector<SdFileInfo> entries;
    if (!sd_manager.listDirectory(BACKUP_DIR, entries).ok()) { Serial.println("[BACKUP] aún no hay carpeta respaldos/."); return; }
    int count = 0;
    for (const SdFileInfo &e : entries) {
        if (e.is_directory || !is_backup_name(e.name)) continue;
        Serial.printf("[BACKUP]   %s (%llu bytes)\n", e.name.c_str(), static_cast<unsigned long long>(e.size_bytes));
        ++count;
    }
    Serial.printf("[BACKUP] %d respaldo(s); se conservan %u.\n", count, static_cast<unsigned>(BACKUP_KEEP_COUNT));
}

bool backup_verify(const char *name)
{
    String file_name(name);
    if (!is_backup_name(file_name)) { Serial.println("[BACKUP] FALLO: nombre no válido (datos_AAAA-MM-DD.respaldo)."); return false; }
    char path[64];
    snprintf(path, sizeof(path), "%s/%s", BACKUP_DIR, name);
    ReadCtx rc;
    uint64_t file_size = 0, streamed = 0;
    const SdFileResult r = sd_manager.streamFile(path, read_start, read_chunk, &rc, false, file_size, streamed);
    if (!r.ok() || !rc.data || rc.size != rc.capacity) {
        Serial.printf("[BACKUP] FALLO lectura %s: %s\n", path, sd_file_error_name(r.error));
        if (rc.data) heap_caps_free(rc.data);
        return false;
    }
    const int sections = validate_container(rc.data, rc.size, true);
    heap_caps_free(rc.data);
    if (sections < 0) { Serial.printf("[BACKUP] FALLO: %s está dañado o incompleto.\n", name); return false; }
    Serial.printf("[BACKUP] %s SANO: %d sección(es), %u bytes.\n", name, sections, static_cast<unsigned>(file_size));
    return true;
}
