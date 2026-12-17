#include "time_manager.h"

#include <Arduino.h>
#include <Preferences.h>
#include <cstdlib>
#include <sys/time.h>

namespace {
// Zona geográfica de referencia del proyecto: America/Mexico_City.
// configTzTime() pasa esta cadena a setenv("TZ", ...) y tzset(); el
// framework/libc instalado interpreta reglas TZ POSIX y no carga una base
// IANA/tzdata. La regla POSIX actual para Ciudad de México es CST6.
// Si cambia la legislación, actualizar únicamente TIME_ZONE_POSIX.
constexpr char TIME_ZONE_IANA[] = "America/Mexico_City";
// Zonas que ofrece la pantalla "Hora y fecha", en el mismo orden. Sin horario de verano.
constexpr const char *const ZONE_POSIX[TimeManager::ZONE_COUNT] = {"PST8", "MST7", "CST6", "EST5"};
constexpr char PREFS_NAMESPACE[] = "banco_time";
constexpr char NTP_SERVER_PRIMARY[] = "pool.ntp.org";
constexpr char NTP_SERVER_SECONDARY[] = "time.nist.gov";
constexpr time_t MIN_VALID_EPOCH = 1735689600LL; // 2025-01-01 00:00:00 UTC
constexpr uint32_t SYNC_CHECK_INTERVAL_MS = 1000;
constexpr uint32_t SYNC_TIMEOUT_MS = 60000;
constexpr uint32_t SYNC_RETRY_INTERVAL_MS = 60000;
}

TimeManager time_manager;

void TimeManager::begin()
{
    Preferences prefs;
    if (prefs.begin(PREFS_NAMESPACE, true)) {
        const uint8_t zone = prefs.getUChar("zone", 2);
        zone_index_ = zone < ZONE_COUNT ? zone : 2;
        use_24_hour_ = prefs.getBool("h24", true);
        prefs.end();
    }
    setenv("TZ", ZONE_POSIX[zone_index_], 1);
    tzset();
    (void)TIME_ZONE_IANA;
    state_ = TimeSyncState::TIME_UNSYNCED;
    previous_wifi_connected_ = false;
    Serial.println("[Time] Esperando Wi-Fi");
}

void TimeManager::startSynchronization(uint32_t now)
{
    configTzTime(ZONE_POSIX[zone_index_], NTP_SERVER_PRIMARY, NTP_SERVER_SECONDARY);
    state_ = TimeSyncState::TIME_SYNCING;
    sync_started_at_ = now;
    next_sync_check_at_ = now;
    Serial.println("[Time] Sincronizando NTP");
}

void TimeManager::logSynchronizedTime(time_t epoch) const
{
    struct tm local_time = {};
    if (localtime_r(&epoch, &local_time) == nullptr) return;

    int hour_12 = local_time.tm_hour % 12;
    if (hour_12 == 0) hour_12 = 12;
    const char *period = local_time.tm_hour < 12 ? "a.m." : "p.m.";
    Serial.printf("[Time] Hora sincronizada\n");
    Serial.printf("[Time] Fecha/hora: %02d/%02d/%04d %d:%02d:%02d %s\n",
                  local_time.tm_mday, local_time.tm_mon + 1, local_time.tm_year + 1900,
                  hour_12, local_time.tm_min, local_time.tm_sec, period);
}

void TimeManager::update(bool wifi_connected)
{
    const uint32_t now = millis();
    if (!wifi_connected) {
        previous_wifi_connected_ = false;
        return;
    }

    if (!previous_wifi_connected_) {
        previous_wifi_connected_ = true;
        startSynchronization(now);
    }

    if (state_ == TimeSyncState::TIME_SYNCED || state_ == TimeSyncState::TIME_UNSYNCED) return;
    if (state_ == TimeSyncState::TIME_ERROR) {
        if (static_cast<int32_t>(now - next_retry_at_) >= 0) startSynchronization(now);
        return;
    }

    if (static_cast<int32_t>(now - next_sync_check_at_) < 0) return;
    next_sync_check_at_ = now + SYNC_CHECK_INTERVAL_MS;

    time_t epoch = 0;
    time(&epoch);
    if (epoch >= MIN_VALID_EPOCH) {
        state_ = TimeSyncState::TIME_SYNCED;
        source_ = TimeSource::INTERNET;
        last_sync_epoch_ = epoch;
        logSynchronizedTime(epoch);
    } else if (now - sync_started_at_ >= SYNC_TIMEOUT_MS) {
        state_ = TimeSyncState::TIME_ERROR;
        next_retry_at_ = now + SYNC_RETRY_INTERVAL_MS;
        Serial.println("[Time] Error de sincronizacion NTP; reintentando en 60 s");
    }
}

TimeSyncState TimeManager::state() const
{
    return state_;
}

bool TimeManager::isSynchronized() const
{
    return state_ == TimeSyncState::TIME_SYNCED;
}

bool TimeManager::getLocalTime(struct tm &local_time) const
{
    time_t epoch = 0;
    time(&epoch);
    if (epoch < MIN_VALID_EPOCH) return false;
    return localtime_r(&epoch, &local_time) != nullptr;
}

bool TimeManager::setZone(uint8_t index)
{
    if (index >= ZONE_COUNT) return false;
    zone_index_ = index;
    setenv("TZ", ZONE_POSIX[index], 1);
    tzset();
    Preferences prefs;
    if (prefs.begin(PREFS_NAMESPACE, false)) {
        prefs.putUChar("zone", index);
        prefs.end();
    }
    return true;
}

void TimeManager::setUse24Hour(bool value)
{
    use_24_hour_ = value;
    Preferences prefs;
    if (prefs.begin(PREFS_NAMESPACE, false)) {
        prefs.putBool("h24", value);
        prefs.end();
    }
}

bool TimeManager::setManual(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute)
{
    if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59) return false;
    struct tm local = {};
    local.tm_year = static_cast<int>(year) - 1900;
    local.tm_mon = month - 1;
    local.tm_mday = day;
    local.tm_hour = hour;
    local.tm_min = minute;
    local.tm_isdst = 0;
    const time_t epoch = mktime(&local);
    if (epoch < MIN_VALID_EPOCH || local.tm_mday != day) return false;  // dia que no existe, por ejemplo 31 de febrero
    struct timeval value = {epoch, 0};
    if (settimeofday(&value, nullptr) != 0) return false;
    state_ = TimeSyncState::TIME_SYNCED;
    source_ = TimeSource::MANUAL;
    last_sync_epoch_ = epoch;
    Serial.println("[Time] Hora ajustada a mano");
    return true;
}

bool TimeManager::requestSync(bool wifi_connected)
{
    if (!wifi_connected) return false;
    startSynchronization(millis());
    return true;
}
