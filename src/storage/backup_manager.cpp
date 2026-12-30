#include "backup_manager.h"

#include <Arduino.h>
#include <FS.h>
#include <algorithm>
#include <esp_heap_caps.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <Preferences.h>
#include <string.h>
#include <string>
#include <vector>

#include "../time/time_manager.h"
#include "bank_littlefs.h"
#include "sd_manager.h"
#include "storage_manager.h"
#include "../services/notice_log.h"

extern StorageManager storage_manager;

namespace {

constexpr char BACKUP_DIR[] = "respaldos";
constexpr char BACKUP_PREFIX[] = "datos_";
constexpr char BACKUP_SUFFIX[] = ".respaldo";  // .bak/.tmp están reservados por SDManager
constexpr char BACKUP_MAGIC[] = "BANCOBK1\n";
constexpr size_t BACKUP_MAX_BYTES = 256U * 1024U;          // respaldo de configuración (chico)
constexpr size_t BACKUP_HARD_MAX_BYTES = 4U * 1024U * 1024U;  // respaldo diario: tope de seguridad en PSRAM
constexpr size_t BACKUP_FILE_MAX_BYTES = 1U * 1024U * 1024U;  // un archivo extra (actividad, Evaluación)
size_t g_backup_limit = BACKUP_MAX_BYTES;  // capacidad del respaldo que se está armando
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
    if (file_size > BACKUP_HARD_MAX_BYTES + 512U) return false;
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

// ---- Configuración (NVS) ----
// Una línea por valor: espacio_de_nombres|clave|tipo|valor. Textos y bloques van en hexadecimal (así las
// contraseñas Wi-Fi nunca quedan legibles en el log ni rompen el formato). Solo se escribe en la SD.
void append_hex(std::string &out, const uint8_t *data, size_t length)
{
    static const char HEX_DIGITS[] = "0123456789ABCDEF";
    for (size_t i = 0; i < length; ++i) { out += HEX_DIGITS[data[i] >> 4U]; out += HEX_DIGITS[data[i] & 15U]; }
}

// only_namespaces: lista separada por comas; nullptr = todos los espacios de nombres.
bool export_nvs(std::string &out, const char *only_namespaces, int &lines)
{
    lines = 0;
    nvs_iterator_t it = nullptr;
    esp_err_t err = nvs_entry_find("nvs", nullptr, NVS_TYPE_ANY, &it);
    if (err == ESP_ERR_NVS_NOT_FOUND) return true;
    if (err != ESP_OK) return false;
    bool ok = true;
    while (it != nullptr) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        bool wanted = only_namespaces == nullptr;
        if (!wanted) {
            const std::string list = std::string(",") + only_namespaces + ",";
            wanted = list.find(std::string(",") + info.namespace_name + ",") != std::string::npos;
        }
        if (wanted) {
            nvs_handle_t handle;
            if (nvs_open(info.namespace_name, NVS_READONLY, &handle) == ESP_OK) {
                char head[96];
                snprintf(head, sizeof(head), "%s|%s|", info.namespace_name, info.key);
                std::string line = head;
                bool have = true;
                char number[32];
                switch (info.type) {
                    case NVS_TYPE_U8:  { uint8_t v;  have = nvs_get_u8(handle, info.key, &v) == ESP_OK;  snprintf(number, sizeof(number), "u8|%u", v); line += number; break; }
                    case NVS_TYPE_I8:  { int8_t v;   have = nvs_get_i8(handle, info.key, &v) == ESP_OK;  snprintf(number, sizeof(number), "i8|%d", v); line += number; break; }
                    case NVS_TYPE_U16: { uint16_t v; have = nvs_get_u16(handle, info.key, &v) == ESP_OK; snprintf(number, sizeof(number), "u16|%u", v); line += number; break; }
                    case NVS_TYPE_I16: { int16_t v;  have = nvs_get_i16(handle, info.key, &v) == ESP_OK; snprintf(number, sizeof(number), "i16|%d", v); line += number; break; }
                    case NVS_TYPE_U32: { uint32_t v; have = nvs_get_u32(handle, info.key, &v) == ESP_OK; snprintf(number, sizeof(number), "u32|%lu", static_cast<unsigned long>(v)); line += number; break; }
                    case NVS_TYPE_I32: { int32_t v;  have = nvs_get_i32(handle, info.key, &v) == ESP_OK; snprintf(number, sizeof(number), "i32|%ld", static_cast<long>(v)); line += number; break; }
                    case NVS_TYPE_U64: { uint64_t v; have = nvs_get_u64(handle, info.key, &v) == ESP_OK; snprintf(number, sizeof(number), "u64|%llu", static_cast<unsigned long long>(v)); line += number; break; }
                    case NVS_TYPE_I64: { int64_t v;  have = nvs_get_i64(handle, info.key, &v) == ESP_OK; snprintf(number, sizeof(number), "i64|%lld", static_cast<long long>(v)); line += number; break; }
                    case NVS_TYPE_STR: {
                        size_t length = 0;
                        have = nvs_get_str(handle, info.key, nullptr, &length) == ESP_OK && length > 0 && length <= 1024;
                        if (have) {
                            std::vector<char> text(length);
                            have = nvs_get_str(handle, info.key, text.data(), &length) == ESP_OK;
                            if (have) { line += "str|"; append_hex(line, reinterpret_cast<const uint8_t *>(text.data()), length - 1); }
                        }
                        break;
                    }
                    case NVS_TYPE_BLOB: {
                        size_t length = 0;
                        have = nvs_get_blob(handle, info.key, nullptr, &length) == ESP_OK && length <= 4096;
                        if (have) {
                            std::vector<uint8_t> blob(length ? length : 1);
                            have = nvs_get_blob(handle, info.key, blob.data(), &length) == ESP_OK;
                            if (have) { line += "blob|"; append_hex(line, blob.data(), length); }
                        }
                        break;
                    }
                    default: have = false; break;
                }
                nvs_close(handle);
                if (have) { out += line; out += '\n'; ++lines; }
                else ok = false;
            } else {
                ok = false;
            }
        }
        err = nvs_entry_next(&it);
        if (err != ESP_OK) break;
    }
    nvs_release_iterator(it);
    return ok;
}

// Agrega una sección "#FILE nombre largo crc\ndatos\n" al contenedor en construcción.
bool append_section(uint8_t *buffer, size_t &size, const char *name, const uint8_t *data, size_t length)
{
    if (size + length + 160U > g_backup_limit) return false;
    char header[128];
    const int header_len = snprintf(header, sizeof(header), "#FILE %s %lu %08lX\n", name,
                                    static_cast<unsigned long>(length), static_cast<unsigned long>(crc32(data, length)));
    memcpy(buffer + size, header, header_len);
    size += static_cast<size_t>(header_len);
    if (length) memcpy(buffer + size, data, length);
    size += length;
    buffer[size++] = '\n';
    return true;
}

bool finish_container(uint8_t *buffer, size_t &size)
{
    char trailer[32];
    const int len = snprintf(trailer, sizeof(trailer), "#END %08lX\n", static_cast<unsigned long>(crc32(buffer, size)));
    memcpy(buffer + size, trailer, len);
    size += static_cast<size_t>(len);
    return true;
}

constexpr char CONFIG_PREFIX[] = "config_";

// config_AAAA-MM-DD.respaldo
bool is_config_name(const String &name)
{
    const size_t expected = strlen(CONFIG_PREFIX) + 10 + strlen(BACKUP_SUFFIX);
    if (name.length() != expected || !name.startsWith(CONFIG_PREFIX) || !name.endsWith(BACKUP_SUFFIX)) return false;
    const char *date = name.c_str() + strlen(CONFIG_PREFIX);
    for (int i = 0; i < 10; ++i) {
        const bool dash = (i == 4 || i == 7);
        if (dash ? date[i] != '-' : (date[i] < '0' || date[i] > '9')) return false;
    }
    return true;
}

std::vector<String> list_config_backups()
{
    std::vector<String> names;
    std::vector<SdFileInfo> entries;
    if (!sd_manager.listDirectory(BACKUP_DIR, entries).ok()) return names;
    for (const SdFileInfo &e : entries)
        if (!e.is_directory && is_config_name(e.name)) names.push_back(e.name);
    std::sort(names.begin(), names.end(), [](const String &a, const String &b) { return strcmp(a.c_str(), b.c_str()) < 0; });
    return names;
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

namespace {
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
// Relee el archivo de la SD y lo compara con lo que se escribió, sin segunda copia en memoria.
bool file_matches(const char *path, const uint8_t *expected, size_t size)
{
    CompareCtx ctx = {expected, size, 0, false};
    uint64_t file_size = 0, streamed = 0;
    const SdFileResult r = sd_manager.streamFile(path, compare_start, compare_chunk, &ctx, false, file_size, streamed);
    return r.ok() && ctx.equal && ctx.position == size;
}
// Nombres de las actividades del maestro (/data/tact_NN.bin) que existen, sin límite de cantidad.
std::vector<std::string> list_activity_files(size_t &total_bytes)
{
    std::vector<std::string> names;
    total_bytes = 0;
    File dir = bank_littlefs.open("/data");
    if (!dir || !dir.isDirectory()) return names;
    for (File entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
        const char *full = entry.name();
        const char *base = strrchr(full, '/') ? strrchr(full, '/') + 1 : full;
        const size_t length = strlen(base);
        if (!entry.isDirectory() && strncmp(base, "tact_", 5) == 0 && length > 9 && strcmp(base + length - 4, ".bin") == 0 &&
            length < 40 && entry.size() > 0 && entry.size() <= BACKUP_FILE_MAX_BYTES) {
            names.emplace_back(base);
            total_bytes += entry.size() + 160U;
        }
    }
    return names;
}
}  // namespace

BackupResult backup_run_now(bool verbose)
{
    char name[40];
    if (!today_name(name, sizeof(name))) return BackupResult::NO_TIME;
    if (!sd_manager.isReady()) return BackupResult::SD_NOT_READY;
    if (!storage_manager.isReady() || !bank_littlefs.isMounted()) return BackupResult::INTERNAL_NOT_READY;
    if (!storage_manager.flushDeferredNow()) return BackupResult::READ_FAILED;  // pasa lo pendiente del diario a la flash
    if (storage_manager.hasIncompleteTransactions()) return BackupResult::READ_FAILED;

    // Tamaño necesario: se suma lo que hay ahora (sin límite de alumnos, movimientos ni actividades; solo el tope
    // de seguridad de la PSRAM) y se reserva exactamente eso con un margen.
    size_t estimate = 40U * 1024U;  // magic, hora, tarjetas NFC (NVS), cierre
    for (const char *source : SOURCE_FILES) {
        if (bank_littlefs.pathStatus(source) != BankLittleFsPathStatus::PRESENT) continue;
        File sized = bank_littlefs.open(source, FILE_READ);
        if (sized) { estimate += sized.size() + 160U; sized.close(); }
    }
    size_t activities_bytes = 0;
    const std::vector<std::string> activity_names = list_activity_files(activities_bytes);
    estimate += activities_bytes;
    std::vector<SdFileInfo> eval_entries;
    if (sd_manager.listDirectory("banco_escolar/evaluacion", eval_entries).ok()) {
        for (const SdFileInfo &entry : eval_entries)
            if (!entry.is_directory && entry.size_bytes > 0 && entry.size_bytes <= BACKUP_FILE_MAX_BYTES) estimate += entry.size_bytes + 160U;
    }
    if (estimate > BACKUP_HARD_MAX_BYTES) return BackupResult::TOO_LARGE;
    g_backup_limit = estimate;
    uint8_t *buffer = static_cast<uint8_t *>(heap_caps_malloc(estimate + 512U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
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
        if (size + length + 160U > g_backup_limit) { file.close(); result = BackupResult::TOO_LARGE; break; }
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
        struct tm created {};
        if (time_manager.getLocalTime(created)) {
            char stamp[24];
            snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d:%02d", created.tm_year + 1900, created.tm_mon + 1,
                     created.tm_mday, created.tm_hour, created.tm_min);
            append_section(buffer, size, "creado", reinterpret_cast<const uint8_t *>(stamp), strlen(stamp));
        }
        // Actividades del maestro (flash, /data/tact_NN.bin) y datos de Evaluación (microSD): son chicos y no
        // tenían otra copia. Si alguno no cabe en el límite se omite con aviso, sin tirar todo el respaldo.
        {
            int extra_files = 0;
            for (const std::string &base : activity_names) {
                char source[64];
                snprintf(source, sizeof(source), "/data/%s", base.c_str());
                File file = bank_littlefs.open(source, FILE_READ);
                if (!file) continue;
                const size_t length = file.size();
                std::vector<uint8_t> data(length ? length : 1);
                const bool read_ok = length > 0 && file.read(data.data(), length) == length;
                file.close();
                if (read_ok && append_section(buffer, size, base.c_str(), data.data(), length)) ++extra_files;
                else if (verbose) Serial.printf("[BACKUP] AVISO: %s no se incluyó\n", base.c_str());
            }
            for (const SdFileInfo &entry : eval_entries) {
                if (entry.is_directory || entry.size_bytes == 0 || entry.size_bytes > BACKUP_FILE_MAX_BYTES || entry.name.length() > 40) continue;
                char path[96];
                snprintf(path, sizeof(path), "banco_escolar/evaluacion/%s", entry.name.c_str());
                std::vector<uint8_t> data;
                char name[64];
                snprintf(name, sizeof(name), "eval_%s", entry.name.c_str());
                bool clean_name = true;
                for (const char *c = name; *c; ++c) if (*c == ' ' || *c == '/' || *c == '\\') clean_name = false;
                if (clean_name && sd_manager.readFile(path, data).ok() && !data.empty() &&
                    append_section(buffer, size, name, data.data(), data.size())) ++extra_files;
                else if (verbose) Serial.printf("[BACKUP] AVISO: %s no se incluyó\n", entry.name.c_str());
            }
            included += extra_files;
        }
        // Tabla de tarjetas NFC y claves de alumnos (están en NVS, no en LittleFS).
        std::string nvs_text;
        int nvs_lines = 0;
        if (export_nvs(nvs_text, "banco_cards,banco_acc", nvs_lines) && nvs_lines > 0 &&
            append_section(buffer, size, "tarjetas_nfc.txt", reinterpret_cast<const uint8_t *>(nvs_text.data()), nvs_text.size()))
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
            const bool same = file_matches(path, buffer, size);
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
    if (result != BackupResult::NO_TIME)
        notice_log::add_now(result == BackupResult::OK ? notice_log::Type::BACKUP_DAILY_OK : notice_log::Type::BACKUP_DAILY_FAILED);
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
        char created[32];
        if (!backup_created_time(e.name.c_str(), created, sizeof(created))) snprintf(created, sizeof(created), "sin hora guardada");
        Serial.printf("[BACKUP]   %s (%llu bytes) creado: %s\n", e.name.c_str(), static_cast<unsigned long long>(e.size_bytes), created);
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

// ---- Respaldo semanal de configuración (todo el NVS, con contraseñas Wi-Fi; solo vive en la SD) ----
BackupResult backup_config_now(bool verbose)
{
    struct tm now {};
    if (!time_manager.isSynchronized() || !time_manager.getLocalTime(now) || now.tm_year < 120) return BackupResult::NO_TIME;
    if (!sd_manager.isReady()) return BackupResult::SD_NOT_READY;
    std::string text;
    int lines = 0;
    if (!export_nvs(text, nullptr, lines)) return BackupResult::READ_FAILED;
    g_backup_limit = BACKUP_MAX_BYTES;
    if (text.size() + 512U > BACKUP_MAX_BYTES) return BackupResult::TOO_LARGE;
    uint8_t *buffer = static_cast<uint8_t *>(heap_caps_malloc(BACKUP_MAX_BYTES + 512U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buffer) return BackupResult::NO_MEMORY;
    size_t size = strlen(BACKUP_MAGIC);
    memcpy(buffer, BACKUP_MAGIC, size);
    char date[16];
    snprintf(date, sizeof(date), "%04d-%02d-%02d", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
    BackupResult result = BackupResult::OK;
    char stamp[24];
    snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d:%02d", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday,
             now.tm_hour, now.tm_min);
    if (!append_section(buffer, size, "fecha", reinterpret_cast<const uint8_t *>(date), 10) ||
        !append_section(buffer, size, "creado", reinterpret_cast<const uint8_t *>(stamp), strlen(stamp)) ||
        !append_section(buffer, size, "nvs.txt", reinterpret_cast<const uint8_t *>(text.data()), text.size())) {
        result = BackupResult::TOO_LARGE;
    } else {
        finish_container(buffer, size);
        sd_manager.createDirectory(BACKUP_DIR);
        // Archivo NUEVO con la fecha en el nombre: el anterior no se toca hasta verificar este.
        char path[64];
        snprintf(path, sizeof(path), "%s/%s%s%s", BACKUP_DIR, CONFIG_PREFIX, date, BACKUP_SUFFIX);
        if (!sd_manager.writeFile(path, buffer, size, true).ok()) {
            result = BackupResult::WRITE_FAILED;
        } else {
            ReadCtx rc;
            uint64_t file_size = 0, streamed = 0;
            const SdFileResult r = sd_manager.streamFile(path, read_start, read_chunk, &rc, false, file_size, streamed);
            const bool same = r.ok() && rc.size == size && rc.data && memcmp(rc.data, buffer, size) == 0 &&
                              validate_container(rc.data, rc.size, false) >= 0;
            if (rc.data) heap_caps_free(rc.data);
            if (!same) {
                result = BackupResult::VERIFY_FAILED;  // el anterior queda intacto
            } else {
                // Verificado: ahora sí se borran las configuraciones anteriores.
                const std::string keep = std::string(CONFIG_PREFIX) + date + BACKUP_SUFFIX;
                for (const String &old_name : list_config_backups()) {
                    if (keep == old_name.c_str()) continue;
                    char old_path[64];
                    snprintf(old_path, sizeof(old_path), "%s/%s", BACKUP_DIR, old_name.c_str());
                    sd_manager.removeFile(old_path);
                }
                sd_manager.removeFile("respaldos/configuracion.respaldo");  // nombre de la primera versión (si existe)
            }
        }
    }
    heap_caps_free(buffer);
    notice_log::add_now(result == BackupResult::OK ? notice_log::Type::BACKUP_WEEKLY_OK : notice_log::Type::BACKUP_WEEKLY_FAILED);
    if (verbose) {
        if (result == BackupResult::OK) Serial.printf("[BACKUP] Configuración OK: %d valores, %u bytes (verificado)\n", lines, static_cast<unsigned>(size));
        else Serial.printf("[BACKUP] Configuración FALLO: %s\n", backup_result_name(result));
    }
    return result;
}

namespace {

// Fecha (AAAAMMDD) del respaldo de configuración más reciente (sale del nombre); 0 si no hay.
int config_backup_date()
{
    const std::vector<String> names = list_config_backups();
    if (names.empty()) return 0;
    int y = 0, m = 0, d = 0;
    if (sscanf(names.back().c_str() + strlen(CONFIG_PREFIX), "%4d-%2d-%2d", &y, &m, &d) != 3) return 0;
    return y * 10000 + m * 100 + d;
}

int ymd_of(const struct tm &t) { return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday; }

}  // namespace

// Planificador: lo llama el ciclo principal. Respeta los horarios de la pantalla Desarrollo (NVS banco_bkp).
// Si la terminal estaba apagada a la hora programada, lo hace al encender en cuanto haya hora y SD.
void backup_service(bool idle_allowed)
{
    static uint32_t next_check_ms = 0;
    static uint32_t retry_after_ms = 0;
    static int weekly_done_ymd = -1;  // -1 = aún no leído de la SD
    const uint32_t now_ms = millis();
    if (!idle_allowed || now_ms < next_check_ms || now_ms < retry_after_ms) return;
    next_check_ms = now_ms + 30000U;
    if (!sd_manager.isReady() || !storage_manager.isReady() || !time_manager.isSynchronized()) return;
    struct tm now {};
    if (!time_manager.getLocalTime(now) || now.tm_year < 120) return;

    bool daily_enabled = false, weekly_enabled = false;
    int8_t dh = -1, dm = -1, wd = -1, wh = -1, wm = -1;
    {
        Preferences prefs;
        if (!prefs.begin("banco_bkp", true)) return;
        daily_enabled = prefs.getBool("de", false);
        dh = prefs.getChar("dh", -1); dm = prefs.getChar("dm", -1);
        weekly_enabled = prefs.getBool("we", false);
        wd = prefs.getChar("wd", -1); wh = prefs.getChar("wh", -1); wm = prefs.getChar("wm", -1);
        prefs.end();
    }
    const int minutes_now = now.tm_hour * 60 + now.tm_min;
    if (daily_enabled && dh >= 0 && dm >= 0 && minutes_now >= dh * 60 + dm) {
        const BackupResult result = backup_run_if_due();
        if (result == BackupResult::OK) Serial.println("[BACKUP] Respaldo diario automático hecho");
        else if (result == BackupResult::ALREADY_DONE_TODAY) {
            static int logged_ymd = 0;
            if (logged_ymd != ymd_of(now)) {
                logged_ymd = ymd_of(now);
                Serial.println("[BACKUP] Respaldo diario: el de hoy ya existe, no se repite");
            }
        } else {
            Serial.printf("[BACKUP] Respaldo diario automático falló: %s; se reintenta en 30 min\n", backup_result_name(result));
            retry_after_ms = now_ms + 1800000U;
            return;
        }
    }
    if (weekly_enabled && wd >= 0 && wh >= 0) {
        const int minute = wm >= 0 ? wm : 0;
        // Última ocurrencia programada (día de la semana y hora) que ya pasó.
        const int weekday_mon0 = (now.tm_wday + 6) % 7;
        int days_back = (weekday_mon0 - wd + 7) % 7;
        if (days_back == 0 && minutes_now < wh * 60 + minute) days_back = 7;
        struct tm due = now;
        due.tm_mday -= days_back;
        mktime(&due);
        const int due_ymd = ymd_of(due);
        if (weekly_done_ymd < 0) weekly_done_ymd = config_backup_date();
        if (weekly_done_ymd < due_ymd) {
            const BackupResult result = backup_config_now(true);
            if (result == BackupResult::OK) weekly_done_ymd = ymd_of(now);
            else retry_after_ms = now_ms + 1800000U;
        }
    }
}

// Hora de creación guardada dentro del respaldo (sección "creado"): "22 dic 2026 10:30". false si no la tiene.
bool backup_created_time(const char *file_name, char *out, size_t capacity)
{
    if (!sd_manager.isReady() || file_name == nullptr || capacity < 20) return false;
    const String name(file_name);
    if (!is_backup_name(name) && !is_config_name(name)) return false;
    char path[64];
    snprintf(path, sizeof(path), "%s/%s", BACKUP_DIR, file_name);
    ReadCtx rc;
    uint64_t file_size = 0, streamed = 0;
    const SdFileResult r = sd_manager.streamFile(path, read_start, read_chunk, &rc, false, file_size, streamed);
    bool found = false;
    if (r.ok() && rc.data && rc.size == rc.capacity) {
        const char *tag = "#FILE creado ";
        const uint8_t *hit = static_cast<const uint8_t *>(memmem(rc.data, rc.size, tag, strlen(tag)));
        if (hit) {
            const char *eol = static_cast<const char *>(memchr(hit, '\n', rc.data + rc.size - hit));
            int y = 0, mo = 0, d = 0, h = 0, mi = 0;
            if (eol && eol + 17 <= reinterpret_cast<const char *>(rc.data + rc.size) &&
                sscanf(eol + 1, "%4d-%2d-%2d %2d:%2d", &y, &mo, &d, &h, &mi) == 5 && mo >= 1 && mo <= 12) {
                static const char *const MONTHS[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
                snprintf(out, capacity, "%d %s %d %02d:%02d", d, MONTHS[mo - 1], y, h, mi);
                found = true;
            }
        }
    }
    if (rc.data) heap_caps_free(rc.data);
    return found;
}

// Nombre del respaldo de configuración más reciente ("" si no hay).
bool backup_latest_config_name(char *out, size_t capacity)
{
    if (!sd_manager.isReady() || capacity < 32) return false;
    const std::vector<String> names = list_config_backups();
    if (names.empty()) return false;
    snprintf(out, capacity, "%s", names.back().c_str());
    return true;
}

// Borra un respaldo por nombre (datos_* o config_*). Para pruebas por comando.
bool backup_delete(const char *file_name)
{
    if (!sd_manager.isReady() || file_name == nullptr) return false;
    const String name(file_name);
    if (!is_backup_name(name) && !is_config_name(name)) { Serial.println("[BACKUP] FALLO: nombre no válido."); return false; }
    char path[64];
    snprintf(path, sizeof(path), "%s/%s", BACKUP_DIR, file_name);
    const SdFileResult r = sd_manager.removeFile(path);
    Serial.printf("[BACKUP] borrar %s: %s\n", file_name, r.ok() ? "ok" : sd_file_error_name(r.error));
    return r.ok();
}
