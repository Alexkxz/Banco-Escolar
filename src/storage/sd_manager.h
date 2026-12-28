#pragma once

#include <stddef.h>
#include <stdint.h>
#include <atomic>
#include <memory>
#include <vector>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <WString.h>

namespace esp_expander {
class Base;
}
namespace esp_panel::drivers {
class IO_Expander;
}

enum class SdState : uint8_t {
    SD_NOT_PRESENT,
    SD_MOUNTING,
    SD_READY,
    SD_UNMOUNTED,
    SD_ERROR
};

enum class SdBootStatus : uint8_t {
    CHECKING,
    AVAILABLE,
    UNAVAILABLE
};

constexpr SdBootStatus sd_boot_status(SdState state)
{
    switch (state) {
        case SdState::SD_MOUNTING: return SdBootStatus::CHECKING;
        case SdState::SD_READY: return SdBootStatus::AVAILABLE;
        case SdState::SD_UNMOUNTED:
        case SdState::SD_NOT_PRESENT:
        case SdState::SD_ERROR: return SdBootStatus::UNAVAILABLE;
    }
    return SdBootStatus::UNAVAILABLE;
}

static_assert(sd_boot_status(SdState::SD_MOUNTING) == SdBootStatus::CHECKING,
              "The splash must show that the SD probe is running");
static_assert(sd_boot_status(SdState::SD_READY) == SdBootStatus::AVAILABLE,
              "A successful SD probe must be shown as available");
static_assert(sd_boot_status(SdState::SD_NOT_PRESENT) == SdBootStatus::UNAVAILABLE &&
              sd_boot_status(SdState::SD_UNMOUNTED) == SdBootStatus::UNAVAILABLE &&
              sd_boot_status(SdState::SD_ERROR) == SdBootStatus::UNAVAILABLE,
              "Missing or failed SD probes must be shown as unavailable");

enum class SdCardType : uint8_t {
    NONE,
    MMC,
    SDSC,
    SDHC,
    UNKNOWN
};

enum class SdError : uint8_t {
    NONE,
    EXPANDER_UNAVAILABLE,
    CHIP_SELECT_FAILED,
    SPI_DRIVER_FAILED,
    CARD_NOT_RESPONDING,
    FILESYSTEM_MOUNT_FAILED,
    ROOT_READ_FAILED,
    UNMOUNT_FAILED,
    IO_FAILED
};

enum class SdFileError : uint8_t {
    NONE,
    NOT_MOUNTED,
    INVALID_PATH,
    NOT_FOUND,
    ALREADY_EXISTS,
    NOT_DIRECTORY,
    IS_DIRECTORY,
    RESOURCE_LIMIT,
    NO_SPACE,
    READ_FAILED,
    WRITE_FAILED,
    CLOSE_FAILED,
    LIST_FAILED,
    CREATE_DIRECTORY_FAILED,
    REMOVE_FAILED,
    RENAME_FAILED,
    MAINTENANCE_LOCKED,
    CLOSING
};

struct SdFileResult {
    SdFileError error = SdFileError::NONE;
    int system_error = 0;
    bool ok() const { return error == SdFileError::NONE; }
};

using SdStreamCallback = bool (*)(void *context, const uint8_t *data, size_t length);
using SdStreamStartCallback = bool (*)(void *context, uint64_t file_size_bytes);

const char *sd_file_error_name(SdFileError error);

struct SdFileInfo {
    String name;
    bool is_directory = false;
    uint64_t size_bytes = 0;
};

struct SdChipSelectDiagnostics {
    uint32_t calls = 0;
    uint32_t mutex_acquired = 0;
    uint32_t mutex_not_acquired = 0;
    uint32_t failures = 0;
    uint32_t last_started_us = 0;
    uint32_t last_finished_us = 0;
    uint32_t last_duration_us = 0;
    uint32_t max_duration_us = 0;
    uint64_t total_duration_us = 0;
    int last_result = 0;
    bool last_mutex_acquired = false;
    TaskHandle_t task = nullptr;
    char task_name[configMAX_TASK_NAME_LEN] = {};
};

constexpr SdState sd_state_after_mount_failure(SdCardType card_type)
{
    // CARD_UNKNOWN means the SD driver could not get a valid response from a
    // card. A recognized card with a failed FAT mount is a different failure.
    return card_type == SdCardType::UNKNOWN ? SdState::SD_NOT_PRESENT : SdState::SD_ERROR;
}

static_assert(sd_state_after_mount_failure(SdCardType::UNKNOWN) == SdState::SD_NOT_PRESENT,
              "A non-responding SD card must be reported as not detected");
static_assert(sd_state_after_mount_failure(SdCardType::SDHC) == SdState::SD_ERROR &&
              sd_state_after_mount_failure(SdCardType::SDSC) == SdState::SD_ERROR &&
              sd_state_after_mount_failure(SdCardType::MMC) == SdState::SD_ERROR,
              "A recognized card with a failed filesystem mount must report an error");

class SDManager {
public:
    // Reuses the CH422G instance already initialized by Board::begin().
    bool begin(std::shared_ptr<esp_panel::drivers::IO_Expander> expander);
    bool mount();
    // Releases the card and the bus and mounts again with the expander given to begin().
    bool remount();
    // Recuperación automática (etapa 1b del plan): si la tarjeta quedó en error (p. ej. el selector de CS
    // por I2C falló una vez al arrancar), vuelve a montarla sin reiniciar. Con pausa entre intentos:
    // 5 s los primeros 6, luego 30 s. Llamar desde loop() cuando no haya diagnóstico ni OTA en curso.
    bool needsRecovery() const;
    bool recoverIfFailed();
    // Detección de tarjeta retirada o sin respuesta: llamar desde loop() cada ~3 s (solo con la tarjeta lista y sin
    // diagnóstico ni OTA). Si la tarjeta no contesta dos veces seguidas pasa a SD_NOT_PRESENT ("Sin microSD"); la
    // recuperación automática vuelve a montarla cuando se reinserta. No escribe ni lee datos.
    void probeCard();
    // true si el último sondeo falló una vez: conviene repetirlo pronto para confirmar (se necesitan 2 seguidos).
    bool probeSuspect() const { return probe_failures_ > 0; }
    bool unmount();

    // Board PRE/POST_BOARD_DEL hooks. The owner remains retained until Board
    // confirms that its controller del() succeeded.
    bool shutdownForBoardDelete();
    bool completeBoardDelete();

    SdState state() const;
    SdError error() const;
    bool isReady() const;
    SdCardType cardType() const;
    const char *cardTypeName() const;
    const char *errorName() const;
    uint64_t cardCapacityBytes() const;
    uint32_t cardSectorCount() const;
    uint32_t cardSectorSizeBytes() const;
    uint8_t filesystemTypeCode() const;
    size_t rootEntryCount() const;
    bool filesystemStatsAvailable() const;
    uint64_t totalBytes() const;
    uint64_t usedBytes() const;
    uint64_t freeBytes() const;

    // File paths are relative to /sdcard and may not contain traversal or
    // transaction-reserved .tmp/.bak suffixes.
    SdFileResult fileExists(const char *path, bool &exists);
    SdFileResult fileSize(const char *path, uint64_t &size_bytes);
    SdFileResult readFile(const char *path, std::vector<uint8_t> &contents);
    // Reads a file with a fixed-size buffer and forwards chunks to the callback.
    SdFileResult streamFile(const char *path, SdStreamStartCallback on_start,
                            SdStreamCallback on_chunk, void *context, bool headers_only,
                            uint64_t &file_size_bytes, uint64_t &bytes_streamed,
                            SdChipSelectDiagnostics *chip_select_diagnostics = nullptr);
    SdFileResult listDirectory(const char *path, std::vector<SdFileInfo> &entries);
    SdFileResult createDirectory(const char *path);
    SdFileResult writeFile(const char *path, const uint8_t *data, size_t length,
                           bool replace = true);
    SdFileResult writeFile(const char *path, const String &contents,
                           bool replace = true);
    // Agrega bytes al final de un archivo (lo crea si no existe; la carpeta debe existir). Para historiales
    // que solo crecen (historial/AAAA-MM.ndjson). Una línea por llamada: un corte deja a lo sumo una línea parcial.
    SdFileResult appendFile(const char *path, const uint8_t *data, size_t length);
    // Lee hasta `capacity` bytes del FINAL del archivo (para leer lo último sin recorrerlo entero).
    SdFileResult readFileTail(const char *path, uint8_t *buffer, size_t capacity, size_t &read_length,
                              uint64_t &file_size);
    // O_EXCL creation only; never recovers/replaces/removes. Partial files remain on error.
    SdFileResult createFileExclusive(const char *path, const uint8_t *data, size_t length);
    // Exclusive diagnostic lease: other tasks receive CLOSING until released.
    bool beginDiagnosticExclusive(uint32_t timeout_ms = 10000);
    bool endDiagnosticExclusive();
    SdFileResult beginExclusiveStreamWrite(const char *path);
    SdFileResult writeExclusiveStreamChunk(const uint8_t *data, size_t length,
                                            size_t &bytes_written);
    SdFileResult finishExclusiveStreamWrite();
    SdFileResult removeFile(const char *path);

private:
    class OperationGuard {
    public:
        explicit OperationGuard(SDManager &manager): manager_(manager), admitted_(manager_.enterOperation()) {}
        ~OperationGuard() { if (admitted_) manager_.leaveOperation(); }
        explicit operator bool() const { return admitted_; }
    private:
        SDManager &manager_;
        bool admitted_;
    };

    bool enterOperation();
    void leaveOperation();
    bool closeAdmissionAndDrain(uint32_t timeout_ms = 10000);
    void reopenAdmission();
    bool mountImpl();
    bool unmountImpl();
    bool listRoot();
    bool releaseBus();
    static bool setExternalSdCsCallback(void *context, bool selected);
    bool setExternalSdCs(bool selected);
    void beginChipSelectTrace();
    SdChipSelectDiagnostics endChipSelectTrace();
    bool initializeBus();
    SdFileResult validateAndBuildPath(const char *path, String &full_path) const;
    SdFileResult recoverWrite(const String &full_path);
    SdFileResult directoryIoError(SdFileError fallback, int system_error);

    SdState state_ = SdState::SD_NOT_PRESENT;
    SdError error_ = SdError::NONE;
    uint32_t last_recovery_ms_ = 0;
    uint8_t recovery_attempts_ = 0;
    uint8_t probe_failures_ = 0;
    SdCardType card_type_ = SdCardType::NONE;
    std::shared_ptr<esp_panel::drivers::IO_Expander> expander_owner_;
    esp_expander::Base *expander_ = nullptr;
    // High bit closes admission; remaining bits count all admitted operations.
    static constexpr uint32_t OPERATION_CLOSING_BIT = UINT32_C(1) << 31;
    static constexpr uint32_t OPERATION_COUNT_MASK = ~OPERATION_CLOSING_BIT;
    std::atomic<uint32_t> operation_gate_{0};
    std::atomic_flag close_owner_ = ATOMIC_FLAG_INIT;
    std::atomic_flag io_owner_ = ATOMIC_FLAG_INIT;
    std::atomic<TaskHandle_t> diagnostic_owner_{nullptr};
    int exclusive_write_descriptor_ = -1;
    bool board_shutdown_complete_ = false;
    uint8_t drive_ = 0xFF;
    bool spi_started_ = false;
    bool mounted_ = false;
    uint64_t card_capacity_bytes_ = 0;
    uint32_t card_sector_count_ = 0;
    uint32_t card_sector_size_bytes_ = 0;
    uint8_t filesystem_type_code_ = 0;
    uint64_t total_bytes_ = 0;
    uint64_t used_bytes_ = 0;
    uint64_t free_bytes_ = 0;
    bool filesystem_stats_available_ = false;
    size_t root_entry_count_ = 0;
    bool chip_select_trace_active_ = false;
    SdChipSelectDiagnostics chip_select_trace_{};
};

extern SDManager sd_manager;
