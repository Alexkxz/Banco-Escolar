#pragma once

#include <stdint.h>
#include <time.h>

enum class TimeSyncState : uint8_t {
    TIME_UNSYNCED,
    TIME_SYNCING,
    TIME_SYNCED,
    TIME_ERROR
};

enum class TimeSource : uint8_t { NONE, INTERNET, MANUAL };

class TimeManager {
public:
    static constexpr uint8_t ZONE_COUNT = 4;  // UTC-8, UTC-7, UTC-6 (por defecto), UTC-5

    void begin();
    void update(bool wifi_connected);
    TimeSyncState state() const;
    bool isSynchronized() const;
    bool getLocalTime(struct tm &local_time) const;

    // Ajustes del maestro. Se guardan en NVS (espacio "banco_time") y se leen en begin().
    uint8_t zoneIndex() const { return zone_index_; }
    bool setZone(uint8_t index);
    bool use24Hour() const { return use_24_hour_; }
    void setUse24Hour(bool value);
    // Hora local escrita a mano. Falla si la fecha no existe. Si hay Wi-Fi, internet la vuelve a corregir.
    bool setManual(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute);
    // Pide una sincronizacion por internet; false si no hay Wi-Fi.
    bool requestSync(bool wifi_connected);
    TimeSource source() const { return source_; }
    time_t lastSyncEpoch() const { return last_sync_epoch_; }

private:
    void startSynchronization(uint32_t now);
    void logSynchronizedTime(time_t epoch) const;

    TimeSyncState state_ = TimeSyncState::TIME_UNSYNCED;
    uint8_t zone_index_ = 2;
    bool use_24_hour_ = true;
    TimeSource source_ = TimeSource::NONE;
    time_t last_sync_epoch_ = 0;
    bool previous_wifi_connected_ = false;
    uint32_t sync_started_at_ = 0;
    uint32_t next_sync_check_at_ = 0;
    uint32_t next_retry_at_ = 0;
};

extern TimeManager time_manager;
