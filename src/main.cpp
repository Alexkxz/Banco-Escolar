#include <Arduino.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>
#include <memory>
#include <vector>

#include <Adafruit_PN532.h>
#include <Wire.h>
#include "esp_heap_caps.h"

#include "esp_display_panel.hpp"
#include "esp_lv_adapter_arduino.h"
#include "lvgl.h"
LV_IMG_DECLARE(logo_banco_escolar);
LV_IMG_DECLARE(logo_y_nombre);
#include "app_config.h"
#include "academic_config.h"
#include "data/provisional_data.h"
#include "student_model.h"
#include "activity_session.h"
#include "network/wifi_manager.h"
#include "network/panel_http_server.h"
#include "network/ota_manager.h"
#include "network/ota_boot_validation.h"
#include "time/time_manager.h"
#include "storage/storage_manager.h"
#include "storage/history_mirror.h"
#include "storage/backup_manager.h"
#include "storage/ota_maintenance_gate.h"
#include "storage/storage_metrics.h"
#include "storage/activity_storage_manager.h"
#include "storage/activity_claim_storage_manager.h"
#include "storage/sd_manager.h"
#include "diagnostics/terminal_capture.h"
#include "data/roster_sd.h"
#include <Preferences.h>
#include "app/student_view.h"
#include "app/teacher_activities.h"
#include "app/teacher_cards.h"
#include "app/teacher_data.h"
#include "app/teacher_finance.h"
#include "app/teacher_host.h"
#include "app/teacher_notices.h"
#include "app/student_transfer.h"
#include "app/teacher_students.h"
#include "services/card_registry.h"
#include "ui/teacher/teacher_home_screen.h"
#include "ui/system/system_settings_screen.h"
#include "ui/system/system_storage_screen.h"
#include "ui/system/system_dev_screen.h"
#include "ui/system/system_sync_screen.h"
#include "app/teacher_evaluation.h"
#include "ui/system/system_time_screen.h"
#include "ui/system/system_wifi_screen.h"
#include "ui/system/system_ota_screen.h"
#include "services/access_control.h"
#include "services/student_directory.h"
#include "ui/auth/card_wait_screen.h"
#include "ui/auth/user_login_screen.h"
#include "ui/auth/welcome_screen.h"
#include "ui/art/art_images.h"
#include "ui/shared/ui_theme.h"
#include "ui/student/student_appearance_screen.h"
#include "ui/student/student_home_screen.h"
#include "ui/student/student_password_screen.h"
#include "ui/student/student_settings_screen.h"
#include <freertos/semphr.h>
#include <esp_heap_caps.h>
#include <esp_random.h>

using namespace esp_panel::board;

namespace {
// Keep this aligned with platformio.ini monitor_speed and the DIAG.1 receiver.
constexpr uint32_t SERIAL_BAUD_RATE = diag_capture::SERIAL_BAUD_RATE;
constexpr int SCREEN_WIDTH = 800;
constexpr int SCREEN_HEIGHT = 480;
constexpr lv_coord_t GRID_MARGIN = 18;
constexpr lv_coord_t GRID_GAP = 12;
constexpr lv_coord_t HEADER_HEIGHT = 96;
constexpr lv_coord_t NAV_HEIGHT = 50;
constexpr lv_coord_t APP_SPACE_8 = 8;
constexpr lv_coord_t APP_SPACE_12 = 12;
constexpr lv_coord_t APP_SPACE_16 = 16;
constexpr lv_coord_t APP_SPACE_24 = 24;
constexpr lv_coord_t MONITOR_WIDTH = 112;
constexpr lv_coord_t MONITOR_HEIGHT = 54;
constexpr lv_coord_t MONITOR_SAFE_X = 636;
constexpr lv_coord_t MONITOR_SAFE_Y = 410;
constexpr lv_coord_t WAIT_MONITOR_SAFE_X = 676;
constexpr lv_coord_t WAIT_MONITOR_SAFE_Y = 44;
constexpr lv_coord_t CONFIG_GEAR_SIZE = 32;
constexpr bool FRAME_TIMING_TEST_ENABLED = false;
constexpr uint32_t FRAME_TIMING_PHASE_HOLD_MS = 3000;
constexpr uint32_t BUTTON_PRESS_FEEDBACK_MS = 75;
// Temporary diagnostic suite. Enable only for an explicitly requested on-device run.
constexpr bool PERFORMANCE_TEST_ENABLED = false;
constexpr uint32_t PERFORMANCE_SCREEN_HOLD_MS = 3000;
constexpr bool HOME_EFFECT_ISOLATION_TEST_ENABLED = false;
constexpr uint32_t HOME_EFFECT_ISOLATION_HOLD_MS = 5000;
constexpr uint32_t HOME_EFFECT_ISOLATION_POST_FADE_MS = 500;
constexpr uint32_t HOME_EFFECT_ISOLATION_PRE_CAPTURE_MS =
    HOME_EFFECT_ISOLATION_POST_FADE_MS;
constexpr bool HOME_POST_OPT_TEST_ENABLED = false;
constexpr uint32_t HOME_POST_OPT_TEST_HOLD_MS = 10000;
constexpr uint8_t HOME_EFFECT_CARD = 1U << 0;
constexpr uint8_t HOME_EFFECT_RINGS = 1U << 1;
constexpr uint8_t HOME_EFFECT_PARTICLES = 1U << 2;
constexpr uint8_t HOME_EFFECT_PULSES = 1U << 3;
constexpr uint8_t HOME_EFFECT_ALL = HOME_EFFECT_CARD | HOME_EFFECT_RINGS |
                                    HOME_EFFECT_PARTICLES | HOME_EFFECT_PULSES;
constexpr uint32_t INK = 0x17324D;
constexpr uint32_t MUTED = 0x557086;
constexpr uint32_t SKY = 0xEAF4FC;
constexpr uint32_t NAVY = 0x0B2B59;
constexpr uint32_t BLUE = 0x1267D6;
constexpr uint32_t ELECTRIC_BLUE = 0x1E88FF;
constexpr uint32_t CYAN = 0x27D7FF;
constexpr uint32_t GREEN = 0x398C68;
constexpr uint32_t YELLOW = 0xF4B82E;
constexpr uint32_t GOLD_LIGHT = 0xFFD75A;
constexpr uint32_t ORANGE = 0xC98220;
constexpr uint32_t DANGER = 0xC8555D;
constexpr uint32_t PINK = 0xCF6C86;
constexpr uint32_t PURPLE = 0x5E70B5;
constexpr uint32_t HEADER_TEXT = 0xF3F8FD;
constexpr uint32_t HEADER_MUTED = 0xBED0E3;

enum class AppTheme : uint8_t { LIGHT, DARK };
enum class ButtonVariant : uint8_t { SECONDARY, PRIMARY, DANGER };
AppTheme current_theme = AppTheme::LIGHT;

struct ThemePalette {
    uint32_t background;
    uint32_t surface;
    uint32_t primary_text;
    uint32_t secondary_text;
    uint32_t border;
};

const ThemePalette LIGHT_PALETTE = {0xF3F8FD, 0xFFFFFF, INK, MUTED, 0xC9DCEC};
const ThemePalette DARK_PALETTE = {0x071522, 0x10283A, 0xEAF4FC, 0xB3C6D7, 0x27516F};

const ThemePalette &theme_palette()
{
    return current_theme == AppTheme::DARK ? DARK_PALETTE : LIGHT_PALETTE;
}

lv_color_t theme_color_hex(uint32_t color)
{
    const bool dark = current_theme == AppTheme::DARK;
    switch (color) {
    case 0xF7FBFF: case 0xF4F8FC: case 0xEEF6FF:
        color = dark ? DARK_PALETTE.background : LIGHT_PALETTE.background; break;
    case 0xFFFFFF: case 0xFBFDFF:
        color = dark ? DARK_PALETTE.surface : LIGHT_PALETTE.surface; break;
    case INK:
        color = dark ? DARK_PALETTE.primary_text : LIGHT_PALETTE.primary_text; break;
    case MUTED:
        color = dark ? DARK_PALETTE.secondary_text : LIGHT_PALETTE.secondary_text; break;
    case 0xD8EEF7: case 0xBFE8F8: case 0xB6D6E8: case 0xC5DCEB:
        color = dark ? DARK_PALETTE.border : LIGHT_PALETTE.border; break;
    case 0xF2F8FF: case 0xE8F7FF: case 0xE8F0FF: case 0xDDF3FF:
        color = dark ? 0x1C3448 : 0xEAF4FC; break;
    case 0xFFF4D8:
        color = dark ? 0x403922 : 0xFFF6E1; break;
    case 0xFBEAF2:
        color = dark ? 0x3B2C3A : 0xFCEEF1; break;
    case 0xE4F7EC:
        color = dark ? 0x203A35 : 0xEAF6EF; break;
    case 0xEEE8FF:
        color = dark ? 0x332F49 : 0xF0EFFA; break;
    case 0xE3D8F7:
        color = dark ? 0x3C4057 : 0xDCE9F4; break;
    default: break;
    }
    return lv_color_make((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
}

#define lv_color_hex theme_color_hex

std::shared_ptr<Board> board;
bool sd_manager_pre_board_delete(void *)
{
    return sd_manager.shutdownForBoardDelete();
}

bool sd_manager_post_board_delete(void *)
{
    return sd_manager.completeBoardDelete();
}

lv_obj_t *nfc_panel = nullptr;
lv_obj_t *nfc_status_label = nullptr;
lv_obj_t *wifi_status_label = nullptr;
lv_obj_t *nfc_message_label = nullptr, *nfc_hint_label = nullptr;
lv_obj_t *clock_label = nullptr, *date_label = nullptr, *motivation_label = nullptr;
lv_obj_t *wifi_config_state_label = nullptr;
lv_obj_t *wifi_config_ssid_label = nullptr;
lv_obj_t *wifi_config_ip_label = nullptr;
lv_obj_t *wifi_config_rssi_label = nullptr;
bool wifi_ui_needs_refresh = true;
lv_obj_t *wifi_scan_status_label = nullptr;
lv_obj_t *wifi_scan_list = nullptr;
lv_obj_t *wifi_password_textarea = nullptr;
lv_obj_t *wifi_manual_ssid_textarea = nullptr;
lv_obj_t *wifi_keyboard = nullptr;
lv_obj_t *wifi_connect_status_label = nullptr;
String wifi_selected_ssid;
String wifi_forget_ssid;
bool wifi_selected_secured = false;
bool wifi_manual_network = false;
uint32_t wifi_rendered_scan_revision = UINT32_MAX;
struct BootProgressState {
    uint8_t percent = 0;
    char message[72] = "";
};
BootProgressState boot_progress_state;
constexpr uint32_t BOOT_MIN_SPLASH_MS = 8000;  // la barra tarda unos 8 s en llenarse para dar tiempo a verificar todo
constexpr uint32_t BOOT_FINAL_HOLD_MS = 1000;
constexpr uint32_t BOOT_PROGRESS_ANIMATION_MS = 350;
constexpr uint32_t BOOT_NTP_WAIT_MS = 15000;  // con Wi-Fi conectado se espera la hora hasta 15 s
constexpr uint32_t BOOT_WIFI_MAX_WAIT_MS = 25000;  // con red guardada se espera la conexion hasta 25 s
lv_obj_t *boot_splash_screen = nullptr;
lv_obj_t *boot_progress_bar = nullptr;
lv_obj_t *boot_percent_label = nullptr;
lv_obj_t *boot_state_label = nullptr;
constexpr uint8_t BOOT_CHECK_COUNT = 4;  // Wi-Fi, Hora, microSD, NFC
lv_obj_t *boot_check_icon[BOOT_CHECK_COUNT] = {};
lv_obj_t *boot_check_text[BOOT_CHECK_COUNT] = {};
int8_t boot_check_state[BOOT_CHECK_COUNT] = {-1, -1, -1, -1};  // 0 comprobando, 1 listo, 2 sin lograr
lv_timer_t *boot_display_timer = nullptr;
lv_obj_t *boot_deferred_screen = nullptr;
lv_timer_t *boot_progress_timer = nullptr;
lv_timer_t *session_timeout_lv_timer = nullptr;
uint8_t boot_bar_current_value = 0;
uint32_t boot_wifi_started_ms = 0;
uint32_t boot_splash_started_ms = 0;
uint32_t boot_wifi_connected_ms = 0;
uint32_t boot_ready_since_ms = 0;
uint32_t boot_last_detail_update_ms = 0;
bool boot_adapter_started = false;
bool boot_setup_complete = false;
SemaphoreHandle_t ota_background_io_mutex = nullptr;
lv_display_t *ota_health_display = nullptr;
lv_indev_t *ota_health_touch = nullptr;
uint32_t ota_health_frame_baseline = 0;
uint32_t ota_health_loop_baseline = 0;
std::atomic<uint32_t> ota_main_loop_iterations{0};
bool ota_startup_critical_error = false;
bool ota_boot_validation_hold = false;
bool ota_boot_validation_manager_ready = false;
bool ota_boot_validation_release_reported = false;
std::atomic<bool> ota_boot_validation_screen_active{false};
OtaBootValidationProof ota_boot_validation_proof;
lv_obj_t *ota_boot_validation_screen = nullptr;
lv_obj_t *ota_boot_validation_screen_status = nullptr;
lv_obj_t *ota_boot_validation_touch_status = nullptr;
lv_obj_t *ota_boot_validation_overall_status = nullptr;
uint32_t ota_boot_validation_ui_boot_id = 0;
struct OtaBootValidationButtonContext {
    uint32_t boot_id = 0;
    bool acknowledge_screen = false;
};
OtaBootValidationButtonContext ota_boot_screen_ack_context;
OtaBootValidationButtonContext ota_boot_touch_test_context;
bool ota_ready_notice_reported = false;
bool ota_ready_notice_visible = false;
bool boot_wifi_resolved = false;
bool boot_wifi_connection_seen = false;
bool boot_ui_prepared = false;
bool boot_final_hold_started = false;
bool boot_splash_active = false;
bool boot_defer_screen_load = false;
lv_obj_t *waiting_indicator = nullptr;
lv_obj_t *balance_amount_label = nullptr;
lv_obj_t *balance_demo_label = nullptr;
lv_obj_t *balance_unit_label = nullptr;
lv_obj_t *performance_overlay = nullptr;
lv_obj_t *performance_label = nullptr;
lv_timer_t *performance_timer = nullptr;
bool boot_ntp_fallback_elapsed = false;
bool transition_in_progress = false;
bool performance_monitor_enabled = false;
bool visual_effects_enabled = true;
uint8_t home_effect_isolation_mask = HOME_EFFECT_ALL;
bool home_effect_isolation_running = false;
bool home_effect_isolation_waiting_for_fade = false;
uint8_t home_effect_isolation_scenario = 0;
lv_timer_t *home_effect_isolation_timer = nullptr;
lv_timer_t *home_post_opt_test_timer = nullptr;
bool home_post_opt_test_running = false;
uint32_t performance_last_frame_count = 0;
uint32_t performance_last_sample_ms = 0;
uint32_t performance_transition_started_ms = 0;
uint32_t performance_screen_create_ms = 0;
uint32_t performance_transition_ms = 0;
bool ui_time_synchronized = false;
lv_timer_t *performance_test_timer = nullptr;
uint8_t performance_test_scenario = 0;
uint8_t performance_test_step = 0;
struct PerformanceScreenStats {
    uint32_t samples = 0;
    uint32_t fps_min = UINT32_MAX;
    uint32_t fps_max = 0;
    uint64_t fps_sum = 0;
    uint32_t heap_min = UINT32_MAX;
    size_t psram_free_min = SIZE_MAX;
    uint32_t create_ms = 0;
    uint32_t transition_ms = 0;
};
PerformanceScreenStats performance_stats[64];
struct FrameTimingStats {
    char label[48] = "";
    bool transition = false;
    uint32_t configured_ms = 0;
    uint32_t started_ms = 0;
    uint32_t sequence_cursor = 0;
    uint16_t animations_at_start = 0;
    uint16_t timers_at_start = 0;
    uint16_t animations_at_end = 0;
    uint16_t timers_at_end = 0;
    uint32_t samples = 0;
    uint64_t interval_sum_us = 0;
    uint32_t interval_min_us = UINT32_MAX;
    uint32_t interval_max_us = 0;
    uint32_t over_33ms = 0;
    uint32_t over_50ms = 0;
    uint32_t over_100ms = 0;
    uint32_t dropped_samples = 0;
    uint32_t histogram[6] = {};
};
struct FrameTimingAggregate {
    uint32_t samples = 0;
    uint64_t interval_sum_us = 0;
    uint32_t interval_max_us = 0;
    uint32_t over_33ms = 0;
    uint32_t over_50ms = 0;
    uint32_t over_100ms = 0;
};
FrameTimingStats frame_timing_current;
FrameTimingStats home_effect_isolation_stats[9];
FrameTimingAggregate frame_timing_scenario_stats[2];
bool frame_timing_capture_active = false;
bool frame_timing_test_running = false;
uint8_t frame_timing_test_scenario = 0;
uint8_t frame_timing_test_route_index = 0;
lv_timer_t *frame_timing_test_timer = nullptr;

// MODO DEMOSTRACION TEMPORAL: tocar la tarjeta simula un alumno identificado.
// Cambiar a false cuando el flujo de identificación real del PN532 sea la fuente de sesión.
constexpr bool DEMO_MODE = true;

enum Pantalla : uint8_t {
    PANTALLA_ESPERA,
    PANTALLA_DETECCION,
    PANTALLA_ALUMNO,
    PANTALLA_CUENTA,
    PANTALLA_HISTORIAL,
    PANTALLA_PROGRESO,
    PANTALLA_FLUIDEZ,
    PANTALLA_DICTADO,
    PANTALLA_METAS,
    PANTALLA_LOGROS,
    PANTALLA_ENTRADA,
    PANTALLA_CONFIGURACION,
    PANTALLA_WIFI_REDES,
    PANTALLA_WIFI_PASSWORD,
    PANTALLA_WIFI_PROGRESS,
    PANTALLA_WIFI_RESULT,
    PANTALLA_WIFI_OLVIDAR,
    PANTALLA_STORAGE_LOCAL,
    PANTALLA_STORAGE_CONFIRMAR,
    PANTALLA_STORAGE_CONFIRMAR_FINAL,
    PANTALLA_TRANSFERIR,
    PANTALLA_TRANSFER_TECLADO,
    PANTALLA_TRANSFER_CONFIRMAR,
    PANTALLA_TRANSFER_RESULTADO,
    PANTALLA_ACCOUNT_ENTRY,
    PANTALLA_ACCOUNT_ENTRY_CONFIRM,
    PANTALLA_ACCOUNT_ENTRY_RESULT,
    PANTALLA_MASTER_MENU,
    PANTALLA_ACTIVITY_SETUP,
    PANTALLA_ACTIVITY_STUDENTS,
    PANTALLA_ACTIVITY_KEYPAD,
    PANTALLA_ACTIVITY_READY,
    PANTALLA_ACTIVITY_SESSIONS,
    PANTALLA_ACTIVITY_DETAIL,
    PANTALLA_ACTIVITY_CLAIM,
    PANTALLA_ACTIVITY_CLAIM_CONFIRM,
    PANTALLA_ACTIVITY_CLAIMS,
    // Acceso con las pantallas nuevas (PANTALLA_ESPERA es la bienvenida).
    PANTALLA_TARJETA,
    PANTALLA_ACCESO,
    PANTALLA_INICIO_ALUMNO,
    PANTALLA_ALUMNO_CUENTA,
    PANTALLA_ALUMNO_PROGRESO,
    PANTALLA_ALUMNO_FLUIDEZ,
    PANTALLA_ALUMNO_DICTADO,
    PANTALLA_ALUMNO_COMPRENSION,
    PANTALLA_ALUMNO_METAS,
    PANTALLA_ALUMNO_TRANSFERIR,
    PANTALLA_ALUMNO_CONFIG,
    PANTALLA_ALUMNO_CLAVE,
    PANTALLA_ALUMNO_APARIENCIA
};
static_assert(PANTALLA_ALUMNO_APARIENCIA < 64, "Performance screen stats capacity exceeded");

constexpr uint16_t MAX_ACTIVITY_MINUTES = 999;
constexpr uint8_t MAX_ACTIVITY_SECONDS = 59;

constexpr bool activity_number_value_valid(bool enabled, uint16_t number)
{
    return !enabled || (number > 0 && number <= MAX_ACTIVITY_NUMBER);
}

constexpr bool activity_duration_value_valid(bool timed, uint32_t duration_seconds)
{
    return !timed || (duration_seconds > 0 && duration_seconds <= MAX_ACTIVITY_DURATION_SECONDS);
}

constexpr bool activity_reward_value_valid(uint32_t amount)
{
    return amount > 0 && amount <= MAX_ACTIVITY_REWARD;
}

constexpr bool activity_selected_count_valid(bool selected_mode, size_t count)
{
    return !selected_mode || count > 0;
}

static_assert(activity_number_value_valid(false, 0), "Activity number is optional");
static_assert(activity_number_value_valid(true, 12), "Positive activity number is valid");
static_assert(!activity_number_value_valid(true, 0), "Enabled activity number must be positive");
static_assert(!activity_number_value_valid(true, 10000), "Activity number is limited to 9999");
static_assert(activity_duration_value_valid(false, 0), "Untimed activities use zero duration");
static_assert(!activity_duration_value_valid(true, 0), "Timed activity duration must be positive");
static_assert(activity_duration_value_valid(true, 30) && activity_duration_value_valid(true, 300),
              "30 seconds and five minutes are valid durations");
static_assert(!activity_duration_value_valid(true, MAX_ACTIVITY_DURATION_SECONDS + 1),
              "Activity duration exceeds the configured limit");
static_assert(!activity_reward_value_valid(0) && activity_reward_value_valid(10) &&
              activity_reward_value_valid(MAX_ACTIVITY_REWARD) && !activity_reward_value_valid(MAX_ACTIVITY_REWARD + 1),
              "Activity reward range is 1 to 10000");
static_assert(!activity_selected_count_valid(true, 0) && activity_selected_count_valid(true, 3) &&
              activity_selected_count_valid(false, 0), "Selected mode requires at least one student");

enum class ActivityKeypadTarget : uint8_t { NONE, ACTIVITY_NUMBER, TIME_MINUTES, TIME_SECONDS, REWARD };

struct ActivityDraft {
    bool activity_number_enabled = false;
    uint16_t activity_number = 0;
    bool timed = false;
    uint32_t duration_seconds = 0;
    uint32_t reward_amount = 0;
    ActivityParticipantMode participant_mode = ActivityParticipantMode::ALL;
    std::vector<uint16_t> selected_student_ids;
    bool valid = false;
};

ActivityDraft activity_draft;
ActivitySession saved_activity_session;
ActivitySession selected_activity_session;
std::vector<uint64_t> activity_visible_session_ids;
std::vector<uint64_t> activity_claim_session_options;
std::vector<uint16_t> activity_claim_student_options;
ActivityClaim activity_claim_saved;
enum class ActivityListFilter : uint8_t { ACTIVE, FINISHED, CANCELLED };
lv_timer_t *activity_ui_timer = nullptr;
struct ActivityTimeLabel {
    lv_obj_t *label = nullptr;
    ActivitySession session;
    char prefix[176] = {};
};
std::vector<ActivityTimeLabel> activity_time_labels;
bool saved_activity_session_valid = false;
bool activity_start_in_progress = false;
bool activity_edit_mode = false;
ActivityStorageResult activity_storage_startup_result = ActivityStorageResult::NOT_READY;
ActivityClaimStorageResult activity_claim_startup_result = ActivityClaimStorageResult::NOT_READY;
char activity_start_feedback[128] = {};
std::vector<uint16_t> activity_selection_staged;
ActivityKeypadTarget activity_keypad_target = ActivityKeypadTarget::NONE;
char activity_keypad_buffer[6] = {};
char activity_keypad_feedback[80] = {};
lv_coord_t activity_student_scroll_y = 0;
lv_obj_t *activity_keypad_value_label = nullptr;
lv_obj_t *activity_keypad_feedback_label = nullptr;

Pantalla pantalla_actual = PANTALLA_ESPERA;
// Sesión y modos del acceso nuevo.
constexpr uint32_t LOGIN_IDLE_LIMIT_MS = 30000;
constexpr uint32_t TEACHER_IDLE_LIMIT_MS = 120000;
bool teacher_session = false;
bool link_card_mode = false;
bool change_code_mode = false;
uint8_t first_code_student = 0;  // alumno que entro con tarjeta y aun no tiene clave: la crea al entrar
bool card_wait_teacher = false;
uint8_t session_student_id = 0;
uint32_t card_wait_serial = 0;
uint32_t welcome_status_ms = 0;
// Visualizacion elegida (1..5) de fluidez, dictado y comprension del alumno en sesion.
uint8_t student_look[3] = {1, 1, 1};
teacher_host::View teacher_view = teacher_host::View::HOME;
uint8_t card_wait_student = 0;  // alumno de la tarjeta leida en "Con tarjeta"
// Una tarjeta leida se muestra como "Verificando" antes de comprobarla (la cuenta se detiene).
uint32_t card_check_ms = 0;     // 0: ninguna en comprobacion
constexpr uint32_t CARD_CHECK_MS = 500;
lv_obj_t *top_clock_label = nullptr;  // fecha y hora en la franja superior
lv_obj_t *photo_area = nullptr;       // zona de la hora: dejarla presionada toma una foto
uint32_t photo_requested_ms = 0;
bool cards_waiting = false;     // la ventana "Acerca la tarjeta" del maestro esta abierta
bool student_data_open = false;  // los datos abiertos son los del alumno en sesion
bool transfer_intent = false;    // entro por "Transferir" del inicio: tarjeta, clave y directo a transferir

bool is_student_session_screen(Pantalla pantalla)
{
    return pantalla >= PANTALLA_INICIO_ALUMNO && pantalla <= PANTALLA_ALUMNO_APARIENCIA;
}
Pantalla performance_transition_from = PANTALLA_ESPERA;
Pantalla performance_transition_to = PANTALLA_ESPERA;
lv_timer_t *demo_detection_timer = nullptr;
lv_timer_t *terminal_capture_ui_timer = nullptr;
lv_obj_t *terminal_capture_previous_screen = nullptr;
lv_obj_t *terminal_capture_transfer_screen = nullptr;
lv_obj_t *terminal_capture_status_label = nullptr;
lv_obj_t *terminal_capture_detail_label = nullptr;
lv_obj_t *terminal_capture_blocks_label = nullptr;
lv_obj_t *terminal_capture_percent_label = nullptr;
lv_obj_t *terminal_capture_progress_bar = nullptr;
lv_obj_t *terminal_capture_return_button = nullptr;
uint32_t last_student_activity_ms = 0;

const Student *selected_student = getDemoStudent();
uint16_t transfer_sender_id = 0;
uint16_t transfer_receiver_id = 0;
uint32_t transfer_amount = 0;
bool transfer_receiver_detected = false;
bool transfer_balance_warning = false;
char transfer_keypad_buffer[8] = {};
lv_obj_t *transfer_feedback_label = nullptr;
lv_obj_t *transfer_keypad_input_label = nullptr;
uint32_t account_entry_amount = 0;
char account_entry_keypad_buffer[8] = {};
char account_entry_feedback_text[96] = {};
bool account_entry_keypad_active = false;
bool account_entry_confirmation_in_progress = false;
bool account_entry_movement_reload_failed = false;
lv_obj_t *account_entry_confirm_button = nullptr;
char movement_feedback_text[96] = {};
uint64_t saved_movement_id = 0;
uint16_t saved_movement_student_id = 0;
bool saved_movement_reload_failed = false;
size_t saved_movement_count = 0;
int64_t saved_movement_balance = 0;
size_t movement_history_page = 0;
enum class MovementHistoryFilter : uint8_t { ALL, ENTRIES, EXITS, PENDING };
MovementHistoryFilter movement_history_filter = MovementHistoryFilter::ALL;
std::vector<MovementRecord> movement_history_records;
bool movement_history_cache_valid = false;

const char *student_short_name(const Student *student)
{
    if (student == nullptr) return "Alumno";
    if (student->preferred_name != nullptr) return student->preferred_name;
    const char *last_space = strrchr(student->name ? student->name : "", ' ');
    return last_space ? last_space + 1 : (student->name ? student->name : "Alumno");
}

bool read_stored_movement_by_id(uint64_t movement_id, MovementRecord &found_record)
{
    constexpr size_t PAGE_SIZE = 4;
    const size_t movement_count = storage_manager.getMovementCount();
    for (size_t offset = 0; offset < movement_count; offset += PAGE_SIZE) {
        MovementRecord page[PAGE_SIZE] = {};
        size_t read_count = 0;
        if (storage_manager.readMovements(offset, page, PAGE_SIZE, read_count) != StorageResult::STORAGE_OK) {
            return false;
        }
        for (size_t i = 0; i < read_count; ++i) {
            if (page[i].id == movement_id) {
                found_record = page[i];
                return true;
            }
        }
        if (read_count < PAGE_SIZE) break;
    }
    return false;
}

void mostrar_pantalla(Pantalla pantalla);
void demo_menu_event(lv_event_t *event);
void demo_back_event(lv_event_t *event);
void activity_draft_reset();
void demo_exit_event(lv_event_t *event);
void create_movement_history_screen(lv_obj_t *screen);
lv_obj_t *create_activity_control_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                         lv_coord_t width, lv_coord_t height,
                                         const char *text, lv_event_cb_t callback,
                                         intptr_t user_data, ButtonVariant variant,
                                         bool enabled);
void create_global_header(lv_obj_t *screen, const char *title, bool show_exit);
void config_event(lv_event_t *event);
void config_theme_event(lv_event_t *event);
void config_performance_event(lv_event_t *event);
void config_effects_event(lv_event_t *event);
void config_wifi_event(lv_event_t *event);
void config_storage_event(lv_event_t *event);
void storage_back_event(lv_event_t *event);
void storage_delete_event(lv_event_t *event);
void storage_confirm_continue_event(lv_event_t *event);
void storage_confirm_cancel_event(lv_event_t *event);
void storage_delete_final_event(lv_event_t *event);
void create_wifi_page_header(lv_obj_t *screen, const char *title);
void wifi_scan_event(lv_event_t *event);
void wifi_other_network_event(lv_event_t *event);
void wifi_forget_event(lv_event_t *event);
void wifi_forget_confirm_event(lv_event_t *event);
void wifi_forget_select_event(lv_event_t *event);
void wifi_forget_all_event(lv_event_t *event);
void wifi_correct_password_event(lv_event_t *event);
void wifi_network_select_event(lv_event_t *event);
void wifi_password_cancel_event(lv_event_t *event);
void wifi_connect_event(lv_event_t *event);
void wifi_textarea_focus_event(lv_event_t *event);
void startup_progress_timer_cb(lv_timer_t *timer);
void terminal_capture_ui_timer_cb(lv_timer_t *timer);
void terminal_capture_return_event(lv_event_t *event);

#define WIFI_KB_POPOVER(width) (LV_BTNMATRIX_CTRL_POPOVER | (width))
#define WIFI_KB_ACTION(width) (LV_KEYBOARD_CTRL_BTN_FLAGS | (width))

static const char *wifi_kb_map_lower[] = {
    "123", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "BORRAR", "\n",
    "ABC", "a", "s", "d", "f", "g", "h", "j", "k", "l", "ENTER", "\n",
    "_", "-", "z", "x", "c", "v", "b", "n", "m", ".", ",", ":", "\n",
    "TECLADO", "IZQ", " ", "DER", "OK", ""
};

static const lv_btnmatrix_ctrl_t wifi_kb_ctrl_lower[] = {
    WIFI_KB_ACTION(5), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4),
    WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_ACTION(7),
    WIFI_KB_ACTION(6), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3),
    WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_ACTION(7),
    WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1),
    WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1),
    WIFI_KB_ACTION(3), WIFI_KB_ACTION(2), WIFI_KB_POPOVER(6), WIFI_KB_ACTION(2), WIFI_KB_ACTION(3)
};

static const char *wifi_kb_map_upper[] = {
    "123", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "BORRAR", "\n",
    "abc", "A", "S", "D", "F", "G", "H", "J", "K", "L", "ENTER", "\n",
    "_", "-", "Z", "X", "C", "V", "B", "N", "M", ".", ",", ":", "\n",
    "TECLADO", "IZQ", " ", "DER", "OK", ""
};

static const lv_btnmatrix_ctrl_t wifi_kb_ctrl_upper[] = {
    WIFI_KB_ACTION(5), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4),
    WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_POPOVER(4), WIFI_KB_ACTION(7),
    WIFI_KB_ACTION(6), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3),
    WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_ACTION(7),
    WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1),
    WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1),
    WIFI_KB_ACTION(3), WIFI_KB_ACTION(2), WIFI_KB_POPOVER(6), WIFI_KB_ACTION(2), WIFI_KB_ACTION(3)
};

static const char *wifi_kb_map_special[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "BORRAR", "\n",
    "abc", "+", "&", "/", "*", "=", "%", "!", "?", "#", "<", ">", "\n",
    "\\", "@", "$", "(", ")", "{", "}", "[", "]", ";", "\"", "'", "\n",
    "ABC", "IZQ", " ", "DER", "OK", ""
};

static const lv_btnmatrix_ctrl_t wifi_kb_ctrl_special[] = {
    WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1),
    WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_ACTION(2),
    WIFI_KB_ACTION(5), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3),
    WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3), WIFI_KB_POPOVER(3),
    WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1),
    WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1), WIFI_KB_POPOVER(1),
    WIFI_KB_ACTION(3), WIFI_KB_ACTION(2), WIFI_KB_POPOVER(6), WIFI_KB_ACTION(2), WIFI_KB_ACTION(3)
};

#undef WIFI_KB_POPOVER
#undef WIFI_KB_ACTION
void wifi_progress_cancel_event(lv_event_t *event);
void wifi_retry_event(lv_event_t *event);
void wifi_change_network_event(lv_event_t *event);
void wifi_result_cancel_event(lv_event_t *event);
void wifi_result_accept_event(lv_event_t *event);
void transfer_menu_event(lv_event_t *event);
void transfer_receiver_event(lv_event_t *event);
void transfer_amount_event(lv_event_t *event);
void transfer_keypad_event(lv_event_t *event);
void transfer_continue_event(lv_event_t *event);
void transfer_confirm_event(lv_event_t *event);
void transfer_cancel_event(lv_event_t *event);
void account_entry_amount_event(lv_event_t *event);
void account_entry_continue_event(lv_event_t *event);
void account_entry_confirm_event(lv_event_t *event);
void account_entry_cancel_event(lv_event_t *event);
void account_entry_done_event(lv_event_t *event);
lv_obj_t *make_content_panel(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                             lv_coord_t width, lv_coord_t height, uint32_t color);
void create_date_clock_card(lv_obj_t *parent, lv_coord_t width, lv_coord_t height,
                            lv_coord_t right_offset, lv_coord_t top_offset,
                            bool compact_header = false);
void update_performance_overlay(lv_timer_t *timer);
void performance_test_step_cb(lv_timer_t *timer);
void frame_timing_test_step_cb(lv_timer_t *timer);
const char *performance_screen_name(Pantalla screen);
void update_wifi_ui();
void update_wifi_setup_ui();

constexpr bool PN532_ENABLED = true;
// UART2 connector is switched onto UART0 signals on Waveshare Rev. 1.2.
constexpr int PN532_UART_TX = 43; // ESP_TXD -> PN532 RX
constexpr int PN532_UART_RX = 44; // ESP_RXD <- PN532 TX
constexpr uint32_t PN532_UART_BAUD = 115200;
Adafruit_PN532 *pn532 = nullptr;

enum NfcState : uint8_t { NFC_INITIALIZING, NFC_READY, NFC_NO_DEVICE, NFC_CARD_DETECTED };
volatile NfcState nfc_state = NFC_INITIALIZING;
volatile uint32_t nfc_detection_serial = 0;
volatile bool nfc_card_latched = false;
volatile uint32_t nfc_latched_ms = 0;  // cuando se detecto la tarjeta que sigue presente
uint8_t nfc_uid[10] = {};
uint8_t nfc_uid_length = 0;
portMUX_TYPE nfc_mux = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t nfc_task_handle = nullptr;

void formatear_fecha_hora(const struct tm &local_time, char *date_buffer, size_t date_size,
                          char *time_buffer, size_t time_size)
{
    static const char *const weekdays[] = {
        "Dom", "Lun", "Mar", "Mié", "Jue", "Vie", "Sáb"
    };
    static const char *const months[] = {
        "Ene", "Feb", "Mar", "Abr", "May", "Jun",
        "Jul", "Ago", "Sep", "Oct", "Nov", "Dic"
    };
    const char *weekday = local_time.tm_wday >= 0 && local_time.tm_wday < 7
                              ? weekdays[local_time.tm_wday]
                              : "";
    const char *month = local_time.tm_mon >= 0 && local_time.tm_mon < 12
                            ? months[local_time.tm_mon]
                            : "";
    snprintf(date_buffer, date_size, "%s %02d %s %04d", weekday, local_time.tm_mday,
             month, local_time.tm_year + 1900);
    snprintf(time_buffer, time_size, "%02d:%02d:%02d", local_time.tm_hour,
             local_time.tm_min, local_time.tm_sec);
}

void obtener_texto_fecha_hora(char *date_buffer, size_t date_size,
                              char *time_buffer, size_t time_size)
{
    struct tm local_time = {};
    if (!activity_edit_mode && !time_manager.getLocalTime(local_time)) {
        snprintf(date_buffer, date_size, "--- -- --- ----");
        snprintf(time_buffer, time_size, "--:--:--");
        return;
    }
    formatear_fecha_hora(local_time, date_buffer, date_size, time_buffer, time_size);
}
void halt_on_error()
{
    ota_startup_critical_error = true;
    // If this is a pending OTA image, do not leave a fatal startup failure
    // parked forever before loop() can run its health monitor.
    ota_manager.rejectRunningImageAndRollback();
    while (true) vTaskDelay(pdMS_TO_TICKS(1000));
}

bool ota_enter_maintenance()
{
    bool expected = false;
    if (!ota_maintenance_active.compare_exchange_strong(expected, true)) return false;

    // Drain in-flight UI callbacks first. Mutation call sites also check the
    // flag, so new financial writes are rejected once this gate is raised.
    if (esp_lv_adapter_lock(pdMS_TO_TICKS(2000)) != ESP_OK) {
        ota_maintenance_active.store(false);
        return false;
    }
    const bool storage_safe = storage_manager.isReady() &&
        !storage_manager.hasIncompleteTransactions() &&
        activity_storage_startup_result == ActivityStorageResult::OK &&
        activity_claim_startup_result == ActivityClaimStorageResult::OK;
    esp_lv_adapter_unlock();
    if (!storage_safe || ota_background_io_mutex == nullptr ||
        xSemaphoreTake(ota_background_io_mutex, pdMS_TO_TICKS(2000)) != pdTRUE) {
        ota_maintenance_active.store(false);
        return false;
    }
    // The main-loop service section (Wi-Fi credential persistence and serial
    // diagnostics, including any SD test) has drained. It rechecks the gate
    // after taking the same mutex before starting another pass.
    xSemaphoreGive(ota_background_io_mutex);
    return true;
}

void ota_leave_maintenance()
{
    ota_maintenance_active.store(false);
}

bool ota_can_reboot()
{
    return ota_maintenance_active.load() && storage_manager.isReady() &&
        !storage_manager.hasIncompleteTransactions() &&
        activity_storage_startup_result == ActivityStorageResult::OK &&
        activity_claim_startup_result == ActivityClaimStorageResult::OK;
}

bool ota_boot_health_ok()
{
    if (ota_startup_critical_error || !boot_setup_complete || !boot_adapter_started ||
        board == nullptr || ota_health_display == nullptr || ota_health_touch == nullptr ||
        ota_main_loop_iterations.load() <= ota_health_loop_baseline ||
        !heap_caps_check_integrity_all(false) ||
        esp_lv_adapter_lock(0) != ESP_OK) return false;
    const bool operator_checks_complete = ota_boot_validation_screen_active.load() &&
        ota_boot_validation_proof.complete(ota_boot_validation_ui_boot_id);
    const bool healthy = operator_checks_complete && lv_scr_act() != nullptr &&
        esp_lv_adapter_get_frame_count() > ota_health_frame_baseline &&
        storage_manager.isReady() && !storage_manager.hasIncompleteTransactions() &&
        activity_storage_startup_result == ActivityStorageResult::OK &&
        activity_claim_startup_result == ActivityClaimStorageResult::OK;
    esp_lv_adapter_unlock();
    return healthy;
}

bool ota_prepare_boot_storage()
{
    if (!ota_maintenance_active.load() || ota_background_io_mutex == nullptr ||
        xSemaphoreTake(ota_background_io_mutex, pdMS_TO_TICKS(2000)) != pdTRUE) return false;
    const bool ready = storage_manager.prepareFilesystemForBootConfirmation();
    xSemaphoreGive(ota_background_io_mutex);
    return ready;
}

void boot_apply_value(lv_obj_t *object, int32_t value)
{
    if (object == nullptr) return;
    lv_bar_set_value(object, value, LV_ANIM_OFF);
    // Celeste mientras avanza; el ultimo tramo pasa al naranja de la marca.
    lv_obj_set_style_bg_color(object, lv_color_hex(value >= 85 ? 0xFF7E00 : 0x00ACE4), LV_PART_INDICATOR);
}

void boot_progress_animation_exec(void *object, int32_t value)
{
    boot_apply_value(static_cast<lv_obj_t *>(object), value);
    boot_bar_current_value = static_cast<uint8_t>(value);
    if (boot_percent_label) {
        char percent_text[8];
        snprintf(percent_text, sizeof(percent_text), "%u%%", static_cast<unsigned>(value));
        lv_label_set_text(boot_percent_label, percent_text);
    }
}

void set_boot_progress(uint8_t percent, const char *message)
{
    if (percent > 100) percent = 100;
    if (percent < boot_progress_state.percent) return;

    const bool message_changed = strcmp(boot_progress_state.message, message) != 0;
    if (percent == boot_progress_state.percent && !message_changed) return;

    boot_progress_state.percent = percent;
    strncpy(boot_progress_state.message, message, sizeof(boot_progress_state.message) - 1);
    boot_progress_state.message[sizeof(boot_progress_state.message) - 1] = '\0';
    Serial.printf("[Boot] %u%% %s\n", static_cast<unsigned>(percent), message);

    if (!boot_adapter_started || boot_progress_bar == nullptr) return;
    if (esp_lv_adapter_lock(1000) != ESP_OK) return;

    lv_label_set_text(boot_state_label, boot_progress_state.message);
    esp_lv_adapter_unlock();
}

void update_boot_detail();

// La barra sigue el avance real, pero sin pasar de una rampa lineal: llena en BOOT_MIN_SPLASH_MS.
void boot_display_tick(lv_timer_t *)
{
    if (boot_progress_bar == nullptr) return;
    const uint32_t elapsed = millis() - boot_splash_started_ms;
    const uint32_t ramp = elapsed >= BOOT_MIN_SPLASH_MS ? 100 : elapsed * 100 / BOOT_MIN_SPLASH_MS;
    const uint32_t shown = ramp < boot_progress_state.percent ? ramp : boot_progress_state.percent;
    if (shown != boot_bar_current_value) boot_progress_animation_exec(boot_progress_bar, static_cast<int32_t>(shown));
}

// Franja diagonal en una esquina: banda entre x+y=a y x+y=b (esquina superior izquierda), o su espejo.
void boot_stripe(lv_obj_t *parent, bool top_left, int a, int b, uint32_t color)
{
    // Se dibuja como una linea gruesa de 45 grados; el objeto es mas grande que la pantalla para que los extremos
    // queden fuera y no dejen huecos triangulares en los bordes.
    const int center = (a + b) / 2;
    const int span = 700;
    lv_obj_t *line = lv_line_create(parent);
    static lv_point_t points[8][2];
    static uint8_t used = 0;
    lv_point_t *p = points[used++ % 8];
    constexpr int OFFSET = 300;
    if (top_left) {
        p[0] = {static_cast<lv_coord_t>(OFFSET - 100), static_cast<lv_coord_t>(OFFSET + center + 100)};
        p[1] = {static_cast<lv_coord_t>(OFFSET + center + 100), static_cast<lv_coord_t>(OFFSET - 100)};
    } else {
        const int cx = SCREEN_WIDTH, cy = SCREEN_HEIGHT;
        p[0] = {static_cast<lv_coord_t>(OFFSET + cx + 100), static_cast<lv_coord_t>(OFFSET + cy - center - 100)};
        p[1] = {static_cast<lv_coord_t>(OFFSET + cx - center - 100), static_cast<lv_coord_t>(OFFSET + cy + 100)};
    }
    lv_line_set_points(line, p, 2);
    lv_obj_set_size(line, SCREEN_WIDTH + 2 * OFFSET, SCREEN_HEIGHT + 2 * OFFSET + span);
    lv_obj_set_pos(line, -OFFSET, -OFFSET);
    lv_obj_set_style_line_width(line, static_cast<lv_coord_t>((b - a) * 707 / 1000), 0);
    lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(line, false, 0);
    lv_obj_clear_flag(line, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
}

void boot_fade_exec(void *object, int32_t value)
{
    lv_obj_t *target = static_cast<lv_obj_t *>(object);
    if (lv_obj_check_type(target, &lv_img_class)) lv_obj_set_style_img_opa(target, static_cast<lv_opa_t>(value), 0);
    else lv_obj_set_style_opa(target, static_cast<lv_opa_t>(value), 0);
}

// Aparece con fundido: `delay` y `duration` en ms desde que se crea la pantalla.
void boot_fade_in(lv_obj_t *object, uint32_t delay, uint32_t duration)
{
    boot_fade_exec(object, 0);
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, object);
    lv_anim_set_exec_cb(&animation, boot_fade_exec);
    lv_anim_set_values(&animation, 0, 255);
    lv_anim_set_time(&animation, duration);
    lv_anim_set_delay(&animation, delay);
    lv_anim_set_path_cb(&animation, lv_anim_path_ease_out);
    lv_anim_start(&animation);
}

void create_boot_splash()
{
    constexpr uint32_t NAVY_INK = 0x0F2A5C;
    boot_splash_screen = lv_obj_create(nullptr);
    lv_obj_remove_style_all(boot_splash_screen);
    lv_obj_set_size(boot_splash_screen, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(boot_splash_screen, lv_color_hex(0xE6F4FD), 0);  // celeste muy claro, igual en tema claro u oscuro
    lv_obj_set_style_bg_opa(boot_splash_screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(boot_splash_screen, LV_OBJ_FLAG_SCROLLABLE);

    // Franjas diagonales en las esquinas superior izquierda e inferior derecha (marino, celeste y naranja).
    for (int corner = 0; corner < 2; ++corner) {
        const bool top_left = corner == 0;
        boot_stripe(boot_splash_screen, top_left, 0, 120, 0x0A1F4B);
        boot_stripe(boot_splash_screen, top_left, 132, 190, 0x00ACE4);
        boot_stripe(boot_splash_screen, top_left, 206, 232, 0xFF7E00);
    }

    lv_obj_t *mark = lv_img_create(boot_splash_screen);
    lv_img_set_src(mark, &banco_ui::art::arranque_marca_edukdata);
    lv_obj_align(mark, LV_ALIGN_TOP_MID, 0, 46);
    boot_fade_in(mark, 100, 700);
    lv_obj_t *word = lv_img_create(boot_splash_screen);
    lv_img_set_src(word, &banco_ui::art::arranque_palabra_edukdata);
    lv_obj_align(word, LV_ALIGN_TOP_MID, 0, 176);
    boot_fade_in(word, 900, 500);

    // Todo lo que informa el avance aparece despues del logo.
    lv_obj_t *info = lv_obj_create(boot_splash_screen);
    lv_obj_remove_style_all(info);
    lv_obj_set_size(info, SCREEN_WIDTH, 190);
    lv_obj_set_pos(info, 0, 270);
    lv_obj_clear_flag(info, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    boot_fade_in(info, 1400, 400);

    boot_progress_bar = lv_bar_create(info);
    lv_obj_set_size(boot_progress_bar, 460, 14);
    lv_obj_align(boot_progress_bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_bar_set_range(boot_progress_bar, 0, 100);
    lv_obj_set_style_bg_color(boot_progress_bar, lv_color_hex(0xC9D6E3), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(boot_progress_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(boot_progress_bar, 7, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(boot_progress_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(boot_progress_bar, 7, LV_PART_INDICATOR);
    boot_bar_current_value = 0;
    boot_apply_value(boot_progress_bar, 0);

    boot_percent_label = lv_label_create(info);
    lv_label_set_text(boot_percent_label, "0%");
    lv_obj_set_style_text_font(boot_percent_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(boot_percent_label, lv_color_hex(NAVY_INK), 0);
    lv_obj_set_width(boot_percent_label, 60);
    lv_obj_set_style_text_align(boot_percent_label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_pos(boot_percent_label, 640, -2);

    boot_state_label = lv_label_create(info);
    lv_label_set_text(boot_state_label, boot_progress_state.message[0] != '\0' ? boot_progress_state.message : "Cargando...");
    lv_obj_set_style_text_font(boot_state_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(boot_state_label, lv_color_hex(NAVY_INK), 0);
    lv_label_set_long_mode(boot_state_label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(boot_state_label, 560);
    lv_obj_set_style_text_align(boot_state_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(boot_state_label, LV_ALIGN_TOP_MID, 0, 28);

    // Una sola fila con lo que se verifica; cada uno recibe su palomita al quedar listo.
    static const char *const check_names[BOOT_CHECK_COUNT] = {"Wi-Fi", "Hora", "Almacenamiento", "NFC"};
    lv_obj_t *row = lv_obj_create(info);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 760, 30);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 78);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 36, 0);
    for (uint8_t i = 0; i < BOOT_CHECK_COUNT; ++i) {
        lv_obj_t *chip = lv_obj_create(row);
        lv_obj_remove_style_all(chip);
        lv_obj_set_size(chip, LV_SIZE_CONTENT, 28);
        lv_obj_clear_flag(chip, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(chip, 8, 0);
        boot_check_icon[i] = lv_label_create(chip);
        lv_obj_set_style_text_font(boot_check_icon[i], &lv_font_montserrat_16, 0);
        boot_check_text[i] = lv_label_create(chip);
        lv_label_set_text(boot_check_text[i], check_names[i]);
        lv_obj_set_style_text_font(boot_check_text[i], &banco_escolar_font_16, 0);
        boot_check_state[i] = -1;
    }
    update_boot_detail();

    boot_display_timer = lv_timer_create(boot_display_tick, 100, nullptr);
    boot_splash_active = true;
    lv_scr_load(boot_splash_screen);
    boot_splash_started_ms = millis();
}

void refresh_ota_boot_validation_status()
{
    if (ota_boot_validation_screen_status != nullptr) {
        lv_label_set_text(ota_boot_validation_screen_status,
            ota_boot_validation_proof.screenAcknowledged()
                ? "Pantalla: operador confirmó que la interfaz se ve correctamente"
                : "Pantalla: pendiente de confirmación visual del operador");
    }
    if (ota_boot_validation_touch_status != nullptr) {
        lv_label_set_text(ota_boot_validation_touch_status,
            ota_boot_validation_proof.touchVerified()
                ? "Touch GT911: interacción registrada en este arranque"
                : "Touch GT911: pendiente de tocar el control de prueba");
    }
    if (ota_boot_validation_overall_status != nullptr) {
        const bool complete = ota_boot_validation_proof.complete(ota_boot_validation_ui_boot_id);
        lv_label_set_text(ota_boot_validation_overall_status,
            complete ? "Comprobaciones visual y táctil completas; almacenamiento aún en validación"
                     : "No habrá operaciones financieras durante esta comprobación");
        lv_obj_set_style_text_color(ota_boot_validation_overall_status,
            lv_color_hex(complete ? GREEN : DANGER), 0);
    }
}

void ota_boot_validation_button_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *context = static_cast<OtaBootValidationButtonContext *>(lv_event_get_user_data(event));
    if (context == nullptr) return;

    const bool recorded = context->acknowledge_screen
        ? ota_boot_validation_proof.acknowledgeScreen(context->boot_id)
        : ota_boot_validation_proof.verifyTouch(context->boot_id);
    if (!recorded) return;

    Serial.printf("[OTA-BOOT-CHECK] boot=%08lx screen=%u touch=%u\n",
        static_cast<unsigned long>(context->boot_id),
        ota_boot_validation_proof.screenAcknowledged() ? 1U : 0U,
        ota_boot_validation_proof.touchVerified() ? 1U : 0U);
    refresh_ota_boot_validation_status();
}

void create_ota_boot_validation_screen(uint32_t boot_id)
{
    ota_boot_validation_ui_boot_id = boot_id;
    ota_boot_screen_ack_context = {boot_id, true};
    ota_boot_touch_test_context = {boot_id, false};

    ota_boot_validation_screen = lv_obj_create(nullptr);
    lv_obj_remove_style_all(ota_boot_validation_screen);
    lv_obj_set_size(ota_boot_validation_screen, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(ota_boot_validation_screen, lv_color_hex(theme_palette().background), 0);
    lv_obj_set_style_bg_opa(ota_boot_validation_screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(ota_boot_validation_screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(ota_boot_validation_screen);
    lv_label_set_text(title, "Comprobación del firmware");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_26, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(NAVY), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 36);

    lv_obj_t *instruction = lv_label_create(ota_boot_validation_screen);
    lv_label_set_text(instruction,
        "La imagen aún no está confirmada. Las funciones financieras permanecen bloqueadas.\n"
        "Si puedes leer esta interfaz, confirma la pantalla y después prueba el touch.");
    lv_obj_set_style_text_font(instruction, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(instruction, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_width(instruction, 740);
    lv_obj_set_style_text_align(instruction, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(instruction, LV_ALIGN_TOP_MID, 0, 92);

    lv_obj_t *screen_ack = lv_btn_create(ota_boot_validation_screen);
    lv_obj_set_size(screen_ack, 520, 64);
    lv_obj_align(screen_ack, LV_ALIGN_TOP_MID, 0, 170);
    lv_obj_set_style_bg_color(screen_ack, lv_color_hex(BLUE), LV_PART_MAIN);
    lv_obj_set_style_radius(screen_ack, 12, LV_PART_MAIN);
    lv_obj_add_event_cb(screen_ack, ota_boot_validation_button_event, LV_EVENT_CLICKED,
                        &ota_boot_screen_ack_context);
    lv_obj_t *screen_ack_label = lv_label_create(screen_ack);
    lv_label_set_text(screen_ack_label, "Confirmo que la pantalla se ve correctamente");
    lv_obj_set_style_text_font(screen_ack_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(screen_ack_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(screen_ack_label);

    lv_obj_t *touch_test = lv_btn_create(ota_boot_validation_screen);
    lv_obj_set_size(touch_test, 520, 72);
    lv_obj_align(touch_test, LV_ALIGN_TOP_MID, 0, 254);
    lv_obj_set_style_bg_color(touch_test, lv_color_hex(GREEN), LV_PART_MAIN);
    lv_obj_set_style_radius(touch_test, 12, LV_PART_MAIN);
    lv_obj_add_event_cb(touch_test, ota_boot_validation_button_event, LV_EVENT_CLICKED,
                        &ota_boot_touch_test_context);
    lv_obj_t *touch_label = lv_label_create(touch_test);
    lv_label_set_text(touch_label, "Tocar aquí para probar el touch");
    lv_obj_set_style_text_font(touch_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(touch_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(touch_label);

    ota_boot_validation_screen_status = lv_label_create(ota_boot_validation_screen);
    lv_obj_set_style_text_font(ota_boot_validation_screen_status, &banco_escolar_font_16, 0);
    lv_obj_set_width(ota_boot_validation_screen_status, 760);
    lv_obj_set_style_text_align(ota_boot_validation_screen_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ota_boot_validation_screen_status, LV_ALIGN_TOP_MID, 0, 350);

    ota_boot_validation_touch_status = lv_label_create(ota_boot_validation_screen);
    lv_obj_set_style_text_font(ota_boot_validation_touch_status, &banco_escolar_font_16, 0);
    lv_obj_set_width(ota_boot_validation_touch_status, 760);
    lv_obj_set_style_text_align(ota_boot_validation_touch_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ota_boot_validation_touch_status, LV_ALIGN_TOP_MID, 0, 380);

    ota_boot_validation_overall_status = lv_label_create(ota_boot_validation_screen);
    lv_obj_set_style_text_font(ota_boot_validation_overall_status, &banco_escolar_font_16, 0);
    lv_obj_set_width(ota_boot_validation_overall_status, 760);
    lv_obj_set_style_text_align(ota_boot_validation_overall_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ota_boot_validation_overall_status, LV_ALIGN_TOP_MID, 0, 425);

    refresh_ota_boot_validation_status();
    lv_scr_load(ota_boot_validation_screen);
}

const char *sd_boot_status_text()
{
    switch (sd_boot_status(sd_manager.state())) {
        case SdBootStatus::CHECKING: return "MicroSD: comprobando";
        case SdBootStatus::AVAILABLE: return "MicroSD: disponible";
        case SdBootStatus::UNAVAILABLE: return "MicroSD: no disponible";
    }
    return "MicroSD: no disponible";
}

NfcState nfc_get_state();

void update_boot_detail()
{
    if (boot_check_icon[0] == nullptr) return;
    const bool wifi_connected = wifi_manager.state() == WiFiState::CONNECTED;
    const SdBootStatus sd = sd_boot_status(sd_manager.state());
    const NfcState nfc = nfc_get_state();
    const int8_t next[BOOT_CHECK_COUNT] = {
        wifi_connected ? int8_t{1} : (boot_wifi_resolved ? int8_t{2} : int8_t{0}),
        time_manager.isSynchronized() ? int8_t{1} : (boot_wifi_resolved ? int8_t{2} : int8_t{0}),
        sd == SdBootStatus::AVAILABLE ? int8_t{1} : (sd == SdBootStatus::UNAVAILABLE ? int8_t{2} : int8_t{0}),
        !PN532_ENABLED ? int8_t{2}
            : ((nfc == NFC_READY || nfc == NFC_CARD_DETECTED) ? int8_t{1}
               : (nfc == NFC_NO_DEVICE ? int8_t{2} : int8_t{0})),
    };
    for (uint8_t i = 0; i < BOOT_CHECK_COUNT; ++i) {
        if (next[i] == boot_check_state[i]) continue;
        boot_check_state[i] = next[i];
        const bool ok = next[i] == 1;
        const bool failed = next[i] == 2;
        lv_label_set_text(boot_check_icon[i], ok ? LV_SYMBOL_OK : (failed ? LV_SYMBOL_WARNING : LV_SYMBOL_REFRESH));
        // La pantalla de arranque tiene fondo claro fijo: colores propios, no los del tema.
        lv_obj_set_style_text_color(boot_check_icon[i], lv_color_hex(ok ? 0x2E9E5B : (failed ? 0xC98A00 : 0x5B6B86)), 0);
        lv_obj_set_style_text_color(boot_check_text[i], lv_color_hex(ok ? 0x0F2A5C : 0x5B6B86), 0);
    }
}

void register_student_activity()
{
    last_student_activity_ms = millis();
}

bool is_master_context_active()
{
    switch (pantalla_actual) {
        case PANTALLA_MASTER_MENU:
        case PANTALLA_ACTIVITY_SETUP:
        case PANTALLA_ACTIVITY_STUDENTS:
        case PANTALLA_ACTIVITY_KEYPAD:
        case PANTALLA_ACTIVITY_READY:
        case PANTALLA_ACTIVITY_SESSIONS:
        case PANTALLA_ACTIVITY_DETAIL:
        case PANTALLA_ACTIVITY_CLAIM:
        case PANTALLA_ACTIVITY_CLAIM_CONFIRM:
        case PANTALLA_ACTIVITY_CLAIMS:
            return true;
        default:
            return false;
    }
}

void session_timeout_timer(lv_timer_t *timer)
{
    (void)timer;
    // La espera de tarjeta y las pantallas del alumno tienen su propio temporizador.
    if (pantalla_actual == PANTALLA_TARJETA || is_student_session_screen(pantalla_actual)) return;
    const uint32_t idle_ms = lv_disp_get_inactive_time(nullptr);
    if (pantalla_actual == PANTALLA_ACCESO) {
        if (idle_ms >= LOGIN_IDLE_LIMIT_MS) mostrar_pantalla(PANTALLA_ESPERA);
        return;
    }
    if (teacher_session) {
        if (idle_ms >= TEACHER_IDLE_LIMIT_MS && !terminal_capture_busy()) mostrar_pantalla(PANTALLA_ESPERA);
        return;
    }
    if (is_master_context_active()) return;
    if (pantalla_actual < PANTALLA_ALUMNO || pantalla_actual == PANTALLA_ESPERA ||
        (pantalla_actual >= PANTALLA_CONFIGURACION && pantalla_actual <= PANTALLA_STORAGE_CONFIRMAR_FINAL)) return;
    const uint32_t timeout_ms = SESSION_TIMEOUT_SECONDS * 1000UL;
    if (millis() - last_student_activity_ms >= timeout_ms) {
        transfer_sender_id = 0; transfer_receiver_id = 0; transfer_amount = 0; transfer_receiver_detected = false; transfer_balance_warning = false; transfer_keypad_buffer[0] = '\0';
        mostrar_pantalla(PANTALLA_ESPERA);
    }
}

void nfc_set_state(NfcState state)
{
    portENTER_CRITICAL(&nfc_mux);
    nfc_state = state;
    portEXIT_CRITICAL(&nfc_mux);
}

NfcState nfc_get_state()
{
    portENTER_CRITICAL(&nfc_mux);
    const NfcState state = nfc_state;
    portEXIT_CRITICAL(&nfc_mux);
    return state;
}

uint32_t nfc_get_detection_serial()
{
    portENTER_CRITICAL(&nfc_mux);
    const uint32_t serial = nfc_detection_serial;
    portEXIT_CRITICAL(&nfc_mux);
    return serial;
}

void nfc_copy_uid(const uint8_t *uid, uint8_t uid_length)
{
    portENTER_CRITICAL(&nfc_mux);
    nfc_uid_length = uid_length > sizeof(nfc_uid) ? sizeof(nfc_uid) : uid_length;
    memcpy(nfc_uid, uid, nfc_uid_length);
    ++nfc_detection_serial;
    nfc_state = NFC_CARD_DETECTED;
    portEXIT_CRITICAL(&nfc_mux);
}

void nfc_get_uid(uint8_t *uid, uint8_t *uid_length)
{
    portENTER_CRITICAL(&nfc_mux);
    *uid_length = nfc_uid_length;
    memcpy(uid, nfc_uid, nfc_uid_length);
    portEXIT_CRITICAL(&nfc_mux);
}

void nfc_task(void *parameter)
{
    (void)parameter;
    // Adafruit PN532 1.3.4 HSU uses HardwareSerial and 115200 baud.
    // This test does not drive PN532 reset; the local 1.3.4 fork handles -1 safely.
    Serial0.begin(PN532_UART_BAUD, SERIAL_8N1, PN532_UART_RX, PN532_UART_TX);
    pn532 = new Adafruit_PN532(-1, &Serial0);
    bool initialized = false;
    bool no_reader_logged = false;
    uint32_t next_init_attempt = 0;
    uint32_t no_card_since = 0;

    for (;;) {
        const uint32_t now = millis();

        if (!initialized) {
            if (now < next_init_attempt) {
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }

            pn532->begin();
            const uint32_t firmware = pn532->getFirmwareVersion();
            if (firmware == 0 || !pn532->SAMConfig()) {
                nfc_set_state(NFC_NO_DEVICE);
                if (!no_reader_logged) {
                    Serial.println("[PN532] No se detecta el lector NFC; se reintentará.");
                    no_reader_logged = true;
                }
                next_init_attempt = millis() + 2000;
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }

            // Limita cada sondeo para que la tarea NFC nunca bloquee LVGL.
            pn532->setPassiveActivationRetries(0x01);
            initialized = true;
            no_reader_logged = false;
            nfc_set_state(NFC_READY);
            Serial.printf("[PN532] Lector NFC detectado (firmware 0x%08lX).\n",
                          static_cast<unsigned long>(firmware));
        }

        uint8_t uid[10] = {};
        uint8_t uid_length = 0;
        // Una respuesta atrasada del sondeo anterior desfasaria las lecturas siguientes.
        while (Serial0.available()) Serial0.read();
        const bool card_found = pn532->readPassiveTargetID(
            PN532_MIFARE_ISO14443A, uid, &uid_length, 120);

        if (card_found) {
            no_card_since = 0;
            if (!nfc_card_latched) {
                nfc_card_latched = true;
                nfc_latched_ms = millis();
                nfc_copy_uid(uid, uid_length);
                Serial.println("[PN532] Tarjeta leida.");
            }
        } else if (nfc_card_latched) {
            if (no_card_since == 0) no_card_since = millis();
            if (millis() - no_card_since >= 1000) {
                nfc_card_latched = false;
                nfc_set_state(NFC_READY);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(40));
    }
}

void set_panel_style(lv_obj_t *object, lv_color_t color, lv_coord_t radius)
{
    lv_obj_set_style_bg_color(object, color, 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(object, radius, 0);
}

lv_obj_t *make_shape(lv_obj_t *parent, lv_coord_t width, lv_coord_t height,
                     uint32_t color, lv_coord_t radius);

void apply_arcade_panel_style(lv_obj_t *object, uint32_t background, lv_coord_t radius,
                              uint32_t accent = 0x000000, bool accented = true)
{
    set_panel_style(object, lv_color_hex(background), radius);
    lv_obj_set_style_border_width(object, 1, 0);
    lv_obj_set_style_border_color(object, lv_color_hex(accented ? accent : theme_palette().border), 0);
    lv_obj_set_style_shadow_width(object, 0, 0);
}

void apply_student_surface_style(lv_obj_t *object, lv_coord_t radius = 16)
{
    set_panel_style(object, lv_color_hex(theme_palette().surface), radius);
    lv_obj_set_style_border_width(object, 1, 0);
    lv_obj_set_style_border_color(object, lv_color_hex(theme_palette().border), 0);
    lv_obj_set_style_shadow_width(object, 0, 0);
}

void apply_arcade_header_style(lv_obj_t *header)
{
    set_panel_style(header, lv_color_hex(NAVY), 0);
    lv_obj_set_style_border_side(header, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(header, 3, 0);
    lv_obj_set_style_border_color(header, lv_color_hex(CYAN), 0);
}

void apply_arcade_button_style(lv_obj_t *button, uint32_t background, uint32_t accent, bool enabled = true)
{
    set_panel_style(button, lv_color_hex(theme_palette().surface), 12);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(enabled ? background : 0xEAF4FC), 0);
    lv_obj_set_style_border_color(button,
                                  lv_color_hex(enabled ? accent : theme_palette().border), 0);
    lv_obj_set_style_opa(button, enabled ? LV_OPA_COVER : LV_OPA_70, 0);
}

void apply_primary_button_style(lv_obj_t *button, bool enabled = true)
{
    set_panel_style(button, lv_color_hex(enabled ? BLUE : 0xEAF4FC), 12);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(enabled ? BLUE : theme_palette().border), 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    if (!enabled) lv_obj_set_style_opa(button, LV_OPA_70, 0);
}

void apply_danger_button_style(lv_obj_t *button)
{
    set_panel_style(button, lv_color_hex(current_theme == AppTheme::DARK ? 0x3B2C3A : 0xFCEEF1), 12);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(DANGER), 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
}

void apply_button_variant(lv_obj_t *button, ButtonVariant variant, bool enabled = true)
{
    if (!enabled) {
        apply_primary_button_style(button, false);
    } else if (variant == ButtonVariant::PRIMARY) {
        apply_primary_button_style(button, true);
    } else if (variant == ButtonVariant::DANGER) {
        apply_danger_button_style(button);
    } else {
        apply_arcade_button_style(button, 0xEAF4FC, BLUE, true);
    }
}

void apply_arcade_badge_style(lv_obj_t *badge, uint32_t background, uint32_t accent)
{
    apply_arcade_panel_style(badge, background, 12, accent, true);
    lv_obj_set_style_shadow_width(badge, 0, 0);
}

void button_press_zoom_exec(void *object, int32_t value)
{
    lv_obj_set_style_transform_zoom(static_cast<lv_obj_t *>(object),
                                    static_cast<lv_coord_t>(value), 0);
}

bool button_feedback_uses_outline(lv_obj_t *button)
{
    const uint64_t layer_bytes =
        static_cast<uint64_t>(lv_obj_get_width(button) + 10) *
        static_cast<uint64_t>(lv_obj_get_height(button) + 10) * sizeof(lv_color_t);
    return layer_bytes >= LV_MEM_SIZE / 2U;
}

void start_button_press_feedback(lv_obj_t *button)
{
    if (button_feedback_uses_outline(button)) {
        lv_obj_set_style_border_width(button, 2, 0);
        lv_obj_set_style_border_color(button, lv_color_hex(ELECTRIC_BLUE), 0);
        return;
    }

    lv_anim_del(button, button_press_zoom_exec);
    lv_anim_t feedback;
    lv_anim_init(&feedback);
    lv_anim_set_var(&feedback, button);
    lv_anim_set_values(&feedback, 256, 250);
    lv_anim_set_time(&feedback, BUTTON_PRESS_FEEDBACK_MS / 2U);
    lv_anim_set_playback_time(&feedback, BUTTON_PRESS_FEEDBACK_MS - BUTTON_PRESS_FEEDBACK_MS / 2U);
    lv_anim_set_path_cb(&feedback, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&feedback, button_press_zoom_exec);
    lv_anim_start(&feedback);
}

void end_button_press_feedback(lv_obj_t *button)
{
    if (button_feedback_uses_outline(button)) {
        lv_obj_set_style_border_width(button, 1, 0);
        lv_obj_set_style_border_color(button, lv_color_hex(theme_palette().border), 0);
        return;
    }
    lv_anim_del(button, button_press_zoom_exec);
    lv_obj_set_style_transform_zoom(button, 256, 0);
}

void arcade_button_feedback_event(lv_event_t *event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t *target = lv_event_get_target(event);
    if (code == LV_EVENT_PRESSED) {
        start_button_press_feedback(target);
    } else if (code == LV_EVENT_PRESS_LOST) {
        end_button_press_feedback(target);
    } else if (code == LV_EVENT_RELEASED) {
        if (button_feedback_uses_outline(target)) end_button_press_feedback(target);
    }
}

lv_obj_t *create_arcade_marker(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                               lv_coord_t width, uint32_t color)
{
    lv_obj_t *marker = make_shape(parent, width, 5, color, 2);
    lv_obj_set_pos(marker, x, y);
    return marker;
}

lv_obj_t *make_shape(lv_obj_t *parent, lv_coord_t width, lv_coord_t height, uint32_t color, lv_coord_t radius = LV_RADIUS_CIRCLE)
{
    lv_obj_t *shape = lv_obj_create(parent);
    lv_obj_remove_style_all(shape);
    lv_obj_set_size(shape, width, height);
    set_panel_style(shape, lv_color_hex(color), radius);
    return shape;
}

// ---- Acceso: pantallas de la maqueta con datos reales ----
void welcome_action_event(banco_ui::WelcomeAction action, void *)
{
    register_student_activity();
    link_card_mode = false;
    transfer_intent = action == banco_ui::WelcomeAction::OPEN_TRANSFER;
    mostrar_pantalla(action == banco_ui::WelcomeAction::OPEN_USER_LOGIN ? PANTALLA_ACCESO
                                                                        : PANTALLA_TARJETA);
}

void create_welcome_access_screen(lv_obj_t *screen)
{
    banco_ui::create_welcome_screen(screen, {welcome_action_event, nullptr}, true);
    welcome_status_ms = 0;
}

void update_welcome_access()
{
    if (welcome_status_ms != 0 && millis() - welcome_status_ms < 1000) return;
    welcome_status_ms = millis() | 1;
    const NfcState nfc = nfc_get_state();
    const bool nfc_ok = nfc == NFC_READY || nfc == NFC_CARD_DETECTED;
    const bool wifi_ok = wifi_manager.state() == WiFiState::CONNECTED;
    const SdState sd = sd_manager.state();
    const char *sd_text = sd == SdState::SD_READY ? "microSD conectada"
                        : sd == SdState::SD_UNMOUNTED ? "microSD desmontada"
                        : sd == SdState::SD_NOT_PRESENT ? "Sin microSD"
                        : sd == SdState::SD_MOUNTING ? "microSD preparando" : "microSD con error";
    banco_ui::update_welcome_status({
        nfc_ok ? "NFC listo" : nfc == NFC_NO_DEVICE ? "Sin lector NFC" : "NFC pendiente", nfc_ok,
        wifi_ok ? "Wi-Fi conectado" : "Wi-Fi sin conexi\xC3\xB3n", wifi_ok,
        sd_text, sd == SdState::SD_READY});
}

void start_teacher_session()
{
    teacher_session = true;
    teacher_view = teacher_host::View::HOME;
    teacher_finance::reset();
    teacher_activities::reset();
    teacher_evaluation::reset();
    teacher_data::reset();
    banco_ui::reset_teacher_home_page();
}

void card_wait_action_event(banco_ui::CardWaitAction action, void *)
{
    if (link_card_mode) {
        link_card_mode = false;
        mostrar_pantalla(PANTALLA_MASTER_MENU);
        return;
    }
    if (action == banco_ui::CardWaitAction::CARD_READ && card_wait_teacher) {
        start_teacher_session();
        mostrar_pantalla(PANTALLA_MASTER_MENU);
        return;
    }
    if (action == banco_ui::CardWaitAction::CARD_READ && card_wait_student != 0) {
        register_student_activity();
        // Transferir desde el inicio pide tambien la clave; la primera vez, todos la crean.
        if (transfer_intent || !access_control::has_student_code(card_wait_student)) {
            first_code_student = card_wait_student;  // abre directo el paso de su clave
            mostrar_pantalla(PANTALLA_ACCESO);
            return;
        }
        session_student_id = card_wait_student;
        mostrar_pantalla(PANTALLA_INICIO_ALUMNO);
        return;
    }
    mostrar_pantalla(PANTALLA_ESPERA);
}

void create_card_access_screen(lv_obj_t *screen)
{
    card_wait_serial = nfc_get_detection_serial();
    card_wait_teacher = false;
    card_wait_student = 0;
    card_check_ms = 0;
    // Una tarjeta acercada justo antes de abrir esta pantalla tambien cuenta.
    if (nfc_card_latched && millis() - nfc_latched_ms < 5000) nfc_card_latched = false;
    banco_ui::CardWaitActions actions;
    actions.action = card_wait_action_event;
    actions.demo = false;
    actions.title = link_card_mode ? "Vincular mi tarjeta" : transfer_intent ? "Transferir" : "Con tarjeta";
    actions.subtitle = link_card_mode ? "La tarjeta que acerques abrir\xC3\xA1 el men\xC3\xBA del maestro"
                       : transfer_intent ? "Primero tu tarjeta y despu\xC3\xA9s tu clave"
                                         : "Lector NFC";
    banco_ui::create_card_wait_screen(screen, actions);
}

void update_card_access()
{
    banco_ui::card_wait_set_reader_ready(nfc_get_state() != NFC_NO_DEVICE);
    if (card_check_ms == 0) {
        const uint32_t serial = nfc_get_detection_serial();
        if (serial == card_wait_serial) return;
        card_wait_serial = serial;
        banco_ui::card_wait_show_verifying();
        card_check_ms = millis() | 1;
        return;  // se comprueba cuando el aviso ya esta en pantalla
    }
    if (millis() - card_check_ms < CARD_CHECK_MS) return;
    card_check_ms = 0;
    uint8_t uid[10] = {};
    uint8_t length = 0;
    nfc_get_uid(uid, &length);
    if (link_card_mode) {
        if (card_registry::find_student(uid, length) != 0)
            banco_ui::card_wait_show_rejected("Esa tarjeta es de un alumno");
        else if (access_control::set_teacher_card(uid, length))
            banco_ui::card_wait_show_accepted("Tarjeta vinculada", "Ya abre el men\xC3\xBA del maestro");
        else
            banco_ui::card_wait_show_rejected("No se pudo guardar");
    } else if (access_control::is_teacher_card(uid, length)) {
        card_wait_teacher = true;
        banco_ui::card_wait_show_accepted("\xC2\xA1Tarjeta le\xC3\xAD" "da!", "Entrando como maestro");
    } else {
        const uint8_t id = card_registry::find_student(uid, length);
        if (id != 0 && student_directory::find(id) != nullptr) {
            card_wait_student = id;
            banco_ui::card_wait_show_accepted("\xC2\xA1Tarjeta le\xC3\xAD" "da!",
                                              transfer_intent ? "Ahora escribe tu clave" : "Entrando a tu cuenta");
        } else {
            card_wait_student = 0;
            banco_ui::card_wait_show_rejected("Tarjeta no registrada");
            teacher_notices::add(notice_log::Type::UNKNOWN_CARD);
        }
    }
}

banco_ui::LoginUser login_users[roster::MAX_STUDENTS + 1];

// El maestro y cada alumno tienen su propia clave de 8 digitos. La del alumno la crea el mismo
// alumno la primera vez que entra (o tras restablecerla el maestro).
bool login_needs_password(uint32_t, void *) { return true; }
bool login_has_password(uint32_t user_id, void *)
{
    return user_id == 0 ? access_control::has_teacher_code()
                        : access_control::has_student_code(static_cast<uint8_t>(user_id));
}
bool login_create_password(uint32_t user_id, const char *password, void *)
{
    return user_id == 0 ? access_control::set_teacher_code(password)
                        : access_control::set_student_code(static_cast<uint8_t>(user_id), password);
}
bool login_verify(uint32_t user_id, const char *password, void *)
{
    return user_id == 0 ? access_control::verify_teacher_code(password)
                        : access_control::verify_student_code(static_cast<uint8_t>(user_id), password);
}

void login_accepted(uint32_t user_id, void *)
{
    register_student_activity();
    if (user_id == 0) {
        change_code_mode = false;
        start_teacher_session();
        mostrar_pantalla(PANTALLA_MASTER_MENU);
        return;
    }
    session_student_id = static_cast<uint8_t>(user_id);
    student_data_open = false;  // los abre el inicio del alumno
    mostrar_pantalla(transfer_intent ? PANTALLA_ALUMNO_TRANSFERIR : PANTALLA_INICIO_ALUMNO);
    transfer_intent = false;
}

void login_locked(uint32_t user_id, void *)
{
    if (user_id != 0) {
        Serial.println("[Acceso] Tres claves incorrectas de un alumno");
        return;
    }
    Serial.println("[Acceso] Tres claves incorrectas del maestro");
    teacher_notices::add(notice_log::Type::TEACHER_LOCKOUT);
}

void login_back(void *)
{
    const bool to_menu = change_code_mode;
    change_code_mode = false;
    mostrar_pantalla(to_menu ? PANTALLA_MASTER_MENU : PANTALLA_ESPERA);
}

void create_access_screen(lv_obj_t *screen)
{
    size_t count = 0;
    login_users[count++] = {0, "Maestro", "Maestro", nullptr};
    for (size_t i = 0; !change_code_mode && i < student_directory::count() && i < roster::MAX_STUDENTS; ++i) {
        const student_directory::Student *student = student_directory::at(i);
        if (student->id != 0) login_users[count++] = {student->id, student->name, "Alumno", student->photo};
    }
    banco_ui::UserLoginActions actions;
    actions.verify = login_verify;
    actions.accepted = login_accepted;
    actions.locked = login_locked;
    actions.back = login_back;
    actions.needs_password = login_needs_password;
    actions.has_password = login_has_password;
    actions.create_password = login_create_password;
    actions.replace_password = change_code_mode;
    if (first_code_student != 0) actions.open_user_id = first_code_student;
    first_code_student = 0;
    actions.demo = false;
    actions.picker_note = student_directory::ready() ? nullptr
        : "Los alumnos a\xC3\xBAn no se han le\xC3\xAD" "do de la microSD";
    banco_ui::create_user_login_screen(screen, login_users, count, actions);
    lv_disp_trig_activity(nullptr);
}

void show_student_note(const char *message)
{
    lv_obj_t *note = lv_label_create(lv_scr_act());
    lv_label_set_text(note, message);
    lv_obj_set_style_text_font(note, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(note, lv_color_hex(banco_ui::COLOR_GOLD), 0);
    lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(note, 330);
    lv_obj_set_pos(note, 214, 410);
    lv_obj_del_delayed(note, 2500);
}

// La visualizacion elegida se recuerda por alumno en NVS.
void load_student_looks(uint8_t id)
{
    char key[8];
    snprintf(key, sizeof(key), "s%u", static_cast<unsigned>(id));
    uint8_t stored[3] = {1, 1, 1};
    Preferences preferences;
    if (preferences.begin("banco_look", true)) {
        if (preferences.getBytesLength(key) == sizeof(stored)) preferences.getBytes(key, stored, sizeof(stored));
        preferences.end();
    }
    for (uint8_t i = 0; i < 3; ++i) student_look[i] = stored[i] >= 1 && stored[i] <= 5 ? stored[i] : 1;
}

void save_student_looks(uint8_t id)
{
    char key[8];
    snprintf(key, sizeof(key), "s%u", static_cast<unsigned>(id));
    Preferences preferences;
    if (!preferences.begin("banco_look", false)) return;
    preferences.putBytes(key, student_look, sizeof(student_look));
    preferences.end();
}

void student_look_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const uintptr_t chart = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
    if (chart >= 3) return;
    student_look[chart] = static_cast<uint8_t>(student_look[chart] % 5 + 1);
    save_student_looks(session_student_id);
    mostrar_pantalla(pantalla_actual);
}

void add_student_look_button(lv_obj_t *screen, uintptr_t chart)
{
    char text[24];
    snprintf(text, sizeof(text), "Visualizaci\xC3\xB3n %u / 5", static_cast<unsigned>(student_look[chart]));
    lv_obj_t *button = banco_ui::create_button(screen, text, true);
    lv_obj_set_size(button, 230, 44);
    lv_obj_set_pos(button, 546, 400);
    banco_ui::make_button_solid(button);
    lv_obj_add_event_cb(button, student_look_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(chart));
}

void student_access_action(banco_ui::StudentHomeAction action, void *)
{
    if (!student_data_open && action != banco_ui::StudentHomeAction::LOGOUT) {
        show_student_note("No se pudieron leer tus datos");
        return;
    }
    switch (action) {
    case banco_ui::StudentHomeAction::LOGOUT: mostrar_pantalla(PANTALLA_ESPERA); break;
    case banco_ui::StudentHomeAction::ACCOUNT: mostrar_pantalla(PANTALLA_ALUMNO_CUENTA); break;
    case banco_ui::StudentHomeAction::PROGRESS: mostrar_pantalla(PANTALLA_ALUMNO_PROGRESO); break;
    case banco_ui::StudentHomeAction::GOALS: mostrar_pantalla(PANTALLA_ALUMNO_METAS); break;
    case banco_ui::StudentHomeAction::TRANSFER: mostrar_pantalla(PANTALLA_ALUMNO_TRANSFERIR); break;
    case banco_ui::StudentHomeAction::SETTINGS: mostrar_pantalla(PANTALLA_ALUMNO_CONFIG); break;
    case banco_ui::StudentHomeAction::ACHIEVEMENTS:
        show_student_note("Pronto habr\xC3\xA1 logros");
        break;
    }
}

// ---- Configuracion del alumno: cambiar contrasena y apariencia ----
// El tema que elige un alumno vale solo mientras dura su sesion: al salir vuelve el del equipo.
bool student_theme_active = false;
AppTheme device_theme_saved = AppTheme::LIGHT;

uint8_t stored_student_theme(uint8_t id)  // 0: sin eleccion, 1: claro, 2: oscuro
{
    char key[8];
    snprintf(key, sizeof(key), "t%u", static_cast<unsigned>(id));
    uint8_t value = 0;
    Preferences preferences;
    if (preferences.begin("banco_look", true)) {
        value = preferences.getUChar(key, 0);
        preferences.end();
    }
    return value <= 2 ? value : 0;
}

void store_student_theme(uint8_t id, uint8_t value)
{
    char key[8];
    snprintf(key, sizeof(key), "t%u", static_cast<unsigned>(id));
    Preferences preferences;
    if (!preferences.begin("banco_look", false)) return;
    preferences.putUChar(key, value);
    preferences.end();
}

void update_student_theme_for(Pantalla next)
{
    if (is_student_session_screen(next)) {
        if (student_theme_active || session_student_id == 0) return;
        device_theme_saved = current_theme;
        student_theme_active = true;
        const uint8_t chosen = stored_student_theme(session_student_id);
        if (chosen != 0) current_theme = chosen == 2 ? AppTheme::DARK : AppTheme::LIGHT;
    } else if (student_theme_active) {
        current_theme = device_theme_saved;
        student_theme_active = false;
    }
}

void student_settings_action(banco_ui::StudentSettingsAction action, void *)
{
    switch (action) {
    case banco_ui::StudentSettingsAction::BACK: mostrar_pantalla(PANTALLA_INICIO_ALUMNO); break;
    case banco_ui::StudentSettingsAction::PASSWORD: mostrar_pantalla(PANTALLA_ALUMNO_CLAVE); break;
    case banco_ui::StudentSettingsAction::APPEARANCE: mostrar_pantalla(PANTALLA_ALUMNO_APARIENCIA); break;
    case banco_ui::StudentSettingsAction::TIMEOUT: mostrar_pantalla(PANTALLA_ESPERA); break;
    }
}

bool student_password_verify(const char *digits, void *)
{
    return session_student_id != 0 && access_control::verify_student_code(session_student_id, digits);
}

bool student_password_save(const char *digits, void *)
{
    return session_student_id != 0 && access_control::set_student_code(session_student_id, digits);
}

void student_password_action(banco_ui::StudentPasswordAction action, void *)
{
    mostrar_pantalla(action == banco_ui::StudentPasswordAction::TIMEOUT ? PANTALLA_ESPERA : PANTALLA_ALUMNO_CONFIG);
}

void student_appearance_action(banco_ui::StudentAppearanceAction action, void *)
{
    using banco_ui::StudentAppearanceAction;
    switch (action) {
    case StudentAppearanceAction::BACK: mostrar_pantalla(PANTALLA_ALUMNO_CONFIG); return;
    case StudentAppearanceAction::TIMEOUT: mostrar_pantalla(PANTALLA_ESPERA); return;
    case StudentAppearanceAction::SET_LIGHT:
    case StudentAppearanceAction::SET_DARK:
        current_theme = action == StudentAppearanceAction::SET_DARK ? AppTheme::DARK : AppTheme::LIGHT;
        store_student_theme(session_student_id, action == StudentAppearanceAction::SET_DARK ? 2 : 1);
        break;
    case StudentAppearanceAction::NEXT_LOOK_FLUENCY:
    case StudentAppearanceAction::NEXT_LOOK_DICTATION:
    case StudentAppearanceAction::NEXT_LOOK_COMPREHENSION: {
        const uint8_t chart = action == StudentAppearanceAction::NEXT_LOOK_FLUENCY     ? 0
                              : action == StudentAppearanceAction::NEXT_LOOK_DICTATION ? 1
                                                                                       : 2;
        student_look[chart] = static_cast<uint8_t>(student_look[chart] % 5 + 1);
        save_student_looks(session_student_id);
        break;
    }
    }
    mostrar_pantalla(PANTALLA_ALUMNO_APARIENCIA);
}

void create_student_access_home(lv_obj_t *screen)
{
    const student_directory::Student *student = student_directory::find(session_student_id);
    // open() vuelve a leer saldo, movimientos y datos academicos del alumno.
    student_data_open = student_view::open(session_student_id);
    load_student_looks(session_student_id);
    banco_ui::StudentHomeInfo info = {student ? student->name : "Alumno",
                                      student ? student->grade_text : "",
                                      student_data_open ? student_view::balance_text() : "--"};
    info.photo = student ? student->photo : nullptr;
    banco_ui::create_student_home_screen(screen, info, {student_access_action, nullptr});
}

void student_account_action(banco_ui::StudentAccountAction action, void *)
{
    mostrar_pantalla(action == banco_ui::StudentAccountAction::BACK ? PANTALLA_INICIO_ALUMNO : PANTALLA_ESPERA);
}

void student_progress_action(banco_ui::StudentProgressAction action, void *)
{
    switch (action) {
    case banco_ui::StudentProgressAction::BACK: mostrar_pantalla(PANTALLA_INICIO_ALUMNO); break;
    case banco_ui::StudentProgressAction::OPEN_FLUENCY: mostrar_pantalla(PANTALLA_ALUMNO_FLUIDEZ); break;
    case banco_ui::StudentProgressAction::OPEN_DICTATION: mostrar_pantalla(PANTALLA_ALUMNO_DICTADO); break;
    case banco_ui::StudentProgressAction::OPEN_COMPREHENSION: mostrar_pantalla(PANTALLA_ALUMNO_COMPRENSION); break;
    case banco_ui::StudentProgressAction::TIMEOUT: mostrar_pantalla(PANTALLA_ESPERA); break;
    }
}

void student_fluency_action(banco_ui::StudentFluencyAction action, void *)
{
    if (action == banco_ui::StudentFluencyAction::BACK) mostrar_pantalla(PANTALLA_ALUMNO_PROGRESO);
    else if (action == banco_ui::StudentFluencyAction::TIMEOUT) mostrar_pantalla(PANTALLA_ESPERA);
    else {
        student_view::step_fluency_month(action == banco_ui::StudentFluencyAction::PREVIOUS_MONTH ? -1 : 1);
        mostrar_pantalla(PANTALLA_ALUMNO_FLUIDEZ);
    }
}

void student_dictation_action(banco_ui::StudentDictationAction action, void *)
{
    if (action == banco_ui::StudentDictationAction::BACK) mostrar_pantalla(PANTALLA_ALUMNO_PROGRESO);
    else if (action == banco_ui::StudentDictationAction::TIMEOUT) mostrar_pantalla(PANTALLA_ESPERA);
    else {
        student_view::step_dictation_month(action == banco_ui::StudentDictationAction::PREVIOUS_MONTH ? -1 : 1);
        mostrar_pantalla(PANTALLA_ALUMNO_DICTADO);
    }
}

void student_comprehension_action(banco_ui::StudentComprehensionAction action, void *)
{
    if (action == banco_ui::StudentComprehensionAction::BACK) mostrar_pantalla(PANTALLA_ALUMNO_PROGRESO);
    else if (action == banco_ui::StudentComprehensionAction::TIMEOUT) mostrar_pantalla(PANTALLA_ESPERA);
    else {
        student_view::step_term(action == banco_ui::StudentComprehensionAction::PREVIOUS_TERM ? -1 : 1);
        mostrar_pantalla(PANTALLA_ALUMNO_COMPRENSION);
    }
}

void student_goals_action(banco_ui::StudentGoalsAction action, void *)
{
    mostrar_pantalla(action == banco_ui::StudentGoalsAction::BACK ? PANTALLA_INICIO_ALUMNO : PANTALLA_ESPERA);
}

// Transferir: salidas de la pantalla hacia el resto del firmware.
void transfer_home() { mostrar_pantalla(PANTALLA_INICIO_ALUMNO); }
void transfer_redraw() { mostrar_pantalla(PANTALLA_ALUMNO_TRANSFERIR); }
void transfer_logout() { mostrar_pantalla(PANTALLA_ESPERA); }

void transfer_back_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) mostrar_pantalla(PANTALLA_INICIO_ALUMNO);
}

// Si no se puede leer la cuenta, una pantalla sencilla en lugar de dejarla en blanco.
void create_transfer_unavailable(lv_obj_t *screen)
{
    banco_ui::style_screen(screen);
    banco_ui::create_page_heading(screen, "Transferir", "No se pudo abrir ahora");
    lv_obj_t *text = banco_ui::create_label(screen, "No se pudieron leer tus datos. Avisa al maestro.",
                                            banco_ui::COLOR_GOLD);
    lv_obj_set_width(text, 600);
    lv_obj_set_pos(text, 28, 130);
    lv_obj_t *back = banco_ui::create_button(screen, "Regresar", true);
    lv_obj_set_size(back, 160, 44);
    lv_obj_set_pos(back, 24, 400);
    banco_ui::make_button_solid(back);
    lv_obj_add_event_cb(back, transfer_back_event, LV_EVENT_CLICKED, nullptr);
}

// Solo se llega a estas pantallas desde el inicio del alumno, que ya abrio sus datos.
void create_student_session_screen(lv_obj_t *screen, Pantalla pantalla)
{
    switch (pantalla) {
    case PANTALLA_ALUMNO_CUENTA:
        banco_ui::create_student_account_screen(screen, student_view::account(), {student_account_action, nullptr});
        break;
    case PANTALLA_ALUMNO_PROGRESO:
        banco_ui::create_student_progress_screen(screen, student_view::progress(), {student_progress_action, nullptr});
        break;
    case PANTALLA_ALUMNO_FLUIDEZ:
        banco_ui::create_student_fluency_screen(screen, student_view::fluency(student_look[0]),
                                                {student_fluency_action, nullptr});
        add_student_look_button(screen, 0);
        break;
    case PANTALLA_ALUMNO_DICTADO:
        banco_ui::create_student_dictation_screen(screen, student_view::dictation(student_look[1]),
                                                  {student_dictation_action, nullptr});
        add_student_look_button(screen, 1);
        break;
    case PANTALLA_ALUMNO_COMPRENSION:
        banco_ui::create_student_comprehension_screen(screen, student_view::comprehension(student_look[2]),
                                                      {student_comprehension_action, nullptr});
        add_student_look_button(screen, 2);
        break;
    case PANTALLA_ALUMNO_METAS:
        banco_ui::create_student_goals_screen(screen, student_view::goals(), {student_goals_action, nullptr});
        break;
    case PANTALLA_ALUMNO_TRANSFERIR:
        if (!student_transfer::create(screen, session_student_id,
                                      {transfer_home, transfer_redraw, transfer_logout}))
            create_transfer_unavailable(screen);
        break;
    case PANTALLA_ALUMNO_CONFIG:
        banco_ui::create_student_settings_screen(screen, {student_settings_action, nullptr});
        break;
    case PANTALLA_ALUMNO_CLAVE:
        banco_ui::create_student_password_screen(
            screen, {student_password_verify, student_password_save, student_password_action, nullptr});
        break;
    case PANTALLA_ALUMNO_APARIENCIA: {
        banco_ui::StudentAppearanceInfo info = {};
        info.dark = current_theme == AppTheme::DARK;
        for (uint8_t i = 0; i < 3; ++i) info.look[i] = student_look[i];
        banco_ui::create_student_appearance_screen(screen, info, {student_appearance_action, nullptr});
        break;
    }
    default:
        break;
    }
}

// Vinculacion de tarjetas de alumnos: pasa al modulo cada lectura mientras espera una.
void update_teacher_cards()
{
    teacher_cards::set_reader_ready(nfc_get_state() != NFC_NO_DEVICE);
    const bool waiting = teacher_cards::waiting_for_card();
    if (waiting && !cards_waiting) {
        card_wait_serial = nfc_get_detection_serial();
        if (nfc_card_latched && millis() - nfc_latched_ms < 5000) nfc_card_latched = false;
    }
    cards_waiting = waiting;
    if (!waiting) {
        card_check_ms = 0;
        return;
    }
    if (card_check_ms == 0) {
        const uint32_t serial = nfc_get_detection_serial();
        if (serial == card_wait_serial) return;
        card_wait_serial = serial;
        teacher_cards::show_verifying();
        card_check_ms = millis() | 1;
        return;
    }
    if (millis() - card_check_ms < CARD_CHECK_MS) return;
    card_check_ms = 0;
    uint8_t uid[10] = {};
    uint8_t length = 0;
    nfc_get_uid(uid, &length);
    teacher_cards::on_card(uid, length);
}

// Avisos de la campana que salen del estado del equipo (una vez por arranque o por corte).
void watch_notices()
{
    static uint32_t checked_ms = 0;
    static uint32_t wifi_down_ms = 0;
    static bool wifi_was_up = false, students_noted = false, clock_noted = false;
    const uint32_t now = millis();
    if (now - checked_ms < 1000) return;
    checked_ms = now;
    if (!students_noted && now > 30000 && !student_directory::ready()) {
        students_noted = true;
        teacher_notices::add(notice_log::Type::STUDENTS_UNAVAILABLE);
    }
    if (!clock_noted && now > 90000 && !time_manager.isSynchronized()) {
        clock_noted = true;
        teacher_notices::add(notice_log::Type::CLOCK_UNSYNCED);
    }
    if (teacher_activities::take_time_notice())
        teacher_notices::add(notice_log::Type::ACTIVITY_TIME_OVER);
    if (wifi_manager.state() == WiFiState::CONNECTED) {
        wifi_was_up = true;
        wifi_down_ms = 0;
    } else if (wifi_was_up) {
        if (wifi_down_ms == 0) wifi_down_ms = now;
        else if (now - wifi_down_ms > 60000) {
            wifi_was_up = false;
            teacher_notices::add(notice_log::Type::WIFI_LOST);
        }
    }
}

void update_top_clock()
{
    if (top_clock_label == nullptr) return;
    char date_text[48];
    char time_text[16];
    obtener_texto_fecha_hora(date_text, sizeof(date_text), time_text, sizeof(time_text));
    char text[72] = "";  // sin hora confiable no se muestra nada
    struct tm local = {};
    if (time_text[0] != '-' && !time_manager.use24Hour() && time_manager.getLocalTime(local)) {
        const int hour12 = local.tm_hour % 12 == 0 ? 12 : local.tm_hour % 12;
        snprintf(text, sizeof(text), "%s  \xC2\xB7  %d:%02d %s", date_text, hour12, local.tm_min,
                 local.tm_hour < 12 ? "a. m." : "p. m.");
    } else if (time_text[0] != '-') {
        snprintf(text, sizeof(text), "%s  \xC2\xB7  %.5s", date_text, time_text);
    }
    // El aviso espera a que la imagen ya este copiada, para que no salga en la foto.
    if (photo_requested_ms != 0 && millis() - photo_requested_ms >= 600) {
        if (terminal_capture_busy()) snprintf(text, sizeof(text), "Enviando foto...");
        else photo_requested_ms = 0;
    }
    if (strcmp(lv_label_get_text(top_clock_label), text) != 0)
        lv_label_set_text(top_clock_label, text);
}

void photo_event(lv_event_t *event)
{
    (void)event;
    if (!terminal_capture_busy() && terminal_capture_request(false)) photo_requested_ms = millis() | 1;
}

// Zona invisible sobre la hora, por encima de las ventanas, para fotografiarlas tambien.
void show_photo_area(bool shown)
{
    if (photo_area == nullptr) {
        photo_area = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(photo_area);
        lv_obj_set_size(photo_area, 260, 42);
        lv_obj_set_pos(photo_area, SCREEN_WIDTH - 260, 0);
        lv_obj_add_flag(photo_area, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(photo_area, photo_event, LV_EVENT_LONG_PRESSED, nullptr);
    }
    if (shown) lv_obj_clear_flag(photo_area, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(photo_area, LV_OBJ_FLAG_HIDDEN);
}

// Las pantallas nuevas dejan libre la franja superior (44 px). La etiqueta es de la pantalla,
// asi que las ventanas que se abren despues la cubren.
void add_top_clock(lv_obj_t *screen, bool brand = true)
{
    // Franja azul marino con linea dorada: la marca, el nombre y la fecha con la hora.
    lv_obj_t *band = lv_obj_create(screen);
    lv_obj_remove_style_all(band);
    lv_obj_set_size(band, SCREEN_WIDTH, 44);
    lv_obj_set_pos(band, 0, 0);
    lv_obj_clear_flag(band, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(band, lv_color_hex(0x0F2A5C), 0);
    lv_obj_set_style_border_side(band, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(band, 3, 0);
    lv_obj_set_style_border_color(band, lv_color_hex(0xF5B82E), 0);
    const uint32_t text_color = 0xFFFFFF;
    if (brand) {  // en «Bienvenido» el logo grande ya esta en la pantalla: la franja solo lleva la fecha y la hora
        lv_obj_t *coin = lv_img_create(band);  // marca de eduKdata (version para fondo oscuro)
        lv_img_set_src(coin, &banco_ui::art::marca_edukdata_34);
        lv_obj_align(coin, LV_ALIGN_LEFT_MID, 20, 0);
        lv_obj_t *name = banco_ui::create_label(band, "#FFFFFF edu##FF7E00 K##00ACE4 data#", text_color);
        lv_label_set_recolor(name, true);  // «edu» blanco, «K» naranja y «data» celeste, como el logo
        lv_obj_set_style_text_font(name, banco_ui::ui_title_font(), 0);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 56, 0);
    }
    top_clock_label = banco_ui::create_label(band, "", text_color);
    lv_obj_align(top_clock_label, LV_ALIGN_RIGHT_MID, -24, 0);
    update_top_clock();
}

// «Con tarjeta» de Transferir: igual que en Vincular, primero «Verificando» y luego se comprueba.
void update_transfer_card()
{
    const bool waiting = student_transfer::waiting_for_card();
    if (waiting && !cards_waiting) {
        card_wait_serial = nfc_get_detection_serial();
        if (nfc_card_latched && millis() - nfc_latched_ms < 5000) nfc_card_latched = false;
    }
    cards_waiting = waiting;
    if (!waiting) {
        card_check_ms = 0;
        return;
    }
    if (card_check_ms == 0) {
        const uint32_t serial = nfc_get_detection_serial();
        if (serial == card_wait_serial) return;
        card_wait_serial = serial;
        student_transfer::show_verifying();
        card_check_ms = millis() | 1;
        return;
    }
    if (millis() - card_check_ms < CARD_CHECK_MS) return;
    card_check_ms = 0;
    uint8_t uid[10] = {};
    uint8_t length = 0;
    nfc_get_uid(uid, &length);
    student_transfer::on_card(uid, length);
}

void update_system_views();

void update_nfc_ui_timer(lv_timer_t *timer)
{
    (void)timer;
    update_top_clock();
    update_system_views();
    watch_notices();
    static bool transfers_checked = false;
    if (!transfers_checked && storage_manager.isReady()) {  // una transferencia que un corte dejo a medias
        transfers_checked = true;
        student_transfer::recover();
    }
    if (pantalla_actual == PANTALLA_ESPERA) update_welcome_access();
    else if (pantalla_actual == PANTALLA_TARJETA) update_card_access();
    else if (pantalla_actual == PANTALLA_MASTER_MENU && teacher_view == teacher_host::View::CARDS)
        update_teacher_cards();
    else if (pantalla_actual == PANTALLA_ALUMNO_TRANSFERIR) update_transfer_card();
}

void refresh_clock_labels()
{
    char date_text[48];
    char time_text[16];
    obtener_texto_fecha_hora(date_text, sizeof(date_text), time_text, sizeof(time_text));
    if (clock_label) lv_label_set_text(clock_label, time_text);
    if (date_label) lv_label_set_text(date_label, date_text);
}

void update_clock_timer(lv_timer_t *timer)
{
    (void)timer;
    refresh_clock_labels();
}

const char *wifi_state_text(WiFiState state)
{
    switch (state) {
        case WiFiState::CONNECTED: return "Wi-Fi conectado";
        case WiFiState::CONNECTING: return "Conectando...";
        case WiFiState::DISCONNECTED: return "Wi-Fi sin conexi\xC3\xB3n";
        case WiFiState::ERROR: return "Error de conexi\xC3\xB3n";
    }
    return "Wi-Fi sin conexi\xC3\xB3n";
}

void update_wifi_ui()
{
    static WiFiSnapshot previous = {};
    const WiFiSnapshot current = wifi_manager.snapshot();
    if (memcmp(&current, &previous, sizeof(current)) == 0 && !wifi_ui_needs_refresh) return;
    previous = current;
    wifi_ui_needs_refresh = false;
    if (wifi_status_label) lv_label_set_text(wifi_status_label, wifi_state_text(current.state));
    if (!wifi_config_state_label && !wifi_config_ssid_label && !wifi_config_ip_label && !wifi_config_rssi_label) return;
    if (wifi_config_state_label) {
        const char *state_text = current.connected ? "Conectado" :
            (current.state == WiFiState::CONNECTING ? "Conectando..." :
             (current.state == WiFiState::ERROR ?
                  (current.failure == WiFiFailure::WRONG_PASSWORD ? "Contrase\xC3\xB1" "a incorrecta" :
                   current.failure == WiFiFailure::NO_SIGNAL ? "Sin se\xC3\xB1" "al" : "Error de conexi\xC3\xB3n") :
                  "Sin conexi\xC3\xB3n"));
        lv_label_set_text(wifi_config_state_label, state_text);
    }
    if (wifi_config_ssid_label) lv_label_set_text(wifi_config_ssid_label, current.state == WiFiState::DISCONNECTED ? "--" : (current.ssid[0] ? current.ssid : "--"));
    if (wifi_config_ip_label) lv_label_set_text(wifi_config_ip_label, current.connected ? current.ip : "--");
    if (wifi_config_rssi_label) {
        if (current.connected) { char text[24]; snprintf(text, sizeof(text), "%ld dBm", static_cast<long>(current.rssi)); lv_label_set_text(wifi_config_rssi_label, text); }
        else lv_label_set_text(wifi_config_rssi_label, "--");
    }
}

static const char *const motivation_messages[] = {
    "\xC2\xA1Tu esfuerzo cuenta!",
    "Cada \xC3\x81ureo te acerca a una meta",
    "Participa, ahorra y alcanza tus metas",
    "Peque\xC3\xB1" "as acciones crean grandes logros"
};

uint8_t particle_intensity_for_screen(Pantalla pantalla)
{
    switch (pantalla) {
        case PANTALLA_ESPERA: return 8;
        case PANTALLA_ALUMNO: return 8;
        case PANTALLA_DETECCION: return 3;
        case PANTALLA_CUENTA:
        case PANTALLA_HISTORIAL:
        case PANTALLA_PROGRESO:
        case PANTALLA_METAS:
        case PANTALLA_LOGROS: return 5;
        case PANTALLA_TRANSFERIR: return 3;
        case PANTALLA_TRANSFER_TECLADO:
        case PANTALLA_TRANSFER_CONFIRMAR: return 2;
        case PANTALLA_TRANSFER_RESULTADO: return 3;
        case PANTALLA_ACCOUNT_ENTRY:
        case PANTALLA_ACCOUNT_ENTRY_CONFIRM:
        case PANTALLA_ACCOUNT_ENTRY_RESULT: return 0;
        case PANTALLA_MASTER_MENU:
        case PANTALLA_ACTIVITY_SETUP:
        case PANTALLA_ACTIVITY_STUDENTS:
        case PANTALLA_ACTIVITY_KEYPAD:
        case PANTALLA_ACTIVITY_READY:
        case PANTALLA_ACTIVITY_SESSIONS:
        case PANTALLA_ACTIVITY_DETAIL:
        case PANTALLA_ACTIVITY_CLAIM:
        case PANTALLA_ACTIVITY_CLAIM_CONFIRM:
        case PANTALLA_ACTIVITY_CLAIMS: return 0;
        case PANTALLA_CONFIGURACION: return 3;
        case PANTALLA_FLUIDEZ:
        case PANTALLA_DICTADO: return 3;
        case PANTALLA_ENTRADA: return 3;
        case PANTALLA_TARJETA:
        case PANTALLA_ACCESO:
        case PANTALLA_INICIO_ALUMNO:
        case PANTALLA_ALUMNO_CUENTA:
        case PANTALLA_ALUMNO_PROGRESO:
        case PANTALLA_ALUMNO_FLUIDEZ:
        case PANTALLA_ALUMNO_DICTADO:
        case PANTALLA_ALUMNO_COMPRENSION:
        case PANTALLA_ALUMNO_METAS:
        case PANTALLA_ALUMNO_TRANSFERIR:
        case PANTALLA_ALUMNO_CONFIG:
        case PANTALLA_ALUMNO_CLAVE:
        case PANTALLA_ALUMNO_APARIENCIA: return 0;
    }
    return 0;
}

void particle_y_exec(void *object, int32_t value)
{
    lv_obj_set_y(static_cast<lv_obj_t *>(object), value);
}

void create_particle_background(lv_obj_t *screen, uint8_t intensity)
{
    if (!visual_effects_enabled || intensity == 0) return;
    if (home_effect_isolation_running && pantalla_actual == PANTALLA_ESPERA &&
        !(home_effect_isolation_mask & HOME_EFFECT_PARTICLES)) return;

    static const lv_coord_t x_positions[] = {34, 96, 168, 244, 326, 404, 486, 566, 644, 714, 758, 282};
    static const lv_coord_t y_positions[] = {438, 392, 348, 420, 300, 454, 368, 418, 334, 452, 386, 270};
    static const uint8_t sizes[] = {4, 3, 5, 3, 4, 6, 3, 5, 4, 3, 5, 4};
    static const uint32_t colors[] = {BLUE, PURPLE, GREEN, YELLOW, ORANGE, BLUE, PINK, GREEN, PURPLE, YELLOW, BLUE, ORANGE};
    static const uint32_t durations[] = {5600, 6200, 6800, 5900, 7200, 6400, 7600, 6100, 7000, 6600, 7400, 6300};

    const uint8_t count = intensity > 12 ? 12 : intensity;
    for (uint8_t i = 0; i < count; ++i) {
        lv_obj_t *particle = make_shape(screen, sizes[i], sizes[i], colors[i]);
        lv_obj_set_pos(particle, x_positions[i], y_positions[i]);
        lv_obj_set_style_opa(particle, current_theme == AppTheme::DARK ? LV_OPA_40 : LV_OPA_60, 0);
        lv_obj_clear_flag(particle, LV_OBJ_FLAG_CLICKABLE);

        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, particle);
        lv_anim_set_values(&anim, y_positions[i], -12);
        lv_anim_set_time(&anim, durations[i]);
        lv_anim_set_delay(&anim, i * 230);
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_exec_cb(&anim, particle_y_exec);
        lv_anim_start(&anim);
    }
}

void create_performance_overlay(lv_obj_t *screen)
{
    if (!performance_monitor_enabled) return;

    lv_coord_t x = MONITOR_SAFE_X;
    lv_coord_t y = MONITOR_SAFE_Y;
    if (pantalla_actual == PANTALLA_ESPERA) {
        // Mantiene el monitor por encima de la barra inferior, sin tapar sus estados.
        x = WAIT_MONITOR_SAFE_X;
        y = WAIT_MONITOR_SAFE_Y;
    } else if (pantalla_actual == PANTALLA_ALUMNO) {
        // En Inicio queda a la derecha de las tarjetas de navegación.
        x = 650;
        y = 330;
    }

    performance_overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(performance_overlay);
    lv_obj_set_size(performance_overlay, MONITOR_WIDTH, MONITOR_HEIGHT);
    lv_obj_set_pos(performance_overlay, x, y);
    set_panel_style(performance_overlay, lv_color_hex(0xE8F0FF), 12);
    lv_obj_set_style_border_width(performance_overlay, 1, 0);
    lv_obj_set_style_border_color(performance_overlay, lv_color_hex(BLUE), 0);
    lv_obj_set_style_bg_opa(performance_overlay, LV_OPA_90, 0);
    lv_obj_clear_flag(performance_overlay, LV_OBJ_FLAG_CLICKABLE);

    performance_label = lv_label_create(performance_overlay);
    lv_obj_set_width(performance_label, 104);
    lv_obj_set_height(performance_label, 50);
    lv_obj_set_style_text_font(performance_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(performance_label, lv_color_hex(INK), 0);
    lv_label_set_long_mode(performance_label, LV_LABEL_LONG_CLIP);
    lv_obj_align(performance_label, LV_ALIGN_CENTER, 0, 0);
    performance_last_frame_count = esp_lv_adapter_get_frame_count();
    performance_last_sample_ms = millis();
}

void update_performance_overlay(lv_timer_t *timer)
{
    (void)timer;
    const uint32_t now = millis();
    const uint32_t elapsed = now - performance_last_sample_ms;
    if (elapsed == 0) return;

    const uint32_t frame_count = esp_lv_adapter_get_frame_count();
    const uint32_t frames = frame_count - performance_last_frame_count;
    const uint32_t fps = (frames * 1000UL + elapsed / 2UL) / elapsed;
    const uint32_t free_heap = ESP.getFreeHeap();
    const uint32_t total_heap = ESP.getHeapSize();
    const uint32_t min_heap = ESP.getMinFreeHeap();
    const size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const size_t psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    const bool sample_metrics = PERFORMANCE_TEST_ENABLED || performance_monitor_enabled;
    if (sample_metrics) {
        PerformanceScreenStats &stats = performance_stats[static_cast<uint8_t>(pantalla_actual)];
        ++stats.samples;
        if (fps < stats.fps_min) stats.fps_min = fps;
        if (fps > stats.fps_max) stats.fps_max = fps;
        stats.fps_sum += fps;
        if (free_heap < stats.heap_min) stats.heap_min = free_heap;
        if (psram_free < stats.psram_free_min) stats.psram_free_min = psram_free;
        if (PERFORMANCE_TEST_ENABLED) {
            uint16_t timer_count = 0;
            for (lv_timer_t *active_timer = lv_timer_get_next(nullptr); active_timer != nullptr;
                 active_timer = lv_timer_get_next(active_timer)) ++timer_count;
            Serial.printf("[Perf] Screen=%s FPS=%lu HeapFree=%luKB HeapUsed=%luKB MinHeap=%luKB PSRAMFree=%luKB PSRAMUsed=%luKB PSRAMTotal=%luKB Anim=%u Timers=%u WiFi=%u NTP=%u Storage=%u\n",
                          performance_screen_name(pantalla_actual), static_cast<unsigned long>(fps),
                          static_cast<unsigned long>(free_heap / 1024U),
                          static_cast<unsigned long>((total_heap - free_heap) / 1024U),
                          static_cast<unsigned long>(min_heap / 1024U),
                          static_cast<unsigned long>(psram_free / 1024U),
                          static_cast<unsigned long>((psram_total - psram_free) / 1024U),
                          static_cast<unsigned long>(psram_total / 1024U),
                          static_cast<unsigned>(lv_anim_count_running()), static_cast<unsigned>(timer_count),
                          static_cast<unsigned>(wifi_manager.state()),
                          static_cast<unsigned>(time_manager.state()),
                          static_cast<unsigned>(storage_manager.state()));
        }
    }

    if (!performance_monitor_enabled || performance_label == nullptr) {
        performance_last_frame_count = frame_count;
        performance_last_sample_ms = now;
        return;
    }

    char text[96];
    snprintf(text, sizeof(text), "FPS %lu\nRAM %luK\nPSR %luK",
             static_cast<unsigned long>(fps),
             static_cast<unsigned long>(free_heap / 1024U),
             static_cast<unsigned long>(psram_free / 1024U));
    lv_label_set_text(performance_label, text);
    performance_last_frame_count = frame_count;
    performance_last_sample_ms = now;
}

const char *performance_screen_name(Pantalla screen)
{
    switch (screen) {
        case PANTALLA_ESPERA: return "Home";
        case PANTALLA_DETECCION: return "Demo";
        case PANTALLA_ALUMNO: return "StudentHome";
        case PANTALLA_CUENTA: return "Account";
        case PANTALLA_HISTORIAL: return "MovementHistory";
        case PANTALLA_PROGRESO: return "Progress";
        case PANTALLA_FLUIDEZ: return "ReadingChart";
        case PANTALLA_DICTADO: return "Dictation";
        case PANTALLA_METAS: return "Goals";
        case PANTALLA_LOGROS: return "Achievements";
        case PANTALLA_ENTRADA: return "Entry";
        case PANTALLA_CONFIGURACION: return "Config";
        case PANTALLA_WIFI_REDES: return "WiFiNetworks";
        case PANTALLA_WIFI_PASSWORD: return "WiFiPassword";
        case PANTALLA_WIFI_PROGRESS: return "WiFiProgress";
        case PANTALLA_WIFI_RESULT: return "WiFiResult";
        case PANTALLA_WIFI_OLVIDAR: return "WiFiForget";
        case PANTALLA_STORAGE_LOCAL: return "LocalStorage";
        case PANTALLA_STORAGE_CONFIRMAR: return "StorageConfirm";
        case PANTALLA_STORAGE_CONFIRMAR_FINAL: return "StorageConfirmFinal";
        case PANTALLA_TRANSFERIR: return "Transfer";
        case PANTALLA_TRANSFER_TECLADO: return "TransferKeypad";
        case PANTALLA_TRANSFER_CONFIRMAR: return "TransferConfirm";
        case PANTALLA_TRANSFER_RESULTADO: return "TransferResult";
        case PANTALLA_ACCOUNT_ENTRY: return "AccountEntry";
        case PANTALLA_ACCOUNT_ENTRY_CONFIRM: return "AccountEntryConfirm";
        case PANTALLA_ACCOUNT_ENTRY_RESULT: return "AccountEntryResult";
        case PANTALLA_MASTER_MENU: return "MasterMenu";
        case PANTALLA_ACTIVITY_SETUP: return "ActivitySetup";
        case PANTALLA_ACTIVITY_STUDENTS: return "ActivityStudents";
        case PANTALLA_ACTIVITY_KEYPAD: return "ActivityKeypad";
        case PANTALLA_ACTIVITY_READY: return "ActivityReady";
        case PANTALLA_ACTIVITY_SESSIONS: return "ActivitySessions";
        case PANTALLA_ACTIVITY_DETAIL: return "ActivityDetail";
        case PANTALLA_ACTIVITY_CLAIM: return "ActivityClaim";
        case PANTALLA_ACTIVITY_CLAIM_CONFIRM: return "ActivityClaimConfirm";
        case PANTALLA_ACTIVITY_CLAIMS: return "ActivityClaims";
        case PANTALLA_TARJETA: return "CardWait";
        case PANTALLA_ACCESO: return "Login";
        case PANTALLA_INICIO_ALUMNO: return "StudentStart";
        case PANTALLA_ALUMNO_CUENTA: return "StudentAccount";
        case PANTALLA_ALUMNO_PROGRESO: return "StudentProgress";
        case PANTALLA_ALUMNO_FLUIDEZ: return "StudentFluency";
        case PANTALLA_ALUMNO_DICTADO: return "StudentDictation";
        case PANTALLA_ALUMNO_COMPRENSION: return "StudentComprehension";
        case PANTALLA_ALUMNO_METAS: return "StudentGoals";
        case PANTALLA_ALUMNO_TRANSFERIR: return "StudentTransfer";
        case PANTALLA_ALUMNO_CONFIG: return "StudentSettings";
        case PANTALLA_ALUMNO_CLAVE: return "StudentPassword";
        case PANTALLA_ALUMNO_APARIENCIA: return "StudentAppearance";
    }
    return "Unknown";
}

uint16_t frame_timing_timer_count()
{
    uint16_t count = 0;
    for (lv_timer_t *timer = lv_timer_get_next(nullptr); timer != nullptr;
         timer = lv_timer_get_next(timer)) ++count;
    return count;
}

void frame_timing_record_interval(uint32_t interval_us)
{
    ++frame_timing_current.samples;
    frame_timing_current.interval_sum_us += interval_us;
    if (interval_us < frame_timing_current.interval_min_us) {
        frame_timing_current.interval_min_us = interval_us;
    }
    if (interval_us > frame_timing_current.interval_max_us) {
        frame_timing_current.interval_max_us = interval_us;
    }
    if (interval_us > 33300) ++frame_timing_current.over_33ms;
    if (interval_us > 50000) ++frame_timing_current.over_50ms;
    if (interval_us > 100000) ++frame_timing_current.over_100ms;

    const uint8_t bucket = interval_us <= 16700 ? 0 : interval_us <= 33300 ? 1 :
                           interval_us <= 50000 ? 2 : interval_us <= 100000 ? 3 :
                           interval_us <= 250000 ? 4 : 5;
    ++frame_timing_current.histogram[bucket];

    if (FRAME_TIMING_TEST_ENABLED && frame_timing_test_running &&
        !home_effect_isolation_running && frame_timing_test_scenario < 2) {
        FrameTimingAggregate &aggregate = frame_timing_scenario_stats[frame_timing_test_scenario];
        ++aggregate.samples;
        aggregate.interval_sum_us += interval_us;
        if (interval_us > aggregate.interval_max_us) aggregate.interval_max_us = interval_us;
        if (interval_us > 33300) ++aggregate.over_33ms;
        if (interval_us > 50000) ++aggregate.over_50ms;
        if (interval_us > 100000) ++aggregate.over_100ms;
    }
}

void frame_timing_collect_intervals()
{
    uint32_t intervals_us[256];
    uint32_t dropped = 0;
    const uint32_t read = esp_lv_adapter_read_frame_intervals(
        &frame_timing_current.sequence_cursor, intervals_us,
        sizeof(intervals_us) / sizeof(intervals_us[0]), &dropped);
    frame_timing_current.dropped_samples += dropped;
    for (uint32_t i = 0; i < read; ++i) frame_timing_record_interval(intervals_us[i]);
}

void frame_timing_begin(const char *label, bool transition, uint32_t configured_ms = 0)
{
    frame_timing_current = FrameTimingStats{};
    strncpy(frame_timing_current.label, label, sizeof(frame_timing_current.label) - 1);
    frame_timing_current.transition = transition;
    frame_timing_current.configured_ms = configured_ms;
    frame_timing_current.started_ms = millis();
    frame_timing_current.sequence_cursor = esp_lv_adapter_get_frame_interval_sequence();
    frame_timing_current.animations_at_start = static_cast<uint16_t>(lv_anim_count_running());
    frame_timing_current.timers_at_start = frame_timing_timer_count();
    frame_timing_capture_active = true;
    Serial.printf("[FrameTiming] BEGIN %s effects=%s anim=%u timers=%u\n",
                  frame_timing_current.label,
                  visual_effects_enabled ? "ON" : "OFF",
                  static_cast<unsigned>(frame_timing_current.animations_at_start),
                  static_cast<unsigned>(frame_timing_current.timers_at_start));

    if (!transition && pantalla_actual == PANTALLA_ESPERA && visual_effects_enabled) {
        Serial.println("[FrameTiming] Home configured: static waiting dot and NFC panel border; NFC waves 2100/1900/1700ms; card float 1800ms; particles 5600-7600ms staggered by 230ms; clock 1000ms; bottom bar static; fade 220ms");
    }
}

const char *frame_timing_p95_label()
{
    if (frame_timing_current.samples == 0) return "n/a";
    const uint32_t target = (frame_timing_current.samples * 95U + 99U) / 100U;
    static const char *const upper_bounds[] = {"16.7", "33.3", "50", "100", "250", ">250"};
    uint32_t accumulated = 0;
    for (uint8_t i = 0; i < 6; ++i) {
        accumulated += frame_timing_current.histogram[i];
        if (accumulated >= target) return upper_bounds[i];
    }
    return ">250";
}

void frame_timing_finish()
{
    if (!frame_timing_capture_active) return;
    frame_timing_collect_intervals();
    const uint32_t elapsed_ms = millis() - frame_timing_current.started_ms;
    const uint16_t animations_now = static_cast<uint16_t>(lv_anim_count_running());
    const uint16_t timers_now = frame_timing_timer_count();
    frame_timing_current.animations_at_end = animations_now;
    frame_timing_current.timers_at_end = timers_now;
    const uint32_t avg_tenth_ms = frame_timing_current.samples == 0 ? 0 :
        static_cast<uint32_t>((frame_timing_current.interval_sum_us * 10ULL) /
                              frame_timing_current.samples / 1000ULL);
    const uint32_t min_tenth_ms = frame_timing_current.samples == 0 ? 0 :
                                  frame_timing_current.interval_min_us / 100U;
    const uint32_t max_tenth_ms = frame_timing_current.interval_max_us / 100U;
    const char *p95_label = frame_timing_p95_label();
    if (frame_timing_current.transition) {
        Serial.printf("[FrameTiming] END %s configured=%lums actual=%lums frames=%lu interval_ms min/avg/max=%lu.%lu/%lu.%lu/%lu.%lu p95~%sms over33/50/100=%lu/%lu/%lu anim=%u->%u timers=%u->%u dropped=%lu\n",
                      frame_timing_current.label,
                      static_cast<unsigned long>(frame_timing_current.configured_ms),
                      static_cast<unsigned long>(elapsed_ms),
                      static_cast<unsigned long>(frame_timing_current.samples),
                      static_cast<unsigned long>(min_tenth_ms / 10U), static_cast<unsigned long>(min_tenth_ms % 10U),
                      static_cast<unsigned long>(avg_tenth_ms / 10U), static_cast<unsigned long>(avg_tenth_ms % 10U),
                      static_cast<unsigned long>(max_tenth_ms / 10U), static_cast<unsigned long>(max_tenth_ms % 10U),
                      p95_label,
                      static_cast<unsigned long>(frame_timing_current.over_33ms),
                      static_cast<unsigned long>(frame_timing_current.over_50ms),
                      static_cast<unsigned long>(frame_timing_current.over_100ms),
                      static_cast<unsigned>(frame_timing_current.animations_at_start),
                      static_cast<unsigned>(animations_now),
                      static_cast<unsigned>(frame_timing_current.timers_at_start),
                      static_cast<unsigned>(timers_now),
                      static_cast<unsigned long>(frame_timing_current.dropped_samples));
    } else {
        Serial.printf("[FrameTiming] END %s duration=%lums frames=%lu interval_ms min/avg/max=%lu.%lu/%lu.%lu/%lu.%lu p95~%sms over33/50/100=%lu/%lu/%lu anim=%u->%u timers=%u->%u dropped=%lu\n",
                      frame_timing_current.label,
                      static_cast<unsigned long>(elapsed_ms),
                      static_cast<unsigned long>(frame_timing_current.samples),
                      static_cast<unsigned long>(min_tenth_ms / 10U), static_cast<unsigned long>(min_tenth_ms % 10U),
                      static_cast<unsigned long>(avg_tenth_ms / 10U), static_cast<unsigned long>(avg_tenth_ms % 10U),
                      static_cast<unsigned long>(max_tenth_ms / 10U), static_cast<unsigned long>(max_tenth_ms % 10U),
                      p95_label,
                      static_cast<unsigned long>(frame_timing_current.over_33ms),
                      static_cast<unsigned long>(frame_timing_current.over_50ms),
                      static_cast<unsigned long>(frame_timing_current.over_100ms),
                      static_cast<unsigned>(frame_timing_current.animations_at_start),
                      static_cast<unsigned>(animations_now),
                      static_cast<unsigned>(frame_timing_current.timers_at_start),
                      static_cast<unsigned>(timers_now),
                      static_cast<unsigned long>(frame_timing_current.dropped_samples));
    }
    frame_timing_capture_active = false;
}

void home_post_opt_test_step_cb(lv_timer_t *timer)
{
    if (!home_post_opt_test_running) {
        if (transition_in_progress || pantalla_actual != PANTALLA_ESPERA) return;
        home_post_opt_test_running = true;
        esp_lv_adapter_set_frame_timing_enabled(true);
        Serial.println("[HomePostOpt] Inicio normal; measuring 10000ms after splash/Wi-Fi/NTP resolution and entry fade");
        frame_timing_begin("Home post-opt", false);
        lv_timer_set_period(timer, HOME_POST_OPT_TEST_HOLD_MS);
        lv_timer_reset(timer);
        return;
    }

    frame_timing_finish();
    esp_lv_adapter_set_frame_timing_enabled(false);
    home_post_opt_test_running = false;
    home_post_opt_test_timer = nullptr;
    lv_timer_del(timer);
    Serial.println("[HomePostOpt] Complete; one 10-second normal Home sample recorded");
}

void frame_timing_print_scenario_summary(uint8_t scenario)
{
    const FrameTimingAggregate &stats = frame_timing_scenario_stats[scenario];
    const uint32_t average_tenth_ms = stats.samples == 0 ? 0 :
        static_cast<uint32_t>((stats.interval_sum_us * 10ULL) / stats.samples / 1000ULL);
    Serial.printf("[FrameTiming] SUMMARY effects=%s frames=%lu interval_avg=%lu.%lums max=%lu.%lums over33/50/100=%lu/%lu/%lu\n",
                  scenario == 0 ? "ON" : "OFF",
                  static_cast<unsigned long>(stats.samples),
                  static_cast<unsigned long>(average_tenth_ms / 10U),
                  static_cast<unsigned long>(average_tenth_ms % 10U),
                  static_cast<unsigned long>(stats.interval_max_us / 1000U),
                  static_cast<unsigned long>((stats.interval_max_us / 100U) % 10U),
                  static_cast<unsigned long>(stats.over_33ms),
                  static_cast<unsigned long>(stats.over_50ms),
                  static_cast<unsigned long>(stats.over_100ms));
}

void frame_timing_test_step_cb(lv_timer_t *timer)
{
    static const Pantalla route[] = {
        PANTALLA_ESPERA, PANTALLA_ALUMNO, PANTALLA_CUENTA, PANTALLA_ALUMNO,
        PANTALLA_PROGRESO, PANTALLA_FLUIDEZ, PANTALLA_PROGRESO, PANTALLA_DICTADO,
        PANTALLA_ALUMNO, PANTALLA_TRANSFERIR, PANTALLA_ESPERA,
        PANTALLA_CONFIGURACION, PANTALLA_WIFI_REDES, PANTALLA_CONFIGURACION,
        PANTALLA_STORAGE_LOCAL, PANTALLA_ESPERA
    };
    constexpr uint8_t ROUTE_LENGTH = sizeof(route) / sizeof(route[0]);

    if (transition_in_progress) return;
    if (!frame_timing_test_running) {
        frame_timing_test_running = true;
        frame_timing_test_scenario = 0;
        frame_timing_test_route_index = 0;
        frame_timing_scenario_stats[0] = FrameTimingAggregate{};
        frame_timing_scenario_stats[1] = FrameTimingAggregate{};
        visual_effects_enabled = true;
        performance_monitor_enabled = false;
        esp_lv_adapter_set_frame_timing_enabled(true);
        Serial.println("[FrameTiming] Scenario A: effects ON; interval sampling from completed LVGL refresh callbacks");
        lv_timer_set_period(timer, FRAME_TIMING_PHASE_HOLD_MS);
        mostrar_pantalla(route[0]);
        return;
    }

    frame_timing_finish();
    ++frame_timing_test_route_index;
    if (frame_timing_test_route_index >= ROUTE_LENGTH) {
        frame_timing_print_scenario_summary(frame_timing_test_scenario);
        if (frame_timing_test_scenario == 0) {
            frame_timing_test_scenario = 1;
            frame_timing_test_route_index = 0;
            visual_effects_enabled = false;
            Serial.println("[FrameTiming] Scenario B: effects OFF; same transitions and screen holds");
        } else {
            const FrameTimingAggregate &on = frame_timing_scenario_stats[0];
            const FrameTimingAggregate &off = frame_timing_scenario_stats[1];
            const uint32_t on_avg = on.samples == 0 ? 0 : static_cast<uint32_t>(on.interval_sum_us / on.samples);
            const uint32_t off_avg = off.samples == 0 ? 0 : static_cast<uint32_t>(off.interval_sum_us / off.samples);
            Serial.printf("[FrameTiming] EFFECTS COMPARISON avg_interval_us ON/OFF=%lu/%lu max_us=%lu/%lu over50=%lu/%lu\n",
                          static_cast<unsigned long>(on_avg), static_cast<unsigned long>(off_avg),
                          static_cast<unsigned long>(on.interval_max_us),
                          static_cast<unsigned long>(off.interval_max_us),
                          static_cast<unsigned long>(on.over_50ms),
                          static_cast<unsigned long>(off.over_50ms));
            Serial.println("[FrameTiming] Test complete; effects restored ON, monitor OFF");
            visual_effects_enabled = true;
            performance_monitor_enabled = false;
            frame_timing_test_running = false;
            frame_timing_test_timer = nullptr;
            esp_lv_adapter_set_frame_timing_enabled(false);
            lv_timer_del(timer);
            return;
        }
    }

    lv_timer_set_period(timer, FRAME_TIMING_PHASE_HOLD_MS);
    mostrar_pantalla(route[frame_timing_test_route_index]);
}

void home_effect_isolation_step_cb(lv_timer_t *timer)
{
    static const char *const names[] = {
        "BASE", "SOLO TARJETA", "SOLO ONDAS NFC", "SOLO PARTICULAS",
        "SOLO PULSOS", "TARJETA + ONDAS", "TARJETA + PARTICULAS",
        "ONDAS + PARTICULAS", "TODOS"
    };
    static const uint8_t masks[] = {
        0, HOME_EFFECT_CARD, HOME_EFFECT_RINGS, HOME_EFFECT_PARTICLES,
        HOME_EFFECT_PULSES, HOME_EFFECT_CARD | HOME_EFFECT_RINGS,
        HOME_EFFECT_CARD | HOME_EFFECT_PARTICLES,
        HOME_EFFECT_RINGS | HOME_EFFECT_PARTICLES, HOME_EFFECT_ALL
    };
    constexpr uint8_t SCENARIO_COUNT = sizeof(masks) / sizeof(masks[0]);

    if (transition_in_progress) return;
    if (!home_effect_isolation_running) {
        home_effect_isolation_running = true;
        home_effect_isolation_scenario = 0;
        visual_effects_enabled = true;
        home_effect_isolation_mask = masks[0];
        for (uint8_t i = 0; i < SCENARIO_COUNT; ++i) {
            home_effect_isolation_stats[i] = FrameTimingStats{};
        }
        esp_lv_adapter_set_frame_timing_enabled(true);
        Serial.println("[HomeIsolation] Waiting for startup splash/Wi-Fi/NTP resolution: complete");
        Serial.println("[HomeIsolation] 9 scenarios, each measured for 5000ms after transition fade + 500ms settle");
        Serial.println("[HomeIsolation] HOME particle count=8; 8 moving simultaneously after stagger; durations=5600-7600ms, delay=230ms each, opacity=40 dark/60 light; y movement only, no transform/zoom/rotation; object invalidation ~3-6px");
        Serial.println("[HomeIsolation] NFC rings=3 (212/198/184px); opacity loop 2100/1900/1700ms with playback, no scale/transform; invalidation bounds up to 212x212px");
        Serial.println("[HomeIsolation] Card=190x122px, align offset 0..-6px, 1800ms playback loop; no shadow on card, no opacity/transform/zoom/rotation; invalidation about card bounds");
        Serial.println("[HomeIsolation] Pulses removed: waiting dot and NFC panel border remain static; fade excluded from sample; clock timer updates text each 1000ms, not an LVGL animation");
        home_effect_isolation_waiting_for_fade = true;
        mostrar_pantalla(PANTALLA_ESPERA);
        lv_timer_set_period(timer, HOME_EFFECT_ISOLATION_PRE_CAPTURE_MS);
        lv_timer_reset(timer);
        return;
    }

    if (home_effect_isolation_waiting_for_fade) {
        home_effect_isolation_waiting_for_fade = false;
        Serial.printf("[HomeIsolation] BEGIN %s; decorative mask=0x%02X\n",
                      names[home_effect_isolation_scenario],
                      static_cast<unsigned>(home_effect_isolation_mask));
        frame_timing_begin(names[home_effect_isolation_scenario], false);
        lv_timer_set_period(timer, HOME_EFFECT_ISOLATION_HOLD_MS);
        lv_timer_reset(timer);
        return;
    }

    frame_timing_finish();
    home_effect_isolation_stats[home_effect_isolation_scenario] = frame_timing_current;
    ++home_effect_isolation_scenario;
    if (home_effect_isolation_scenario >= SCENARIO_COUNT) {
        Serial.println("[HomeIsolation] SUMMARY label | samples | avg ms | P95 upper ms | max ms | >33/>50/>100 | anim start->end | timers start->end");
        for (uint8_t i = 0; i < SCENARIO_COUNT; ++i) {
            const FrameTimingStats &stats = home_effect_isolation_stats[i];
            const uint32_t avg_tenth_ms = stats.samples == 0 ? 0 :
                static_cast<uint32_t>((stats.interval_sum_us * 10ULL) / stats.samples / 1000ULL);
            const uint32_t max_tenth_ms = stats.interval_max_us / 100U;
            frame_timing_current = stats;
            Serial.printf("[HomeIsolation] %s | %lu | %lu.%lu | %s | %lu.%lu | %lu/%lu/%lu | %u->%u | %u->%u\n",
                          names[i], static_cast<unsigned long>(stats.samples),
                          static_cast<unsigned long>(avg_tenth_ms / 10U),
                          static_cast<unsigned long>(avg_tenth_ms % 10U), frame_timing_p95_label(),
                          static_cast<unsigned long>(max_tenth_ms / 10U),
                          static_cast<unsigned long>(max_tenth_ms % 10U),
                          static_cast<unsigned long>(stats.over_33ms),
                          static_cast<unsigned long>(stats.over_50ms),
                          static_cast<unsigned long>(stats.over_100ms),
                          static_cast<unsigned>(stats.animations_at_start),
                          static_cast<unsigned>(stats.animations_at_end),
                          static_cast<unsigned>(stats.timers_at_start),
                          static_cast<unsigned>(stats.timers_at_end));
        }
        home_effect_isolation_mask = HOME_EFFECT_ALL;
        home_effect_isolation_running = false;
        home_effect_isolation_waiting_for_fade = false;
        esp_lv_adapter_set_frame_timing_enabled(false);
        home_effect_isolation_timer = nullptr;
        lv_timer_del(timer);
        Serial.println("[HomeIsolation] Complete; normal Home effects restored; no code optimization was applied");
        return;
    }

    home_effect_isolation_mask = masks[home_effect_isolation_scenario];
    home_effect_isolation_waiting_for_fade = true;
    mostrar_pantalla(PANTALLA_ESPERA);
    lv_timer_set_period(timer, HOME_EFFECT_ISOLATION_PRE_CAPTURE_MS);
    lv_timer_reset(timer);
}

void performance_test_step_cb(lv_timer_t *timer)
{
    (void)timer;
    if (!PERFORMANCE_TEST_ENABLED || transition_in_progress) return;
    static const Pantalla route[] = {
        PANTALLA_ESPERA, PANTALLA_ALUMNO, PANTALLA_CUENTA, PANTALLA_PROGRESO,
        PANTALLA_FLUIDEZ, PANTALLA_DICTADO, PANTALLA_TRANSFERIR,
        PANTALLA_CONFIGURACION, PANTALLA_WIFI_REDES, PANTALLA_STORAGE_LOCAL,
        PANTALLA_ESPERA
    };
    static const bool effects[] = {true, true, false, false};
    static const bool monitor[] = {false, true, false, true};
    if (performance_test_step == 0) {
        visual_effects_enabled = effects[performance_test_scenario];
        performance_monitor_enabled = monitor[performance_test_scenario];
        Serial.printf("[Perf] Scenario %u Effects=%s Monitor=%s\n",
                      static_cast<unsigned>(performance_test_scenario + 1),
                      visual_effects_enabled ? "ON" : "OFF",
                      performance_monitor_enabled ? "ON" : "OFF");
        performance_test_step = 1;
        mostrar_pantalla(route[0]);
        lv_timer_set_period(timer, PERFORMANCE_SCREEN_HOLD_MS);
        return;
    }
    const size_t route_length = sizeof(route) / sizeof(route[0]);
    if (performance_test_step >= route_length) {
        Serial.printf("[Perf] ===== SUMMARY Scenario %u =====\n",
                      static_cast<unsigned>(performance_test_scenario + 1));
        for (uint8_t i = 0; i < sizeof(route) / sizeof(route[0]); ++i) {
            const Pantalla screen = route[i];
            PerformanceScreenStats &stats = performance_stats[static_cast<uint8_t>(screen)];
            if (stats.samples == 0) continue;
            const uint32_t average_fps = static_cast<uint32_t>(stats.fps_sum / stats.samples);
            const char *rating = average_fps >= 50 ? "very-fluid" :
                                 average_fps >= 40 ? "acceptable" :
                                 average_fps >= 30 ? "perceptible" : "slow";
            Serial.printf("[Perf] %s FPS min/avg/max=%lu/%lu/%lu (%s) HeapMin=%luKB PSRAMMin=%luKB Create=%lums Transition=%lums\n",
                          performance_screen_name(screen), static_cast<unsigned long>(stats.fps_min),
                          static_cast<unsigned long>(average_fps),
                          static_cast<unsigned long>(stats.fps_max),
                          rating,
                          static_cast<unsigned long>(stats.heap_min / 1024U),
                          static_cast<unsigned long>(stats.psram_free_min / 1024U),
                          static_cast<unsigned long>(stats.create_ms),
                          static_cast<unsigned long>(stats.transition_ms));
            stats = PerformanceScreenStats{};
        }
        ++performance_test_scenario;
        performance_test_step = 0;
        if (performance_test_scenario >= 4) {
            visual_effects_enabled = true;
            performance_monitor_enabled = false;
            performance_test_timer = nullptr;
            lv_timer_del(timer);
            Serial.println("[Perf] Suite complete; restored Effects=ON Monitor=OFF");
            return;
        }
    } else {
        mostrar_pantalla(route[performance_test_step]);
        ++performance_test_step;
    }
    lv_timer_set_period(timer, PERFORMANCE_SCREEN_HOLD_MS);
}

void create_date_clock_card(lv_obj_t *parent, lv_coord_t width, lv_coord_t height,
                            lv_coord_t right_offset, lv_coord_t top_offset,
                            bool compact_header)
{
    lv_obj_t *date_card = lv_obj_create(parent); lv_obj_remove_style_all(date_card);
    lv_obj_set_size(date_card, width, height);
    if (compact_header) {
        lv_obj_set_style_bg_opa(date_card, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(date_card, 0, 0);
        lv_obj_set_style_shadow_width(date_card, 0, 0);
    } else {
        apply_arcade_badge_style(date_card, 0xE8F7FF, BLUE);
    }
    lv_obj_align(date_card, LV_ALIGN_TOP_RIGHT, right_offset, top_offset);
    char date_text[48];
    char time_text[16];
    obtener_texto_fecha_hora(date_text, sizeof(date_text), time_text, sizeof(time_text));
    date_label = lv_label_create(date_card); lv_label_set_text(date_label, date_text);
    lv_obj_set_style_text_font(date_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(date_label, lv_color_hex(compact_header ? HEADER_MUTED : INK), 0);
    lv_obj_set_style_text_align(date_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(date_label, width - (compact_header ? APP_SPACE_8 : 20));
    lv_obj_set_height(date_label, 22);
    lv_label_set_long_mode(date_label, LV_LABEL_LONG_CLIP);
    lv_obj_align(date_label, LV_ALIGN_TOP_MID, 0, compact_header ? 0 : 5);
    clock_label = lv_label_create(date_card); lv_obj_set_style_text_font(clock_label, &lv_font_montserrat_26, 0);
    lv_label_set_text(clock_label, time_text);
    lv_obj_set_width(clock_label, width - 12); lv_obj_set_height(clock_label, 36); lv_label_set_long_mode(clock_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(clock_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(clock_label,
                                lv_color_hex(compact_header ? HEADER_TEXT : BLUE), 0);
    lv_obj_align(clock_label, LV_ALIGN_BOTTOM_MID, 0, compact_header ? -APP_SPACE_8 : -3);
}

void create_global_header(lv_obj_t *screen, const char *title, bool show_exit)
{
    lv_obj_t *header = lv_obj_create(screen);
    lv_obj_remove_style_all(header);
    lv_obj_set_size(header, SCREEN_WIDTH, HEADER_HEIGHT);
    apply_arcade_header_style(header);

    lv_obj_t *logo_capsule = lv_obj_create(header);
    lv_obj_remove_style_all(logo_capsule);
    lv_obj_set_size(logo_capsule, 60, 60);
    lv_obj_align(logo_capsule, LV_ALIGN_LEFT_MID, APP_SPACE_24, 0);
    set_panel_style(logo_capsule, lv_color_hex(0xFFFFFF), 14);
    lv_obj_set_style_border_width(logo_capsule, 1, 0);
    lv_obj_set_style_border_color(logo_capsule, lv_color_hex(0xDCE9F4), 0);
    lv_obj_t *logo = lv_img_create(logo_capsule);
    lv_img_set_src(logo, &logo_banco_escolar);
    lv_obj_center(logo);

    lv_obj_t *label = lv_label_create(header);
    lv_label_set_text(label, title);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(HEADER_TEXT), 0);
    lv_obj_set_width(label, show_exit ? 300 : 430);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, APP_SPACE_24 + 60 + APP_SPACE_16, 0);

    if (show_exit) {
        lv_obj_t *exit = lv_obj_create(header);
        lv_obj_remove_style_all(exit);
        lv_obj_set_size(exit, 104, 44);
        lv_obj_align(exit, LV_ALIGN_TOP_LEFT, 420, 26);
        set_panel_style(exit, lv_color_hex(0x143D70), 12);
        lv_obj_set_style_border_width(exit, 1, 0);
        lv_obj_set_style_border_color(exit, lv_color_hex(0x3C78B7), 0);
        lv_obj_t *dot = make_shape(exit, APP_SPACE_8, APP_SPACE_8, CYAN);
        lv_obj_align(dot, LV_ALIGN_LEFT_MID, 14, 0);
        lv_obj_t *exit_label = lv_label_create(exit);
        lv_label_set_text(exit_label, "Salir");
        lv_obj_set_style_text_font(exit_label, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(exit_label, lv_color_hex(HEADER_TEXT), 0);
        lv_obj_align(exit_label, LV_ALIGN_LEFT_MID, 34, 0);
        lv_obj_add_flag(exit, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(exit, arcade_button_feedback_event, LV_EVENT_ALL, nullptr);
        lv_obj_add_event_cb(exit, demo_exit_event, LV_EVENT_CLICKED, nullptr);
    }
    create_date_clock_card(header, 212, 72, APP_SPACE_24, APP_SPACE_12, true);
}

void balance_appear_exec(void *object, int32_t value)
{
    lv_obj_set_style_opa(static_cast<lv_obj_t *>(object), static_cast<lv_opa_t>(value), 0);
    lv_obj_set_y(static_cast<lv_obj_t *>(object), 112 + (255 - value) / 18);
}

void demo_menu_event(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        start_button_press_feedback(button);
    } else if (code == LV_EVENT_PRESS_LOST) {
        end_button_press_feedback(button);
    } else if (code == LV_EVENT_CLICKED) {
        register_student_activity();
        const uintptr_t target = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
        const Pantalla destination = static_cast<Pantalla>(target);
        if (button_feedback_uses_outline(button)) end_button_press_feedback(button);
        if (static_cast<Pantalla>(target) == PANTALLA_TRANSFERIR) {
            transfer_sender_id = selected_student ? selected_student->student_id : 0;
            transfer_receiver_id = 0; transfer_amount = 0; transfer_receiver_detected = false; transfer_balance_warning = false; transfer_keypad_buffer[0] = '\0';
            movement_feedback_text[0] = '\0'; saved_movement_id = 0; saved_movement_count = 0; saved_movement_balance = 0;
        }
        if (destination == PANTALLA_ACCOUNT_ENTRY) {
            account_entry_amount = 0;
            account_entry_keypad_buffer[0] = '\0';
            account_entry_feedback_text[0] = '\0';
            account_entry_keypad_active = false;
            account_entry_confirmation_in_progress = false;
            account_entry_confirm_button = nullptr;
            account_entry_movement_reload_failed = false;
        }
        if (static_cast<Pantalla>(target) == PANTALLA_HISTORIAL) {
            movement_history_page = 0;
            movement_history_filter = MovementHistoryFilter::ALL;
            movement_history_cache_valid = false;
        }
        mostrar_pantalla(static_cast<Pantalla>(target));
    }
}

void demo_back_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        register_student_activity();
        Pantalla destination = PANTALLA_ALUMNO;
        if (pantalla_actual == PANTALLA_CONFIGURACION)
            destination = teacher_session ? PANTALLA_MASTER_MENU : PANTALLA_ESPERA;
        else if (pantalla_actual == PANTALLA_HISTORIAL) destination = PANTALLA_CUENTA;
        else if (pantalla_actual == PANTALLA_FLUIDEZ || pantalla_actual == PANTALLA_DICTADO) destination = PANTALLA_PROGRESO;
        mostrar_pantalla(destination);
    }
}

void demo_exit_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        register_student_activity();
        mostrar_pantalla(PANTALLA_ESPERA);
    }
}

void wifi_network_select_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const size_t index = static_cast<size_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    const WifiNetworkInfo network = wifi_manager.getScanResult(index);
    if (network.ssid.length() == 0) return;
    wifi_selected_ssid = network.ssid;
    wifi_selected_secured = network.secured;
    wifi_manual_network = false;
    String stored_password;
    const bool password_rejected = wifi_manager.passwordRejected() && wifi_manager.rejectedSsid() == network.ssid;
    if (password_rejected && network.secured) {
        // La contraseña guardada fue rechazada: pedirla de nuevo en vez de reintentar la misma.
        mostrar_pantalla(PANTALLA_WIFI_PASSWORD);
    } else if (wifi_manager.getSavedPassword(network.ssid, stored_password)) {
        if (wifi_manager.connectToNetwork(network.ssid, stored_password)) mostrar_pantalla(PANTALLA_WIFI_PROGRESS);
    } else if (network.secured) {
        mostrar_pantalla(PANTALLA_WIFI_PASSWORD);
    } else if (wifi_manager.connectToNetwork(network.ssid, "")) {
        mostrar_pantalla(PANTALLA_WIFI_PROGRESS);
    }
}

void wifi_textarea_focus_event(lv_event_t *event);

void create_action_back_button(lv_obj_t *screen, lv_event_cb_t callback,
                               const char *text = "Volver")
{
    lv_obj_t *back = lv_obj_create(screen);
    lv_obj_remove_style_all(back);
    lv_obj_set_size(back, 120, 48);
    lv_obj_align(back, LV_ALIGN_BOTTOM_LEFT, APP_SPACE_24, -APP_SPACE_16);
    apply_button_variant(back, ButtonVariant::SECONDARY);
    lv_obj_t *label = lv_label_create(back);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(BLUE), 0);
    lv_obj_center(label);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(back, arcade_button_feedback_event, LV_EVENT_ALL, nullptr);
    lv_obj_add_event_cb(back, callback, LV_EVENT_CLICKED, nullptr);
}

void create_terminal_capture_transfer_screen()
{
    if (terminal_capture_transfer_screen != nullptr) return;

    terminal_capture_transfer_screen = lv_obj_create(nullptr);
    if (terminal_capture_transfer_screen == nullptr) return;
    lv_obj_remove_style_all(terminal_capture_transfer_screen);
    lv_obj_set_size(terminal_capture_transfer_screen, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(terminal_capture_transfer_screen,
                              theme_color_hex(theme_palette().background), 0);
    lv_obj_set_style_bg_opa(terminal_capture_transfer_screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(terminal_capture_transfer_screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *header = lv_obj_create(terminal_capture_transfer_screen);
    lv_obj_remove_style_all(header);
    lv_obj_set_size(header, SCREEN_WIDTH, HEADER_HEIGHT);
    lv_obj_set_style_bg_color(header, lv_color_hex(NAVY), 0);
    lv_obj_set_style_bg_opa(header, LV_OPA_COVER, 0);
    lv_obj_t *title = lv_label_create(header);
    lv_label_set_text(title, "Capturar por USB");
    lv_obj_set_style_text_font(title, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(HEADER_TEXT), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, APP_SPACE_24, 0);
    lv_obj_t *accent = lv_obj_create(header);
    lv_obj_remove_style_all(accent);
    lv_obj_set_size(accent, 5, 44);
    lv_obj_set_style_bg_color(accent, lv_color_hex(CYAN), 0);
    lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
    lv_obj_align(accent, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *card = lv_obj_create(terminal_capture_transfer_screen);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, 700, 270);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 120);
    set_panel_style(card, lv_color_hex(theme_palette().surface), 20);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(theme_palette().border), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    terminal_capture_status_label = lv_label_create(card);
    lv_obj_set_style_text_font(terminal_capture_status_label, &lv_font_montserrat_26, 0);
    lv_obj_set_style_text_color(terminal_capture_status_label,
                                lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_width(terminal_capture_status_label, 640);
    lv_obj_set_style_text_align(terminal_capture_status_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(terminal_capture_status_label, LV_ALIGN_TOP_MID, 0, 24);

    terminal_capture_progress_bar = lv_bar_create(card);
    lv_obj_set_size(terminal_capture_progress_bar, 600, 28);
    lv_obj_align(terminal_capture_progress_bar, LV_ALIGN_TOP_MID, 0, 86);
    lv_bar_set_range(terminal_capture_progress_bar, 0, terminal_capture_ui::TOTAL_BLOCKS);
    lv_bar_set_value(terminal_capture_progress_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(terminal_capture_progress_bar,
                              lv_color_hex(theme_palette().border), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(terminal_capture_progress_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(terminal_capture_progress_bar, 14, LV_PART_MAIN);
    lv_obj_set_style_bg_color(terminal_capture_progress_bar, lv_color_hex(BLUE), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(terminal_capture_progress_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(terminal_capture_progress_bar, 14, LV_PART_INDICATOR);

    terminal_capture_percent_label = lv_label_create(card);
    lv_obj_set_style_text_font(terminal_capture_percent_label, &lv_font_montserrat_26, 0);
    lv_obj_set_style_text_color(terminal_capture_percent_label,
                                lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_align(terminal_capture_percent_label, LV_ALIGN_TOP_MID, 0, 126);

    terminal_capture_blocks_label = lv_label_create(card);
    lv_obj_set_style_text_font(terminal_capture_blocks_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(terminal_capture_blocks_label,
                                lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_align(terminal_capture_blocks_label, LV_ALIGN_TOP_MID, 0, 158);

    terminal_capture_detail_label = lv_label_create(card);
    lv_obj_set_width(terminal_capture_detail_label, 640);
    lv_obj_set_style_text_font(terminal_capture_detail_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(terminal_capture_detail_label,
                                lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_set_style_text_align(terminal_capture_detail_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(terminal_capture_detail_label, LV_LABEL_LONG_DOT);
    lv_obj_align(terminal_capture_detail_label, LV_ALIGN_TOP_MID, 0, 198);

    lv_scr_load(terminal_capture_transfer_screen);
}

void terminal_capture_return_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || terminal_capture_previous_screen == nullptr ||
        terminal_capture_transfer_screen == nullptr) return;
    lv_scr_load(terminal_capture_previous_screen);
    lv_obj_del_async(terminal_capture_transfer_screen);
    terminal_capture_transfer_screen = nullptr;
    terminal_capture_previous_screen = nullptr;
    terminal_capture_status_label = nullptr;
    terminal_capture_detail_label = nullptr;
    terminal_capture_blocks_label = nullptr;
    terminal_capture_percent_label = nullptr;
    terminal_capture_progress_bar = nullptr;
    terminal_capture_return_button = nullptr;
    terminal_capture_ui_dismiss();
}

void terminal_capture_ui_timer_cb(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    terminal_capture_ui::Snapshot snapshot;
    if (!terminal_capture_get_ui_snapshot(&snapshot)) return;

    if (terminal_capture_transfer_screen == nullptr) {
        create_terminal_capture_transfer_screen();
        if (terminal_capture_transfer_screen == nullptr) return;
        terminal_capture_ui_view_ready();
    }

    if (terminal_capture_status_label == nullptr || terminal_capture_progress_bar == nullptr) return;
    const uint8_t percent = terminal_capture_ui::percent(snapshot.confirmed_blocks);
    lv_bar_set_value(terminal_capture_progress_bar, snapshot.confirmed_blocks, LV_ANIM_OFF);
    char text[64];
    snprintf(text, sizeof(text), "%u%%", static_cast<unsigned>(percent));
    lv_label_set_text(terminal_capture_percent_label, text);
    snprintf(text, sizeof(text), "%u de %u bloques confirmados",
             static_cast<unsigned>(snapshot.confirmed_blocks),
             static_cast<unsigned>(terminal_capture_ui::TOTAL_BLOCKS));
    lv_label_set_text(terminal_capture_blocks_label, text);

    const char *status = "Preparando captura";
    const char *detail = "La imagen de la pantalla está lista.";
    uint32_t status_color = theme_palette().primary_text;
    switch (snapshot.state) {
        case terminal_capture_ui::State::IDLE:
        case terminal_capture_ui::State::PREPARING:
            break;
        case terminal_capture_ui::State::SENDING:
            status = "Enviando";
            detail = "El avance cambia cuando la computadora confirma cada bloque.";
            break;
        case terminal_capture_ui::State::RETRYING:
            status = "Reintentando";
            snprintf(text, sizeof(text), "Reintentando bloque %u de %u (intento %u de %u).",
                     static_cast<unsigned>(snapshot.expected_sequence + 1U),
                     static_cast<unsigned>(terminal_capture_ui::TOTAL_BLOCKS),
                     static_cast<unsigned>(snapshot.retries + 1U),
                     static_cast<unsigned>(terminal_capture_ui::MAX_RETRIES + 1U));
            detail = text;
            status_color = ORANGE;
            break;
        case terminal_capture_ui::State::VERIFYING:
            status = "Verificando";
            detail = "La computadora comprueba y guarda la imagen recibida.";
            break;
        case terminal_capture_ui::State::RECEIVED:
            status = "Captura recibida";
            detail = "La imagen fue verificada y guardada en la computadora.";
            status_color = GREEN;
            break;
        case terminal_capture_ui::State::ERROR:
            status = "Error al enviar";
            status_color = DANGER;
            switch (snapshot.error_code) {
                case 1:
                case 8:
                case 9: detail = "No se pudo reservar memoria para preparar la captura."; break;
                case 3: detail = "La captura de pantalla no terminó a tiempo."; break;
                case 6: detail = "La computadora no confirmó el bloque esperado."; break;
                case 10: detail = "No llegó la confirmación de la imagen verificada."; break;
                default: detail = "La transferencia USB no pudo completarse."; break;
            }
            break;
    }
    lv_label_set_text(terminal_capture_status_label, status);
    lv_obj_set_style_text_color(terminal_capture_status_label, lv_color_hex(status_color), 0);
    lv_label_set_text(terminal_capture_detail_label, detail);

    const bool finished = snapshot.state == terminal_capture_ui::State::RECEIVED ||
                          snapshot.state == terminal_capture_ui::State::ERROR;
    if (finished && terminal_capture_return_button == nullptr) {
        const uint32_t first_new_child = lv_obj_get_child_cnt(terminal_capture_transfer_screen);
        create_action_back_button(terminal_capture_transfer_screen,
                                  terminal_capture_return_event, "Volver");
        terminal_capture_return_button = lv_obj_get_child(terminal_capture_transfer_screen, first_new_child);
    }
}

// ---- Configuracion del maestro (F5a): menu, tema, almacenamiento y desarrollo ----
char settings_wifi_text[72];
char settings_time_text[56];
char settings_storage_text[40];
char dev_build_date[24];

uint32_t to_kb(uint64_t bytes)
{
    const uint64_t kb = bytes / 1024ULL;
    return kb > 0xFFFFFFFFULL ? 0xFFFFFFFFUL : static_cast<uint32_t>(kb);
}

void settings_action(banco_ui::SystemSettingsAction action, void *)
{
    using banco_ui::SystemSettingsAction;
    switch (action) {
    case SystemSettingsAction::BACK: teacher_host::go(teacher_host::View::HOME); break;
    case SystemSettingsAction::OPEN_WIFI: teacher_host::go(teacher_host::View::WIFI); break;
    case SystemSettingsAction::OPEN_TIME: teacher_host::go(teacher_host::View::TIME); break;
    case SystemSettingsAction::LINK_CARD: link_card_mode = true; mostrar_pantalla(PANTALLA_TARJETA); break;
    case SystemSettingsAction::CHANGE_CODE: change_code_mode = true; mostrar_pantalla(PANTALLA_ACCESO); break;
    case SystemSettingsAction::TOGGLE_THEME:
        current_theme = current_theme == AppTheme::DARK ? AppTheme::LIGHT : AppTheme::DARK;
        {
            Preferences prefs;  // el tema sobrevive al reinicio
            if (prefs.begin("banco_ui", false)) {
                prefs.putBool("dark", current_theme == AppTheme::DARK);
                prefs.end();
            }
        }
        teacher_host::go(teacher_host::View::SETTINGS);
        break;
    case SystemSettingsAction::OPEN_STORAGE: teacher_host::go(teacher_host::View::STORAGE); break;
    case SystemSettingsAction::OPEN_BACKUPS: teacher_host::go(teacher_host::View::DEV); break;
    case SystemSettingsAction::OPEN_SYNC: teacher_host::go(teacher_host::View::SYNC); break;
    case SystemSettingsAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

void create_settings_view(lv_obj_t *screen)
{
    const WiFiSnapshot wifi = wifi_manager.snapshot();
    if (wifi.connected) snprintf(settings_wifi_text, sizeof(settings_wifi_text), "Conectado a %s", wifi.ssid);
    else if (wifi.state == WiFiState::CONNECTING) snprintf(settings_wifi_text, sizeof(settings_wifi_text), "Conectando...");
    else snprintf(settings_wifi_text, sizeof(settings_wifi_text), "Sin conexi\xC3\xB3n");
    char date_text[48];
    char time_text[16];
    obtener_texto_fecha_hora(date_text, sizeof(date_text), time_text, sizeof(time_text));
    if (time_text[0] != '-') snprintf(settings_time_text, sizeof(settings_time_text), "%s \xC2\xB7 %.5s", date_text, time_text);
    else snprintf(settings_time_text, sizeof(settings_time_text), "Sin hora sincronizada");
    snprintf(settings_storage_text, sizeof(settings_storage_text), "%s",
             sd_manager.isReady() ? "microSD conectada" : "microSD no disponible");
    banco_ui::SystemSettingsInfo info = {settings_wifi_text, settings_time_text,
                                         current_theme == AppTheme::DARK, settings_storage_text};
    banco_ui::create_system_settings_screen(screen, info, {settings_action, nullptr});
}

void create_sync_view(lv_obj_t *screen)
{
    static char ip[16];
    const WiFiSnapshot wifi = wifi_manager.snapshot();
    snprintf(ip, sizeof(ip), "%s", wifi.ip);
    banco_ui::create_system_sync_screen(screen, wifi.connected ? ip : nullptr, student_directory::ready(),
        {[](void *) { teacher_host::go(teacher_host::View::SETTINGS); }, nullptr});
}

void storage_action(banco_ui::SystemStorageAction action, void *)
{
    using banco_ui::SystemStorageAction;
    switch (action) {
    case SystemStorageAction::BACK: teacher_host::go(teacher_host::View::SETTINGS); break;
    case SystemStorageAction::REFRESH: teacher_host::go(teacher_host::View::STORAGE); break;
    case SystemStorageAction::CHECK:  // solo lectura: no toca archivos
        teacher_host::note(sd_manager.isReady() ? "Revisado: la microSD responde"
                                                : "Revisado: la microSD no est\xC3\xA1 disponible");
        break;
    case SystemStorageAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

void create_storage_view(lv_obj_t *screen)
{
    banco_ui::SystemStorageInfo info = {};
    info.internal_memory = {storage_manager.isReady(), to_kb(storage_manager.getTotalBytes()),
                            to_kb(storage_manager.getUsedBytes())};
    const bool sd_stats = sd_manager.isReady() && sd_manager.filesystemStatsAvailable();
    info.sd_card = {sd_stats, to_kb(sd_manager.totalBytes()), to_kb(sd_manager.usedBytes())};
    info.students_saved = static_cast<uint32_t>(student_directory::count());
    info.movements_saved = static_cast<uint32_t>(storage_manager.getMovementCount());
    banco_ui::create_system_storage_screen(screen, info, {storage_action, nullptr});
}

void format_build_date(char *out, size_t size)
{
    static const char *const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    static const char *const MESES[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                        "jul", "ago", "sep", "oct", "nov", "dic"};
    const char *month = "";
    for (int i = 0; i < 12; ++i) if (strncmp(__DATE__, MONTHS[i], 3) == 0) month = MESES[i];
    snprintf(out, size, "%d %s %s %.5s", atoi(__DATE__ + 4), month, __DATE__ + 7, __TIME__);
}

// ---- Respaldos (pantalla Desarrollo) ----
// Los horarios se guardan en NVS `banco_bkp`. El respaldo automatico por horario NO esta conectado
// todavia (lo hara el chat de almacenamiento); aqui solo "Respaldar datos ahora" y "Verificar".
banco_ui::SystemBackupSettings backup_settings = {false, -1, -1, false, -1, -1, -1};
bool backup_settings_loaded = false;
bool backup_busy = false;
uint8_t backup_requested = 0;  // 1 respaldar datos, 3 verificar el ultimo
uint8_t backup_count = 0;
bool backup_result_ok = false;
char backup_result_text[64] = "";
char backup_last_daily[32] = "Nunca";
char backup_last_weekly[24] = "Nunca";  // fecha del respaldo de configuracion mas reciente
char backup_last_name[32] = "";
char backup_pending_text[48] = "";
uint32_t backup_view_refresh_ms = 0;

void backup_load_settings()
{
    if (backup_settings_loaded) return;
    backup_settings_loaded = true;
    Preferences prefs;
    if (!prefs.begin("banco_bkp", true)) return;
    backup_settings.daily_enabled = prefs.getBool("de", false);
    backup_settings.daily_hour = prefs.getChar("dh", -1);
    backup_settings.daily_minute = prefs.getChar("dm", -1);
    backup_settings.weekly_enabled = prefs.getBool("we", false);
    backup_settings.weekly_weekday = prefs.getChar("wd", -1);
    backup_settings.weekly_hour = prefs.getChar("wh", -1);
    backup_settings.weekly_minute = prefs.getChar("wm", -1);
    prefs.end();
}

void backup_save_settings()
{
    Preferences prefs;
    if (!prefs.begin("banco_bkp", false)) return;
    prefs.putBool("de", backup_settings.daily_enabled);
    prefs.putChar("dh", backup_settings.daily_hour);
    prefs.putChar("dm", backup_settings.daily_minute);
    prefs.putBool("we", backup_settings.weekly_enabled);
    prefs.putChar("wd", backup_settings.weekly_weekday);
    prefs.putChar("wh", backup_settings.weekly_hour);
    prefs.putChar("wm", backup_settings.weekly_minute);
    prefs.end();
}

// Cuenta los respaldos de la microSD y toma el mas reciente (datos_AAAA-MM-DD.respaldo).
void backup_scan()
{
    backup_count = 0;
    backup_last_name[0] = '\0';
    snprintf(backup_last_daily, sizeof(backup_last_daily), "Nunca");
    snprintf(backup_last_weekly, sizeof(backup_last_weekly), "Nunca");
    if (!sd_manager.isReady()) return;
    std::vector<SdFileInfo> entries;
    if (!sd_manager.listDirectory("respaldos", entries).ok()) return;
    String latest;
    String latest_config;
    for (const SdFileInfo &entry : entries) {
        // Respaldo de configuracion: config_AAAA-MM-DD.respaldo (26 caracteres).
        if (!entry.is_directory && entry.name.length() == 26 && entry.name.startsWith("config_") &&
            entry.name.endsWith(".respaldo") &&
            (latest_config.isEmpty() || strcmp(entry.name.c_str(), latest_config.c_str()) > 0))
            latest_config = entry.name;
        if (entry.is_directory || entry.name.length() != 25 || !entry.name.startsWith("datos_") ||
            !entry.name.endsWith(".respaldo")) continue;
        ++backup_count;
        if (latest.isEmpty() || strcmp(entry.name.c_str(), latest.c_str()) > 0) latest = entry.name;
    }
    if (!latest_config.isEmpty()) {
        static const char *const config_months[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
        const int month = atoi(latest_config.c_str() + 12);
        if (month >= 1 && month <= 12)
            snprintf(backup_last_weekly, sizeof(backup_last_weekly), "%d %s %d", atoi(latest_config.c_str() + 15),
                     config_months[month - 1], atoi(latest_config.c_str() + 7));
    }
    {   // con la hora de creación guardada dentro del archivo (si la trae)
        char created[24];
        if (!latest_config.isEmpty() && backup_created_time(latest_config.c_str(), created, sizeof(created)))
            snprintf(backup_last_weekly, sizeof(backup_last_weekly), "%s", created);
        if (!latest.isEmpty() && backup_created_time(latest.c_str(), created, sizeof(created)))
            snprintf(backup_last_daily, sizeof(backup_last_daily), "%s", created);
    }
    if (latest.isEmpty()) return;
    snprintf(backup_last_name, sizeof(backup_last_name), "%s", latest.c_str());
    static const char *const months[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
    const int year = atoi(latest.c_str() + 6);
    const int month = atoi(latest.c_str() + 11);
    const int day = atoi(latest.c_str() + 14);
    if (month >= 1 && month <= 12)
        snprintf(backup_last_daily, sizeof(backup_last_daily), "%d %s %d", day, months[month - 1], year);
    char created_daily[24];
    if (backup_created_time(latest.c_str(), created_daily, sizeof(created_daily)))
        snprintf(backup_last_daily, sizeof(backup_last_daily), "%s", created_daily);
}

banco_ui::SystemDevInfo backup_info()
{
    banco_ui::SystemDevInfo info = {};
    info.last_daily = backup_last_daily;
    info.last_result = backup_result_text[0] != '\0' ? backup_result_text
                       : (backup_count > 0 ? "Hay respaldos en la microSD" : "A\xC3\xBAn sin respaldos");
    info.last_result_ok = backup_result_text[0] != '\0' ? backup_result_ok : backup_count > 0;
    info.backup_count = backup_count;
    info.last_weekly = backup_last_weekly;
    if (!sd_manager.isReady()) snprintf(backup_pending_text, sizeof(backup_pending_text), "Pendiente: microSD no disponible");
    else if (!time_manager.isSynchronized()) snprintf(backup_pending_text, sizeof(backup_pending_text), "Pendiente: sin hora sincronizada");
    else backup_pending_text[0] = '\0';
    info.pending_text = backup_pending_text[0] != '\0' ? backup_pending_text : nullptr;
    info.busy = backup_busy;
    info.settings = backup_settings;
    info.build_version = nullptr;  // el programa no lleva numero de version propio todavia
    info.build_date = dev_build_date;
    return info;
}

void backup_refresh_view()
{
    if (pantalla_actual != PANTALLA_MASTER_MENU || teacher_view != teacher_host::View::DEV) return;
    banco_ui::system_dev_update(lv_scr_act(), backup_info());
}

void backup_run_cb(lv_timer_t *)
{
    const uint8_t request = backup_requested;
    backup_requested = 0;
    if (request == 1) {
        const BackupResult result = backup_run_now(false);
        backup_result_ok = result == BackupResult::OK;
        if (backup_result_ok) snprintf(backup_result_text, sizeof(backup_result_text), "OK");
        else snprintf(backup_result_text, sizeof(backup_result_text), "Fall\xC3\xB3: %s", backup_result_name(result));
    } else if (request == 2) {
        const BackupResult result = backup_config_now(false);
        backup_result_ok = result == BackupResult::OK;
        if (backup_result_ok) snprintf(backup_result_text, sizeof(backup_result_text), "Configuraci\xC3\xB3n respaldada");
        else snprintf(backup_result_text, sizeof(backup_result_text), "Fall\xC3\xB3: %s", backup_result_name(result));
    } else if (request == 3) {
        backup_scan();
        if (backup_last_name[0] == '\0') {
            backup_result_ok = false;
            snprintf(backup_result_text, sizeof(backup_result_text), "No hay respaldos que verificar");
        } else {
            backup_result_ok = backup_verify(backup_last_name);
            snprintf(backup_result_text, sizeof(backup_result_text), backup_result_ok ? "Respaldo sano" : "Fall\xC3\xB3: respaldo da\xC3\xB1" "ado");
        }
    }
    backup_scan();
    backup_busy = false;
    backup_refresh_view();
}

void backup_start(uint8_t request)
{
    if (backup_busy || !sd_manager.isReady()) return;
    backup_busy = true;
    backup_requested = request;
    backup_refresh_view();  // muestra "Trabajando..." antes de bloquear la pantalla
    lv_timer_t *timer = lv_timer_create(backup_run_cb, 200, nullptr);
    lv_timer_set_repeat_count(timer, 1);
}

void dev_action(banco_ui::SystemDevAction action, const banco_ui::SystemBackupSettings *settings, void *)
{
    using banco_ui::SystemDevAction;
    switch (action) {
    case SystemDevAction::BACK: teacher_host::go(teacher_host::View::SETTINGS); break;
    case SystemDevAction::BACKUP_DATA_NOW: backup_start(1); break;
    case SystemDevAction::BACKUP_CONFIG_NOW: backup_start(2); break;
    case SystemDevAction::VERIFY_LAST: backup_start(3); break;
    case SystemDevAction::SETTINGS_CHANGED:
        if (settings != nullptr) { backup_settings = *settings; backup_save_settings(); }
        break;
    case SystemDevAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

void create_dev_view(lv_obj_t *screen)
{
    format_build_date(dev_build_date, sizeof(dev_build_date));
    backup_load_settings();
    backup_scan();
    banco_ui::create_system_dev_screen(screen, backup_info(), {dev_action, nullptr});
}

// ---- Hora y fecha ----
char time_last_sync_text[40];
uint32_t time_view_refresh_ms = 0;

const char *const MESES_CORTOS[12] = {"ene", "feb", "mar", "abr", "may", "jun",
                                      "jul", "ago", "sep", "oct", "nov", "dic"};

void time_action(banco_ui::SystemTimeAction action, const banco_ui::SystemTimeValues *values, void *)
{
    using banco_ui::SystemTimeAction;
    switch (action) {
    case SystemTimeAction::BACK: teacher_host::go(teacher_host::View::SETTINGS); break;
    case SystemTimeAction::SYNC_NOW:
        if (time_manager.requestSync(wifi_manager.isConnected())) {
            teacher_host::note("Sincronizando con internet...");
            time_view_refresh_ms = millis() + 3500;
        } else {
            teacher_host::note("Sin Wi-Fi: no se puede sincronizar");
        }
        break;
    case SystemTimeAction::SET_MANUAL:
        if (values != nullptr &&
            time_manager.setManual(values->year, values->month, values->day, values->hour, values->minute))
            teacher_host::note("Hora guardada");
        else
            teacher_host::note("No se pudo guardar: la fecha no es v\xC3\xA1lida");
        break;
    case SystemTimeAction::CHANGE_ZONE:
        if (values != nullptr) time_manager.setZone(values->zone_index);
        break;
    case SystemTimeAction::CHANGE_FORMAT:
        if (values != nullptr) time_manager.setUse24Hour(values->format24);
        break;
    case SystemTimeAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

void create_time_view(lv_obj_t *screen)
{
    time_view_refresh_ms = 0;
    banco_ui::SystemTimeInfo info = {};
    struct tm local = {};
    const bool known = time_manager.getLocalTime(local);
    info.values.year = known ? static_cast<uint16_t>(local.tm_year + 1900) : 2026;
    info.values.month = known ? static_cast<uint8_t>(local.tm_mon + 1) : 1;
    info.values.day = known ? static_cast<uint8_t>(local.tm_mday) : 1;
    info.values.hour = known ? static_cast<uint8_t>(local.tm_hour) : 8;
    info.values.minute = known ? static_cast<uint8_t>(local.tm_min) : 0;
    info.values.zone_index = time_manager.zoneIndex();
    info.values.format24 = time_manager.use24Hour();
    info.values.source = !time_manager.isSynchronized() ? banco_ui::SystemTimeSource::UNSYNCED
                         : time_manager.source() == TimeSource::MANUAL ? banco_ui::SystemTimeSource::MANUAL
                                                                       : banco_ui::SystemTimeSource::INTERNET;
    const time_t last = time_manager.lastSyncEpoch();
    struct tm last_local = {};
    if (last > 0 && localtime_r(&last, &last_local) != nullptr) {
        snprintf(time_last_sync_text, sizeof(time_last_sync_text), "%d %s \xC2\xB7 %02d:%02d",
                 last_local.tm_mday, MESES_CORTOS[last_local.tm_mon % 12], last_local.tm_hour, last_local.tm_min);
        info.last_sync_text = time_last_sync_text;
    }
    banco_ui::create_system_time_screen(screen, info, {time_action, nullptr});
}

// ---- Wi-Fi ----
constexpr size_t WIFI_VIEW_MAX = 16;
char wifi_view_names[WIFI_VIEW_MAX][33];
banco_ui::SystemWifiNetwork wifi_view_nets[WIFI_VIEW_MAX];
uint16_t wifi_view_count = 0;
uint32_t wifi_view_revision = UINT32_MAX;
bool wifi_view_connecting = false;

uint8_t wifi_view_bars(int32_t rssi)
{
    return rssi >= -55 ? 4 : rssi >= -65 ? 3 : rssi >= -75 ? 2 : rssi >= -85 ? 1 : 0;
}

void wifi_view_build()
{
    const WiFiSnapshot snapshot = wifi_manager.snapshot();
    int32_t rssi[WIFI_VIEW_MAX] = {};
    wifi_view_count = 0;
    const size_t found = wifi_manager.getScanResultCount();
    for (size_t i = 0; i < found && wifi_view_count < WIFI_VIEW_MAX; ++i) {
        const WifiNetworkInfo info = wifi_manager.getScanResult(i);
        if (info.ssid.length() == 0 || info.ssid.length() > 32) continue;
        bool repeated = false;
        for (uint16_t j = 0; j < wifi_view_count; ++j)
            if (info.ssid == wifi_view_names[j]) repeated = true;
        if (repeated) continue;
        const uint16_t n = wifi_view_count++;
        snprintf(wifi_view_names[n], sizeof(wifi_view_names[n]), "%s", info.ssid.c_str());
        const bool connected = snapshot.connected && info.ssid == snapshot.ssid;
        const bool rejected = wifi_manager.passwordRejected() && wifi_manager.rejectedSsid() == info.ssid;
        wifi_view_nets[n] = {wifi_view_names[n], wifi_view_bars(info.rssi), info.secured, connected,
                             !connected && !rejected && wifi_manager.hasSavedNetwork(info.ssid)};
        rssi[n] = info.rssi;
    }
    // Conectada primero, luego las guardadas y despues por senal.
    auto rank = [&](uint16_t n) { return (wifi_view_nets[n].connected ? 2 : wifi_view_nets[n].saved ? 1 : 0); };
    for (uint16_t a = 0; a + 1 < wifi_view_count; ++a)
        for (uint16_t b = 0; b + 1 < wifi_view_count - a; ++b) {
            const bool swap = rank(b) < rank(b + 1) || (rank(b) == rank(b + 1) && rssi[b] < rssi[b + 1]);
            if (!swap) continue;
            banco_ui::SystemWifiNetwork tmp_net = wifi_view_nets[b];
            wifi_view_nets[b] = wifi_view_nets[b + 1];
            wifi_view_nets[b + 1] = tmp_net;
            const int32_t tmp_rssi = rssi[b]; rssi[b] = rssi[b + 1]; rssi[b + 1] = tmp_rssi;
        }
}

banco_ui::SystemWifiInfo wifi_view_info()
{
    banco_ui::SystemWifiInfo info = {};
    info.networks = wifi_view_nets;
    info.network_count = wifi_view_count;
    info.scanning = wifi_manager.isScanInProgress();
    return info;
}

void wifi_action(banco_ui::SystemWifiAction action, int32_t index, void *)
{
    using banco_ui::SystemWifiAction;
    switch (action) {
    case SystemWifiAction::BACK:
        wifi_manager.cancelPendingConnection();
        teacher_host::go(teacher_host::View::SETTINGS);
        break;
    case SystemWifiAction::CONNECT_REQUESTED: {
        const bool hidden = index == -2;  // red oculta: el nombre lo escribio el maestro
        if (!hidden && (index < 0 || index >= wifi_view_count)) break;
        const String ssid = hidden ? String(banco_ui::system_wifi_manual_name()) : String(wifi_view_nets[index].name);
        const char *typed = banco_ui::system_wifi_password();
        String password = typed != nullptr ? String(typed) : String();
        if (password.length() == 0) wifi_manager.getSavedPassword(ssid, password);
        wifi_view_connecting = wifi_manager.connectToNetwork(ssid, password);
        if (!wifi_view_connecting) banco_ui::system_wifi_show_result(false, "Revisa el nombre o la clave");
        break;
    }
    case SystemWifiAction::FORGET_REQUESTED:
        if (index >= 0 && index < wifi_view_count) {
            wifi_manager.forgetNetwork(String(wifi_view_nets[index].name));
            wifi_view_build();
            banco_ui::system_wifi_update(wifi_view_info());
        }
        break;
    case SystemWifiAction::SHOW_PASSWORD_REQUESTED:
        if (index >= 0 && index < wifi_view_count) {
            String saved;
            const bool found = wifi_manager.getSavedPassword(String(wifi_view_nets[index].name), saved);
            banco_ui::system_wifi_show_password(wifi_view_nets[index].name, found ? saved.c_str() : nullptr);
        }
        break;
    case SystemWifiAction::CANCEL_REQUESTED:
        wifi_manager.cancelPendingConnection();
        wifi_view_connecting = false;
        break;
    case SystemWifiAction::SCAN_REQUESTED:
        wifi_view_revision = UINT32_MAX;
        wifi_manager.startScan();
        banco_ui::system_wifi_update(wifi_view_info());
        break;
    case SystemWifiAction::DONE: teacher_host::go(teacher_host::View::SETTINGS); break;
    case SystemWifiAction::TIMEOUT:
        wifi_manager.cancelPendingConnection();
        teacher_host::exit_session();
        break;
    }
}

void create_wifi_view(lv_obj_t *screen)
{
    wifi_manager.cancelPendingConnection();
    wifi_view_connecting = false;
    wifi_view_revision = UINT32_MAX;
    wifi_manager.startScan();
    wifi_view_build();
    banco_ui::create_system_wifi_screen(screen, wifi_view_info(), {wifi_action, nullptr});
}

// ---- Actualizaciones ----
void ota_action(banco_ui::SystemOtaAction action, void *)
{
    using banco_ui::SystemOtaAction;
    switch (action) {
    case SystemOtaAction::BACK: teacher_host::go(teacher_host::View::HOME); break;
    case SystemOtaAction::CHECK_REQUESTED:
    case SystemOtaAction::UPDATE_CONFIRMED:
        teacher_host::note("Las actualizaciones a\xC3\xBAn no est\xC3\xA1n habilitadas");
        break;
    case SystemOtaAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

void create_ota_view(lv_obj_t *screen)
{
    // El motor de actualizaciones esta apagado en este firmware y su autorizacion la da el
    // Panel Maestro (aun no conectado): la pantalla solo informa, sin botones activos.
    static char version[24];
    const OtaSnapshot snapshot = ota_manager.snapshot();
    if (snapshot.current_version[0] != '\0') snprintf(version, sizeof(version), "%s", snapshot.current_version);
    else format_build_date(version, sizeof(version));  // sin version propia: la fecha de compilacion
    banco_ui::SystemOtaInfo info = {};
    info.current_version = version;
    info.status = banco_ui::SystemOtaStatus::UNAVAILABLE;
    info.last_check = "Las autoriza el Panel Maestro";
    banco_ui::create_system_ota_screen(screen, info, {ota_action, nullptr, nullptr});
}

// Se llama cada medio segundo: busquedas de Wi-Fi, resultado de conexion y avisos de la hora.
void update_system_views()
{
    if (pantalla_actual != PANTALLA_MASTER_MENU || !teacher_session) return;
    if (teacher_view == teacher_host::View::WIFI) {
        if (banco_ui::system_wifi_list_visible() && wifi_manager.hasScanCompleted() &&
            !wifi_manager.isScanInProgress() && wifi_view_revision != wifi_manager.scanRevision()) {
            wifi_view_revision = wifi_manager.scanRevision();
            wifi_view_build();
            banco_ui::system_wifi_update(wifi_view_info());
        }
        if (wifi_view_connecting) {
            const WiFiManualResult result = wifi_manager.manualConnectionResult();
            if (result == WiFiManualResult::SUCCEEDED || result == WiFiManualResult::SAVE_FAILED) {
                wifi_view_connecting = false;
                banco_ui::system_wifi_show_result(true, nullptr);
            } else if (result == WiFiManualResult::FAILED) {
                wifi_view_connecting = false;
                const WiFiFailure failure = wifi_manager.lastFailure();
                banco_ui::system_wifi_show_result(false,
                    failure == WiFiFailure::WRONG_PASSWORD ? "Clave incorrecta. Escr\xC3\xAD" "bela de nuevo"
                    : failure == WiFiFailure::NO_SIGNAL ? "No se encontr\xC3\xB3 la red o la se\xC3\xB1" "al es d\xC3\xA9" "bil"
                                                        : "Revisa la clave y la se\xC3\xB1" "al de la red");
            }
        }
    } else if (teacher_view == teacher_host::View::DEV) {
        if (backup_view_refresh_ms == 0 || static_cast<int32_t>(millis() - backup_view_refresh_ms) >= 0) {
            backup_view_refresh_ms = millis() + 1000;
            backup_refresh_view();
        }
    } else if (teacher_view == teacher_host::View::TIME && time_view_refresh_ms != 0 &&
               static_cast<int32_t>(millis() - time_view_refresh_ms) >= 0) {
        time_view_refresh_ms = 0;
        teacher_host::go(teacher_host::View::TIME);
    }
}

void teacher_home_action(banco_ui::TeacherHomeAction action, void *)
{
    switch (action) {
    case banco_ui::TeacherHomeAction::ACCOUNTS: teacher_host::go(teacher_host::View::STUDENTS_MENU); break;
    case banco_ui::TeacherHomeAction::FINANCES: teacher_host::go(teacher_host::View::FINANCE); break;
    case banco_ui::TeacherHomeAction::ACTIVITIES: teacher_host::go(teacher_host::View::ACTIVITIES); break;
    case banco_ui::TeacherHomeAction::SETTINGS: teacher_host::go(teacher_host::View::SETTINGS); break;
    case banco_ui::TeacherHomeAction::STORAGE: teacher_host::go(teacher_host::View::STORAGE); break;
    case banco_ui::TeacherHomeAction::LOGOUT: mostrar_pantalla(PANTALLA_ESPERA); break;
    case banco_ui::TeacherHomeAction::DEV_TOOLS: teacher_host::go(teacher_host::View::DEV); break;
    case banco_ui::TeacherHomeAction::EVALUATION:
        teacher_evaluation::reset();  // siempre entra por el inicio de Evaluacion (campos formativos / asignaturas)
        teacher_host::go(teacher_host::View::EVALUATION);
        break;
    case banco_ui::TeacherHomeAction::EDIT_DATA: teacher_host::go(teacher_host::View::EDIT_DATA); break;
    case banco_ui::TeacherHomeAction::OTA: teacher_host::go(teacher_host::View::OTA); break;
    case banco_ui::TeacherHomeAction::NOTIFICATIONS:
        teacher_host::note("Disponible en el siguiente paso");
        break;
    }
}

// PANTALLA_MASTER_MENU es toda el area del maestro; teacher_view elige que se dibuja.
void create_master_menu_screen(lv_obj_t *screen)
{
    switch (teacher_view) {
    case teacher_host::View::HOME: {
        banco_ui::TeacherHomeActions actions = {teacher_home_action, nullptr};
        actions.notices = teacher_notices::list();
        banco_ui::create_teacher_home_screen(screen, actions);
        break;
    }
    case teacher_host::View::STUDENTS_MENU: teacher_students::create_menu(screen); break;
    case teacher_host::View::STUDENTS: teacher_students::create(screen); break;
    case teacher_host::View::ACTIVITIES: teacher_activities::create(screen); break;
    case teacher_host::View::STUDENT_FORM: teacher_data::create_form(screen); break;
    case teacher_host::View::EDIT_DATA: teacher_data::create_edit_data(screen); break;
    case teacher_host::View::SETTINGS: create_settings_view(screen); break;
    case teacher_host::View::SYNC: create_sync_view(screen); break;
    case teacher_host::View::STORAGE: create_storage_view(screen); break;
    case teacher_host::View::DEV: create_dev_view(screen); break;
    case teacher_host::View::EVALUATION: teacher_evaluation::create(screen); break;
    case teacher_host::View::TIME: create_time_view(screen); break;
    case teacher_host::View::WIFI: create_wifi_view(screen); break;
    case teacher_host::View::OTA: create_ota_view(screen); break;
    case teacher_host::View::CARDS:
        cards_waiting = false;
        teacher_cards::create(screen);
        break;
    case teacher_host::View::FINANCE:
    case teacher_host::View::MOVEMENT:
    case teacher_host::View::MOVEMENT_LOG: teacher_finance::create(screen, teacher_view); break;
    }
}

std::vector<uint16_t> registered_activity_student_ids()
{
    std::vector<uint16_t> ids;
    ids.reserve(getStudentCount());
    for (size_t i = 0; i < getStudentCount(); ++i) {
        const Student *student = getStudentAtIndex(i);
        if (student != nullptr) ids.push_back(student->student_id);
    }
    return ids;
}

ActivityConfiguration activity_configuration_from_draft()
{
    ActivityConfiguration configuration;
    configuration.activity_number_enabled = activity_draft.activity_number_enabled;
    configuration.activity_number = activity_draft.activity_number;
    configuration.timed = activity_draft.timed;
    configuration.duration_seconds = activity_draft.timed ? activity_draft.duration_seconds : 0;
    configuration.reward_amount = activity_draft.reward_amount;
    configuration.participant_mode = activity_draft.participant_mode;
    configuration.selected_student_ids = activity_draft.selected_student_ids;
    return configuration;
}

const char *activity_session_status_text(ActivitySessionStatus status)
{
    switch (status) {
        case ActivitySessionStatus::ACTIVE: return "Activa";
        case ActivitySessionStatus::FINISHED: return "Finalizada";
        case ActivitySessionStatus::CANCELLED: return "Cancelada";
    }
    return "Desconocido";
}

void activity_session_time_text(const ActivitySession &session,
                                char *buffer, size_t buffer_size)
{
    struct tm local_time = {};
    const bool valid_time = time_manager.getLocalTime(local_time);
    time_t epoch = 0;
    time(&epoch);
    const ActivityRemainingTime remaining = getActivityRemainingTime(
        session, static_cast<int64_t>(epoch), valid_time);
    switch (remaining.state) {
        case ActivityRemainingState::UNTIMED:
            snprintf(buffer, buffer_size, "Sin tiempo");
            break;
        case ActivityRemainingState::PENDING_VALID_TIME:
            snprintf(buffer, buffer_size, "Hora pendiente de verificar");
            break;
        case ActivityRemainingState::RUNNING: {
            const uint32_t hours = remaining.seconds / 3600U;
            const uint32_t minutes = (remaining.seconds % 3600U) / 60U;
            const uint32_t seconds = remaining.seconds % 60U;
            snprintf(buffer, buffer_size, "Quedan %02lu:%02lu:%02lu",
                     static_cast<unsigned long>(hours),
                     static_cast<unsigned long>(minutes),
                     static_cast<unsigned long>(seconds));
            break;
        }
        case ActivityRemainingState::EXPIRED:
            snprintf(buffer, buffer_size, "Tiempo agotado");
            break;
        case ActivityRemainingState::CLOSED:
            snprintf(buffer, buffer_size, "%s", activity_session_status_text(session.status));
            break;
    }
}

void activity_ui_timer_cb(lv_timer_t *timer)
{
    if (pantalla_actual != PANTALLA_ACTIVITY_SESSIONS && pantalla_actual != PANTALLA_ACTIVITY_DETAIL) {
        lv_timer_del(timer);
        if (activity_ui_timer == timer) activity_ui_timer = nullptr;
        activity_time_labels.clear();
        return;
    }
    for (const ActivityTimeLabel &entry : activity_time_labels) {
        if (entry.label == nullptr) continue;
        char remaining[64];
        char text[256];
        activity_session_time_text(entry.session, remaining, sizeof(remaining));
        snprintf(text, sizeof(text), "%s%s", entry.prefix, remaining);
        lv_label_set_text(entry.label, text);
    }
}

enum class ActivityClaimCheck : uint8_t { READY, ACCOUNT_MISSING, INVALID };

void create_wifi_network_row(lv_obj_t *parent, size_t index)
{
    const WifiNetworkInfo network = wifi_manager.getScanResult(index);
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 728, 56);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 8 + static_cast<lv_coord_t>(index * 64));
    apply_arcade_button_style(row, 0xE8F0FF, BLUE, true);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, arcade_button_feedback_event, LV_EVENT_ALL, nullptr);
    lv_obj_add_event_cb(row, wifi_network_select_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<uintptr_t>(index)));

    lv_obj_t *ssid = lv_label_create(row);
    lv_label_set_text(ssid, network.ssid.c_str());
    lv_obj_set_style_text_font(ssid, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(ssid, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_width(ssid, 690);
    lv_label_set_long_mode(ssid, LV_LABEL_LONG_DOT);
    lv_obj_align(ssid, LV_ALIGN_TOP_LEFT, 16, 5);

    char detail[48];
    snprintf(detail, sizeof(detail), "%ld dBm | %s", static_cast<long>(network.rssi),
             network.secured ? "PROTEGIDA" : "ABIERTA");
    lv_obj_t *info = lv_label_create(row);
    lv_label_set_text(info, detail);
    lv_obj_set_style_text_font(info, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(info, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_align(info, LV_ALIGN_BOTTOM_LEFT, 16, -4);
}

void refresh_wifi_network_list()
{
    if (wifi_scan_list == nullptr) return;
    lv_obj_clean(wifi_scan_list);
    const size_t count = wifi_manager.getScanResultCount();
    for (size_t i = 0; i < count; ++i) create_wifi_network_row(wifi_scan_list, i);
}

void update_wifi_setup_ui()
{
    if (pantalla_actual == PANTALLA_WIFI_REDES && wifi_scan_status_label && wifi_scan_list) {
        if (wifi_manager.isScanInProgress()) {
            lv_label_set_text(wifi_scan_status_label, "Escaneando redes...");
        } else if (!wifi_manager.hasScanCompleted()) {
            lv_label_set_text(wifi_scan_status_label, "Toca ESCANEAR para buscar redes.");
        } else if (wifi_rendered_scan_revision != wifi_manager.scanRevision()) {
            wifi_rendered_scan_revision = wifi_manager.scanRevision();
            refresh_wifi_network_list();
            if (wifi_manager.scanFailed()) lv_label_set_text(wifi_scan_status_label, "No se pudo completar el escaneo.");
            else if (wifi_manager.getScanResultCount() == 0) lv_label_set_text(wifi_scan_status_label, "No se encontraron redes. Prueba ESCANEAR otra vez.");
            else lv_label_set_text_fmt(wifi_scan_status_label, "Redes encontradas: %u", static_cast<unsigned>(wifi_manager.getScanResultCount()));
        }
    }

    if (pantalla_actual == PANTALLA_WIFI_PROGRESS && wifi_connect_status_label) {
        const WiFiManualResult result = wifi_manager.manualConnectionResult();
        if (result == WiFiManualResult::SUCCEEDED || result == WiFiManualResult::SAVE_FAILED || result == WiFiManualResult::FAILED) {
            mostrar_pantalla(PANTALLA_WIFI_RESULT);
        }
    }
}

lv_obj_t *make_content_panel(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                             lv_coord_t width, lv_coord_t height, uint32_t color)
{
    lv_obj_t *panel = lv_obj_create(parent); lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, width, height); lv_obj_set_pos(panel, x, y);
    apply_student_surface_style(panel, 16);
    uint32_t accent = BLUE;
    if (color == 0xFFF4D8) accent = YELLOW;
    else if (color == 0xFBEAF2) accent = DANGER;
    else if (color == 0xE4F7EC) accent = GREEN;
    else if (color == 0xEEE8FF) accent = PURPLE;
    else if (color == 0xDDF3FF || color == 0xE8F0FF) accent = ELECTRIC_BLUE;
    lv_obj_t *marker = make_shape(panel, 44, 3, accent, 2);
    lv_obj_align(marker, LV_ALIGN_TOP_LEFT, APP_SPACE_16, 5);
    return panel;
}

void transfer_clear_state()
{
    transfer_sender_id = 0; transfer_receiver_id = 0; transfer_amount = 0; transfer_receiver_detected = false; transfer_balance_warning = false; transfer_keypad_buffer[0] = '\0';
}

void transfer_set_amount(int32_t delta)
{
    const uint32_t balance = getStudentBalance() > 0 ? static_cast<uint32_t>(getStudentBalance()) : 0;
    int64_t next = static_cast<int64_t>(transfer_amount) + delta;
    if (next < 0) next = 0;
    if (next > static_cast<int64_t>(balance)) {
        next = balance;
        transfer_balance_warning = true;
    } else if (transfer_feedback_label) {
        transfer_balance_warning = false;
    }
    transfer_amount = static_cast<uint32_t>(next);
}

void mostrar_pantalla(Pantalla pantalla)
{
    if (transition_in_progress) return;
    if (pantalla == PANTALLA_ESPERA) {
        teacher_session = false; link_card_mode = false; change_code_mode = false;
        transfer_intent = false;
        session_student_id = 0;
    }
    update_student_theme_for(pantalla);
    const bool access_screen = pantalla == PANTALLA_ESPERA || pantalla == PANTALLA_TARJETA ||
        pantalla == PANTALLA_ACCESO || is_student_session_screen(pantalla) ||
        (pantalla == PANTALLA_MASTER_MENU && teacher_session);
    banco_ui::set_light_theme(current_theme == AppTheme::LIGHT);
    if (activity_ui_timer != nullptr) {
        lv_timer_del(activity_ui_timer);
        activity_ui_timer = nullptr;
    }
    activity_time_labels.clear();
    const Pantalla previous_screen = pantalla_actual;
    lv_obj_t *const previous_screen_obj = lv_scr_act();
    transition_in_progress = true;
    const uint32_t screen_create_started_ms = millis();
    if (demo_detection_timer && pantalla != PANTALLA_DETECCION) { lv_timer_del(demo_detection_timer); demo_detection_timer = nullptr; }

    lv_obj_t *next_screen = lv_obj_create(nullptr);
    lv_obj_remove_style_all(next_screen);
    lv_obj_set_size(next_screen, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(next_screen, theme_color_hex(theme_palette().background), 0);
    lv_obj_set_style_bg_opa(next_screen, LV_OPA_COVER, 0);

    pantalla_actual = pantalla;
    wifi_ui_needs_refresh = true;
    nfc_message_label = nullptr; nfc_hint_label = nullptr; nfc_status_label = nullptr; wifi_status_label = nullptr; wifi_config_state_label = nullptr; wifi_config_ssid_label = nullptr; wifi_config_ip_label = nullptr; wifi_config_rssi_label = nullptr; wifi_scan_status_label = nullptr; wifi_scan_list = nullptr; wifi_password_textarea = nullptr; wifi_manual_ssid_textarea = nullptr; wifi_keyboard = nullptr; wifi_connect_status_label = nullptr; motivation_label = nullptr; waiting_indicator = nullptr; nfc_panel = nullptr; clock_label = nullptr; date_label = nullptr; balance_amount_label = nullptr; balance_demo_label = nullptr; balance_unit_label = nullptr; transfer_feedback_label = nullptr; transfer_keypad_input_label = nullptr; account_entry_confirm_button = nullptr;
    performance_overlay = nullptr; performance_label = nullptr;
    top_clock_label = nullptr;
    activity_keypad_value_label = nullptr; activity_keypad_feedback_label = nullptr;
    if (pantalla == PANTALLA_ALUMNO) register_student_activity();
    if (!access_screen) create_particle_background(next_screen, particle_intensity_for_screen(pantalla));
    switch (pantalla) {
        case PANTALLA_ESPERA: create_welcome_access_screen(next_screen); break;
        case PANTALLA_TARJETA: create_card_access_screen(next_screen); break;
        case PANTALLA_ACCESO: create_access_screen(next_screen); break;
        case PANTALLA_INICIO_ALUMNO: create_student_access_home(next_screen); break;
        case PANTALLA_ALUMNO_CUENTA:
        case PANTALLA_ALUMNO_PROGRESO:
        case PANTALLA_ALUMNO_FLUIDEZ:
        case PANTALLA_ALUMNO_DICTADO:
        case PANTALLA_ALUMNO_COMPRENSION:
        case PANTALLA_ALUMNO_METAS:
        case PANTALLA_ALUMNO_TRANSFERIR:
        case PANTALLA_ALUMNO_CONFIG:
        case PANTALLA_ALUMNO_CLAVE:
        case PANTALLA_ALUMNO_APARIENCIA: create_student_session_screen(next_screen, pantalla); break;
        case PANTALLA_MASTER_MENU: create_master_menu_screen(next_screen); break;
    }
    if (access_screen) banco_ui::refresh_button_contrast(next_screen);
    if (access_screen) add_top_clock(next_screen, pantalla != PANTALLA_ESPERA);
    show_photo_area(access_screen);
    if (pantalla == PANTALLA_ACTIVITY_SESSIONS || pantalla == PANTALLA_ACTIVITY_DETAIL)
        activity_ui_timer = lv_timer_create(activity_ui_timer_cb, 1000, nullptr);
    create_performance_overlay(next_screen);
    performance_screen_create_ms = millis() - screen_create_started_ms;
    if (PERFORMANCE_TEST_ENABLED) {
        performance_stats[static_cast<uint8_t>(pantalla)].create_ms = performance_screen_create_ms;
        Serial.printf("[Perf] Create %s %lums\n", performance_screen_name(pantalla),
                      static_cast<unsigned long>(performance_screen_create_ms));
    }
    char date_text[48];
    char time_text[16];
    obtener_texto_fecha_hora(date_text, sizeof(date_text), time_text, sizeof(time_text));
    if (clock_label) lv_label_set_text(clock_label, time_text);
    if (boot_defer_screen_load) {
        boot_deferred_screen = next_screen;
        transition_in_progress = false;
        return;
    }
    performance_transition_from = previous_screen;
    performance_transition_to = pantalla;
    performance_transition_started_ms = millis();
    if (FRAME_TIMING_TEST_ENABLED && frame_timing_test_running) {
        char transition_label[48];
        snprintf(transition_label, sizeof(transition_label), "%s->%s",
                 performance_screen_name(previous_screen), performance_screen_name(pantalla));
        frame_timing_begin(transition_label, true, 0);
    }
    lv_obj_set_style_opa(next_screen, LV_OPA_COVER, 0);
    lv_obj_set_pos(next_screen, 0, 0);
    lv_scr_load(next_screen);
    if (previous_screen_obj != nullptr && previous_screen_obj != next_screen) {
        lv_obj_del_async(previous_screen_obj);
    }
    performance_transition_ms = millis() - performance_transition_started_ms;
    if (PERFORMANCE_TEST_ENABLED) {
        PerformanceScreenStats &stats = performance_stats[static_cast<uint8_t>(performance_transition_to)];
        stats.transition_ms = performance_transition_ms;
        Serial.printf("[Perf] Instant screen change %s->%s %lums\n",
                      performance_screen_name(performance_transition_from),
                      performance_screen_name(performance_transition_to),
                      static_cast<unsigned long>(performance_transition_ms));
    }
    transition_in_progress = false;
    if (FRAME_TIMING_TEST_ENABLED && frame_timing_test_running &&
        frame_timing_capture_active && frame_timing_current.transition) {
        frame_timing_finish();
        char screen_label[48];
        snprintf(screen_label, sizeof(screen_label), "%s active",
                 performance_screen_name(pantalla_actual));
        frame_timing_begin(screen_label, false);
        if (frame_timing_test_timer) {
            lv_timer_set_period(frame_timing_test_timer, FRAME_TIMING_PHASE_HOLD_MS);
            lv_timer_reset(frame_timing_test_timer);
        }
    }
}

void create_ui()
{
    if (!boot_defer_screen_load) {
        lv_obj_t *screen = lv_scr_act();
        lv_obj_set_style_bg_color(screen, lv_color_hex(0xF7FBFF), 0);
        lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    }
    mostrar_pantalla(PANTALLA_ESPERA);
    lv_timer_create(update_clock_timer, 1000, nullptr);
    lv_timer_create(update_nfc_ui_timer, 100, nullptr); lv_timer_create([](lv_timer_t *) { update_wifi_ui(); update_wifi_setup_ui(); }, 500, nullptr);
    if (!boot_defer_screen_load && session_timeout_lv_timer == nullptr) {
        session_timeout_lv_timer = lv_timer_create(session_timeout_timer, 1000, nullptr);
    }
    performance_timer = lv_timer_create(update_performance_overlay, 1000, nullptr);
}

void startup_progress_timer_cb(lv_timer_t *timer)
{
    if (!boot_setup_complete) return;
    // Keep the pending-image diagnostic screen visible until both operator
    // checks pass and the OTA manager confirms the image.
    if (ota_boot_validation_screen_active.load()) return;

    const uint32_t now = millis();
    if (now - boot_last_detail_update_ms >= 250) {
        boot_last_detail_update_ms = now;
        update_boot_detail();
    }

    if (!boot_wifi_resolved) {
        const WiFiState wifi_state = wifi_manager.state();
        const uint32_t elapsed = now - boot_wifi_started_ms;
        // Sin red guardada no hay nada que esperar: se continua enseguida. Con red guardada se espera
        // a que conecte (y luego a la hora) y solo se sigue si el intento falla o pasa demasiado tiempo.
        const bool no_saved_network = !wifi_manager.hasSavedCredentials() && elapsed >= 800 &&
                                      wifi_state != WiFiState::CONNECTED;
        const bool attempt_failed = wifi_state == WiFiState::ERROR && elapsed >= 800;
        const bool connection_timeout = elapsed >= BOOT_WIFI_MAX_WAIT_MS;
        if (wifi_state == WiFiState::CONNECTED) {
            if (!boot_wifi_connection_seen) {
                boot_wifi_connection_seen = true;
                boot_wifi_connected_ms = now;
            }
            set_boot_progress(76, "Wi-Fi conectado");
            if (time_manager.isSynchronized()) {
                set_boot_progress(82, "Hora sincronizada");
                set_boot_progress(85, sd_boot_status_text());
                boot_wifi_resolved = true;
            } else if (now - boot_wifi_connected_ms >= BOOT_NTP_WAIT_MS) {
                boot_ntp_fallback_elapsed = true;
                set_boot_progress(82, "Hora: pendiente; continuando");
                set_boot_progress(85, sd_boot_status_text());
                boot_wifi_resolved = true;
            } else {
                set_boot_progress(82, "Sincronizando hora...");
            }
        } else if (no_saved_network || attempt_failed || connection_timeout) {
            set_boot_progress(76, no_saved_network ? "Sin red guardada; continuando" : "Wi-Fi no disponible; continuando");
            set_boot_progress(82, "Hora: pendiente; continuando");
            set_boot_progress(85, sd_boot_status_text());
            boot_wifi_resolved = true;
        }
    }

    if (!boot_wifi_resolved) return;

    if (!boot_ui_prepared) {
        set_boot_progress(90, "Cargando interfaz...");
        boot_defer_screen_load = true;
        create_ui();
        boot_defer_screen_load = false;
        boot_ui_prepared = true;
        return;
    }

    if (!boot_final_hold_started) {
        if (now - boot_splash_started_ms < BOOT_MIN_SPLASH_MS) return;
        if (time_manager.isSynchronized()) {
            refresh_clock_labels();
            ui_time_synchronized = true;
        }
        update_boot_detail();
        set_boot_progress(100, "Sistema listo");
        boot_ready_since_ms = now;
        boot_final_hold_started = true;
        return;
    }

    const uint32_t final_visible_ms = BOOT_FINAL_HOLD_MS + BOOT_PROGRESS_ANIMATION_MS;
    if (now - boot_ready_since_ms < final_visible_ms || boot_deferred_screen == nullptr) return;

    boot_splash_active = false;
    boot_splash_screen = nullptr;
    boot_progress_bar = nullptr;
    boot_percent_label = nullptr;
    boot_state_label = nullptr;
    if (boot_display_timer != nullptr) { lv_timer_del(boot_display_timer); boot_display_timer = nullptr; }
    for (uint8_t i = 0; i < BOOT_CHECK_COUNT; ++i) { boot_check_icon[i] = nullptr; boot_check_text[i] = nullptr; }
    lv_obj_t *ready_screen = boot_deferred_screen;
    boot_deferred_screen = nullptr;
    lv_scr_load_anim(ready_screen, LV_SCR_LOAD_ANIM_FADE_ON, 220, 0, true);
    if (session_timeout_lv_timer == nullptr) {
        session_timeout_lv_timer = lv_timer_create(session_timeout_timer, 1000, nullptr);
    }
    performance_last_frame_count = esp_lv_adapter_get_frame_count();
    performance_last_sample_ms = millis();
    if (PERFORMANCE_TEST_ENABLED && performance_test_timer == nullptr) {
        performance_test_timer = lv_timer_create(performance_test_step_cb,
                                                 PERFORMANCE_SCREEN_HOLD_MS, nullptr);
    }
    if (FRAME_TIMING_TEST_ENABLED && frame_timing_test_timer == nullptr) {
        frame_timing_test_timer = lv_timer_create(frame_timing_test_step_cb, 500, nullptr);
    }
    if (HOME_EFFECT_ISOLATION_TEST_ENABLED && home_effect_isolation_timer == nullptr) {
        home_effect_isolation_timer = lv_timer_create(home_effect_isolation_step_cb, 500, nullptr);
    }
    if (HOME_POST_OPT_TEST_ENABLED && home_post_opt_test_timer == nullptr) {
        home_post_opt_test_timer = lv_timer_create(home_post_opt_test_step_cb, 500, nullptr);
    }
    if (boot_progress_timer == timer) boot_progress_timer = nullptr;
    lv_timer_del(timer);
}
} // namespace

// Navegacion que usan las funciones del maestro (src/app/teacher_host.h).
namespace teacher_host {

void go(View view)
{
    teacher_view = view;
    mostrar_pantalla(PANTALLA_MASTER_MENU);
}

void exit_session() { mostrar_pantalla(PANTALLA_ESPERA); }

void note(const char *text)
{
    lv_obj_t *box = lv_label_create(lv_scr_act());
    lv_label_set_text(box, text);
    lv_label_set_long_mode(box, LV_LABEL_LONG_WRAP);
    // Azul fuerte con borde claro: se lee igual en tema claro y oscuro.
    lv_obj_set_width(box, 600);
    lv_obj_set_style_text_font(box, banco_ui::ui_body_font(), 0);
    lv_obj_set_style_text_align(box, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(box, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(0x1D4ED8), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(box, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(box, 2, 0);
    lv_obj_set_style_radius(box, 14, 0);
    lv_obj_set_style_pad_hor(box, 16, 0);
    lv_obj_set_style_pad_ver(box, 10, 0);
    lv_obj_align(box, LV_ALIGN_BOTTOM_MID, 0, -76);
    lv_obj_del_delayed(box, 3500);
}

}  // namespace teacher_host

void updateBalanceUI()
{
    if (balance_amount_label == nullptr) return;
    StudentAccount account = {};
    const bool valid = selected_student && storage_manager.getStudentAccount(selected_student->student_id, account) == StorageResult::STORAGE_OK;
    char amount_text[32];
    if (valid) snprintf(amount_text, sizeof(amount_text), "%lld", static_cast<long long>(account.balance));
    else snprintf(amount_text, sizeof(amount_text), "--");
    lv_label_set_text(balance_amount_label, amount_text);
    if (balance_demo_label) {
        if (valid) lv_obj_add_flag(balance_demo_label, LV_OBJ_FLAG_HIDDEN);
        else { lv_label_set_text(balance_demo_label, "NO DISPONIBLE"); lv_obj_clear_flag(balance_demo_label, LV_OBJ_FLAG_HIDDEN); }
    }
}

void setStudentBalance(int32_t aureos)
{
    (void)aureos;
    // Balance changes must go through StorageManager::applyAccountMovement.
    updateBalanceUI();
}

int32_t getStudentBalance()
{
    StudentAccount account = {};
    if (!selected_student || storage_manager.getStudentAccount(selected_student->student_id, account) != StorageResult::STORAGE_OK) return 0;
    if (account.balance > std::numeric_limits<int32_t>::max()) return std::numeric_limits<int32_t>::max();
    return static_cast<int32_t>(account.balance);
}

void setup()
{
    // Arduino initArduino() has already run. Re-read persistent OTA state now,
    // before display, storage, or application services can accept writes.
    const bool ota_manager_ready_at_boot = ota_manager.begin();
    ota_boot_validation_manager_ready = ota_manager_ready_at_boot;
    ota_boot_validation_hold = !ota_manager_ready_at_boot || ota_manager.bootValidationHoldRequired();
    const bool pending_boot = ota_manager_ready_at_boot && ota_manager.bootValidationPending();
    if (pending_boot) {
        ota_boot_validation_ui_boot_id = esp_random();
        if (ota_boot_validation_ui_boot_id == 0) ota_boot_validation_ui_boot_id = 1;
        ota_boot_validation_proof.begin(ota_boot_validation_ui_boot_id);
        ota_boot_validation_screen_active.store(true);
        Serial.printf("[OTA-BOOT-CHECK] pending boot session=%08lx; visual and touch checks required\n",
                      static_cast<unsigned long>(ota_boot_validation_ui_boot_id));
    } else {
        ota_boot_validation_ui_boot_id = 0;
        ota_boot_validation_proof.clear();
        ota_boot_validation_screen_active.store(false);
    }
    ota_maintenance_active.store(ota_boot_validation_hold);
    Serial.begin(SERIAL_BAUD_RATE);
    if (!ota_manager_ready_at_boot) Serial.println("[OTA] Gestor no disponible; OTA permanece cerrada");
    if (ota_manager.bootValidationPending()) {
        Serial.println("[OTA] Imagen pendiente; escrituras escolares bloqueadas hasta validar salud");
    } else if (ota_manager.bootValidationState() == OtaBootValidationState::STATE_UNKNOWN ||
               !ota_manager_ready_at_boot) {
        Serial.printf("[OTA] Estado OTA desconocido (0x%x); escrituras bloqueadas, sin confirmar ni reiniciar automáticamente\n",
                      static_cast<unsigned>(ota_manager.bootValidationError()));
    } else if (ota_manager.bootValidationState() == OtaBootValidationState::STATE_UNSAFE) {
        Serial.printf("[OTA] Estado/particiones OTA incompatibles (0x%x); escrituras bloqueadas\n",
                      static_cast<unsigned>(ota_manager.bootValidationError()));
    }
    ota_background_io_mutex = xSemaphoreCreateMutex();
    Serial.println("================================");
    Serial.println("EDUKDATA");
    Serial.println("Sistema iniciado");
    Serial.print("Serial: ");
    Serial.print(SERIAL_BAUD_RATE);
    Serial.println(" baudios");
    Serial.println("================================");
    set_boot_progress(5, "Consola serial iniciada");
    time_manager.begin();
    {
        Preferences prefs;
        if (prefs.begin("banco_ui", true)) {
            current_theme = prefs.getBool("dark", false) ? AppTheme::DARK : AppTheme::LIGHT;
            prefs.end();
        }
    }
    set_boot_progress(12, "Servicio de hora iniciado");

    board = std::make_shared<Board>(); if (board == nullptr) halt_on_error();
    if (!board->configCallback(BoardConfig::STAGE_CALLBACK_PRE_BOARD_DEL, sd_manager_pre_board_delete) ||
        !board->configCallback(BoardConfig::STAGE_CALLBACK_POST_BOARD_DEL, sd_manager_post_board_delete) ||
        !board->init()) halt_on_error();
    if (!board->begin()) halt_on_error();
    // EXIO5 (USB_SEL) selects the native USB path; HIGH selects the CAN path.
    // This firmware has no CAN/TWAI use, and USB CDC is the diagnostic console.
    auto io_expander = board->getIO_ExpanderShared();
    auto io_expander_base = io_expander != nullptr ? io_expander->getBase() : nullptr;
    if (io_expander_base == nullptr || !io_expander_base->digitalWrite(5, LOW)) halt_on_error();
    set_boot_progress(28, "Placa y periféricos inicializados");
    esp_lv_adapter_config_t lvgl_config = ESP_LV_ADAPTER_DEFAULT_CONFIG(); lvgl_config.task_stack_size = 12 * 1024; /* guardar datos en la microSD */ if (esp_lv_adapter_init(&lvgl_config) != ESP_OK) halt_on_error();
    set_boot_progress(36, "Motor gráfico iniciado");
    const esp_lv_adapter_display_config_t display_config = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(board->getLCD(), SCREEN_WIDTH, SCREEN_HEIGHT, ESP_LV_ADAPTER_ROTATE_0);
    lv_display_t *display = esp_lv_adapter_register_display(&display_config); if (display == nullptr) halt_on_error();
    ota_health_display = display;
    set_boot_progress(40, "Pantalla registrada");
    const esp_lv_adapter_touch_config_t touch_config = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(display, board->getTouch());
    ota_health_touch = esp_lv_adapter_register_touch(&touch_config); if (ota_health_touch == nullptr) halt_on_error();
    if (esp_lv_adapter_lock(-1) != ESP_OK) halt_on_error();
    create_boot_splash();
    if (pending_boot) create_ota_boot_validation_screen(ota_boot_validation_ui_boot_id);
    esp_lv_adapter_unlock();
    set_boot_progress(44, "Pantalla táctil lista");
    if (esp_lv_adapter_start() != ESP_OK) halt_on_error();
    boot_adapter_started = true;
    if (esp_lv_adapter_lock(-1) != ESP_OK) halt_on_error();
    boot_progress_timer = lv_timer_create(startup_progress_timer_cb, 100, nullptr);
    esp_lv_adapter_unlock();
    if (boot_progress_timer == nullptr) halt_on_error();

    if (esp_lv_adapter_lock(-1) != ESP_OK) halt_on_error();
    const bool capture_timer_ready = terminal_capture_init();
    terminal_capture_ui_timer = lv_timer_create(terminal_capture_ui_timer_cb, 100, nullptr);
    esp_lv_adapter_unlock();
    if (!capture_timer_ready || terminal_capture_ui_timer == nullptr)
        Serial.println("[DIAG1] No se pudieron crear los temporizadores de captura");

    wifi_manager.begin();
    boot_wifi_started_ms = millis();
    set_boot_progress(50, "Servicio Wi-Fi iniciado");
    set_boot_progress(56, "MicroSD: comprobando");
    sd_manager.begin(std::move(io_expander)); // Retains the same CH422G until coordinated Board teardown.
    panel_http_server.begin();
    set_boot_progress(56, sd_boot_status_text());
    const bool storage_ready = storage_manager.begin(); // Storage errors are non-fatal; continue to the UI.
    activity_claim_startup_result = storage_ready
        ? activity_claim_storage_manager.begin() : ActivityClaimStorageResult::NOT_READY;
    if (activity_claim_startup_result != ActivityClaimStorageResult::OK)
        Serial.printf("[ActivityClaim] Storage unavailable or requires inspection (code=%u)\n",
                      static_cast<unsigned>(activity_claim_startup_result));
    activity_storage_startup_result = storage_ready
        ? activity_storage_manager.begin() : ActivityStorageResult::NOT_READY;
    if (activity_storage_startup_result != ActivityStorageResult::OK) {
            Serial.printf("[Activities] Storage unavailable or requires inspection (code=%u)\n",
                          static_cast<unsigned>(activity_storage_startup_result));
    }
    set_boot_progress(storage_ready ? 68 : 64,
                      storage_ready ? "Almacenamiento local listo" : "Almacenamiento local no disponible");
    boot_setup_complete = true;
    ota_health_frame_baseline = esp_lv_adapter_get_frame_count();
    ota_health_loop_baseline = ota_main_loop_iterations.load();
    ota_manager.setBootHealthHook(ota_boot_health_ok);
    if (!ota_manager.setBootStoragePreparationHook(ota_prepare_boot_storage))
        Serial.println("[OTA] Preparación previa de LittleFS no disponible; imagen pendiente no se confirmará");
    const OtaMaintenanceHooks maintenance_hooks = {
        ota_enter_maintenance, ota_leave_maintenance, ota_can_reboot
    };
    if (!ota_manager.setMaintenanceHooks(maintenance_hooks))
        Serial.println("[OTA] Modo mantenimiento no disponible; las actualizaciones se rechazarían");
    if (PN532_ENABLED) xTaskCreatePinnedToCore(nfc_task, "pn532_uart2", 4096, nullptr, 1, &nfc_task_handle, 1);
}

void loop()
{
    if (ota_background_io_mutex == nullptr) {
        terminal_capture_poll();
        wifi_manager.update();
        panel_http_server.update();
    } else if (xSemaphoreTake(ota_background_io_mutex, 0) == pdTRUE) {
        if (!ota_maintenance_active.load()) {
            terminal_capture_poll();
            wifi_manager.update();
            panel_http_server.update();
        }
        xSemaphoreGive(ota_background_io_mutex);
    }
    // La microSD a veces no responde al encender y solo un reinicio la recuperaba: mientras
    // no haya alumnos se vuelve a montar (hasta un minuto aproximadamente).
    static uint32_t next_sd_try_ms = 12000;
    static uint8_t sd_tries = 0;
    if (!student_directory::ready() && !teacher_session && sd_tries < 12 && millis() >= next_sd_try_ms &&
        !terminal_capture_busy() && !ota_maintenance_active.load()) {
        next_sd_try_ms = millis() + 5000;
        ++sd_tries;
        const bool mounted = sd_manager.remount();
        Serial.printf("[MicroSD] Reintento %u: %s\n", static_cast<unsigned>(sd_tries),
                      mounted ? "montada" : sd_manager.errorName());
    }
    // Recuperación de la microSD tras un fallo en marcha (ver docs/PLAN_ALMACENAMIENTO.md, etapa 1b).
    static uint32_t next_sd_recovery_check_ms = 0;
    if (millis() >= next_sd_recovery_check_ms) {
        next_sd_recovery_check_ms = millis() + 2000;
        if (sd_manager.needsRecovery() && !terminal_capture_busy() && !ota_maintenance_active.load())
            sd_manager.recoverIfFailed();
    }
    // Indicador real de la microSD: detecta una tarjeta retirada o sin respuesta (CMD13, no lee ni escribe datos).
    // Poca carga en el bus I²C compartido con el touch: en reposo (pantalla de espera) cada 60 s, en uso cada 15 s,
    // y si un sondeo falla se repite a los 3 s para confirmar (se necesitan 2 fallos seguidos).
    static uint32_t next_sd_probe_ms = 0;
    if (millis() >= next_sd_probe_ms) {
        const uint32_t normal_ms = pantalla_actual == PANTALLA_ESPERA ? 60000U : 15000U;
        if (sd_manager.isReady() && !terminal_capture_busy() && !ota_maintenance_active.load()) sd_manager.probeCard();
        next_sd_probe_ms = millis() + (sd_manager.probeSuspect() ? 3000U : normal_ms);
    }
    // Espejo del historial en la microSD (docs/PLAN_ALMACENAMIENTO.md, etapa 2): solo con la terminal sin
    // diagnóstico; trabaja de a pocos movimientos y nunca interviene en guardar un movimiento.
    if (!terminal_capture_busy()) history_mirror::service();
    // Etapa 4: pasa a la flash lo guardado en el diario de la microSD cuando la terminal lleva 30 s en reposo.
    const bool storage_idle = pantalla_actual == PANTALLA_ESPERA && !terminal_capture_busy() &&
                              lv_disp_get_inactive_time(nullptr) >= 30000U;
    storage_manager.deferredService(storage_idle);
    backup_service(storage_idle);  // respaldos automáticos según los horarios de Desarrollo
    static uint32_t next_directory_try_ms = 0;
    if (!student_directory::ready() && sd_manager.isReady() && !terminal_capture_busy() &&
        !ota_maintenance_active.load() && millis() >= next_directory_try_ms) {
        static bool failure_logged = false;
        if (!student_directory::load() && !failure_logged) {
            Serial.printf("[Alumnos] No disponibles: %s\n", roster::error());  // sin datos personales
            failure_logged = true;
        }
        next_directory_try_ms = millis() + 5000;
    }
    ota_manager.update();
    if (ota_boot_validation_hold && ota_boot_validation_manager_ready &&
        !ota_manager.bootValidationHoldRequired()) {
        // Resume the existing startup flow only after the OTA manager confirms
        // the image. Keep the maintenance gate closed if LVGL cannot switch.
        if (esp_lv_adapter_lock(pdMS_TO_TICKS(100)) == ESP_OK) {
            ota_boot_validation_screen_active.store(false);
            if (boot_splash_screen != nullptr) lv_scr_load(boot_splash_screen);
            esp_lv_adapter_unlock();
            // Storage was mounted read/write without growth and revalidated
            // before confirmation. Only now may school-data writers resume.
            ota_maintenance_active.store(false);
            ota_boot_validation_hold = false;
            if (!ota_boot_validation_release_reported) {
                Serial.println("[OTA] Imagen confirmada, pruebas visual/táctil completadas y LittleFS preparado; mantenimiento liberado");
                ota_boot_validation_release_reported = true;
            }
        }
    }
    ota_main_loop_iterations.fetch_add(1);
    const OtaSnapshot ota_snapshot = ota_manager.snapshot();
    if (ota_snapshot.state == OtaState::READY_TO_REBOOT && !ota_ready_notice_reported) {
        Serial.printf("[OTA] Imagen %s preparada; esperando aprobación administrativa reciente para reiniciar\n",
                      ota_snapshot.target_version);
        ota_ready_notice_reported = true;
    }
    if (ota_snapshot.state == OtaState::READY_TO_REBOOT && !ota_ready_notice_visible &&
        esp_lv_adapter_lock(100) == ESP_OK) {
        lv_obj_t *notice = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(notice);
        lv_obj_set_size(notice, 760, 58);
        lv_obj_set_style_bg_color(notice, lv_color_hex(NAVY), 0);
        lv_obj_set_style_bg_opa(notice, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(notice, 12, 0);
        lv_obj_set_style_border_width(notice, 1, 0);
        lv_obj_set_style_border_color(notice, lv_color_hex(CYAN), 0);
        lv_obj_align(notice, LV_ALIGN_TOP_MID, 0, 10);
        lv_obj_clear_flag(notice, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *label = lv_label_create(notice);
        lv_label_set_text(label, "Actualización preparada · esperando aprobación del maestro para reiniciar");
        lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);
        lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
        ota_ready_notice_visible = true;
        esp_lv_adapter_unlock();
    }
    time_manager.update(wifi_manager.isConnected());
    const bool synchronized = time_manager.isSynchronized();
    if (synchronized && !ui_time_synchronized) {
        ui_time_synchronized = true;
        if (esp_lv_adapter_lock(100) == ESP_OK) {
            refresh_clock_labels();
            esp_lv_adapter_unlock();
        }
    }
    storage_manager.updateSelfTest();
    // Durante una captura DIAG.1 cada vuelta envía solo un tramo pequeño y lee
    // el ACK; con la espera normal la imagen tarda varios minutos.
    vTaskDelay(pdMS_TO_TICKS(terminal_capture_busy() ? 1 : 50));
}

