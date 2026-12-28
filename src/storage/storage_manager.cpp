#include "storage_manager.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include "bank_littlefs.h"
#include <Preferences.h>
#include <esp_partition.h>
#include <nvs.h>

#include <cstring>
#include <ctime>
#include <limits>
#include <mutex>
#include <vector>

#include "time/time_manager.h"
#include "activity_claim_storage_manager.h"
#include "activity_session.h"
#include "ota_maintenance_gate.h"
#include "history_mirror.h"
#include "sd_manager.h"
#include "../services/notice_log.h"

namespace {
constexpr char STORAGE_MOUNT_PATH[] = "/littlefs";
constexpr char MOVEMENTS_DIRECTORY[] = "/data";
constexpr char MOVEMENTS_FILE[] = "/data/movements.ndjson";
constexpr char ACCOUNTS_FILE[] = "/data/accounts.ndjson";
constexpr char ACCOUNT_TXN_FILE[] = "/data/pending_transaction.json";
constexpr char ID_NAMESPACE[] = "bank_storage";
constexpr char NEXT_MOVEMENT_ID_KEY[] = "next_mv_id";
constexpr char FS_INITIALIZED_KEY[] = "fs_initialized";
constexpr char FS_FORMAT_ATTEMPTED_KEY[] = "fs_fmt_try";
constexpr char TEST_DONE_KEY[] = "st_test_done";
constexpr char TEST_ID_KEY[] = "storage_test_id";
constexpr uint32_t EXPECTED_FS_OFFSET = 0xC90000;
constexpr size_t EXPECTED_FS_SIZE = 0x360000;
constexpr size_t MAX_MOVEMENT_LINE_LENGTH = 384;
constexpr time_t MIN_VALID_EPOCH = 1735689600; // 2025-01-01 UTC, same gate as TimeManager.

constexpr bool validBalanceChange(int64_t balance, int64_t amount)
{
    return balance >= 0 && balance <= MAX_ACCOUNT_BALANCE && amount != 0 &&
           amount >= -balance && amount <= MAX_ACCOUNT_BALANCE - balance;
}

struct StorageOperationGuard {
    explicit StorageOperationGuard(bool &active_flag) : flag(active_flag), acquired(!active_flag)
    { if (acquired) flag = true; }
    ~StorageOperationGuard() { if (acquired) flag = false; }
    bool &flag;
    bool acquired;
};

static_assert(validBalanceChange(125, -5) && 125 + (-5) == 120, "125 - 5 validation");
static_assert(validBalanceChange(125, -125) && 125 + (-125) == 0, "125 - 125 validation");
static_assert(!validBalanceChange(125, -126), "insufficient balance validation");
static_assert(!validBalanceChange(0, -5), "negative balance rejection");
static_assert(validBalanceChange(120, 5) && 120 + 5 == 125, "120 + 5 validation");
static_assert(validBalanceChange(120, 10) && 120 + 10 == 130, "120 + 10 validation");
static_assert(!validBalanceChange(120, 0), "zero movement rejection");
static_assert(!validBalanceChange(MAX_ACCOUNT_BALANCE, 1), "balance overflow rejection");

const char *movementTypeName(StoredMovementType type)
{
    return type == StoredMovementType::ENTRY ? "entry" : "exit";
}

const char *originName(StoredRecordOrigin origin)
{
    return origin == StoredRecordOrigin::PANEL ? "panel" : "terminal";
}

bool parseMovementLine(const char *line, MovementRecord &record)
{
    StaticJsonDocument<512> document;
    if (deserializeJson(document, line) != DeserializationError::Ok) return false;
    if ((document["schema_version"] | 0) != STORAGE_SCHEMA_VERSION) return false;
    if (strcmp(document["record"] | "", "movement") != 0) return false;
    if (!document["id"].is<uint64_t>() || !document["student_id"].is<uint16_t>() ||
        !document["amount"].is<int32_t>() || !document["timestamp"].is<int64_t>()) return false;

    const char *type = document["type"] | "";
    const char *origin = document["origin"] | "";
    const char *reason = document["reason"] | "";
    if (strcmp(type, "entry") == 0) record.type = StoredMovementType::ENTRY;
    else if (strcmp(type, "exit") == 0) record.type = StoredMovementType::EXIT;
    else return false;
    if (strcmp(origin, "terminal") == 0) record.origin = StoredRecordOrigin::TERMINAL;
    else if (strcmp(origin, "panel") == 0) record.origin = StoredRecordOrigin::PANEL;
    else return false;
    if (strlen(reason) > MOVEMENT_REASON_MAX_LENGTH) return false;

    record.id = document["id"].as<uint64_t>();
    record.student_id = document["student_id"].as<uint16_t>();
    record.amount = document["amount"].as<int32_t>();
    record.timestamp = document["timestamp"].as<int64_t>();
    record.synced = document["synced"] | false;
    record.schema_version = STORAGE_SCHEMA_VERSION;
    memcpy(record.reason, reason, strlen(reason) + 1);
    return record.id != 0 && record.timestamp >= MIN_VALID_EPOCH;
}

bool parseAccountLine(const char *line, StudentAccount &account)
{
    StaticJsonDocument<192> document;
    if (deserializeJson(document, line) != DeserializationError::Ok ||
        (document["schema_version"] | 0) != 1 ||
        strcmp(document["record"] | "", "account") != 0 ||
        !document["student_id"].is<uint16_t>() || !document["balance"].is<int64_t>()) return false;
    account.student_id = document["student_id"].as<uint16_t>();
    account.balance = document["balance"].as<int64_t>();
    account.schema_version = 1;
    return account.student_id != 0 && account.balance >= 0 && account.balance <= MAX_ACCOUNT_BALANCE;
}

// Lector de líneas por bloques (etapa 1c del plan de almacenamiento): file.read() byte a byte con
// file.available() tardaba ~21 us por byte; leer bloques de 512 B es mucho más rápido. Misma semántica
// que antes: una línea termina en '\n' o al final del archivo; si no cabe en `capacity`, se descarta el
// resto y `overflow` queda en true; devuelve false solo cuando ya no queda ningún byte por leer.
struct LineReader {
    explicit LineReader(File &f) : file(f) {}
    File &file;
    uint8_t block[512];
    size_t position = 0;
    size_t length = 0;
    bool at_eof = false;

    bool fill()
    {
        if (at_eof) return false;
        const size_t count = file.read(block, sizeof(block));
        position = 0;
        length = count;
        if (count == 0) { at_eof = true; return false; }
        return true;
    }
};

bool readBoundedLine(LineReader &reader, char *line, size_t capacity, bool &overflow);

// ---- Saldos (etapa 1 del plan de almacenamiento, docs/PLAN_ALMACENAMIENTO.md) ----
// accounts.ndjson guarda una línea por MOVIMIENTO; antes se leía entero y byte a byte en cada consulta de
// saldo (89 ms con 38 líneas, segundos con miles). Ahora se lee por bloques UNA vez y se guarda el último
// saldo de cada alumno en RAM. Solo este módulo escribe el archivo (agregar, archivar, borrar): cualquier
// código nuevo que lo cambie (p. ej. restaurar un respaldo) DEBE llamar a invalidateAccountCache(). No se
// comprueba el tamaño en cada consulta porque abrir un archivo de la flash cuesta ~30 ms. El archivo sigue
// siendo la fuente de verdad.
struct AccountCache {
    bool valid = false;
    size_t file_size = 0;
    std::vector<StudentAccount> entries;
};
AccountCache account_cache;
std::mutex account_cache_mutex;

void mergeAccount(std::vector<StudentAccount> &entries, const StudentAccount &account)
{
    for (StudentAccount &existing : entries) {
        if (existing.student_id == account.student_id) { existing = account; return; }
    }
    entries.push_back(account);
}

bool currentAccountsFileSize(size_t &size)
{
    size = 0;
    const BankLittleFsPathStatus status = bank_littlefs.pathStatus(ACCOUNTS_FILE);
    if (status == BankLittleFsPathStatus::MISSING) return true;
    if (status != BankLittleFsPathStatus::PRESENT) return false;
    File file = bank_littlefs.open(ACCOUNTS_FILE, FILE_READ);
    if (!file) return false;
    size = file.size();
    file.close();
    return true;
}

// Lee todo accounts.ndjson en bloques de 512 B. Una línea completa inválida o demasiado larga es error.
// Un final sin salto de línea es un agregado interrumpido: se ignora (o es error si require_clean_end).
bool scanAccountsFile(std::vector<StudentAccount> &entries, size_t &file_size, bool require_clean_end)
{
    entries.clear();
    file_size = 0;
    const BankLittleFsPathStatus status = bank_littlefs.pathStatus(ACCOUNTS_FILE);
    if (status == BankLittleFsPathStatus::MISSING) return true;
    if (status != BankLittleFsPathStatus::PRESENT) return false;
    File file = bank_littlefs.open(ACCOUNTS_FILE, FILE_READ);
    if (!file) return false;
    uint8_t block[512];
    char line[256];
    size_t length = 0;
    for (;;) {
        const size_t count = file.read(block, sizeof(block));
        if (count == 0) break;
        for (size_t i = 0; i < count; ++i) {
            const char c = static_cast<char>(block[i]);
            if (c == '\n') {
                line[length] = '\0';
                StudentAccount account = {};
                if (length == 0 || !parseAccountLine(line, account)) { file.close(); return false; }
                mergeAccount(entries, account);
                length = 0;
            } else if (length + 1 < sizeof(line)) {
                line[length++] = c;
            } else {
                file.close();
                return false;
            }
        }
    }
    file_size = file.size();
    file.close();
    return !require_clean_end || length == 0;
}

void invalidateAccountCache()
{
    std::lock_guard<std::mutex> lock(account_cache_mutex);
    account_cache.valid = false;
    account_cache.entries.clear();
}

// Tras agregar una línea de saldo con éxito: actualiza la caché sin tocar la flash. Un agregado fallido o
// incompleto deja una línea sin salto final, que el escaneo ignora, así que la caché sigue coincidiendo.
void accountCacheAppended(const StudentAccount &account, size_t appended_bytes)
{
    std::lock_guard<std::mutex> lock(account_cache_mutex);
    if (!account_cache.valid) return;
    mergeAccount(account_cache.entries, account);
    account_cache.file_size += appended_bytes;
}

// Escritura a flash de un saldo que ya está en la caché (cola diferida): solo suma los bytes.
void accountCacheBytesOnly(size_t appended_bytes)
{
    std::lock_guard<std::mutex> lock(account_cache_mutex);
    if (account_cache.valid) account_cache.file_size += appended_bytes;
}

// Etapa 4: movimientos confirmados en el diario de la microSD y pendientes de pasar a la flash.
struct DeferredMovement {
    MovementRecord record;
    int64_t new_balance;
};
constexpr char JOURNAL_DIR[] = "journal";
constexpr char JOURNAL_FILE[] = "journal/pendientes.ndjson";
constexpr size_t DEFERRED_QUEUE_MAX = 24;
constexpr size_t JOURNAL_MAX_BYTES = 64 * 1024;
constexpr uint32_t DEFERRED_RETRY_MS = 5000;
std::vector<DeferredMovement> deferred_queue;
std::mutex deferred_mutex;

size_t deferredQueueSize()
{
    std::lock_guard<std::mutex> lock(deferred_mutex);
    return deferred_queue.size();
}

bool readLatestAccount(uint16_t student_id, StudentAccount &out, bool &found)
{
    found = false;
    std::lock_guard<std::mutex> lock(account_cache_mutex);
    if (!account_cache.valid) {
        std::vector<StudentAccount> entries;
        size_t scanned = 0;
        if (!scanAccountsFile(entries, scanned, false)) return false;
        account_cache.entries.swap(entries);
        account_cache.file_size = scanned;
        account_cache.valid = true;
    }
    for (const StudentAccount &entry : account_cache.entries) {
        if (entry.student_id == student_id) { out = entry; found = true; break; }
    }
    return true;
}

bool validateAccountSnapshots()
{
    const BankLittleFsPathStatus account_file = bank_littlefs.pathStatus(ACCOUNTS_FILE);
    if (account_file == BankLittleFsPathStatus::MISSING) return true;
    if (account_file != BankLittleFsPathStatus::PRESENT) return false;
    std::vector<StudentAccount> entries;
    size_t size = 0;
    // A pending candidate must not accept an incomplete account snapshot.
    // Leave the bytes untouched so the reference firmware can inspect them.
    if (!scanAccountsFile(entries, size, true)) return false;
    std::lock_guard<std::mutex> lock(account_cache_mutex);  // aprovecha la lectura para calentar la caché
    account_cache.entries.swap(entries);
    account_cache.file_size = size;
    account_cache.valid = true;
    return true;
}

bool validateCompleteMovementRecords()
{
    File file = bank_littlefs.open(MOVEMENTS_FILE, FILE_READ);
    if (!file) return false;
    char line[MAX_MOVEMENT_LINE_LENGTH];
    size_t length = 0;
    while (file.available()) {
        const int value = file.read();
        if (value < 0) break;
        if (value == '\n') {
            line[length] = '\0';
            MovementRecord movement = {};
            if (length == 0 || !parseMovementLine(line, movement)) { file.close(); return false; }
            length = 0;
        } else if (length + 1 < sizeof(line)) {
            line[length++] = static_cast<char>(value);
        } else {
            file.close();
            return false;
        }
    }
    const bool reached_file_end = file.position() == file.size();
    file.close();
    // An interrupted append is not repaired here; it rejects the candidate
    // and remains byte-for-byte available to the reference firmware.
    return reached_file_end && length == 0;
}

bool writePendingTransaction(uint16_t student_id, uint64_t movement_id,
                             int64_t old_balance, int64_t new_balance,
                             int32_t amount, int64_t timestamp,
                             StoredMovementType type, const char *reason,
                             StoredRecordOrigin origin, const ActivityClaim *claim = nullptr)
{
    StaticJsonDocument<512> document;
    document["schema_version"] = claim == nullptr ? 1 : 2;
    document["student_id"] = student_id;
    document["movement_id"] = movement_id;
    document["old_balance"] = old_balance;
    document["new_balance"] = new_balance;
    document["amount"] = amount;
    document["timestamp"] = timestamp;
    document["type"] = movementTypeName(type);
    document["reason"] = reason;
    document["origin"] = originName(origin);
    if (claim != nullptr) {
        JsonObject claim_document = document.createNestedObject("activity_claim");
        claim_document["id"] = claim->id;
        claim_document["activity_id"] = claim->activity_id;
        claim_document["student_id"] = claim->student_id;
        claim_document["reward_amount"] = claim->reward_amount;
        claim_document["claimed_at"] = claim->claimed_at;
        claim_document["movement_id"] = movement_id;
        claim_document["status"] = "paid";
        claim_document["void_movement_id"] = 0;
    }
    if (document.overflowed()) return false;
    File file = bank_littlefs.open(ACCOUNT_TXN_FILE, FILE_WRITE);
    if (!file) return false;
    const size_t expected = measureJson(document);
    const size_t written = serializeJson(document, file);
    file.flush();
    file.close();
    return written == expected;
}

bool findMovementById(uint64_t id, MovementRecord &found, size_t &matches)
{
    File file = bank_littlefs.open(MOVEMENTS_FILE, FILE_READ);
    if (!file) return false;
    matches = 0;
    char line[MAX_MOVEMENT_LINE_LENGTH];
    bool overflow = false;
    LineReader reader(file);
    while (readBoundedLine(reader, line, sizeof(line), overflow)) {
        MovementRecord record = {};
        if (!overflow && parseMovementLine(line, record) && record.id == id) {
            found = record;
            ++matches;
        }
    }
    file.close();
    return true;
}

bool readBoundedLine(LineReader &reader, char *line, size_t capacity, bool &overflow)
{
    size_t length = 0;
    overflow = false;
    bool read_any = false;
    for (;;) {
        if (reader.position >= reader.length && !reader.fill()) break;
        const uint8_t value = reader.block[reader.position++];
        read_any = true;
        if (value == '\n') break;
        if (length + 1 < capacity) line[length++] = static_cast<char>(value);
        else overflow = true;
    }
    line[length] = '\0';
    return read_any;
}

bool persistNextMovementId(uint64_t next_id)
{
    Preferences preferences;
    if (!preferences.begin(ID_NAMESPACE, false)) return false;
    const size_t written = preferences.putULong64(NEXT_MOVEMENT_ID_KEY, next_id);
    preferences.end();
    return written == sizeof(uint64_t);
}

uint64_t storedNextMovementId()
{
    Preferences preferences;
    if (!preferences.begin(ID_NAMESPACE, true)) return 0;
    const uint64_t value = preferences.getULong64(NEXT_MOVEMENT_ID_KEY, 0);
    preferences.end();
    return value;
}

uint64_t findMaximumMovementId()
{
    File file = bank_littlefs.open(MOVEMENTS_FILE, FILE_READ);
    if (!file) return 0;

    uint64_t maximum_id = 0;
    char line[MAX_MOVEMENT_LINE_LENGTH];
    bool overflow = false;
    LineReader reader(file);
    while (readBoundedLine(reader, line, sizeof(line), overflow)) {
        MovementRecord record = {};
        if (!overflow && parseMovementLine(line, record) && record.id > maximum_id) {
            maximum_id = record.id;
        }
    }
    file.close();
    return maximum_id;
}

size_t countMovements(bool pending_only)
{
    File file = bank_littlefs.open(MOVEMENTS_FILE, FILE_READ);
    if (!file) return 0;

    size_t count = 0;
    char line[MAX_MOVEMENT_LINE_LENGTH];
    bool overflow = false;
    LineReader reader(file);
    while (readBoundedLine(reader, line, sizeof(line), overflow)) {
        MovementRecord record = {};
        if (!overflow && parseMovementLine(line, record) && (!pending_only || !record.synced)) ++count;
    }
    file.close();
    return count;
}

StorageResult readMovementRecords(size_t offset, MovementRecord *records, size_t capacity,
                                  size_t &read_count, bool pending_only)
{
    read_count = 0;
    if (records == nullptr && capacity != 0) return StorageResult::STORAGE_INVALID_ARGUMENT;
    File file = bank_littlefs.open(MOVEMENTS_FILE, FILE_READ);
    if (!file) return StorageResult::STORAGE_IO_ERROR;

    size_t matching_index = 0;
    char line[MAX_MOVEMENT_LINE_LENGTH];
    bool overflow = false;
    LineReader reader(file);
    while (readBoundedLine(reader, line, sizeof(line), overflow)) {
        MovementRecord record = {};
        if (overflow || !parseMovementLine(line, record) || (pending_only && record.synced)) continue;
        if (matching_index++ < offset) continue;
        if (read_count >= capacity) break;
        records[read_count++] = record;
    }
    file.close();
    return StorageResult::STORAGE_OK;
}

bool readStorageTestMarker(bool &done, uint64_t &test_id)
{
    Preferences preferences;
    if (!preferences.begin(ID_NAMESPACE, true)) return false;
    done = preferences.getBool(TEST_DONE_KEY, false);
    test_id = preferences.getULong64(TEST_ID_KEY, 0);
    preferences.end();
    return true;
}

bool writeStorageTestMarker(uint64_t test_id)
{
    Preferences preferences;
    if (!preferences.begin(ID_NAMESPACE, false)) return false;
    const size_t id_written = preferences.putULong64(TEST_ID_KEY, test_id);
    const size_t done_written = preferences.putBool(TEST_DONE_KEY, true);
    preferences.end();
    return id_written == sizeof(uint64_t) && done_written == sizeof(uint8_t);
}

bool readFilesystemGuard(bool &initialized, bool &format_attempted)
{
    nvs_handle_t handle;
    esp_err_t error = nvs_open(ID_NAMESPACE, NVS_READONLY, &handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) {
        // A read-only open cannot create a namespace on its first use.
        error = nvs_open(ID_NAMESPACE, NVS_READWRITE, &handle);
        if (error == ESP_OK) Serial.println("[Storage] NVS bank_storage inicializado");
    }
    if (error != ESP_OK) {
        Serial.printf("[Storage] Error al abrir NVS; formato bloqueado: %s\n",
                      esp_err_to_name(error));
        return false;
    }

    // Preferences::putBool stores an NVS u8. Only a missing key means false;
    // a type mismatch or another read error must not authorize formatting.
    auto read_bool = [handle](const char *key, bool &value) {
        uint8_t raw = 0;
        const esp_err_t read_error = nvs_get_u8(handle, key, &raw);
        if (read_error == ESP_ERR_NVS_NOT_FOUND) {
            value = false;
            return true;
        }
        if (read_error != ESP_OK || raw > 1) {
            Serial.printf("[Storage] Error al leer NVS (%s); formato bloqueado: %s\n",
                          key, read_error == ESP_OK ? "valor invalido" : esp_err_to_name(read_error));
            return false;
        }
        value = raw == 1;
        return true;
    };

    const bool valid = read_bool(FS_INITIALIZED_KEY, initialized) &&
                       read_bool(FS_FORMAT_ATTEMPTED_KEY, format_attempted);
    nvs_close(handle);
    return valid;
}

bool writeFilesystemGuard(const char *key, bool value)
{
    Preferences preferences;
    if (!preferences.begin(ID_NAMESPACE, false)) return false;
    const size_t written = preferences.putBool(key, value);
    preferences.end();
    return written == sizeof(uint8_t);
}

bool isExpectedFilesystemPartition()
{
    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
    return partition != nullptr && partition->type == ESP_PARTITION_TYPE_DATA &&
           partition->subtype == ESP_PARTITION_SUBTYPE_DATA_SPIFFS &&
           strcmp(partition->label, "spiffs") == 0 &&
           partition->address == EXPECTED_FS_OFFSET && partition->size == EXPECTED_FS_SIZE;
}

bool mountOrInitializeFilesystem()
{
    const bool validating_ota_image = ota_maintenance_active.load();
    if (bank_littlefs.mount(validating_ota_image, STORAGE_MOUNT_PATH, "spiffs",
                            !validating_ota_image)) return true;

    Serial.println("[Storage] Mount fallÃ³");
    if (validating_ota_image) {
        Serial.println("[Storage] Montaje de validaciÃ³n de solo lectura fallÃ³; formato bloqueado");
        return false;
    }
    if (!STORAGE_ALLOW_ONE_TIME_FORMAT) {
        Serial.println("[Storage] Formateo no autorizado; se continÃºa sin almacenamiento");
        return false;
    }

    bool initialized = false;
    bool format_attempted = false;
    if (!readFilesystemGuard(initialized, format_attempted)) {
        Serial.println("[Storage] No se pudo leer la protecciÃ³n NVS; formato bloqueado");
        return false;
    }
    if (initialized) {
        Serial.println("[Storage] fs_initialized activo; formato bloqueado");
        return false;
    }
    if (format_attempted) {
        Serial.println("[Storage] Ya existe un intento de formato; formato bloqueado");
        return false;
    }
    if (!isExpectedFilesystemPartition()) {
        Serial.println("[Storage] ParticiÃ³n inesperada; formato bloqueado");
        return false;
    }

    Serial.println("[Storage] InicializaciÃ³n de filesystem autorizada");
    Serial.printf("[Storage] ParticiÃ³n validada: spiffs, offset 0x%06lX, tamaÃ±o 0x%06lX\n",
                  static_cast<unsigned long>(EXPECTED_FS_OFFSET),
                  static_cast<unsigned long>(EXPECTED_FS_SIZE));

    // Persist the attempt before erasing anything. A failed format/remount will
    // not be repeated on a later boot, even if the development flag stays on.
    if (!writeFilesystemGuard(FS_FORMAT_ATTEMPTED_KEY, true)) {
        Serial.println("[Storage] No se pudo guardar protecciÃ³n NVS; formato bloqueado");
        return false;
    }

    Serial.println("[Storage] Formateando Ãºnicamente particiÃ³n LittleFS");
    // bank_littlefs.format() delegates to esp_littlefs_format(partitionLabel_),
    // where partitionLabel_ was set to "spiffs" by the failed begin() above.
    if (!bank_littlefs.format()) {
        Serial.println("[Storage] Formato fallÃ³");
        return false;
    }

    Serial.println("[Storage] Formato OK");
    Serial.println("[Storage] Remontando LittleFS");
    if (!bank_littlefs.mount(false, STORAGE_MOUNT_PATH, "spiffs", true)) {
        Serial.println("[Storage] Remontaje fallÃ³; filesystem deshabilitado");
        return false;
    }
    return true;
}

bool findStorageTestRecord(uint64_t requested_id, MovementRecord &found, size_t &matches)
{
    File file = bank_littlefs.open(MOVEMENTS_FILE, FILE_READ);
    if (!file) return false;
    matches = 0;
    char line[MAX_MOVEMENT_LINE_LENGTH];
    bool overflow = false;
    LineReader reader(file);
    while (readBoundedLine(reader, line, sizeof(line), overflow)) {
        MovementRecord record = {};
        if (overflow || !parseMovementLine(line, record) ||
            strcmp(record.reason, "PRUEBA_STORAGE") != 0) continue;
        ++matches;
        if (requested_id == 0 || record.id == requested_id) found = record;
    }
    file.close();
    return true;
}

bool isExpectedStorageTestRecord(const MovementRecord &record)
{
    return record.id != 0 && record.student_id == 7 && record.amount == 1 &&
           record.type == StoredMovementType::ENTRY &&
           record.origin == StoredRecordOrigin::TERMINAL && !record.synced;
}
}

StorageManager storage_manager;

bool StorageManager::begin()
{
    invalidateAccountCache();
    if (state_ == StorageState::STORAGE_READY) return true;

    Serial.println("[Storage] Montando LittleFS");
    // false explicitly disables auto-formatting; optional format is a separate,
    // development-only path guarded by NVS and the exact partition geometry.
    if (!mountOrInitializeFilesystem()) {
        state_ = StorageState::STORAGE_ERROR;
        Serial.println("[Storage] Error al montar filesystem");
        notice_log::add_now(notice_log::Type::STORAGE_FAULT);
        return false;
    }

    // A rollback candidate must not create files, repair journals, or write
    // the NVS initialization marker before its health decision. If a journal
    // is present, reject this boot and let the known-good image recover it.
    const bool validating_ota_image = ota_maintenance_active.load();
    const BankLittleFsPathStatus pending_transaction_status =
        bank_littlefs.pathStatus(ACCOUNT_TXN_FILE);
    if (validating_ota_image &&
        (bank_littlefs.pathStatus(MOVEMENTS_DIRECTORY) != BankLittleFsPathStatus::PRESENT ||
         bank_littlefs.pathStatus(MOVEMENTS_FILE) != BankLittleFsPathStatus::PRESENT ||
         pending_transaction_status != BankLittleFsPathStatus::MISSING ||
         !validateCompleteMovementRecords() ||
         !validateAccountSnapshots())) {
        state_ = StorageState::STORAGE_ERROR;
        recovery_required_ = pending_transaction_status != BankLittleFsPathStatus::MISSING;
        Serial.println("[Storage] Validacion OTA bloqueada: datos base ausentes o transaccion pendiente");
        return false;
    }

    if (!validating_ota_image && !bank_littlefs.exists(MOVEMENTS_DIRECTORY) && !bank_littlefs.mkdir(MOVEMENTS_DIRECTORY)) {
        state_ = StorageState::STORAGE_ERROR;
        Serial.println("[Storage] Error al crear directorio de datos");
        return false;
    }
    if (!validating_ota_image && !bank_littlefs.exists(MOVEMENTS_FILE)) {
        File empty_file = bank_littlefs.open(MOVEMENTS_FILE, FILE_WRITE);
        if (!empty_file) {
            state_ = StorageState::STORAGE_ERROR;
            Serial.println("[Storage] Error al crear archivo de movimientos");
            return false;
        }
        empty_file.close();
    }

    const uint64_t maximum_id = findMaximumMovementId();
    const uint64_t minimum_next_id = maximum_id == std::numeric_limits<uint64_t>::max()
                                         ? maximum_id
                                         : maximum_id + 1;
    const uint64_t persisted_next_id = storedNextMovementId();
    next_movement_id_ = persisted_next_id > minimum_next_id ? persisted_next_id : minimum_next_id;
    if (next_movement_id_ == 0) next_movement_id_ = 1;

    total_bytes_ = bank_littlefs.totalBytes();
    used_bytes_ = bank_littlefs.usedBytes();
    if (!validating_ota_image && !writeFilesystemGuard(FS_INITIALIZED_KEY, true)) {
        state_ = StorageState::STORAGE_ERROR;
        Serial.println("[Storage] No se pudo guardar fs_initialized; almacenamiento deshabilitado");
        return false;
    }
    state_ = StorageState::STORAGE_READY;

    if (!validating_ota_image && !recoverPendingAccountMovement()) {
        recovery_required_ = true;
        state_ = StorageState::STORAGE_ERROR;
        Serial.println("[Account] Recuperacion pendiente; almacenamiento bloqueado");
        notice_log::add_now(notice_log::Type::STORAGE_FAULT);
        return false;
    }

    Serial.println("[Storage] LittleFS listo");
    Serial.printf("[Storage] Movimientos: %u\n", static_cast<unsigned>(getMovementCount()));
    Serial.printf("[Storage] Total: %u bytes\n", static_cast<unsigned>(totalBytes()));
    Serial.printf("[Storage] Usado: %u bytes\n", static_cast<unsigned>(usedBytes()));
    Serial.printf("[Storage] Libre: %u bytes\n", static_cast<unsigned>(freeBytes()));
    return true;
}

StorageState StorageManager::state() const
{
    return state_;
}

bool StorageManager::prepareFilesystemForBootConfirmation()
{
    if (!ota_maintenance_active.load() || !bank_littlefs.isReadOnly() ||
        state_ != StorageState::STORAGE_READY || recovery_required_ || transaction_in_progress_ ||
        bank_littlefs.pathStatus(ACCOUNT_TXN_FILE) != BankLittleFsPathStatus::MISSING) return false;

    // In esp_littlefs 1.16.1 / LittleFS 2.10.1, lfs_mount scans metadata and
    // does not program or erase blocks. Growth is a separate lfs_fs_grow call;
    // the boot-validation remount pins it off. School VFS writes remain gated.
    // This verifies the normal mount before rollback is cancelled.
    if (!bank_littlefs.remountReadWriteForBootValidation()) {
        state_ = StorageState::STORAGE_ERROR;
        recovery_required_ = true;
        Serial.println("[Storage] No se pudo preparar LittleFS RW sin crecimiento; rollback antes de confirmar");
        return false;
    }

    const bool records_valid = bank_littlefs.totalBytes() == EXPECTED_FS_SIZE &&
        bank_littlefs.pathStatus(MOVEMENTS_DIRECTORY) == BankLittleFsPathStatus::PRESENT &&
        bank_littlefs.pathStatus(MOVEMENTS_FILE) == BankLittleFsPathStatus::PRESENT &&
        bank_littlefs.pathStatus(ACCOUNT_TXN_FILE) == BankLittleFsPathStatus::MISSING &&
        validateCompleteMovementRecords() && validateAccountSnapshots();
    if (!records_valid) {
        (void)bank_littlefs.remountReadOnly();
        state_ = StorageState::STORAGE_ERROR;
        recovery_required_ = true;
        Serial.println("[Storage] Revalidación falló; LittleFS vuelve a solo lectura y se rechaza la imagen");
        return false;
    }

    // No school-file, journal-recovery, NVS-marker, format, or growth writes
    // occur before confirmation. The filesystem has a normal RW mount, but
    // the VFS and financial-operation gates remain closed until confirmation.
    total_bytes_ = bank_littlefs.totalBytes();
    used_bytes_ = bank_littlefs.usedBytes();
    return true;
}

bool StorageManager::isReady() const
{
    return state_ == StorageState::STORAGE_READY && !recovery_required_ && !transaction_in_progress_;
}

bool StorageManager::hasIncompleteTransactions() const
{
    const BankLittleFsPathStatus journal_status = bank_littlefs.pathStatus(ACCOUNT_TXN_FILE);
    return state_ != StorageState::STORAGE_READY || recovery_required_ || transaction_in_progress_ ||
           deferredQueueSize() > 0 || journal_status != BankLittleFsPathStatus::MISSING;
}

size_t StorageManager::totalBytes() const
{
    return total_bytes_;
}

size_t StorageManager::usedBytes() const
{
    return used_bytes_;
}

size_t StorageManager::freeBytes() const
{
    return total_bytes_ > used_bytes_ ? total_bytes_ - used_bytes_ : 0;
}

size_t StorageManager::getTotalBytes() const
{
    return totalBytes();
}

size_t StorageManager::getUsedBytes() const
{
    return usedBytes();
}

size_t StorageManager::getFreeBytes() const
{
    return freeBytes();
}

uint64_t StorageManager::nextMovementId() const
{
    return next_movement_id_;
}

void StorageManager::updateSelfTest()
{
    if (ota_maintenance_active.load() || !STORAGE_SELF_TEST || self_test_finished_ ||
        state_ != StorageState::STORAGE_READY) return;

    if (!self_test_initialized_) {
        bool marker_done = false;
        uint64_t marker_id = 0;
        if (!readStorageTestMarker(marker_done, marker_id)) {
            Serial.println("[StorageTest] Error al leer marcador NVS; prueba detenida");
            self_test_finished_ = true;
            return;
        }

        if (marker_done) {
            MovementRecord prior = {};
            size_t matches = 0;
            if (!findStorageTestRecord(marker_id, prior, matches) || matches != 1 ||
                !isExpectedStorageTestRecord(prior)) {
                Serial.println("[StorageTest] Error: registro previo ausente o invalido; prueba detenida");
                self_test_finished_ = true;
                return;
            }
            Serial.println("[StorageTest] Registro previo encontrado");
            Serial.printf("[StorageTest] ID: %llu, timestamp: %lld\n",
                          static_cast<unsigned long long>(prior.id),
                          static_cast<long long>(prior.timestamp));
            Serial.println("[StorageTest] Persistencia OK");
            Serial.printf("[StorageTest] next_mv_id: %llu\n",
                          static_cast<unsigned long long>(next_movement_id_));
            self_test_finished_ = true;
            return;
        }

        // Recover safely if power was lost after appending the record but before
        // the NVS completion marker was committed.
        MovementRecord existing = {};
        size_t existing_matches = 0;
        if (!findStorageTestRecord(0, existing, existing_matches)) {
            Serial.println("[StorageTest] Error de lectura; prueba detenida");
            self_test_finished_ = true;
            return;
        }
        if (existing_matches > 1 || (existing_matches == 1 && !isExpectedStorageTestRecord(existing))) {
            Serial.println("[StorageTest] Error: registro de prueba ambiguo; prueba detenida");
            self_test_finished_ = true;
            return;
        }
        if (existing_matches == 1) {
            if (!writeStorageTestMarker(existing.id)) {
                Serial.println("[StorageTest] Error al guardar marcador NVS; prueba detenida");
                self_test_finished_ = true;
                return;
            }
            Serial.println("[StorageTest] Registro previo encontrado");
            Serial.printf("[StorageTest] ID: %llu, timestamp: %lld\n",
                          static_cast<unsigned long long>(existing.id),
                          static_cast<long long>(existing.timestamp));
            Serial.println("[StorageTest] Persistencia OK");
            self_test_finished_ = true;
            return;
        }
        self_test_initialized_ = true;
    }

    struct tm local_time = {};
    if (!time_manager.getLocalTime(local_time)) return; // Wait without blocking for NTP.

    Serial.println("[StorageTest] Escribiendo registro de prueba");
    const size_t used_before = usedBytes();
    uint64_t created_id = 0;
    const StorageResult result = appendMovement(7, 1, StoredMovementType::ENTRY,
                                                "PRUEBA_STORAGE", StoredRecordOrigin::TERMINAL,
                                                &created_id);
    if (result != StorageResult::STORAGE_OK) {
        if (result != StorageResult::STORAGE_TIME_UNSYNCED) {
            Serial.printf("[StorageTest] Error de escritura (%u); prueba detenida\n",
                          static_cast<unsigned>(result));
            self_test_finished_ = true;
        }
        return;
    }
    Serial.println("[StorageTest] Escritura OK");

    MovementRecord written = {};
    size_t matches = 0;
    if (!findStorageTestRecord(created_id, written, matches) || matches != 1 ||
        !isExpectedStorageTestRecord(written)) {
        Serial.println("[StorageTest] Error de lectura/verificacion; prueba detenida");
        self_test_finished_ = true;
        return;
    }
    Serial.println("[StorageTest] Lectura OK");
    Serial.printf("[StorageTest] ID: %llu, timestamp: %lld\n",
                  static_cast<unsigned long long>(written.id),
                  static_cast<long long>(written.timestamp));

    if (!writeStorageTestMarker(created_id)) {
        Serial.println("[StorageTest] Error al guardar marcador NVS; prueba detenida");
        self_test_finished_ = true;
        return;
    }
    used_bytes_ = bank_littlefs.usedBytes();
    Serial.printf("[StorageTest] usedBytes antes: %u, despues: %u, libre: %u bytes\n",
                  static_cast<unsigned>(used_before), static_cast<unsigned>(used_bytes_),
                  static_cast<unsigned>(freeBytes()));
    Serial.println("[StorageTest] Persistencia pendiente de reinicio");
    Serial.printf("[StorageTest] next_mv_id: %llu\n",
                  static_cast<unsigned long long>(next_movement_id_));
    self_test_finished_ = true;
}

StorageResult StorageManager::appendMovement(uint16_t student_id, int32_t amount,
                                              StoredMovementType type, const char *reason,
                                              StoredRecordOrigin origin, uint64_t *created_id)
{
    if (ota_maintenance_active.load()) return StorageResult::STORAGE_NOT_READY;
    if (!isReady()) return StorageResult::STORAGE_NOT_READY;
    StorageOperationGuard operation(transaction_in_progress_);
    if (!operation.acquired) return StorageResult::STORAGE_NOT_READY;
    if (student_id == 0 || (type != StoredMovementType::ENTRY && type != StoredMovementType::EXIT) ||
        (origin != StoredRecordOrigin::TERMINAL && origin != StoredRecordOrigin::PANEL)) {
        return StorageResult::STORAGE_INVALID_ARGUMENT;
    }

    const char *safe_reason = reason == nullptr ? "" : reason;
    if (strlen(safe_reason) > MOVEMENT_REASON_MAX_LENGTH) return StorageResult::STORAGE_INVALID_ARGUMENT;

    struct tm local_time = {};
    if (!time_manager.getLocalTime(local_time)) return StorageResult::STORAGE_TIME_UNSYNCED;
    time_t epoch = 0;
    time(&epoch);
    if (epoch < MIN_VALID_EPOCH) return StorageResult::STORAGE_TIME_UNSYNCED;
    if (next_movement_id_ == 0 || next_movement_id_ == std::numeric_limits<uint64_t>::max()) {
        return StorageResult::STORAGE_ID_ERROR;
    }

    MovementRecord record = {};
    record.id = next_movement_id_;
    record.student_id = student_id;
    record.amount = amount;
    record.type = type;
    memcpy(record.reason, safe_reason, strlen(safe_reason) + 1);
    record.timestamp = static_cast<int64_t>(epoch);
    record.origin = origin;
    record.synced = false;
    record.schema_version = STORAGE_SCHEMA_VERSION;

    // Persist the next ID before appending. A failed write may leave a gap,
    // but can never cause an ID to be reused after a reboot.
    if (!persistNextMovementId(next_movement_id_ + 1)) return StorageResult::STORAGE_ID_ERROR;
    ++next_movement_id_;

    const StorageResult write_result = appendReservedMovement(record);
    if (write_result != StorageResult::STORAGE_OK) return write_result;
    if (created_id) *created_id = record.id;
    return StorageResult::STORAGE_OK;
}

StorageResult StorageManager::appendReservedMovement(const MovementRecord &record)
{
    StaticJsonDocument<512> document;
    document["schema_version"] = STORAGE_SCHEMA_VERSION;
    document["record"] = "movement";
    document["id"] = record.id;
    document["student_id"] = record.student_id;
    document["amount"] = record.amount;
    document["type"] = movementTypeName(record.type);
    document["reason"] = record.reason;
    document["timestamp"] = record.timestamp;
    document["origin"] = originName(record.origin);
    document["synced"] = record.synced;

    // Separate an interrupted tail before appending the reserved record.
    bool needs_separator = false;
    File tail = bank_littlefs.open(MOVEMENTS_FILE, FILE_READ);
    if (!tail) return StorageResult::STORAGE_IO_ERROR;
    if (tail.size() > 0) {
        const bool positioned = tail.seek(tail.size() - 1, SeekSet);
        const int final_byte = positioned ? tail.read() : -1;
        if (final_byte < 0) {
            tail.close();
            return StorageResult::STORAGE_IO_ERROR;
        }
        needs_separator = final_byte != '\n';
    }
    tail.close();

    File file = bank_littlefs.open(MOVEMENTS_FILE, FILE_APPEND);
    if (!file) return StorageResult::STORAGE_IO_ERROR;
    if (needs_separator) {
        if (file.write(static_cast<uint8_t>('\n')) != 1) {
            file.close();
            return StorageResult::STORAGE_IO_ERROR;
        }
    }

    const size_t expected_size = measureJson(document);
    const size_t written_size = serializeJson(document, file);
    const bool newline_written = file.write(static_cast<uint8_t>('\n')) == 1;
    file.flush();
    file.close();
    if (written_size != expected_size || !newline_written) return StorageResult::STORAGE_IO_ERROR;

    history_mirror::notify_changed();  // la copia a la microSD se hace después, fuera del guardado
    used_bytes_ = bank_littlefs.usedBytes();
    return StorageResult::STORAGE_OK;
}

StorageResult StorageManager::getStudentAccount(uint16_t student_id, StudentAccount &out) const
{
    if (state_ != StorageState::STORAGE_READY || recovery_required_) return StorageResult::STORAGE_NOT_READY;
    if (student_id == 0) return StorageResult::STORAGE_INVALID_ARGUMENT;
    bool found = false;
    if (!readLatestAccount(student_id, out, found)) return StorageResult::STORAGE_IO_ERROR;
    return found ? StorageResult::STORAGE_OK : StorageResult::STORAGE_NOT_FOUND;
}

StorageResult StorageManager::getMovementById(uint64_t id, MovementRecord &out) const
{
    if (state_ != StorageState::STORAGE_READY || recovery_required_) return StorageResult::STORAGE_NOT_READY;
    if (!id) return StorageResult::STORAGE_INVALID_ARGUMENT;
    {
        std::lock_guard<std::mutex> lock(deferred_mutex);
        for (const DeferredMovement &item : deferred_queue)
            if (item.record.id == id) { out = item.record; return StorageResult::STORAGE_OK; }
    }
    size_t matches = 0;
    if (!findMovementById(id, out, matches)) return StorageResult::STORAGE_IO_ERROR;
    if (matches == 0) return StorageResult::STORAGE_NOT_FOUND;
    return matches == 1 ? StorageResult::STORAGE_OK : StorageResult::STORAGE_IO_ERROR;
}

StorageResult StorageManager::appendAccountSnapshot(const StudentAccount &account, bool update_cache)
{
    if (ota_maintenance_active.load()) return StorageResult::STORAGE_NOT_READY;
    bool found = false;
    StudentAccount current = {};
    if (!readLatestAccount(account.student_id, current, found)) return StorageResult::STORAGE_IO_ERROR;
    StaticJsonDocument<192> document;
    document["schema_version"] = 1;
    document["record"] = "account";
    document["student_id"] = account.student_id;
    document["balance"] = account.balance;
    bool needs_separator = false;
    if (bank_littlefs.exists(ACCOUNTS_FILE)) {
        File tail = bank_littlefs.open(ACCOUNTS_FILE, FILE_READ);
        if (!tail) return StorageResult::STORAGE_IO_ERROR;
        if (tail.size() > 0) {
            if (!tail.seek(tail.size() - 1, SeekSet)) { tail.close(); return StorageResult::STORAGE_IO_ERROR; }
            const int final_byte = tail.read();
            if (final_byte < 0) { tail.close(); return StorageResult::STORAGE_IO_ERROR; }
            needs_separator = final_byte != '\n';
        }
        tail.close();
    }
    File file = bank_littlefs.open(ACCOUNTS_FILE, FILE_APPEND);
    if (!file) return StorageResult::STORAGE_IO_ERROR;
    if (needs_separator && file.write(static_cast<uint8_t>('\n')) != 1) { file.close(); return StorageResult::STORAGE_IO_ERROR; }
    const size_t expected = measureJson(document);
    const size_t written = serializeJson(document, file);
    const bool newline_written = file.write(static_cast<uint8_t>('\n')) == 1;
    file.flush();
    file.close();
    if (written != expected || !newline_written) return StorageResult::STORAGE_IO_ERROR;
    if (update_cache) accountCacheAppended(account, (needs_separator ? 1U : 0U) + written + 1U);
    else accountCacheBytesOnly((needs_separator ? 1U : 0U) + written + 1U);
    used_bytes_ = bank_littlefs.usedBytes();
    Serial.printf("[Account] Cuenta persistida student_id=%u balance=%lld\n",
                  static_cast<unsigned>(account.student_id), static_cast<long long>(account.balance));
    return StorageResult::STORAGE_OK;
}

StorageResult StorageManager::createAccountIfMissing(uint16_t student_id, int64_t initial_balance,
                                                      StudentAccount &out)
{
    if (ota_maintenance_active.load()) return StorageResult::STORAGE_NOT_READY;
    if (!isReady()) return StorageResult::STORAGE_NOT_READY;
    StorageOperationGuard operation(transaction_in_progress_);
    if (!operation.acquired) return StorageResult::STORAGE_NOT_READY;
    if (!student_id || initial_balance < 0 || initial_balance > MAX_ACCOUNT_BALANCE) return StorageResult::STORAGE_INVALID_ARGUMENT;
    StorageResult result = getStudentAccount(student_id, out);
    if (result == StorageResult::STORAGE_OK) return result;
    if (result != StorageResult::STORAGE_NOT_FOUND) return result;
    out = {student_id, initial_balance, 1};
    result = appendAccountSnapshot(out);
    if (result == StorageResult::STORAGE_OK) Serial.printf("[Account] Saldo inicial creado student_id=%u balance=%lld\n", static_cast<unsigned>(student_id), static_cast<long long>(initial_balance));
    return result;
}

// Los 4 pasos de flash de un movimiento (diario de transacción, movimiento, saldo, cierre del diario).
AccountMovementResult StorageManager::commitMovementToFlash(const MovementRecord &movement, int64_t old_balance,
                                                            int64_t new_balance, bool update_cache)
{
    if (!writePendingTransaction(movement.student_id, movement.id, old_balance, new_balance,
                                 movement.amount, movement.timestamp, movement.type, movement.reason, movement.origin)) {
        recovery_required_ = bank_littlefs.exists(ACCOUNT_TXN_FILE);
        notice_log::add_now(notice_log::Type::STORAGE_FAULT);
        return AccountMovementResult::RECOVERY_REQUIRED;
    }
    if (appendReservedMovement(movement) != StorageResult::STORAGE_OK) {
        recovery_required_ = true;
        notice_log::add_now(notice_log::Type::STORAGE_FAULT);
        return AccountMovementResult::MOVEMENT_WRITE_FAILED;
    }
    const StudentAccount next = {movement.student_id, new_balance, 1};
    if (appendAccountSnapshot(next, update_cache) != StorageResult::STORAGE_OK) {
        recovery_required_ = true;
        notice_log::add_now(notice_log::Type::STORAGE_FAULT);
        return AccountMovementResult::ACCOUNT_WRITE_FAILED;
    }
    if (!bank_littlefs.remove(ACCOUNT_TXN_FILE)) {
        recovery_required_ = true;
        notice_log::add_now(notice_log::Type::STORAGE_FAULT);
        return AccountMovementResult::RECOVERY_REQUIRED;
    }
    return AccountMovementResult::OK;
}

bool StorageManager::deferredAvailable() const
{
    return journal_checked_ && !recovery_required_ && sd_manager.isReady() && !ota_maintenance_active.load();
}

size_t StorageManager::deferredCount() const { return deferredQueueSize(); }

// Pasa UN movimiento de la cola a la flash (misma secuencia de siempre, recuperable tras un corte).
bool StorageManager::deferredFlushOne(bool guard_held)
{
    DeferredMovement entry = {};
    {
        std::lock_guard<std::mutex> lock(deferred_mutex);
        if (deferred_queue.empty()) return true;
        entry = deferred_queue.front();
    }
    bool guard_flag_unused = false;
    StorageOperationGuard operation(guard_held ? guard_flag_unused : transaction_in_progress_);
    if (!operation.acquired) return false;
    const int64_t old_balance = entry.new_balance - entry.record.amount;
    if (commitMovementToFlash(entry.record, old_balance, entry.new_balance, false) != AccountMovementResult::OK) {
        Serial.printf("[Journal] Error al pasar el movimiento %llu a la flash\n",
                      static_cast<unsigned long long>(entry.record.id));
        return false;
    }
    bool now_empty = false;
    {
        std::lock_guard<std::mutex> lock(deferred_mutex);
        if (!deferred_queue.empty()) deferred_queue.erase(deferred_queue.begin());
        now_empty = deferred_queue.empty();
    }
    if (now_empty) {
        persistNextMovementId(next_movement_id_);
        used_bytes_ = bank_littlefs.usedBytes();
        journal_clear_pending_ = true;
        Serial.println("[Journal] Todo pasado a la flash");
    }
    return true;
}

bool StorageManager::flushDeferredNow(bool guard_held)
{
    if (ota_maintenance_active.load()) return false;
    while (deferredQueueSize() > 0) {
        if (!deferredFlushOne(guard_held)) return false;
    }
    return true;
}

// Al arrancar (o al volver la SD): lo que quedó en el diario y no está en la flash vuelve a la cola.
bool StorageManager::deferredRecoverJournal()
{
    std::vector<uint8_t> contents;
    const SdFileResult read_result = sd_manager.readFile(JOURNAL_FILE, contents);
    if (!read_result.ok()) {
        if (read_result.error == SdFileError::NOT_FOUND) { journal_checked_ = true; return true; }
        return false;
    }
    if (contents.size() > JOURNAL_MAX_BYTES) { Serial.println("[Journal] Diario demasiado grande; no se reprodujo"); return false; }
    size_t recovered = 0;
    size_t bad_lines = 0;
    size_t start = 0;
    while (start < contents.size()) {
        size_t end = start;
        while (end < contents.size() && contents[end] != '\n') ++end;
        const bool complete_line = end < contents.size();
        if (complete_line && end > start) {
            StaticJsonDocument<384> document;
            const bool parsed = deserializeJson(document, reinterpret_cast<const char *>(contents.data()) + start,
                                                end - start) == DeserializationError::Ok;
            if (!parsed) ++bad_lines;
            if (parsed) {
                MovementRecord record = {};
                record.id = document["id"] | static_cast<uint64_t>(0);
                record.student_id = document["student_id"] | 0;
                record.amount = document["amount"] | 0;
                const char *type_name = document["type"] | "";
                const char *origin_value = document["origin"] | "";
                const char *reason = document["reason"] | "";
                record.timestamp = document["timestamp"] | static_cast<int64_t>(0);
                record.type = strcmp(type_name, "exit") == 0 ? StoredMovementType::EXIT : StoredMovementType::ENTRY;
                record.origin = strcmp(origin_value, "panel") == 0 ? StoredRecordOrigin::PANEL : StoredRecordOrigin::TERMINAL;
                record.synced = false;
                record.schema_version = STORAGE_SCHEMA_VERSION;
                snprintf(record.reason, sizeof(record.reason), "%s", reason);
                if (record.id && record.student_id && record.amount && record.timestamp >= MIN_VALID_EPOCH) {
                    MovementRecord existing = {};
                    size_t matches = 0;
                    bool already_there = false;
                    if (!findMovementById(record.id, existing, matches)) return false;
                    if (matches > 0) {
                        if (existing.student_id == record.student_id && existing.amount == record.amount &&
                            existing.timestamp == record.timestamp) already_there = true;
                        else record.id = next_movement_id_;  // otro movimiento ya usó ese número: se renumera
                    }
                    bool queued_already = false;
                    {
                        std::lock_guard<std::mutex> lock(deferred_mutex);
                        for (const DeferredMovement &item : deferred_queue)
                            if (item.record.id == record.id) queued_already = true;
                    }
                    StudentAccount account = {};
                    if (!already_there && !queued_already &&
                        getStudentAccount(record.student_id, account) == StorageResult::STORAGE_OK &&
                        validBalanceChange(account.balance, record.amount)) {
                        const int64_t new_balance = account.balance + record.amount;
                        {
                            std::lock_guard<std::mutex> lock(deferred_mutex);
                            deferred_queue.push_back({record, new_balance});
                        }
                        accountCacheAppended({record.student_id, new_balance, 1}, 0);
                        ++recovered;
                    } else if (!already_there && !queued_already) {
                        Serial.printf("[Journal] Movimiento %llu del diario descartado (saldo o alumno no válido)\n",
                                      static_cast<unsigned long long>(record.id));
                    }
                    if (record.id >= next_movement_id_) next_movement_id_ = record.id + 1;
                }
            }
        }
        start = end + 1;
    }
    journal_checked_ = true;
    if (bad_lines > 0) {
        // Línea dañada en el diario: no se puede reconstruir ese movimiento; se guarda una copia para revisarla.
        Serial.printf("[Journal] %u línea(s) dañada(s) en el diario; se guarda copia en journal/danado.ndjson\n",
                      static_cast<unsigned>(bad_lines));
        (void)sd_manager.writeFile("journal/danado.ndjson", contents.data(), contents.size(), true);
    }
    if (bad_lines > 0) notice_log::add_now(notice_log::Type::JOURNAL_DAMAGED);
    if (recovered > 0) notice_log::add_now(notice_log::Type::JOURNAL_RECOVERED);
    if (recovered > 0) Serial.printf("[Journal] %u movimientos recuperados del diario de la microSD\n", static_cast<unsigned>(recovered));
    else if (!contents.empty()) journal_clear_pending_ = true;  // el diario ya estaba al día
    return true;
}

void StorageManager::deferredService(bool idle_allowed)
{
    if (state_ != StorageState::STORAGE_READY || ota_maintenance_active.load() || transaction_in_progress_) return;
    {   // Avisos de la campanita: la microSD dejó de responder / volvió.
        static bool sd_seen_ready = false;
        static bool problem_reported = false;
        static uint32_t not_ready_since_ms = 0;
        static bool was_ready = false;
        const bool ready_now = sd_manager.isReady();
        if (ready_now && !was_ready) {
            // La microSD apareció o volvió (quizá otra tarjeta): revisar el diario y crear su carpeta de nuevo.
            journal_checked_ = false;
            journal_retry_ms_ = 0;
        }
        was_ready = ready_now;
        if (sd_manager.isReady()) {
            if (problem_reported) notice_log::add_now(notice_log::Type::SD_RECOVERED);
            sd_seen_ready = true;
            problem_reported = false;
            not_ready_since_ms = 0;
        } else if (sd_seen_ready && !problem_reported) {
            if (not_ready_since_ms == 0) not_ready_since_ms = millis() | 1U;
            else if (millis() - not_ready_since_ms >= 3000U) {   // 3 s para no avisar por un remontaje corto
                notice_log::add_now(notice_log::Type::SD_PROBLEM);
                problem_reported = true;
            }
        }
    }
    if (!sd_manager.isReady()) {
        // Sin microSD (retirada con movimientos pendientes): lo que está en RAM se pasa a la flash igualmente.
        if (journal_checked_ && !recovery_required_ && idle_allowed && deferredQueueSize() > 0) deferredFlushOne();
        return;
    }
    const uint32_t now = millis();
    if (!journal_checked_) {
        if (now - journal_retry_ms_ < DEFERRED_RETRY_MS) return;
        journal_retry_ms_ = now;
        StorageOperationGuard operation(transaction_in_progress_);
        if (!operation.acquired) return;
        const SdFileResult dir_result = sd_manager.createDirectory(JOURNAL_DIR);
        (void)dir_result;
        deferredRecoverJournal();
        return;
    }
    if (recovery_required_) return;
    if (deferredQueueSize() > 0) {
        if (idle_allowed) deferredFlushOne();  // uno por vuelta del ciclo principal
        return;
    }
    if (journal_clear_pending_ && now - journal_retry_ms_ >= DEFERRED_RETRY_MS) {
        journal_retry_ms_ = now;
        if (sd_manager.writeFile(JOURNAL_FILE, nullptr, 0, true).ok()) journal_clear_pending_ = false;
    }
}

AccountMovementResult StorageManager::applyAccountMovement(uint16_t student_id, int64_t amount,
                                                            StoredMovementType type, const char *reason,
                                                            StoredRecordOrigin origin,
                                                            StudentAccount &updated, uint64_t *created_id)
{
    if (ota_maintenance_active.load()) return AccountMovementResult::RECOVERY_REQUIRED;
    if (!isReady()) return AccountMovementResult::RECOVERY_REQUIRED;
    StorageOperationGuard operation(transaction_in_progress_);
    if (!operation.acquired) return AccountMovementResult::RECOVERY_REQUIRED;
    if (type != StoredMovementType::ENTRY && type != StoredMovementType::EXIT) return AccountMovementResult::INVALID_AMOUNT;
    StudentAccount current = {};
    const StorageResult account_result = getStudentAccount(student_id, current);
    if (account_result == StorageResult::STORAGE_NOT_FOUND) return AccountMovementResult::ACCOUNT_NOT_FOUND;
    if (account_result != StorageResult::STORAGE_OK) return AccountMovementResult::RECOVERY_REQUIRED;
    if (amount == 0 || amount < std::numeric_limits<int32_t>::min() || amount > std::numeric_limits<int32_t>::max()) return AccountMovementResult::INVALID_AMOUNT;
    if ((type == StoredMovementType::EXIT && amount >= 0) || (type == StoredMovementType::ENTRY && amount <= 0)) return AccountMovementResult::INVALID_AMOUNT;
    if (type == StoredMovementType::ENTRY && amount > MAX_SINGLE_CREDIT) return AccountMovementResult::INVALID_AMOUNT;
    if (type == StoredMovementType::EXIT && current.balance < -amount) return AccountMovementResult::INSUFFICIENT_FUNDS;
    if (!validBalanceChange(current.balance, amount)) return AccountMovementResult::INVALID_AMOUNT;
    const int64_t next_balance = current.balance + amount;
    if (next_balance < 0 || next_balance > MAX_ACCOUNT_BALANCE) return AccountMovementResult::INVALID_AMOUNT;
    const char *safe_reason = reason ? reason : "";
    if (!student_id || strlen(safe_reason) > MOVEMENT_REASON_MAX_LENGTH || (origin != StoredRecordOrigin::TERMINAL && origin != StoredRecordOrigin::PANEL)) return AccountMovementResult::INVALID_AMOUNT;
    struct tm local_time = {};
    time_t epoch = 0;
    time(&epoch);
    if (!time_manager.isSynchronized() || !time_manager.getLocalTime(local_time) || epoch < MIN_VALID_EPOCH) return AccountMovementResult::INVALID_TIME;
    if (bank_littlefs.exists(ACCOUNT_TXN_FILE) || next_movement_id_ == 0 || next_movement_id_ == std::numeric_limits<uint64_t>::max()) return AccountMovementResult::RECOVERY_REQUIRED;

    // Etapa 4: con la microSD lista el movimiento se confirma en el diario de la SD y en RAM (sin escribir en
    // la flash, que es lo que hace parpadear la pantalla). La flash se pone al día en reposo.
    if (deferredQueueSize() >= DEFERRED_QUEUE_MAX) flushDeferredNow(true);
    if (deferredAvailable()) {
        MovementRecord queued = {};
        queued.id = next_movement_id_; queued.student_id = student_id; queued.amount = static_cast<int32_t>(amount);
        queued.type = type; memcpy(queued.reason, safe_reason, strlen(safe_reason) + 1);
        queued.timestamp = static_cast<int64_t>(epoch); queued.origin = origin; queued.synced = false;
        queued.schema_version = STORAGE_SCHEMA_VERSION;
        StaticJsonDocument<384> line_document;
        line_document["id"] = queued.id;
        line_document["student_id"] = queued.student_id;
        line_document["amount"] = queued.amount;
        line_document["type"] = movementTypeName(queued.type);
        line_document["reason"] = queued.reason;
        line_document["timestamp"] = queued.timestamp;
        line_document["origin"] = originName(queued.origin);
        char line[400];
        const size_t line_length = serializeJson(line_document, line, sizeof(line) - 1);
        bool journaled = false;
        if (line_length > 0 && line_length < sizeof(line) - 1) {
            line[line_length] = '\n';
            journaled = sd_manager.appendFile(JOURNAL_FILE, reinterpret_cast<const uint8_t *>(line),
                                              line_length + 1).ok();
        }
        if (journaled) {
            const StudentAccount queued_account = {student_id, next_balance, 1};
            {
                std::lock_guard<std::mutex> lock(deferred_mutex);
                deferred_queue.push_back({queued, next_balance});
            }
            ++next_movement_id_;
            accountCacheAppended(queued_account, 0);
            updated = queued_account;
            if (created_id) *created_id = queued.id;
            Serial.printf("[Account] Saldo actualizado (diario SD) student_id=%u %lld -> %lld\n", static_cast<unsigned>(student_id), static_cast<long long>(current.balance), static_cast<long long>(next_balance));
            return AccountMovementResult::OK;
        }
        Serial.println("[Journal] No se pudo escribir en la microSD; se guarda directo en flash");
        }

    // Camino directo: antes hay que dejar la flash al día para que los números sigan en orden.
    if (!flushDeferredNow(true)) return AccountMovementResult::RECOVERY_REQUIRED;
    const uint64_t movement_id = next_movement_id_;
    if (!persistNextMovementId(movement_id + 1)) return AccountMovementResult::MOVEMENT_WRITE_FAILED;
    ++next_movement_id_;
    MovementRecord movement = {};
    movement.id = movement_id; movement.student_id = student_id; movement.amount = static_cast<int32_t>(amount);
    movement.type = type; memcpy(movement.reason, safe_reason, strlen(safe_reason) + 1);
    movement.timestamp = static_cast<int64_t>(epoch); movement.origin = origin; movement.synced = false;
    movement.schema_version = STORAGE_SCHEMA_VERSION;
    const AccountMovementResult direct_result = commitMovementToFlash(movement, current.balance, next_balance, true);
    if (direct_result != AccountMovementResult::OK) return direct_result;
    const StudentAccount next = {student_id, next_balance, 1};
    updated = next;
    if (created_id) *created_id = movement_id;
    Serial.printf("[Account] Saldo actualizado student_id=%u %lld -> %lld\n", static_cast<unsigned>(student_id), static_cast<long long>(current.balance), static_cast<long long>(next_balance));
    return AccountMovementResult::OK;
}

AccountMovementResult StorageManager::applyActivityReward(ActivityClaim &claim,
                                                          StudentAccount &updated)
{
    if (ota_maintenance_active.load()) return AccountMovementResult::RECOVERY_REQUIRED;
    if (!isReady()) return AccountMovementResult::RECOVERY_REQUIRED;
    if (!claim.id || !claim.activity_id || !claim.student_id || claim.reward_amount == 0 ||
        claim.reward_amount > MAX_ACTIVITY_REWARD || claim.claimed_at < MIN_VALID_EPOCH ||
        claim.status != ActivityClaimStatus::PAID || claim.void_movement_id != 0)
        return AccountMovementResult::INVALID_AMOUNT;

    bool prior_claim = false;
    if (activity_claim_storage_manager.hasClaimForPair(claim.activity_id, claim.student_id,
                                                       prior_claim) != ActivityClaimStorageResult::OK ||
        prior_claim) return AccountMovementResult::RECOVERY_REQUIRED;
    StorageOperationGuard operation(transaction_in_progress_);
    if (!operation.acquired) return AccountMovementResult::RECOVERY_REQUIRED;
    if (!flushDeferredNow(true)) return AccountMovementResult::RECOVERY_REQUIRED;
    StudentAccount current = {};
    const StorageResult account_result = getStudentAccount(claim.student_id, current);
    if (account_result == StorageResult::STORAGE_NOT_FOUND) return AccountMovementResult::ACCOUNT_NOT_FOUND;
    if (account_result != StorageResult::STORAGE_OK) return AccountMovementResult::RECOVERY_REQUIRED;
    const int64_t amount = static_cast<int64_t>(claim.reward_amount);
    if (!validBalanceChange(current.balance, amount)) return AccountMovementResult::INVALID_AMOUNT;
    const int64_t next_balance = current.balance + amount;
    struct tm local_time = {};
    if (!time_manager.isSynchronized() || !time_manager.getLocalTime(local_time))
        return AccountMovementResult::INVALID_TIME;
    time_t now = 0;
    time(&now);
    if (now < MIN_VALID_EPOCH || claim.claimed_at > static_cast<int64_t>(now))
        return AccountMovementResult::INVALID_TIME;
    if (bank_littlefs.exists(ACCOUNT_TXN_FILE) || next_movement_id_ == 0 ||
        next_movement_id_ == std::numeric_limits<uint64_t>::max())
        return AccountMovementResult::RECOVERY_REQUIRED;

    const uint64_t movement_id = next_movement_id_;
    if (!persistNextMovementId(movement_id + 1)) return AccountMovementResult::MOVEMENT_WRITE_FAILED;
    ++next_movement_id_;
    char reason[MOVEMENT_REASON_MAX_LENGTH + 1] = {};
    snprintf(reason, sizeof(reason), "Actividad %llu", static_cast<unsigned long long>(claim.activity_id));
    MovementRecord movement = {};
    movement.id = movement_id;
    movement.student_id = claim.student_id;
    movement.amount = static_cast<int32_t>(amount);
    movement.type = StoredMovementType::ENTRY;
    memcpy(movement.reason, reason, strlen(reason) + 1);
    movement.timestamp = claim.claimed_at;
    movement.origin = StoredRecordOrigin::TERMINAL;
    movement.synced = false;
    movement.schema_version = STORAGE_SCHEMA_VERSION;
    if (!writePendingTransaction(claim.student_id, movement_id, current.balance, next_balance,
                                 movement.amount, claim.claimed_at, StoredMovementType::ENTRY,
                                 reason, StoredRecordOrigin::TERMINAL, &claim)) {
        recovery_required_ = bank_littlefs.exists(ACCOUNT_TXN_FILE);
        return AccountMovementResult::RECOVERY_REQUIRED;
    }
    const StorageResult movement_result = appendReservedMovement(movement);
    if (movement_result != StorageResult::STORAGE_OK) {
        recovery_required_ = true;
        return AccountMovementResult::MOVEMENT_WRITE_FAILED;
    }
    const StudentAccount next = {claim.student_id, next_balance, 1};
    if (appendAccountSnapshot(next) != StorageResult::STORAGE_OK) {
        recovery_required_ = true;
        return AccountMovementResult::ACCOUNT_WRITE_FAILED;
    }
    claim.movement_id = movement_id;
    const ActivityClaimStorageResult claim_result = activity_claim_storage_manager.ensureClaimPersisted(claim);
    if (claim_result != ActivityClaimStorageResult::OK) {
        recovery_required_ = true;
        return AccountMovementResult::RECOVERY_REQUIRED;
    }
    if (!bank_littlefs.remove(ACCOUNT_TXN_FILE)) {
        recovery_required_ = true;
        return AccountMovementResult::RECOVERY_REQUIRED;
    }
    updated = next;
    used_bytes_ = bank_littlefs.usedBytes();
    Serial.printf("[ActivityClaim] claim_id=%llu activity_id=%llu student_id=%u movement_id=%llu\n",
                  static_cast<unsigned long long>(claim.id),
                  static_cast<unsigned long long>(claim.activity_id),
                  static_cast<unsigned>(claim.student_id),
                  static_cast<unsigned long long>(claim.movement_id));
    return AccountMovementResult::OK;
}

bool StorageManager::recoverPendingAccountMovement()
{
    if (ota_maintenance_active.load()) return false;
    const BankLittleFsPathStatus journal_status = bank_littlefs.pathStatus(ACCOUNT_TXN_FILE);
    if (journal_status == BankLittleFsPathStatus::MISSING) return true;
    if (journal_status != BankLittleFsPathStatus::PRESENT) return false;
    File file = bank_littlefs.open(ACCOUNT_TXN_FILE, FILE_READ);
    if (!file || file.size() > 512) { if (file) file.close(); return false; }
    char json[513]; const size_t size = file.readBytes(json, sizeof(json) - 1); file.close(); json[size] = '\0';
    StaticJsonDocument<512> document;
    if (deserializeJson(document, json) != DeserializationError::Ok) return false;
    const uint8_t journal_version = document["schema_version"] | 0;
    if (journal_version != 1 && journal_version != 2) return false;
    const uint16_t student_id = document["student_id"] | 0;
    const uint64_t movement_id = document["movement_id"] | static_cast<uint64_t>(0);
    const int64_t old_balance = document["old_balance"] | static_cast<int64_t>(-1);
    const int64_t new_balance = document["new_balance"] | static_cast<int64_t>(-1);
    const int32_t amount = document["amount"] | 0;
    const int64_t timestamp = document["timestamp"] | static_cast<int64_t>(0);
    const char *type_name = document["type"] | "";
    const char *origin_name_value = document["origin"] | "";
    const char *reason = document["reason"] | "";
    if (!student_id || !movement_id || old_balance < 0 || new_balance < 0 || old_balance > MAX_ACCOUNT_BALANCE || new_balance > MAX_ACCOUNT_BALANCE || timestamp < MIN_VALID_EPOCH || strlen(reason) > MOVEMENT_REASON_MAX_LENGTH) return false;
    MovementRecord expected = {};
    expected.id = movement_id; expected.student_id = student_id; expected.amount = amount; expected.timestamp = timestamp;
    expected.type = strcmp(type_name, "exit") == 0 ? StoredMovementType::EXIT : (strcmp(type_name, "entry") == 0 ? StoredMovementType::ENTRY : static_cast<StoredMovementType>(255));
    expected.origin = strcmp(origin_name_value, "terminal") == 0 ? StoredRecordOrigin::TERMINAL : (strcmp(origin_name_value, "panel") == 0 ? StoredRecordOrigin::PANEL : static_cast<StoredRecordOrigin>(255));
    expected.synced = false; expected.schema_version = STORAGE_SCHEMA_VERSION; memcpy(expected.reason, reason, strlen(reason) + 1);
    if (expected.type == static_cast<StoredMovementType>(255) || expected.origin == static_cast<StoredRecordOrigin>(255) ||
        (expected.type == StoredMovementType::ENTRY && (amount <= 0 || amount > MAX_SINGLE_CREDIT)) ||
        (expected.type == StoredMovementType::EXIT && amount >= 0) ||
        !validBalanceChange(old_balance, amount) || new_balance != old_balance + amount) return false;
    ActivityClaim pending_claim;
    const bool has_activity_claim = journal_version == 2;
    if (has_activity_claim) {
        JsonObjectConst claim_document = document["activity_claim"].as<JsonObjectConst>();
        if (claim_document.isNull() || !claim_document["id"].is<uint64_t>() ||
            !claim_document["activity_id"].is<uint64_t>() ||
            !claim_document["student_id"].is<uint16_t>() ||
            !claim_document["reward_amount"].is<uint32_t>() ||
            !claim_document["claimed_at"].is<int64_t>() ||
            !claim_document["movement_id"].is<uint64_t>() ||
            strcmp(claim_document["status"] | "", "paid") != 0 ||
            (claim_document["void_movement_id"] | static_cast<uint64_t>(0)) != 0) return false;
        pending_claim.id = claim_document["id"].as<uint64_t>();
        pending_claim.activity_id = claim_document["activity_id"].as<uint64_t>();
        pending_claim.student_id = claim_document["student_id"].as<uint16_t>();
        pending_claim.reward_amount = claim_document["reward_amount"].as<uint32_t>();
        pending_claim.claimed_at = claim_document["claimed_at"].as<int64_t>();
        pending_claim.movement_id = claim_document["movement_id"].as<uint64_t>();
        pending_claim.status = ActivityClaimStatus::PAID;
        char expected_reason[MOVEMENT_REASON_MAX_LENGTH + 1] = {};
        snprintf(expected_reason, sizeof(expected_reason), "Actividad %llu",
                 static_cast<unsigned long long>(pending_claim.activity_id));
        if (expected.type != StoredMovementType::ENTRY || expected.origin != StoredRecordOrigin::TERMINAL || pending_claim.id == 0 ||
            pending_claim.activity_id == 0 || pending_claim.student_id != student_id ||
            pending_claim.reward_amount == 0 || pending_claim.reward_amount != static_cast<uint32_t>(amount) ||
            pending_claim.claimed_at != timestamp || pending_claim.movement_id != movement_id ||
            strcmp(reason, expected_reason) != 0) return false;
    }
    StudentAccount current = {}; bool found = false;
    if (!readLatestAccount(student_id, current, found) || !found || (current.balance != old_balance && current.balance != new_balance)) return false;
    MovementRecord existing = {}; size_t matches = 0;
    if (!findMovementById(movement_id, existing, matches) || matches > 1) return false;
    if (matches == 1) {
        if (existing.student_id != expected.student_id || existing.amount != expected.amount || existing.type != expected.type || existing.timestamp != expected.timestamp || existing.origin != expected.origin || existing.synced || strcmp(existing.reason, expected.reason) != 0) return false;
    } else {
        if (current.balance != old_balance || appendReservedMovement(expected) != StorageResult::STORAGE_OK) return false;
    }
    if (current.balance == old_balance) {
        const StudentAccount next = {student_id, new_balance, 1};
        if (appendAccountSnapshot(next) != StorageResult::STORAGE_OK) return false;
    }
    if (has_activity_claim &&
        activity_claim_storage_manager.ensureClaimPersisted(pending_claim) != ActivityClaimStorageResult::OK) return false;
    if (!bank_littlefs.remove(ACCOUNT_TXN_FILE)) return false;
    Serial.printf("[Account] Transaccion recuperada student_id=%u movement_id=%llu\n", static_cast<unsigned>(student_id), static_cast<unsigned long long>(movement_id));
    used_bytes_ = bank_littlefs.usedBytes();
    return true;
}

size_t StorageManager::getMovementCount() const
{
    return state_ == StorageState::STORAGE_READY ? countMovements(false) + deferredQueueSize() : 0;
}

size_t StorageManager::getPendingMovementCount() const
{
    return state_ == StorageState::STORAGE_READY ? countMovements(true) + deferredQueueSize() : 0;
}

namespace {
// Lee de la flash y, a continuación, de la cola diferida (los movimientos que aún no pasan a la flash).
StorageResult readWithDeferred(size_t offset, MovementRecord *records, size_t capacity, size_t &read_count,
                               bool pending_only)
{
    if (deferredQueueSize() == 0) return readMovementRecords(offset, records, capacity, read_count, pending_only);
    read_count = 0;
    if (records == nullptr && capacity != 0) return StorageResult::STORAGE_INVALID_ARGUMENT;
    const size_t flash_total = countMovements(pending_only);
    if (offset < flash_total) {
        const StorageResult result = readMovementRecords(offset, records, capacity, read_count, pending_only);
        if (result != StorageResult::STORAGE_OK) return result;
    }
    const size_t queue_start = offset > flash_total ? offset - flash_total : 0;
    std::lock_guard<std::mutex> lock(deferred_mutex);
    for (size_t index = queue_start; index < deferred_queue.size() && read_count < capacity; ++index)
        records[read_count++] = deferred_queue[index].record;
    return StorageResult::STORAGE_OK;
}
}  // namespace

StorageResult StorageManager::readMovements(size_t offset, MovementRecord *records,
                                             size_t capacity, size_t &read_count) const
{
    if (state_ != StorageState::STORAGE_READY) return StorageResult::STORAGE_NOT_READY;
    return readWithDeferred(offset, records, capacity, read_count, false);
}

StorageResult StorageManager::getPendingMovements(size_t offset, MovementRecord *records,
                                                   size_t capacity, size_t &read_count) const
{
    if (state_ != StorageState::STORAGE_READY) return StorageResult::STORAGE_NOT_READY;
    return readWithDeferred(offset, records, capacity, read_count, true);
}

StorageResult StorageManager::markMovementSynced(uint64_t id)
{
    (void)id;
    if (ota_maintenance_active.load()) return StorageResult::STORAGE_NOT_READY;
    return state_ == StorageState::STORAGE_READY ? StorageResult::STORAGE_UNSUPPORTED
                                                 : StorageResult::STORAGE_NOT_READY;
}

StorageResult StorageManager::archiveTestRecords()
{
    if (ota_maintenance_active.load() || !isReady()) return StorageResult::STORAGE_NOT_READY;
    StorageOperationGuard operation(transaction_in_progress_);
    if (!operation.acquired) return StorageResult::STORAGE_NOT_READY;
    if (!flushDeferredNow(true)) return StorageResult::STORAGE_NOT_READY;
    if (bank_littlefs.pathStatus(ACCOUNT_TXN_FILE) != BankLittleFsPathStatus::MISSING)
        return StorageResult::STORAGE_NOT_READY;

    const char *const files[] = {MOVEMENTS_FILE, ACCOUNTS_FILE, "/data/activity_claims.ndjson"};
    char target[48];
    for (const char *file : files) {
        snprintf(target, sizeof(target), "%s.prueba", file);
        if (bank_littlefs.pathStatus(target) != BankLittleFsPathStatus::MISSING)
            return StorageResult::STORAGE_INVALID_ARGUMENT;  // already archived once
    }
    for (const char *file : files) {
        snprintf(target, sizeof(target), "%s.prueba", file);
        if (bank_littlefs.pathStatus(file) == BankLittleFsPathStatus::PRESENT &&
            !bank_littlefs.rename(file, target)) return StorageResult::STORAGE_IO_ERROR;
    }
    invalidateAccountCache();
    File empty_file = bank_littlefs.open(MOVEMENTS_FILE, FILE_WRITE);
    if (!empty_file) return StorageResult::STORAGE_IO_ERROR;
    empty_file.close();
    notice_log::add_now(notice_log::Type::DATA_RESET);
    return StorageResult::STORAGE_OK;
}

StorageResult StorageManager::clearLocalData()
{
    if (ota_maintenance_active.load()) return StorageResult::STORAGE_NOT_READY;
    if (!isReady()) {
        Serial.println("[Storage] Borrado cancelado: almacenamiento no disponible");
        return StorageResult::STORAGE_NOT_READY;
    }
    StorageOperationGuard operation(transaction_in_progress_);
    if (!operation.acquired) return StorageResult::STORAGE_NOT_READY;

    // This list is intentionally explicit. Never format or recursively delete.
    {
        std::lock_guard<std::mutex> lock(deferred_mutex);
        deferred_queue.clear();
    }
    if (sd_manager.isReady()) (void)sd_manager.writeFile(JOURNAL_FILE, nullptr, 0, true);
    invalidateAccountCache();
    if (bank_littlefs.exists(MOVEMENTS_FILE) && !bank_littlefs.remove(MOVEMENTS_FILE)) {
        Serial.println("[Storage] Error al eliminar /data/movements.ndjson");
        return StorageResult::STORAGE_IO_ERROR;
    }

    File empty_file = bank_littlefs.open(MOVEMENTS_FILE, FILE_WRITE);
    if (!empty_file) {
        Serial.println("[Storage] Error al recrear /data/movements.ndjson");
        return StorageResult::STORAGE_IO_ERROR;
    }
    empty_file.close();

    used_bytes_ = bank_littlefs.usedBytes();
    Serial.println("[Storage] Datos locales eliminados: /data/movements.ndjson");
    Serial.printf("[Storage] Total: %u, usado: %u, libre: %u bytes\n",
                  static_cast<unsigned>(totalBytes()), static_cast<unsigned>(usedBytes()),
                  static_cast<unsigned>(freeBytes()));
    Serial.printf("[Storage] next_mv_id conservado: %llu\n",
                  static_cast<unsigned long long>(next_movement_id_));
    notice_log::add_now(notice_log::Type::DATA_RESET);
    return StorageResult::STORAGE_OK;
}
