#include "sd_manager.h"
#include "ota_maintenance_gate.h"
#include "storage_metrics.h"

#include <Arduino.h>
#include <SPI.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <stdio.h>
#include <utility>
#include <sys/stat.h>
#include <unistd.h>

#include <esp_heap_caps.h>

#include <esp_io_expander.hpp>
#include "drivers/io_expander/esp_panel_io_expander.hpp"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <ff.h>
#include <sd_defines.h>
#include "sd_diskio_external_cs.h"
#include "sd_path.h"

namespace {
constexpr uint8_t SD_CS_EXIO = 4;
constexpr int SD_MOSI_GPIO = 11;
constexpr int SD_SCK_GPIO = 12;
constexpr int SD_MISO_GPIO = 13;
constexpr int SD_SPI_FREQUENCY_HZ = 10000000;
constexpr char SD_MOUNT_PATH[] = "/sdcard";
constexpr uint8_t SD_MAX_OPEN_FILES = 5;
constexpr bool SD_FORMAT_IF_EMPTY = false;
constexpr uint32_t SD_MAX_BUFFERED_READ_BYTES = 256U * 1024U;
constexpr size_t SD_MAX_EXCLUSIVE_WRITE_CHUNK_BYTES = 16384;
constexpr size_t SD_MAX_DIRECTORY_ENTRIES = 128;
constexpr uint32_t SD_CLOSE_DRAIN_TIMEOUT_MS = 10000;

static_assert(!SD_FORMAT_IF_EMPTY, "SD diagnosis must never format a card");

SdFileResult file_error(SdFileError error, int system_error = 0)
{
    return {error, system_error};
}

SdFileError map_io_error(int value, SdFileError fallback)
{
    if (value == ENOSPC || value == EDQUOT) return SdFileError::NO_SPACE;
    if (value == ENOENT) return SdFileError::NOT_FOUND;
    if (value == EISDIR) return SdFileError::IS_DIRECTORY;
    if (value == ENOTDIR) return SdFileError::NOT_DIRECTORY;
    if (value == EEXIST) return SdFileError::ALREADY_EXISTS;
    return fallback;
}

bool io_error_disables_device(int value)
{
    return value == EBADF || value == EIO || value == ENODEV || value == ENXIO;
}

bool path_suffix(String &path, const char *suffix)
{
    const size_t old_length = path.length();
    const size_t suffix_length = strlen(suffix);
    if (old_length + suffix_length >= 256) return false;
    return path.concat(suffix);
}

bool close_file(FILE *file, SdFileResult &result, SdFileError close_fallback)
{
    if (file == nullptr) return true;
    errno = 0;
    if (fclose(file) == 0) return true;
    if (result.ok()) result = file_error(map_io_error(errno, close_fallback), errno);
    return false;
}

SdCardType map_card_type(sdcard_type_t card_type)
{
    switch (card_type) {
        case CARD_NONE: return SdCardType::NONE;
        case CARD_MMC: return SdCardType::MMC;
        case CARD_SD: return SdCardType::SDSC;
        case CARD_SDHC: return SdCardType::SDHC;
        case CARD_UNKNOWN: return SdCardType::UNKNOWN;
    }
    return SdCardType::UNKNOWN;
}

} // namespace

SDManager sd_manager;

bool SDManager::setExternalSdCsCallback(void *context, bool selected)
{
    auto *manager = static_cast<SDManager *>(context);
    return manager != nullptr && manager->setExternalSdCs(selected);
}

bool SDManager::setExternalSdCs(bool selected)
{
    if (expander_ == nullptr) return false;
    if (!chip_select_trace_active_) {
        return expander_->digitalWrite(SD_CS_EXIO, selected ? LOW : HIGH);
    }

    const uint32_t started_us = micros();
    bool mutex_acquired = false;
    const esp_err_t result = expander_->digitalWriteWithDiagnostics(
        SD_CS_EXIO, selected ? LOW : HIGH, mutex_acquired);
    const uint32_t finished_us = micros();
    const uint32_t duration_us = finished_us - started_us;

    ++chip_select_trace_.calls;
    if (mutex_acquired) ++chip_select_trace_.mutex_acquired;
    else ++chip_select_trace_.mutex_not_acquired;
    if (result != ESP_OK) ++chip_select_trace_.failures;
    chip_select_trace_.last_started_us = started_us;
    chip_select_trace_.last_finished_us = finished_us;
    chip_select_trace_.last_duration_us = duration_us;
    if (duration_us > chip_select_trace_.max_duration_us) {
        chip_select_trace_.max_duration_us = duration_us;
    }
    chip_select_trace_.total_duration_us += duration_us;
    chip_select_trace_.last_result = static_cast<int>(result);
    chip_select_trace_.last_mutex_acquired = mutex_acquired;
    chip_select_trace_.task = xTaskGetCurrentTaskHandle();
    const char *task_name = pcTaskGetName(chip_select_trace_.task);
    strlcpy(chip_select_trace_.task_name, task_name != nullptr ? task_name : "unknown",
            sizeof(chip_select_trace_.task_name));
    return result == ESP_OK;
}

void SDManager::beginChipSelectTrace()
{
    chip_select_trace_ = {};
    chip_select_trace_active_ = true;
}

SdChipSelectDiagnostics SDManager::endChipSelectTrace()
{
    chip_select_trace_active_ = false;
    return chip_select_trace_;
}

const char *sd_file_error_name(SdFileError error)
{
    switch (error) {
        case SdFileError::NONE: return "sin error";
        case SdFileError::NOT_MOUNTED: return "microSD no montada";
        case SdFileError::INVALID_PATH: return "ruta inválida o fuera de /sdcard";
        case SdFileError::NOT_FOUND: return "archivo no encontrado";
        case SdFileError::ALREADY_EXISTS: return "el destino ya existe";
        case SdFileError::NOT_DIRECTORY: return "la ruta no es un directorio";
        case SdFileError::IS_DIRECTORY: return "la ruta es un directorio";
        case SdFileError::RESOURCE_LIMIT: return "el archivo excede el límite de recursos";
        case SdFileError::NO_SPACE: return "espacio insuficiente en microSD";
        case SdFileError::READ_FAILED: return "falló la lectura";
        case SdFileError::WRITE_FAILED: return "falló la escritura";
        case SdFileError::CLOSE_FAILED: return "falló el cierre del archivo";
        case SdFileError::LIST_FAILED: return "falló la lectura del directorio";
        case SdFileError::CREATE_DIRECTORY_FAILED: return "falló la creación del directorio";
        case SdFileError::REMOVE_FAILED: return "falló la eliminación";
        case SdFileError::RENAME_FAILED: return "falló el renombrado";
        case SdFileError::MAINTENANCE_LOCKED: return "escritura bloqueada durante validación OTA";
        case SdFileError::CLOSING: return "microSD en cierre; vuelva a intentar";
    }
    return "error de archivo microSD";
}

bool SDManager::enterOperation()
{
    const TaskHandle_t current_task = xTaskGetCurrentTaskHandle();
    const TaskHandle_t diagnostic_owner = diagnostic_owner_.load(std::memory_order_acquire);
    if (diagnostic_owner != nullptr && diagnostic_owner != current_task) return false;
    if (io_owner_.test_and_set(std::memory_order_acquire)) return false;
    uint32_t observed = operation_gate_.load(std::memory_order_acquire);
    for (;;) {
        if ((observed & OPERATION_CLOSING_BIT) != 0 ||
            (observed & OPERATION_COUNT_MASK) == OPERATION_COUNT_MASK) {
            io_owner_.clear(std::memory_order_release);
            return false;
        }
        if (operation_gate_.compare_exchange_weak(observed, observed + 1,
                                                  std::memory_order_acq_rel,
                                                  std::memory_order_acquire)) return true;
    }
}

void SDManager::leaveOperation()
{
    io_owner_.clear(std::memory_order_release);
    operation_gate_.fetch_sub(1, std::memory_order_release);
}

bool SDManager::beginDiagnosticExclusive(uint32_t timeout_ms)
{
    if (!closeAdmissionAndDrain(timeout_ms)) return false;
    const TaskHandle_t current_task = xTaskGetCurrentTaskHandle();
    if (current_task == nullptr || exclusive_write_descriptor_ >= 0) {
        reopenAdmission();
        close_owner_.clear(std::memory_order_release);
        return false;
    }
    diagnostic_owner_.store(current_task, std::memory_order_release);
    // Keep one admission count as a lease. Board teardown cannot unmount FAT
    // until endDiagnosticExclusive() releases it.
    operation_gate_.store(1, std::memory_order_release);
    reopenAdmission();
    close_owner_.clear(std::memory_order_release);
    return true;
}

bool SDManager::endDiagnosticExclusive()
{
    const TaskHandle_t current_task = xTaskGetCurrentTaskHandle();
    if (diagnostic_owner_.load(std::memory_order_acquire) != current_task) return false;
    bool ok = true;
    if (exclusive_write_descriptor_ >= 0) {
        errno = 0;
        if (close(exclusive_write_descriptor_) != 0) ok = false;
        exclusive_write_descriptor_ = -1;
    }
    diagnostic_owner_.store(nullptr, std::memory_order_release);
    operation_gate_.fetch_sub(1, std::memory_order_release);
    return ok;
}

bool SDManager::closeAdmissionAndDrain(uint32_t timeout_ms)
{
    if (close_owner_.test_and_set(std::memory_order_acquire)) return false;
    operation_gate_.fetch_or(OPERATION_CLOSING_BIT, std::memory_order_acq_rel);
    const uint32_t start = millis();
    for (;;) {
        if ((operation_gate_.load(std::memory_order_acquire) & OPERATION_COUNT_MASK) == 0) {
            return true;
        }
        if (static_cast<uint32_t>(millis() - start) >= timeout_ms) {
            reopenAdmission();
            close_owner_.clear(std::memory_order_release);
            return false;
        }
        vTaskDelay(1);
    }
}

void SDManager::reopenAdmission()
{
    operation_gate_.fetch_and(OPERATION_COUNT_MASK, std::memory_order_release);
}

bool SDManager::begin(std::shared_ptr<esp_panel::drivers::IO_Expander> expander)
{
    OperationGuard operation(*this);
    if (!operation) return false;
    // Recover resources if the board manager is initialized again.
    if (drive_ != 0xFF || spi_started_) {
        if (!unmountImpl()) return false;
    }

    state_ = SdState::SD_MOUNTING;
    error_ = SdError::NONE;
    card_type_ = SdCardType::NONE;
    card_capacity_bytes_ = 0;
    card_sector_count_ = 0;
    card_sector_size_bytes_ = 0;
    filesystem_type_code_ = 0;
    total_bytes_ = 0;
    used_bytes_ = 0;
    free_bytes_ = 0;
    filesystem_stats_available_ = false;
    root_entry_count_ = 0;
    expander_owner_ = std::move(expander);
    expander_ = expander_owner_ != nullptr ? expander_owner_->getBase() : nullptr;
    board_shutdown_complete_ = false;

    if (expander_ == nullptr) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::EXPANDER_UNAVAILABLE;
        Serial.println("[MicroSD] Error: no está disponible el expansor CH422G de la placa");
        return false;
    }

    if (!initializeBus()) return false;

    if (!mountImpl()) {
        Serial.printf("[MicroSD] %s; tipo=%s; capacidad=%llu bytes\n",
                      errorName(), cardTypeName(),
                      static_cast<unsigned long long>(card_capacity_bytes_));
        unmountImpl();
        return false;
    }

    Serial.printf("[MicroSD] Montada: tipo=%s; capacidad=%llu bytes\n",
                  cardTypeName(), static_cast<unsigned long long>(card_capacity_bytes_));
    if (!listRoot()) {
        unmountImpl();
        return false;
    }

    state_ = SdState::SD_READY;
    error_ = SdError::NONE;
    probe_failures_ = 0;
    Serial.println("[MicroSD] Montaje FAT persistente listo");
    return true;
}

bool SDManager::initializeBus()
{
    if (drive_ != 0xFF) return true;
    // A prior close may have unregistered the SD device but failed to
    // deselect CS. Finish that release before attempting another SPI setup.
    if (spi_started_ && !releaseBus()) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::UNMOUNT_FAILED;
        return false;
    }
    if (expander_ == nullptr) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::EXPANDER_UNAVAILABLE;
        return false;
    }

    // Board::begin() already initialized this same CH422G instance and set
    // EXIO0-7 to outputs. Keep external CS inactive until the SPI driver
    // asserts it for each transaction.
    if (!expander_->digitalWrite(SD_CS_EXIO, HIGH)) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::CHIP_SELECT_FAILED;
        Serial.println("[MicroSD] Error: no se pudo desactivar EXIO4 (SD_CS)");
        return false;
    }

    SPI.setHwCs(false);
    SPI.begin(SD_SCK_GPIO, SD_MISO_GPIO, SD_MOSI_GPIO);
    spi_started_ = true;
    drive_ = sdcard_init_external_cs(&SPI, SD_SPI_FREQUENCY_HZ,
                                     setExternalSdCsCallback, this);
    if (drive_ == 0xFF) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::SPI_DRIVER_FAILED;
        Serial.println("[MicroSD] Error: no se pudo preparar el controlador SPI de la tarjeta");
        unmountImpl();
        return false;
    }
    return true;
}

bool SDManager::remount()
{
    std::shared_ptr<esp_panel::drivers::IO_Expander> expander = expander_owner_;
    return expander != nullptr && begin(std::move(expander));
}

bool SDManager::needsRecovery() const
{
    // Tambien sin tarjeta: al reinsertarla (o insertarla tras el arranque) se vuelve a montar sola.
    return (state_ == SdState::SD_ERROR || state_ == SdState::SD_NOT_PRESENT) && expander_owner_ != nullptr;
}

bool SDManager::recoverIfFailed()
{
    if (!needsRecovery()) {
        recovery_attempts_ = 0;
        return false;
    }
    const uint32_t now = millis();
    const uint32_t wait_ms = recovery_attempts_ < 6 ? 5000U : 30000U;
    if (last_recovery_ms_ != 0 && static_cast<uint32_t>(now - last_recovery_ms_) < wait_ms) return false;
    last_recovery_ms_ = now;
    if (recovery_attempts_ < 255) ++recovery_attempts_;
    const char *reason = errorName();
    const bool mounted = remount();
    // Sin tarjeta el intento se repite cada 30 s: tras los 6 primeros solo se registra uno de cada 20 (y el éxito).
    const bool quiet = recovery_attempts_ > 6 && (recovery_attempts_ % 20) != 0;
    if (mounted || !quiet)
        Serial.printf("[MicroSD] Recuperación automática %u (%s): %s\n", static_cast<unsigned>(recovery_attempts_),
                      reason, mounted ? "tarjeta montada de nuevo" : errorName());
    if (mounted) recovery_attempts_ = 0;
    return mounted;
}

void SDManager::probeCard()
{
    OperationGuard operation(*this);
    if (!operation) return;  // otra operacion usa la tarjeta: se prueba la proxima vez
    if (!isReady() || drive_ == 0xFF) {
        probe_failures_ = 0;
        return;
    }
    if (sdcard_probe(drive_)) {
        probe_failures_ = 0;
        return;
    }
    if (++probe_failures_ < 2) return;  // un fallo suelto no cuenta
    probe_failures_ = 0;
    state_ = SdState::SD_NOT_PRESENT;
    error_ = SdError::CARD_NOT_RESPONDING;
    Serial.println("[MicroSD] La tarjeta dej\xC3\xB3 de responder (retirada o fallo)");
}

bool SDManager::mount()
{
    OperationGuard operation(*this);
    return operation && mountImpl();
}

bool SDManager::mountImpl()
{
    if (mounted_) {
        state_ = SdState::SD_READY;
        error_ = SdError::NONE;
        return true;
    }
    card_type_ = SdCardType::NONE;
    card_capacity_bytes_ = 0;
    card_sector_count_ = 0;
    card_sector_size_bytes_ = 0;
    filesystem_type_code_ = 0;
    total_bytes_ = 0;
    used_bytes_ = 0;
    free_bytes_ = 0;
    filesystem_stats_available_ = false;
    if (!initializeBus()) return false;
    if (drive_ == 0xFF) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::SPI_DRIVER_FAILED;
        return false;
    }

    state_ = SdState::SD_MOUNTING;
    // Explicit false is required here: a missing/unsupported FAT volume must
    // fail untouched, never trigger f_mkfs.
    if (!sdcard_mount(drive_, SD_MOUNT_PATH, SD_MAX_OPEN_FILES, SD_FORMAT_IF_EMPTY)) {
        card_type_ = map_card_type(sdcard_type(drive_));
        card_sector_count_ = sdcard_num_sectors(drive_);
        card_sector_size_bytes_ = sdcard_sector_size(drive_);
        card_capacity_bytes_ = measured_capacity_bytes(card_sector_count_, card_sector_size_bytes_);
        state_ = sd_state_after_mount_failure(card_type_);
        error_ = state_ == SdState::SD_NOT_PRESENT ? SdError::CARD_NOT_RESPONDING :
                                                     SdError::FILESYSTEM_MOUNT_FAILED;
        return false;
    }

    mounted_ = true;
    card_type_ = map_card_type(sdcard_type(drive_));
    card_sector_count_ = sdcard_num_sectors(drive_);
    card_sector_size_bytes_ = sdcard_sector_size(drive_);
    card_capacity_bytes_ = measured_capacity_bytes(card_sector_count_, card_sector_size_bytes_);
    if (card_type_ == SdCardType::NONE || card_type_ == SdCardType::UNKNOWN ||
        card_capacity_bytes_ == 0) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::CARD_NOT_RESPONDING;
        return false;
    }

    char volume[3] = {static_cast<char>('0' + drive_), ':', '\0'};
    FATFS *filesystem = nullptr;
    DWORD free_clusters = 0;
    if (f_getfree(volume, &free_clusters, &filesystem) == FR_OK && filesystem != nullptr) {
        filesystem_type_code_ = filesystem->fs_type;
        const uint64_t cluster_count = filesystem->n_fatent > 2U
            ? static_cast<uint64_t>(filesystem->n_fatent - 2U) : 0;
#if _MAX_SS != 512
        const uint64_t bytes_per_sector = filesystem->ssize;
#else
        constexpr uint64_t bytes_per_sector = 512;
#endif
        const uint64_t cluster_bytes = measured_capacity_bytes(filesystem->csize,
                                                               bytes_per_sector);
        const uint64_t filesystem_total = measured_capacity_bytes(cluster_count, cluster_bytes);
        const uint64_t filesystem_free = measured_capacity_bytes(free_clusters, cluster_bytes);
        if (filesystem_total > 0 && filesystem_free <= filesystem_total) {
            total_bytes_ = filesystem_total;
            free_bytes_ = filesystem_free;
            used_bytes_ = total_bytes_ - free_bytes_;
            filesystem_stats_available_ = true;
        }
    }
    state_ = SdState::SD_READY;
    error_ = SdError::NONE;
    return true;
}

bool SDManager::listRoot()
{
    DIR *root = opendir(SD_MOUNT_PATH);
    if (root == nullptr) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::ROOT_READ_FAILED;
        Serial.printf("[MicroSD] Error al abrir la raíz %s: errno=%d\n", SD_MOUNT_PATH, errno);
        return false;
    }

    Serial.printf("[MicroSD] Contenido de %s:\n", SD_MOUNT_PATH);
    errno = 0;
    struct dirent *entry = nullptr;
    while ((entry = readdir(root)) != nullptr) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        ++root_entry_count_;
        Serial.printf("[MicroSD]   %s%s\n",
                      entry->d_type == DT_DIR ? "[DIR]  " : "[FILE] ", entry->d_name);
    }
    const int read_error = errno;
    closedir(root);
    if (read_error != 0) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::ROOT_READ_FAILED;
        Serial.printf("[MicroSD] Error al leer la raíz: errno=%d\n", read_error);
        return false;
    }
    if (root_entry_count_ == 0) Serial.println("[MicroSD]   (raíz vacía)");
    Serial.printf("[MicroSD] Elementos en la raíz: %u\n",
                  static_cast<unsigned>(root_entry_count_));
    return true;
}

bool SDManager::unmount()
{
    if (!closeAdmissionAndDrain(SD_CLOSE_DRAIN_TIMEOUT_MS)) return false;
    const bool result = unmountImpl();
    reopenAdmission();
    close_owner_.clear(std::memory_order_release);
    return result;
}

bool SDManager::unmountImpl()
{
    const bool was_mounted = mounted_;
    if (drive_ != 0xFF && mounted_) {
        if (sdcard_unmount(drive_) != 0) {
            Serial.println("[MicroSD] Error al desmontar FAT");
            state_ = SdState::SD_ERROR;
            error_ = SdError::UNMOUNT_FAILED;
            return false;
        }
        mounted_ = false;
    }
    if (drive_ != 0xFF) {
        const uint8_t old_drive = drive_;
        const uint8_t uninit_result = sdcard_uninit(old_drive);
        // sdcard_uninit unregisters the disk and frees its card object even
        // when VFS path unregistration reports an error. Never call it twice.
        drive_ = 0xFF;
        if (uninit_result != 0) {
            Serial.println("[MicroSD] Error al liberar el controlador de la tarjeta");
            state_ = SdState::SD_ERROR;
            error_ = SdError::UNMOUNT_FAILED;
            return false;
        }
    }

    if (!releaseBus()) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::UNMOUNT_FAILED;
        return false;
    }
    if (was_mounted && state_ != SdState::SD_ERROR) {
        state_ = SdState::SD_UNMOUNTED;
        error_ = SdError::NONE;
    }
    return true;
}

bool SDManager::releaseBus()
{
    if (expander_ != nullptr && !expander_->digitalWrite(SD_CS_EXIO, HIGH)) {
        Serial.println("[MicroSD] Error al desactivar EXIO4 (SD_CS)");
        return false;
    }
    if (spi_started_) {
        SPI.end();
        spi_started_ = false;
    }
    return true;
}

bool SDManager::shutdownForBoardDelete()
{
    if (board_shutdown_complete_) return true;
    if (!closeAdmissionAndDrain(SD_CLOSE_DRAIN_TIMEOUT_MS)) return false;
    if (!unmountImpl()) {
        // Keep admission closed and retain the owner/callback context. A
        // later Board::del() retry can safely resume teardown.
        close_owner_.clear(std::memory_order_release);
        return false;
    }
    expander_ = nullptr;
    board_shutdown_complete_ = true;
    close_owner_.clear(std::memory_order_release);
    return true;
}

bool SDManager::completeBoardDelete()
{
    if (!board_shutdown_complete_ || drive_ != 0xFF || spi_started_) return false;
    expander_ = nullptr;
    expander_owner_.reset();
    board_shutdown_complete_ = false;
    reopenAdmission();
    return true;
}

SdState SDManager::state() const
{
    return state_;
}

SdError SDManager::error() const
{
    return error_;
}

bool SDManager::isReady() const
{
    return mounted_ && state_ == SdState::SD_READY;
}

SdCardType SDManager::cardType() const
{
    return card_type_;
}

const char *SDManager::cardTypeName() const
{
    switch (card_type_) {
        case SdCardType::NONE: return "desconocido";
        case SdCardType::MMC: return "MMC";
        case SdCardType::SDSC: return "SDSC";
        case SdCardType::SDHC: return "SDHC";
        case SdCardType::UNKNOWN: return "sin respuesta";
    }
    return "desconocido";
}

const char *SDManager::errorName() const
{
    switch (error_) {
        case SdError::NONE: return "sin error";
        case SdError::EXPANDER_UNAVAILABLE: return "CH422G no disponible";
        case SdError::CHIP_SELECT_FAILED: return "falló EXIO4/SD_CS";
        case SdError::SPI_DRIVER_FAILED: return "falló el controlador SPI";
        case SdError::CARD_NOT_RESPONDING: return "tarjeta ausente o sin respuesta";
        case SdError::FILESYSTEM_MOUNT_FAILED: return "tarjeta detectada, montaje FAT fallido (sin formatear)";
        case SdError::ROOT_READ_FAILED: return "no se pudo leer la raíz";
        case SdError::UNMOUNT_FAILED: return "falló el desmontaje de FAT o SPI";
        case SdError::IO_FAILED: return "fallo de E/S; microSD/controlador requiere reinicialización";
    }
    return "fallo de microSD";
}

SdFileResult SDManager::directoryIoError(SdFileError fallback, int system_error)
{
    if (io_error_disables_device(system_error)) {
        state_ = SdState::SD_ERROR;
        error_ = SdError::IO_FAILED;
    }
    return file_error(map_io_error(system_error, fallback), system_error);
}

uint64_t SDManager::cardCapacityBytes() const
{
    return card_capacity_bytes_;
}

uint32_t SDManager::cardSectorCount() const { return card_sector_count_; }
uint32_t SDManager::cardSectorSizeBytes() const { return card_sector_size_bytes_; }
uint8_t SDManager::filesystemTypeCode() const { return filesystem_type_code_; }

size_t SDManager::rootEntryCount() const
{
    return root_entry_count_;
}

bool SDManager::filesystemStatsAvailable() const
{
    return filesystem_stats_available_;
}

uint64_t SDManager::totalBytes() const
{
    return total_bytes_;
}

uint64_t SDManager::usedBytes() const
{
    return used_bytes_;
}

uint64_t SDManager::freeBytes() const
{
    return free_bytes_;
}

SdFileResult SDManager::validateAndBuildPath(const char *path, String &full_path) const
{
    if (validate_sd_path(path) != SdPathError::NONE) return file_error(SdFileError::INVALID_PATH);
    full_path = SD_MOUNT_PATH;
    if (!full_path.concat("/") || !full_path.concat(path))
        return file_error(SdFileError::INVALID_PATH);
    return {};
}

SdFileResult SDManager::recoverWrite(const String &full_path)
{
    if (ota_maintenance_active.load()) return file_error(SdFileError::MAINTENANCE_LOCKED);
    String temporary = full_path;
    String backup = full_path;
    if (!path_suffix(temporary, ".tmp") || !path_suffix(backup, ".bak"))
        return file_error(SdFileError::INVALID_PATH);

    struct stat target_info {};
    struct stat backup_info {};
    errno = 0;
    const bool target_exists = stat(full_path.c_str(), &target_info) == 0;
    const int target_errno = target_exists ? 0 : errno;
    errno = 0;
    const bool backup_exists = stat(backup.c_str(), &backup_info) == 0;
    const int backup_errno = backup_exists ? 0 : errno;
    if (!target_exists && target_errno != ENOENT)
        return file_error(map_io_error(target_errno, SdFileError::READ_FAILED), target_errno);
    if (!backup_exists && backup_errno != ENOENT)
        return file_error(map_io_error(backup_errno, SdFileError::READ_FAILED), backup_errno);
    if (backup_exists) {
        if (target_exists) {
            if (unlink(backup.c_str()) != 0)
                return file_error(map_io_error(errno, SdFileError::REMOVE_FAILED), errno);
        } else if (rename(backup.c_str(), full_path.c_str()) != 0) {
            return file_error(map_io_error(errno, SdFileError::RENAME_FAILED), errno);
        }
    }

    struct stat temporary_info {};
    errno = 0;
    if (stat(temporary.c_str(), &temporary_info) == 0) {
        errno = 0;
        if (unlink(temporary.c_str()) != 0)
            return file_error(map_io_error(errno, SdFileError::REMOVE_FAILED), errno);
    } else if (errno != ENOENT) {
        return file_error(map_io_error(errno, SdFileError::READ_FAILED), errno);
    }
    return {};
}

SdFileResult SDManager::fileExists(const char *path, bool &exists)
{
    exists = false;
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;
    result = recoverWrite(full_path);
    if (!result.ok()) return result;
    struct stat info {};
    errno = 0;
    if (stat(full_path.c_str(), &info) == 0) {
        exists = true;
        return {};
    }
    if (errno == ENOENT) return {};
    return file_error(map_io_error(errno, SdFileError::READ_FAILED), errno);
}

SdFileResult SDManager::fileSize(const char *path, uint64_t &size_bytes)
{
    size_bytes = 0;
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;
    result = recoverWrite(full_path);
    if (!result.ok()) return result;
    struct stat info {};
    errno = 0;
    if (stat(full_path.c_str(), &info) != 0)
        return file_error(map_io_error(errno, SdFileError::READ_FAILED), errno);
    if (S_ISDIR(info.st_mode)) return file_error(SdFileError::IS_DIRECTORY);
    if (info.st_size < 0) return file_error(SdFileError::READ_FAILED);
    size_bytes = static_cast<uint64_t>(info.st_size);
    return {};
}

SdFileResult SDManager::readFile(const char *path, std::vector<uint8_t> &contents)
{
    contents.clear();
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;
    result = recoverWrite(full_path);
    if (!result.ok()) return result;

    errno = 0;
    FILE *file = fopen(full_path.c_str(), "rb");
    if (file == nullptr) return file_error(map_io_error(errno, SdFileError::READ_FAILED), errno);
    result = {};
    struct stat info {};
    errno = 0;
    if (fstat(fileno(file), &info) != 0) {
        result = file_error(map_io_error(errno, SdFileError::READ_FAILED), errno);
    } else if (info.st_size < 0 || static_cast<uint64_t>(info.st_size) > SD_MAX_BUFFERED_READ_BYTES) {
        result = file_error(SdFileError::RESOURCE_LIMIT);
    } else if (static_cast<size_t>(info.st_size) > heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)) {
        result = file_error(SdFileError::RESOURCE_LIMIT, ENOMEM);
    } else {
        contents.reserve(static_cast<size_t>(info.st_size));
    }
    uint8_t buffer[512];
    for (; result.ok();) {
        errno = 0;
        const size_t count = fread(buffer, 1, sizeof(buffer), file);
        if (count > 0) contents.insert(contents.end(), buffer, buffer + count);
        if (count < sizeof(buffer)) {
            if (ferror(file)) result = file_error(map_io_error(errno, SdFileError::READ_FAILED), errno);
            break;
        }
    }
    close_file(file, result, SdFileError::CLOSE_FAILED);
    if (!result.ok()) contents.clear();
    return result;
}

SdFileResult SDManager::streamFile(const char *path, SdStreamStartCallback on_start,
                                   SdStreamCallback on_chunk, void *context, bool headers_only,
                                   uint64_t &file_size_bytes, uint64_t &bytes_streamed,
                                   SdChipSelectDiagnostics *chip_select_diagnostics)
{
    file_size_bytes = 0;
    bytes_streamed = 0;
    if (chip_select_diagnostics != nullptr) *chip_select_diagnostics = {};
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    if (on_start == nullptr || (!headers_only && on_chunk == nullptr))
        return file_error(SdFileError::READ_FAILED, EINVAL);
    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;

    if (chip_select_diagnostics != nullptr) beginChipSelectTrace();
    errno = 0;
    FILE *file = fopen(full_path.c_str(), "rb");
    if (file == nullptr) {
        result = file_error(map_io_error(errno, SdFileError::READ_FAILED), errno);
        if (chip_select_diagnostics != nullptr) *chip_select_diagnostics = endChipSelectTrace();
        return result;
    }
    struct stat info {};
    errno = 0;
    if (fstat(fileno(file), &info) != 0) {
        result = file_error(map_io_error(errno, SdFileError::READ_FAILED), errno);
    } else if (S_ISDIR(info.st_mode)) {
        result = file_error(SdFileError::IS_DIRECTORY);
    } else if (info.st_size < 0) {
        result = file_error(SdFileError::READ_FAILED);
    } else {
        file_size_bytes = static_cast<uint64_t>(info.st_size);
    }

    if (result.ok() && !on_start(context, file_size_bytes))
        result = file_error(SdFileError::RESOURCE_LIMIT);
    if (result.ok() && headers_only) {
        close_file(file, result, SdFileError::CLOSE_FAILED);
        if (chip_select_diagnostics != nullptr) *chip_select_diagnostics = endChipSelectTrace();
        return result;
    }

    // Lectura por bloques grandes: un read() de varios sectores permite a FatFs hacer lecturas
    // multibloque y reduce los cambios de CS por I2C (medido: ~85 % del tiempo). El bloque va en
    // PSRAM para no gastar la RAM interna; sin PSRAM se usa el búfer pequeño de pila.
    // Los datos se entregan a on_chunk en porciones de hasta 1 KiB, como antes.
    constexpr size_t SLICE_BYTES = 1024;
    constexpr size_t FAST_READ_BYTES = 8192;
    uint8_t small_buffer[SLICE_BYTES];
    uint8_t *fast_buffer = static_cast<uint8_t *>(
        heap_caps_malloc(FAST_READ_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    uint8_t *buffer = fast_buffer != nullptr ? fast_buffer : small_buffer;
    const size_t buffer_capacity = fast_buffer != nullptr ? FAST_READ_BYTES : SLICE_BYTES;
    const int read_fd = fileno(file);
    while (result.ok()) {
        errno = 0;
        const ssize_t got = read(read_fd, buffer, buffer_capacity);
        if (got < 0) {
            if (errno == EINTR) continue;
            result = file_error(map_io_error(errno, SdFileError::READ_FAILED), errno);
            break;
        }
        if (got == 0) break; // fin de archivo
        size_t offset = 0;
        while (offset < static_cast<size_t>(got)) {
            const size_t slice = static_cast<size_t>(got) - offset < SLICE_BYTES
                ? static_cast<size_t>(got) - offset : SLICE_BYTES;
            if (!on_chunk(context, buffer + offset, slice)) {
                result = file_error(SdFileError::READ_FAILED);
                break;
            }
            bytes_streamed += slice;
            offset += slice;
        }
    }
    if (fast_buffer != nullptr) heap_caps_free(fast_buffer);
    close_file(file, result, SdFileError::CLOSE_FAILED);
    if (result.ok() && bytes_streamed != static_cast<uint64_t>(info.st_size))
        result = file_error(SdFileError::READ_FAILED);
    if (chip_select_diagnostics != nullptr) *chip_select_diagnostics = endChipSelectTrace();
    return result;
}

SdFileResult SDManager::listDirectory(const char *path, std::vector<SdFileInfo> &entries)
{
    entries.clear();
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    String full_path;
    if (path == nullptr || path[0] == '\0') full_path = SD_MOUNT_PATH;
    else {
        SdFileResult result = validateAndBuildPath(path, full_path);
        if (!result.ok()) return result;
    }

    errno = 0;
    DIR *directory = opendir(full_path.c_str());
    if (directory == nullptr) return directoryIoError(SdFileError::LIST_FAILED, errno);
    SdFileResult result;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(directory);
        if (entry == nullptr) {
            if (errno != 0) result = directoryIoError(SdFileError::LIST_FAILED, errno);
            break;
        }
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        const size_t name_length = strlen(entry->d_name);
        if (sd_path_reserved_suffix(entry->d_name, name_length)) continue;
        if (entries.size() >= SD_MAX_DIRECTORY_ENTRIES) {
            result = file_error(SdFileError::RESOURCE_LIMIT);
            break;
        }

        SdFileInfo info;
        info.name = entry->d_name;
        String child = full_path;
        if (!child.endsWith("/") && !child.concat("/")) {
            result = file_error(SdFileError::LIST_FAILED, ENOMEM);
            break;
        }
        if (!child.concat(entry->d_name)) {
            result = file_error(SdFileError::LIST_FAILED, ENOMEM);
            break;
        }
        struct stat child_info {};
        errno = 0;
        if (stat(child.c_str(), &child_info) != 0) {
            result = directoryIoError(SdFileError::LIST_FAILED, errno);
            break;
        }
        info.is_directory = S_ISDIR(child_info.st_mode);
        info.size_bytes = info.is_directory || child_info.st_size < 0
            ? 0 : static_cast<uint64_t>(child_info.st_size);
        entries.push_back(info);
    }
    errno = 0;
    if (closedir(directory) != 0 && result.ok())
        result = directoryIoError(SdFileError::LIST_FAILED, errno);
    if (!result.ok()) entries.clear();
    return result;
}

SdFileResult SDManager::createDirectory(const char *path)
{
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (ota_maintenance_active.load()) return file_error(SdFileError::MAINTENANCE_LOCKED);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;
    struct stat info {};
    errno = 0;
    if (stat(full_path.c_str(), &info) == 0) return file_error(SdFileError::ALREADY_EXISTS, EEXIST);
    if (errno != ENOENT) return file_error(map_io_error(errno, SdFileError::CREATE_DIRECTORY_FAILED), errno);
    errno = 0;
    if (mkdir(full_path.c_str(), 0777) != 0)
        return file_error(map_io_error(errno, SdFileError::CREATE_DIRECTORY_FAILED), errno);
    return {};
}

SdFileResult SDManager::writeFile(const char *path, const uint8_t *data, size_t length,
                                 bool replace)
{
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (ota_maintenance_active.load()) return file_error(SdFileError::MAINTENANCE_LOCKED);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    if (data == nullptr && length != 0) return file_error(SdFileError::WRITE_FAILED, EINVAL);
    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;
    result = recoverWrite(full_path);
    if (!result.ok()) return result;

    struct stat target_info {};
    errno = 0;
    const bool target_exists = stat(full_path.c_str(), &target_info) == 0;
    if (!target_exists && errno != ENOENT)
        return file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);
    if (target_exists && S_ISDIR(target_info.st_mode)) return file_error(SdFileError::IS_DIRECTORY);
    if (target_exists && !replace) return file_error(SdFileError::ALREADY_EXISTS, EEXIST);

    String temporary = full_path;
    String backup = full_path;
    if (!path_suffix(temporary, ".tmp") || !path_suffix(backup, ".bak"))
        return file_error(SdFileError::INVALID_PATH);
    errno = 0;
    FILE *file = fopen(temporary.c_str(), "wb");
    if (file == nullptr) return file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);

    result = {};
    size_t written = 0;
    while (written < length) {
        errno = 0;
        const size_t count = fwrite(data + written, 1, length - written, file);
        written += count;
        if (count == 0) {
            result = file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);
            break;
        }
    }
    errno = 0;
    if (result.ok() && fflush(file) != 0)
        result = file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);
    if (result.ok() && fsync(fileno(file)) != 0)
        result = file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);
    close_file(file, result, SdFileError::CLOSE_FAILED);
    if (!result.ok()) {
        unlink(temporary.c_str());
        return result;
    }

    if (target_exists && rename(full_path.c_str(), backup.c_str()) != 0) {
        const int saved_errno = errno;
        unlink(temporary.c_str());
        return file_error(map_io_error(saved_errno, SdFileError::RENAME_FAILED), saved_errno);
    }
    if (rename(temporary.c_str(), full_path.c_str()) != 0) {
        const int saved_errno = errno;
        if (target_exists) rename(backup.c_str(), full_path.c_str());
        unlink(temporary.c_str());
        return file_error(map_io_error(saved_errno, SdFileError::RENAME_FAILED), saved_errno);
    }
    if (target_exists && unlink(backup.c_str()) != 0)
        return file_error(map_io_error(errno, SdFileError::REMOVE_FAILED), errno);
    return {};
}

SdFileResult SDManager::writeFile(const char *path, const String &contents, bool replace)
{
    return writeFile(path, reinterpret_cast<const uint8_t *>(contents.c_str()),
                     contents.length(), replace);
}

SdFileResult SDManager::appendFile(const char *path, const uint8_t *data, size_t length)
{
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (ota_maintenance_active.load()) return file_error(SdFileError::MAINTENANCE_LOCKED);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    if (data == nullptr || length == 0) return file_error(SdFileError::WRITE_FAILED, EINVAL);
    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;

    errno = 0;
    const int descriptor = open(full_path.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (descriptor < 0) return directoryIoError(SdFileError::WRITE_FAILED, errno);

    size_t written = 0;
    while (written < length) {
        errno = 0;
        const ssize_t count = write(descriptor, data + written, length - written);
        if (count > 0) {
            written += static_cast<size_t>(count);
            continue;
        }
        if (count < 0 && errno == EINTR) continue;
        result = directoryIoError(SdFileError::WRITE_FAILED, errno);
        break;
    }
    errno = 0;
    if (close(descriptor) != 0 && result.ok())
        result = directoryIoError(SdFileError::CLOSE_FAILED, errno);
    return result;
}

SdFileResult SDManager::readFileTail(const char *path, uint8_t *buffer, size_t capacity, size_t &read_length,
                                     uint64_t &file_size)
{
    read_length = 0;
    file_size = 0;
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    if (buffer == nullptr || capacity == 0) return file_error(SdFileError::READ_FAILED, EINVAL);
    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;

    errno = 0;
    const int descriptor = open(full_path.c_str(), O_RDONLY);
    if (descriptor < 0) return directoryIoError(SdFileError::READ_FAILED, errno);
    errno = 0;
    const off_t end = lseek(descriptor, 0, SEEK_END);
    if (end < 0) {
        result = directoryIoError(SdFileError::READ_FAILED, errno);
    } else {
        file_size = static_cast<uint64_t>(end);
        const off_t start = file_size > capacity ? static_cast<off_t>(file_size - capacity) : 0;
        errno = 0;
        if (lseek(descriptor, start, SEEK_SET) < 0) {
            result = directoryIoError(SdFileError::READ_FAILED, errno);
        } else {
            while (read_length < capacity) {
                errno = 0;
                const ssize_t count = read(descriptor, buffer + read_length, capacity - read_length);
                if (count > 0) { read_length += static_cast<size_t>(count); continue; }
                if (count == 0) break;
                if (errno == EINTR) continue;
                result = directoryIoError(SdFileError::READ_FAILED, errno);
                break;
            }
        }
    }
    close(descriptor);
    return result;
}

SdFileResult SDManager::createFileExclusive(const char *path, const uint8_t *data, size_t length)
{
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (ota_maintenance_active.load()) return file_error(SdFileError::MAINTENANCE_LOCKED);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    if (data == nullptr && length != 0) return file_error(SdFileError::WRITE_FAILED, EINVAL);

    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;

    errno = 0;
    const int descriptor = open(full_path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (descriptor < 0) return file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);

    size_t written = 0;
    while (written < length) {
        errno = 0;
        const ssize_t count = write(descriptor, data + written, length - written);
        if (count > 0) {
            written += static_cast<size_t>(count);
            continue;
        }
        if (count < 0 && errno == EINTR) continue;
        result = file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);
        break;
    }
    if (result.ok()) {
        errno = 0;
        if (fsync(descriptor) != 0)
            result = file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);
    }
    errno = 0;
    if (close(descriptor) != 0 && result.ok())
        result = file_error(map_io_error(errno, SdFileError::CLOSE_FAILED), errno);
    return result;
}

SdFileResult SDManager::beginExclusiveStreamWrite(const char *path)
{
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (diagnostic_owner_.load(std::memory_order_acquire) != xTaskGetCurrentTaskHandle())
        return file_error(SdFileError::CLOSING);
    if (ota_maintenance_active.load()) return file_error(SdFileError::MAINTENANCE_LOCKED);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    if (exclusive_write_descriptor_ >= 0) return file_error(SdFileError::CLOSING);

    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;
    errno = 0;
    const int descriptor = open(full_path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (descriptor < 0) return file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);
    exclusive_write_descriptor_ = descriptor;
    return {};
}

SdFileResult SDManager::writeExclusiveStreamChunk(const uint8_t *data, size_t length,
                                                  size_t &bytes_written)
{
    bytes_written = 0;
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (diagnostic_owner_.load(std::memory_order_acquire) != xTaskGetCurrentTaskHandle() ||
        exclusive_write_descriptor_ < 0)
        return file_error(SdFileError::CLOSING);
    if (data == nullptr && length != 0) return file_error(SdFileError::WRITE_FAILED, EINVAL);
    if (length > SD_MAX_EXCLUSIVE_WRITE_CHUNK_BYTES)
        return file_error(SdFileError::RESOURCE_LIMIT, EINVAL);

    while (bytes_written < length) {
        errno = 0;
        const ssize_t count = write(exclusive_write_descriptor_, data + bytes_written,
                                    length - bytes_written);
        if (count > 0) {
            bytes_written += static_cast<size_t>(count);
            continue;
        }
        if (count < 0 && errno == EINTR) continue;
        const int saved_errno = errno;
        return file_error(map_io_error(saved_errno, SdFileError::WRITE_FAILED), saved_errno);
    }
    if (bytes_written != length) return file_error(SdFileError::WRITE_FAILED);
    return {};
}

SdFileResult SDManager::finishExclusiveStreamWrite()
{
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (diagnostic_owner_.load(std::memory_order_acquire) != xTaskGetCurrentTaskHandle() ||
        exclusive_write_descriptor_ < 0)
        return file_error(SdFileError::CLOSING);

    SdFileResult result;
    errno = 0;
    if (fsync(exclusive_write_descriptor_) != 0)
        result = file_error(map_io_error(errno, SdFileError::WRITE_FAILED), errno);
    errno = 0;
    if (close(exclusive_write_descriptor_) != 0 && result.ok())
        result = file_error(map_io_error(errno, SdFileError::CLOSE_FAILED), errno);
    exclusive_write_descriptor_ = -1;
    return result;
}

SdFileResult SDManager::removeFile(const char *path)
{
    OperationGuard operation(*this);
    if (!operation) return file_error(SdFileError::CLOSING);
    if (ota_maintenance_active.load()) return file_error(SdFileError::MAINTENANCE_LOCKED);
    if (!isReady()) return file_error(SdFileError::NOT_MOUNTED);
    String full_path;
    SdFileResult result = validateAndBuildPath(path, full_path);
    if (!result.ok()) return result;
    result = recoverWrite(full_path);
    if (!result.ok()) return result;
    struct stat info {};
    errno = 0;
    if (stat(full_path.c_str(), &info) != 0)
        return file_error(map_io_error(errno, SdFileError::REMOVE_FAILED), errno);
    if (S_ISDIR(info.st_mode)) return file_error(SdFileError::IS_DIRECTORY);
    errno = 0;
    if (unlink(full_path.c_str()) != 0)
        return file_error(map_io_error(errno, SdFileError::REMOVE_FAILED), errno);
    return {};
}
