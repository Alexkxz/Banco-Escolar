#include "wifi_manager.h"

#include <WiFi.h>
#include <algorithm>
#include <atomic>
#include <cstring>

#include "wifi_credentials.h"
#include "storage/ota_maintenance_gate.h"

namespace {
constexpr uint32_t WIFI_RECONNECT_INTERVAL_MS = 5000;
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 12000;
constexpr char WIFI_PREFERENCES_NAMESPACE[] = "banco_wifi";
constexpr char WIFI_SSID_KEY[] = "ssid";
constexpr char WIFI_PASSWORD_KEY[] = "password";
constexpr char WIFI_COUNT_KEY[] = "count";
constexpr size_t WIFI_MAX_NETWORKS = 8;

// Último motivo de desconexión relevante, escrito por la tarea de eventos del Wi-Fi.
// 0 = ninguno. Solo se guardan los motivos que sirven para distinguir contraseña/señal.
std::atomic<uint8_t> g_disconnect_reason{0};

bool isPasswordReason(uint8_t r)
{
    return r == WIFI_REASON_AUTH_FAIL || r == WIFI_REASON_HANDSHAKE_TIMEOUT ||
           r == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || r == WIFI_REASON_MIC_FAILURE ||
           r == WIFI_REASON_AUTH_EXPIRE;
}

bool isSignalReason(uint8_t r)
{
    return r == WIFI_REASON_NO_AP_FOUND || r == WIFI_REASON_BEACON_TIMEOUT;
}

void onWifiEvent(arduino_event_id_t event, arduino_event_info_t info)
{
    if (event != ARDUINO_EVENT_WIFI_STA_DISCONNECTED) return;
    const uint8_t reason = info.wifi_sta_disconnected.reason;
    // Diagnóstico: motivo numérico de cada desconexión (200 = beacons perdidos, 201 = red no encontrada,
    // 202 = autenticación, 8 = desconexión pedida por el propio firmware).
    Serial.printf("[WiFi] Desconexion: motivo=%u rssi=%d\n", static_cast<unsigned>(reason),
                  static_cast<int>(info.wifi_sta_disconnected.rssi));
    if (isPasswordReason(reason) || isSignalReason(reason)) g_disconnect_reason.store(reason);
}

WiFiFailure classifyFailure()
{
    const uint8_t reason = g_disconnect_reason.load();
    if (isPasswordReason(reason)) return WiFiFailure::WRONG_PASSWORD;
    if (isSignalReason(reason)) return WiFiFailure::NO_SIGNAL;
    return WiFiFailure::OTHER;
}

class SemaphoreGuard {
public:
    explicit SemaphoreGuard(SemaphoreHandle_t semaphore) : semaphore_(semaphore)
    {
        if (semaphore_) xSemaphoreTake(semaphore_, portMAX_DELAY);
    }
    ~SemaphoreGuard()
    {
        if (semaphore_) xSemaphoreGive(semaphore_);
    }
private:
    SemaphoreHandle_t semaphore_;
};
}

WiFiManager wifi_manager;

void WiFiManager::begin()
{
    if (mutex_ == nullptr) mutex_ = xSemaphoreCreateMutex();
    SemaphoreGuard guard(mutex_);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    WiFi.onEvent(onWifiEvent, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.disconnect(false, false);
    preferences_ready_ = preferences_.begin(WIFI_PREFERENCES_NAMESPACE, false);
    loadCredentialsUnlocked();
    state_ = WiFiState::DISCONNECTED;
    next_attempt_at_ = 0;
}

void WiFiManager::setState(WiFiState state)
{
    if (state_ == state) return;
    state_ = state;
    if (state_ == WiFiState::CONNECTING) {
        Serial.printf("[WiFi] Conectando a: %s\n", ssid_);
    } else if (state_ == WiFiState::CONNECTED) {
        Serial.println("[WiFi] Conectado");
        Serial.printf("[WiFi] IP: %s\n", ip_);
        Serial.printf("[WiFi] RSSI: %d dBm\n", static_cast<int>(rssi_));
    } else if (state_ == WiFiState::DISCONNECTED) {
        Serial.println("[WiFi] Sin conexion");
    } else if (state_ == WiFiState::ERROR) {
        Serial.println("[WiFi] Error de conexion");
    }
}

bool WiFiManager::hasSavedCredentials() const
{
    SemaphoreGuard guard(mutex_);
    return saved_credentials_valid_;
}

bool WiFiManager::hasSavedNetwork(const String &ssid) const
{
    SemaphoreGuard guard(mutex_);
    return std::any_of(saved_networks_.begin(), saved_networks_.end(), [&ssid](const SavedNetwork &n) { return n.ssid == ssid; });
}

bool WiFiManager::getSavedPassword(const String &ssid, String &password) const
{
    SemaphoreGuard guard(mutex_);
    for (const auto &network : saved_networks_) if (network.ssid == ssid) { password = network.password; return true; }
    password = ""; return false;
}

std::vector<String> WiFiManager::savedNetworks() const
{
    SemaphoreGuard guard(mutex_);
    std::vector<String> result; for (const auto &network : saved_networks_) result.push_back(network.ssid); return result;
}

bool WiFiManager::forgetNetwork(const String &ssid)
{
    if (ota_maintenance_active.load()) return false;
    SemaphoreGuard guard(mutex_);
    auto it = std::find_if(saved_networks_.begin(), saved_networks_.end(), [&ssid](const SavedNetwork &n) { return n.ssid == ssid; });
    if (it == saved_networks_.end() || !preferences_ready_ || profiles_locked_) return false;
    const auto old = saved_networks_; saved_networks_.erase(it);
    // Rewrite compactly; count is committed last so interrupted writes retain the old visible set.
    for (size_t i = 0; i < saved_networks_.size(); ++i) {
        const String prefix = "n" + String(i) + "_";
        if (preferences_.putString((prefix + "s").c_str(), saved_networks_[i].ssid) != saved_networks_[i].ssid.length() ||
            preferences_.putString((prefix + "p").c_str(), saved_networks_[i].password) != saved_networks_[i].password.length()) { saved_networks_ = old; return false; }
    }
    if (preferences_.putUChar(WIFI_COUNT_KEY, saved_networks_.size()) != 1) { saved_networks_ = old; return false; }
    for (size_t i = saved_networks_.size(); i < old.size(); ++i) { String prefix = "n" + String(i) + "_"; preferences_.remove((prefix + "s").c_str()); preferences_.remove((prefix + "p").c_str()); }
    saved_credentials_valid_ = !saved_networks_.empty();
    if (rejected_ssid_ == ssid) rejected_ssid_ = "";
    if (active_ssid_ == ssid) {
        active_ssid_ = ""; active_password_ = ""; fallback_suppressed_ = true;
        WiFi.disconnect(false, false); ssid_[0] = '\0'; ip_[0] = '\0'; rssi_ = 0;
        next_attempt_at_ = UINT32_MAX; setState(WiFiState::DISCONNECTED);
    }
    return true;
}

bool WiFiManager::loadCredentials()
{
    SemaphoreGuard guard(mutex_);
    return loadCredentialsUnlocked();
}

bool WiFiManager::loadCredentialsUnlocked()
{
    if (!preferences_ready_) {
        preferences_ready_ = preferences_.begin(WIFI_PREFERENCES_NAMESPACE, false);
    }

    saved_credentials_valid_ = false;
    saved_networks_.clear();
    saved_ssid_ = "";
    saved_password_ = "";

    if (preferences_ready_ && preferences_.isKey(WIFI_COUNT_KEY)) {
        const uint8_t count = preferences_.getUChar(WIFI_COUNT_KEY, 0);
        const uint8_t readable = count <= WIFI_MAX_NETWORKS ? count : static_cast<uint8_t>(WIFI_MAX_NETWORKS);
        // Una entrada inválida o repetida se omite; las demás se conservan.
        for (uint8_t i = 0; i < readable; ++i) {
            const String prefix = "n" + String(i) + "_";
            const String ssid = preferences_.getString((prefix + "s").c_str(), "");
            const String password = preferences_.getString((prefix + "p").c_str(), "");
            const bool duplicate = std::any_of(saved_networks_.begin(), saved_networks_.end(), [&ssid](const SavedNetwork &n) { return n.ssid == ssid; });
            if (!ssid.length() || ssid.length() > 32 || password.length() > 63 || duplicate) {
                Serial.printf("[WiFi] Perfil guardado %u invalido: se omite\n", static_cast<unsigned>(i));
                continue;
            }
            saved_networks_.push_back({ssid, password});
        }
        profiles_locked_ = false;
        if (!saved_networks_.empty() && (saved_networks_.size() != count)) {
            // Los índices RAM deben coincidir con las ranuras de NVS: se reescribe la lista compacta.
            // El conteo se escribe al final; si algo falla, se bloquean altas/bajas para no desalinear.
            bool ok = true;
            for (size_t i = 0; i < saved_networks_.size() && ok; ++i) {
                const String prefix = "n" + String(i) + "_";
                ok = preferences_.putString((prefix + "s").c_str(), saved_networks_[i].ssid) == saved_networks_[i].ssid.length() &&
                     preferences_.putString((prefix + "p").c_str(), saved_networks_[i].password) == saved_networks_[i].password.length();
            }
            ok = ok && preferences_.putUChar(WIFI_COUNT_KEY, saved_networks_.size()) == 1;
            if (ok) {
                for (size_t i = saved_networks_.size(); i < readable; ++i) {
                    const String prefix = "n" + String(i) + "_";
                    preferences_.remove((prefix + "s").c_str());
                    preferences_.remove((prefix + "p").c_str());
                }
            } else {
                profiles_locked_ = true;
                Serial.println("[WiFi] No se pudo compactar la lista de perfiles; edicion bloqueada");
            }
        }
        if (!saved_networks_.empty()) {
            saved_credentials_valid_ = true; saved_ssid_ = saved_networks_[0].ssid; saved_password_ = saved_networks_[0].password;
            active_ssid_ = saved_ssid_; active_password_ = saved_password_;
            strncpy(ssid_, active_ssid_.c_str(), sizeof(ssid_) - 1); ssid_[sizeof(ssid_) - 1] = '\0'; return true;
        }
    }
    // One-time migration: write and verify the new profile before removing legacy keys.
    if (preferences_ready_ && preferences_.isKey(WIFI_SSID_KEY)) {
        const String stored_ssid = preferences_.getString(WIFI_SSID_KEY, "");
        const String stored_password = preferences_.getString(WIFI_PASSWORD_KEY, "");
        if (stored_ssid.length() > 0 && stored_ssid.length() <= 32 && stored_password.length() <= 63) {
            saved_ssid_ = stored_ssid;
            saved_password_ = stored_password;
            saved_networks_.push_back({saved_ssid_, saved_password_});
            preferences_.putString("n0_s", saved_ssid_); preferences_.putString("n0_p", saved_password_);
            if (preferences_.getString("n0_s", "") == saved_ssid_ && preferences_.getString("n0_p", "") == saved_password_ && preferences_.putUChar(WIFI_COUNT_KEY, 1) == 1) {
                preferences_.remove(WIFI_SSID_KEY); preferences_.remove(WIFI_PASSWORD_KEY);
            }
            saved_credentials_valid_ = true;
            active_ssid_ = saved_ssid_;
            active_password_ = saved_password_;
            strncpy(ssid_, active_ssid_.c_str(), sizeof(ssid_) - 1);
            ssid_[sizeof(ssid_) - 1] = '\0';
            return true;
        }
    }

    if (!fallback_suppressed_ && WIFI_SSID[0] != '\0') {
        active_ssid_ = WIFI_SSID;
        active_password_ = WIFI_PASSWORD;
        strncpy(ssid_, active_ssid_.c_str(), sizeof(ssid_) - 1);
        ssid_[sizeof(ssid_) - 1] = '\0';
        return true;
    }

    active_ssid_ = "";
    active_password_ = "";
    ssid_[0] = '\0';
    return false;
}

bool WiFiManager::saveCredentials(const String &ssid, const String &password)
{
    SemaphoreGuard guard(mutex_);
    return saveCredentialsUnlocked(ssid, password);
}

bool WiFiManager::saveCredentialsUnlocked(const String &ssid, const String &password)
{
    if (ota_maintenance_active.load()) return false;
    if (ssid.length() == 0 || ssid.length() > 32 || password.length() > 63) return false;
    if (!preferences_ready_) {
        preferences_ready_ = preferences_.begin(WIFI_PREFERENCES_NAMESPACE, false);
    }
    if (!preferences_ready_ || profiles_locked_) return false;

    auto found = std::find_if(saved_networks_.begin(), saved_networks_.end(), [&ssid](const SavedNetwork &n) { return n.ssid == ssid; });
    if (found == saved_networks_.end() && saved_networks_.size() >= WIFI_MAX_NETWORKS) return false;
    const auto old = saved_networks_;
    const size_t i = found == saved_networks_.end() ? saved_networks_.size() : static_cast<size_t>(found - saved_networks_.begin());
    if (found == saved_networks_.end()) saved_networks_.push_back({ssid, password}); else found->password = password;
    const String prefix = "n" + String(i) + "_";
    const size_t a = preferences_.putString((prefix + "s").c_str(), ssid), b = preferences_.putString((prefix + "p").c_str(), password);
    const bool values_ok = a == ssid.length() && b == password.length() &&
        preferences_.getString((prefix + "s").c_str(), "") == ssid &&
        preferences_.getString((prefix + "p").c_str(), "") == password;
    const bool count_ok = values_ok && preferences_.putUChar(WIFI_COUNT_KEY, saved_networks_.size()) == 1;
    if (!count_ok) {
        if (i < old.size()) {
            preferences_.putString((prefix + "s").c_str(), old[i].ssid);
            preferences_.putString((prefix + "p").c_str(), old[i].password);
        } else {
            preferences_.remove((prefix + "s").c_str());
            preferences_.remove((prefix + "p").c_str());
        }
        saved_networks_ = old;
        return false;
    }
    saved_ssid_ = ssid; saved_password_ = password;
    saved_credentials_valid_ = true;
    return true;
}

void WiFiManager::clearCredentials()
{
    if (ota_maintenance_active.load()) return;
    SemaphoreGuard guard(mutex_);
    if (!preferences_ready_) {
        preferences_ready_ = preferences_.begin(WIFI_PREFERENCES_NAMESPACE, false);
    }
    if (preferences_ready_) {
        preferences_.clear();
    }
    saved_credentials_valid_ = false;
    profiles_locked_ = false;
    rejected_ssid_ = "";
    saved_ssid_ = "";
    saved_password_ = "";
    saved_networks_.clear();
    active_ssid_ = "";
    active_password_ = "";
    fallback_suppressed_ = true;
    pending_ssid_ = "";
    pending_password_ = "";
    manual_attempt_pending_ = false;
    manual_result_ = WiFiManualResult::CANCELED;
    WiFi.disconnect(false, false);
    ssid_[0] = '\0';
    ip_[0] = '\0';
    rssi_ = 0;
    next_attempt_at_ = UINT32_MAX;
    setState(WiFiState::DISCONNECTED);
}

bool WiFiManager::startScan()
{
    if (ota_maintenance_active.load()) return false;
    SemaphoreGuard guard(mutex_);
    if (scan_in_progress_ || manual_attempt_pending_) return false;
    if (state_ == WiFiState::CONNECTING) {
        WiFi.disconnect(false, false);
        setState(WiFiState::DISCONNECTED);
        next_attempt_at_ = millis() + WIFI_RECONNECT_INTERVAL_MS;
    }
    WiFi.scanDelete();
    scan_results_.clear();
    scan_completed_ = false;
    scan_failed_ = false;
    scan_in_progress_ = true;
    Serial.println("[WiFi] Escaneando redes");
    const int16_t scan_status = WiFi.scanNetworks(true, true);
    if (scan_status == WIFI_SCAN_FAILED) {
        scan_in_progress_ = false;
        scan_completed_ = true;
        scan_failed_ = true;
        ++scan_revision_;
        Serial.println("[WiFi] Error de escaneo");
        return false;
    }
    return true;
}

void WiFiManager::finishScan(int16_t result_count)
{
    scan_results_.clear();
    if (result_count < 0) {
        scan_failed_ = true;
    } else {
        for (int16_t i = 0; i < result_count; ++i) {
            const String found_ssid = WiFi.SSID(static_cast<uint8_t>(i));
            if (found_ssid.length() == 0) continue;

            WifiNetworkInfo found;
            found.ssid = found_ssid;
            found.rssi = WiFi.RSSI(static_cast<uint8_t>(i));
            found.secured = WiFi.encryptionType(static_cast<uint8_t>(i)) != WIFI_AUTH_OPEN;
            found.channel = WiFi.channel(static_cast<uint8_t>(i));

            auto duplicate = std::find_if(scan_results_.begin(), scan_results_.end(),
                [&found](const WifiNetworkInfo &item) { return item.ssid == found.ssid; });
            if (duplicate == scan_results_.end()) scan_results_.push_back(found);
            else if (found.rssi > duplicate->rssi) *duplicate = found;
        }
        std::sort(scan_results_.begin(), scan_results_.end(),
            [](const WifiNetworkInfo &left, const WifiNetworkInfo &right) { return left.rssi > right.rssi; });
    }

    scan_in_progress_ = false;
    scan_completed_ = true;
    ++scan_revision_;
    if (scan_failed_) Serial.println("[WiFi] Error de escaneo");
    else Serial.printf("[WiFi] Escaneo terminado: %u redes\n", static_cast<unsigned>(scan_results_.size()));
    WiFi.scanDelete();
}

bool WiFiManager::isScanInProgress() const { SemaphoreGuard guard(mutex_); return scan_in_progress_; }
bool WiFiManager::hasScanCompleted() const { SemaphoreGuard guard(mutex_); return scan_completed_; }
bool WiFiManager::scanFailed() const { SemaphoreGuard guard(mutex_); return scan_failed_; }
size_t WiFiManager::getScanResultCount() const { SemaphoreGuard guard(mutex_); return scan_results_.size(); }
WifiNetworkInfo WiFiManager::getScanResult(size_t index) const
{
    SemaphoreGuard guard(mutex_);
    return index < scan_results_.size() ? scan_results_[index] : WifiNetworkInfo{};
}
uint32_t WiFiManager::scanRevision() const { SemaphoreGuard guard(mutex_); return scan_revision_; }

bool WiFiManager::connectToNetwork(const String &ssid, const String &password)
{
    if (ota_maintenance_active.load()) return false;
    SemaphoreGuard guard(mutex_);
    if (ssid.length() == 0 || ssid.length() > 32 || password.length() > 63) return false;
    if (scan_in_progress_) {
        WiFi.scanDelete();
        scan_in_progress_ = false;
        scan_completed_ = false;
    }
    pending_ssid_ = ssid;
    pending_password_ = password;
    manual_attempt_pending_ = true;
    manual_result_ = WiFiManualResult::CONNECTING;
    startManualAttempt(millis());
    return true;
}

void WiFiManager::startManualAttempt(uint32_t now)
{
    if (pending_ssid_.length() == 0) return;
    WiFi.disconnect(false, false);
    strncpy(ssid_, pending_ssid_.c_str(), sizeof(ssid_) - 1);
    ssid_[sizeof(ssid_) - 1] = '\0';
    ip_[0] = '\0';
    rssi_ = 0;
    attempt_started_at_ = now;
    last_failure_ = WiFiFailure::NONE;
    if (rejected_ssid_ == pending_ssid_) rejected_ssid_ = "";
    g_disconnect_reason.store(0);
    next_attempt_at_ = UINT32_MAX;
    setState(WiFiState::CONNECTING);
    WiFi.begin(pending_ssid_.c_str(), pending_password_.c_str());
}

bool WiFiManager::retryPendingConnection()
{
    SemaphoreGuard guard(mutex_);
    if (pending_ssid_.length() == 0 || manual_attempt_pending_) return false;
    manual_attempt_pending_ = true;
    manual_result_ = WiFiManualResult::CONNECTING;
    startManualAttempt(millis());
    return true;
}

void WiFiManager::cancelPendingConnection()
{
    SemaphoreGuard guard(mutex_);
    if (manual_attempt_pending_ || pending_ssid_.length() > 0) {
        WiFi.disconnect(false, false);
        manual_attempt_pending_ = false;
        pending_ssid_ = "";
        pending_password_ = "";
        manual_result_ = WiFiManualResult::CANCELED;
        ip_[0] = '\0';
        rssi_ = 0;
        ssid_[0] = '\0';
        next_attempt_at_ = active_ssid_.length() == 0 ? UINT32_MAX : millis() + WIFI_RECONNECT_INTERVAL_MS;
        setState(WiFiState::DISCONNECTED);
    }
}

WiFiManualResult WiFiManager::manualConnectionResult() const { SemaphoreGuard guard(mutex_); return manual_result_; }
WiFiFailure WiFiManager::lastFailure() const { SemaphoreGuard guard(mutex_); return last_failure_; }
bool WiFiManager::passwordRejected() const { SemaphoreGuard guard(mutex_); return !rejected_ssid_.isEmpty(); }
String WiFiManager::rejectedSsid() const { SemaphoreGuard guard(mutex_); return rejected_ssid_; }

void WiFiManager::startAutomaticAttempt(uint32_t now)
{
    if (active_ssid_.length() == 0 || scan_in_progress_) return;
    strncpy(ssid_, active_ssid_.c_str(), sizeof(ssid_) - 1);
    ssid_[sizeof(ssid_) - 1] = '\0';
    attempt_started_at_ = now;
    g_disconnect_reason.store(0);
    setState(WiFiState::CONNECTING);
    WiFi.begin(active_ssid_.c_str(), active_password_.c_str());
}

void WiFiManager::refreshConnectedData()
{
    WiFi.SSID().substring(0, sizeof(ssid_) - 1).toCharArray(ssid_, sizeof(ssid_));
    WiFi.localIP().toString().substring(0, sizeof(ip_) - 1).toCharArray(ip_, sizeof(ip_));
    rssi_ = WiFi.RSSI();
}

void WiFiManager::failManualAttempt(uint32_t now)
{
    WiFi.disconnect(false, false);
    manual_attempt_pending_ = false;
    manual_result_ = WiFiManualResult::FAILED;
    last_failure_ = classifyFailure();
    // Si era una red guardada y rechazó la contraseña, hay que pedirla de nuevo.
    if (last_failure_ == WiFiFailure::WRONG_PASSWORD &&
        std::any_of(saved_networks_.begin(), saved_networks_.end(),
                    [this](const SavedNetwork &n) { return n.ssid == pending_ssid_; })) {
        rejected_ssid_ = pending_ssid_;
    }
    ip_[0] = '\0';
    rssi_ = 0;
    setState(WiFiState::ERROR);
    next_attempt_at_ = active_ssid_.length() == 0 ? UINT32_MAX : now + WIFI_RECONNECT_INTERVAL_MS;
}

void WiFiManager::update()
{
    SemaphoreGuard guard(mutex_);
    if (scan_in_progress_) {
        const int16_t result = WiFi.scanComplete();
        if (result != WIFI_SCAN_RUNNING) finishScan(result);
    }

    const uint32_t now = millis();
    if (fallback_suppressed_ && active_ssid_.length() == 0 && state_ == WiFiState::DISCONNECTED) {
        if (WiFi.status() == WL_CONNECTED) WiFi.disconnect(false, false);
        return;
    }
    if (WiFi.status() == WL_CONNECTED) {
        refreshConnectedData();
        if (manual_attempt_pending_) {
            const bool saved = saveCredentialsUnlocked(pending_ssid_, pending_password_);
            active_ssid_ = pending_ssid_;
            active_password_ = pending_password_;
            manual_attempt_pending_ = false;
            manual_result_ = saved ? WiFiManualResult::SUCCEEDED : WiFiManualResult::SAVE_FAILED;
            pending_ssid_ = "";
            pending_password_ = "";
            fallback_suppressed_ = false;
        }
        last_failure_ = WiFiFailure::NONE;
        rejected_ssid_ = "";
        setState(WiFiState::CONNECTED);
        return;
    }

    if (state_ == WiFiState::CONNECTING) {
        if (now - attempt_started_at_ >= WIFI_CONNECT_TIMEOUT_MS) {
            if (manual_attempt_pending_) failManualAttempt(now);
            else {
                WiFi.disconnect(false, false);
                last_failure_ = classifyFailure();
                if (last_failure_ == WiFiFailure::WRONG_PASSWORD) rejected_ssid_ = active_ssid_;
                // Si hay varios perfiles guardados, el siguiente intento automático prueba el siguiente
                // (sin repetir una red cuya contraseña fue rechazada).
                bool only_rejected_left = !rejected_ssid_.isEmpty() && rejected_ssid_ == active_ssid_;
                if (saved_networks_.size() > 1) {
                    const auto current = std::find_if(saved_networks_.begin(), saved_networks_.end(),
                        [this](const SavedNetwork &n) { return n.ssid == active_ssid_; });
                    if (current != saved_networks_.end()) {
                        const size_t start = static_cast<size_t>(current - saved_networks_.begin());
                        for (size_t step = 1; step < saved_networks_.size(); ++step) {
                            const SavedNetwork &candidate = saved_networks_[(start + step) % saved_networks_.size()];
                            if (candidate.ssid == rejected_ssid_) continue;
                            active_ssid_ = candidate.ssid;
                            active_password_ = candidate.password;
                            only_rejected_left = false;
                            break;
                        }
                    }
                }
                setState(WiFiState::ERROR);
                // Con la contraseña rechazada y sin otra red que probar, no se reintenta a ciegas:
                // se espera a que el usuario la corrija (la UI lo consulta con passwordRejected()).
                next_attempt_at_ = (active_ssid_.length() == 0 || only_rejected_left)
                                       ? UINT32_MAX : now + WIFI_RECONNECT_INTERVAL_MS;
            }
        }
        return;
    }

    if (state_ == WiFiState::CONNECTED) {
        ssid_[0] = '\0';
        ip_[0] = '\0';
        rssi_ = 0;
        setState(WiFiState::DISCONNECTED);
        next_attempt_at_ = now + WIFI_RECONNECT_INTERVAL_MS;
    }

    // No reintentar una red guardada cuya contraseña fue rechazada hasta que el usuario la corrija.
    const bool blocked_by_password = !rejected_ssid_.isEmpty() && rejected_ssid_ == active_ssid_;
    if (active_ssid_.length() > 0 && !blocked_by_password && static_cast<int32_t>(now - next_attempt_at_) >= 0) {
        startAutomaticAttempt(now);
    }
}

WiFiSnapshot WiFiManager::snapshot() const
{
    SemaphoreGuard guard(mutex_);
    WiFiSnapshot result = {};
    result.state = state_;
    result.connected = state_ == WiFiState::CONNECTED;
    result.failure = last_failure_;
    strncpy(result.ssid, ssid_, sizeof(result.ssid) - 1);
    strncpy(result.ip, ip_, sizeof(result.ip) - 1);
    result.rssi = rssi_;
    return result;
}

WiFiState WiFiManager::state() const { SemaphoreGuard guard(mutex_); return state_; }
bool WiFiManager::isConnected() const { SemaphoreGuard guard(mutex_); return state_ == WiFiState::CONNECTED; }
