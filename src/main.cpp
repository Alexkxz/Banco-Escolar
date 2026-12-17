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
#include "ui/student/student_home_screen.h"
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

lv_obj_t *nfc_message_label = nullptr, *nfc_hint_label = nullptr;
lv_obj_t *clock_label = nullptr, *date_label = nullptr, *motivation_label = nullptr;
lv_obj_t *nfc_card_visual = nullptr, *nfc_ring_outer = nullptr, *nfc_ring_middle = nullptr, *nfc_ring_inner = nullptr;
lv_obj_t *nfc_panel = nullptr;
lv_obj_t *nfc_status_label = nullptr;
lv_obj_t *wifi_status_label = nullptr;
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
lv_obj_t *wifi_forget_status_label = nullptr;
String wifi_selected_ssid;
String wifi_forget_ssid;
bool wifi_selected_secured = false;
bool wifi_manual_network = false;
uint32_t wifi_rendered_scan_revision = UINT32_MAX;
const char *storage_status_message = nullptr;
bool storage_status_success = false;
struct BootProgressState {
    uint8_t percent = 0;
    char message[72] = "";
};
BootProgressState boot_progress_state;
constexpr uint32_t BOOT_MIN_SPLASH_MS = 6000;
constexpr uint32_t BOOT_FINAL_HOLD_MS = 1000;
constexpr uint32_t BOOT_PROGRESS_ANIMATION_MS = 350;
constexpr uint32_t BOOT_NTP_WAIT_MS = 10000;
lv_obj_t *boot_splash_screen = nullptr;
lv_obj_t *boot_progress_bar = nullptr;
lv_obj_t *boot_percent_label = nullptr;
lv_obj_t *boot_state_label = nullptr;
lv_obj_t *boot_detail_label = nullptr;
lv_obj_t *boot_deferred_screen = nullptr;
lv_timer_t *boot_progress_timer = nullptr;
lv_timer_t *session_timeout_lv_timer = nullptr;
uint8_t boot_bar_current_value = 0;
uint32_t boot_wifi_started_ms = 0;
uint32_t boot_splash_started_ms = 0;
uint32_t boot_wifi_connected_ms = 0;
uint32_t boot_ready_since_ms = 0;
uint32_t boot_last_detail_update_ms = 0;
char boot_detail_text[112] = "";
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
PerformanceScreenStats performance_stats[48];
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
uint8_t motivation_index = 0;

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
    PANTALLA_ALUMNO_TRANSFERIR
};
static_assert(PANTALLA_ALUMNO_TRANSFERIR < 48, "Performance screen stats capacity exceeded");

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
bool selected_activity_session_valid = false;
ActivitySessionStatus pending_activity_close_status = ActivitySessionStatus::ACTIVE;
char activity_detail_feedback[128] = {};
std::vector<uint64_t> activity_visible_session_ids;
std::vector<uint64_t> activity_claim_session_options;
std::vector<uint16_t> activity_claim_student_options;
uint64_t activity_claim_selected_activity_id = 0;
uint16_t activity_claim_selected_student_id = 0;
bool activity_claim_in_progress = false;
ActivityClaim activity_claim_saved;
StudentAccount activity_claim_updated_account = {};
char activity_claim_feedback[192] = {};
uint64_t activity_claims_view_activity_id = 0;
enum class ActivityListFilter : uint8_t { ACTIVE, FINISHED, CANCELLED };
ActivityListFilter activity_list_filter = ActivityListFilter::ACTIVE;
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
uint64_t activity_edit_id = 0;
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

bool is_student_session_screen(Pantalla pantalla)
{
    return pantalla >= PANTALLA_INICIO_ALUMNO && pantalla <= PANTALLA_ALUMNO_TRANSFERIR;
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
uint64_t account_entry_movement_id = 0;
uint16_t account_entry_student_id = 0;
size_t account_entry_movement_count = 0;
int64_t account_entry_balance = 0;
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
uint16_t movement_history_student_id = 0;
bool movement_history_cache_valid = false;
bool movement_history_cache_read_ok = false;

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

const char *movement_student_display_name(uint16_t student_id, char *fallback, size_t fallback_size)
{
    const Student *student = getStudentById(student_id);
    if (student != nullptr) {
        const char *display_name = student_short_name(student);
        Serial.printf("[Movement] student_id=%u -> %s\n",
                      static_cast<unsigned>(student_id), display_name);
        return display_name;
    }

    Serial.printf("[Movement] Alumno no encontrado para student_id=%u\n",
                  static_cast<unsigned>(student_id));
    if (fallback == nullptr || fallback_size == 0) return "Alumno desconocido";
    snprintf(fallback, fallback_size, "Alumno desconocido (ID %u)",
             static_cast<unsigned>(student_id));
    return fallback;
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

void wifi_keyboard_ascii_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    lv_obj_t *keyboard = lv_event_get_target(event);
    lv_obj_t *textarea = lv_keyboard_get_textarea(keyboard);
    const uint16_t button = lv_btnmatrix_get_selected_btn(keyboard);
    const char *text = lv_keyboard_get_btn_text(keyboard, button);
    if (text == nullptr) return;

    if (strcmp(text, "ABC") == 0) {
        lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_TEXT_UPPER);
    } else if (strcmp(text, "abc") == 0) {
        lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
    } else if (strcmp(text, "123") == 0) {
        lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_SPECIAL);
    } else if (strcmp(text, "TECLADO") == 0) {
        lv_event_send(keyboard, LV_EVENT_CANCEL, nullptr);
        if (textarea) lv_event_send(textarea, LV_EVENT_CANCEL, nullptr);
    } else if (textarea && strcmp(text, "BORRAR") == 0) {
        lv_textarea_del_char(textarea);
    } else if (textarea && strcmp(text, "IZQ") == 0) {
        lv_textarea_cursor_left(textarea);
    } else if (textarea && strcmp(text, "DER") == 0) {
        lv_textarea_cursor_right(textarea);
    } else if (textarea && strcmp(text, "OK") == 0) {
        lv_event_send(keyboard, LV_EVENT_READY, nullptr);
        lv_event_send(textarea, LV_EVENT_READY, nullptr);
    } else if (textarea && strcmp(text, "ENTER") == 0) {
        lv_textarea_add_char(textarea, '\n');
        if (lv_textarea_get_one_line(textarea)) lv_event_send(textarea, LV_EVENT_READY, nullptr);
    } else if (textarea) {
        lv_textarea_add_text(textarea, text);
    }
}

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

void boot_progress_animation_exec(void *object, int32_t value)
{
    lv_bar_set_value(static_cast<lv_obj_t *>(object), value, LV_ANIM_OFF);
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

    const bool percent_changed = percent != boot_progress_state.percent;
    const bool message_changed = strcmp(boot_progress_state.message, message) != 0;
    if (!percent_changed && !message_changed) return;

    boot_progress_state.percent = percent;
    strncpy(boot_progress_state.message, message, sizeof(boot_progress_state.message) - 1);
    boot_progress_state.message[sizeof(boot_progress_state.message) - 1] = '\0';
    Serial.printf("[Boot] %u%% %s\n", static_cast<unsigned>(percent), message);

    if (!boot_adapter_started || boot_progress_bar == nullptr) return;
    if (esp_lv_adapter_lock(1000) != ESP_OK) return;

    if (percent_changed) {
        lv_anim_del(boot_progress_bar, boot_progress_animation_exec);
        lv_anim_t bar_anim;
        lv_anim_init(&bar_anim);
        lv_anim_set_var(&bar_anim, boot_progress_bar);
        lv_anim_set_values(&bar_anim, boot_bar_current_value, percent);
        lv_anim_set_time(&bar_anim, BOOT_PROGRESS_ANIMATION_MS);
        lv_anim_set_path_cb(&bar_anim, lv_anim_path_ease_out);
        lv_anim_set_exec_cb(&bar_anim, boot_progress_animation_exec);
        lv_anim_start(&bar_anim);
    }

    if (!percent_changed && boot_percent_label) {
        char percent_text[8];
        snprintf(percent_text, sizeof(percent_text), "%u%%", static_cast<unsigned>(percent));
        lv_label_set_text(boot_percent_label, percent_text);
    }
    lv_label_set_text(boot_state_label, boot_progress_state.message);
    esp_lv_adapter_unlock();
}

void create_boot_splash()
{
    boot_splash_screen = lv_obj_create(nullptr);
    lv_obj_remove_style_all(boot_splash_screen);
    lv_obj_set_size(boot_splash_screen, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(boot_splash_screen, lv_color_hex(theme_palette().background), 0);
    lv_obj_set_style_bg_opa(boot_splash_screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(boot_splash_screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *logo_image = lv_img_create(boot_splash_screen);
    lv_img_set_src(logo_image, &logo_y_nombre);
    lv_obj_align(logo_image, LV_ALIGN_TOP_MID, 0, 12);

    boot_progress_bar = lv_bar_create(boot_splash_screen);
    lv_obj_set_size(boot_progress_bar, 600, 24);
    lv_bar_set_range(boot_progress_bar, 0, 100);
    lv_bar_set_value(boot_progress_bar, boot_progress_state.percent, LV_ANIM_OFF);
    boot_bar_current_value = boot_progress_state.percent;
    lv_obj_set_style_bg_color(boot_progress_bar, lv_color_hex(0xC5DCEB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(boot_progress_bar, lv_color_hex(BLUE), LV_PART_INDICATOR);
    lv_obj_set_style_radius(boot_progress_bar, 12, LV_PART_MAIN);
    lv_obj_set_style_radius(boot_progress_bar, 12, LV_PART_INDICATOR);
    lv_obj_align(boot_progress_bar, LV_ALIGN_TOP_MID, 0, 310);

    boot_percent_label = lv_label_create(boot_splash_screen);
    char percent_text[8];
    snprintf(percent_text, sizeof(percent_text), "%u%%",
             static_cast<unsigned>(boot_progress_state.percent));
    lv_label_set_text(boot_percent_label, percent_text);
    lv_obj_set_style_text_font(boot_percent_label, &lv_font_montserrat_26, 0);
    lv_obj_set_style_text_color(boot_percent_label, lv_color_hex(BLUE), 0);
    lv_obj_align(boot_percent_label, LV_ALIGN_TOP_MID, 0, 345);

    boot_state_label = lv_label_create(boot_splash_screen);
    lv_label_set_text(boot_state_label, boot_progress_state.message);
    lv_obj_set_style_text_font(boot_state_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(boot_state_label, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_width(boot_state_label, 720);
    lv_label_set_long_mode(boot_state_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(boot_state_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(boot_state_label, LV_ALIGN_TOP_MID, 0, 392);

    boot_detail_label = lv_label_create(boot_splash_screen);
    lv_obj_set_style_text_font(boot_detail_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(boot_detail_label, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_set_width(boot_detail_label, 760);
    lv_obj_set_height(boot_detail_label, 44);
    lv_label_set_long_mode(boot_detail_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(boot_detail_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(boot_detail_label, LV_ALIGN_TOP_MID, 0, 420);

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

void update_boot_detail()
{
    const char *wifi_text = "Wi-Fi: sin conexión";
    switch (wifi_manager.state()) {
        case WiFiState::CONNECTING: wifi_text = "Wi-Fi: conectando"; break;
        case WiFiState::CONNECTED: wifi_text = "Wi-Fi: conectado"; break;
        case WiFiState::ERROR: wifi_text = "Wi-Fi: no disponible"; break;
        case WiFiState::DISCONNECTED: break;
    }
    const bool wifi_connected = wifi_manager.state() == WiFiState::CONNECTED;
    const char *time_text = time_manager.isSynchronized() ? "Hora: sincronizada" :
                            (wifi_connected && !boot_ntp_fallback_elapsed ?
                                 "Hora: sincronizando" : "Hora: pendiente");
    const char *sd_text = sd_boot_status_text();
    const char *nfc_text = PN532_ENABLED ? "NFC: iniciando" : "NFC: deshabilitado";
    char next_text[sizeof(boot_detail_text)];
    snprintf(next_text, sizeof(next_text), "%s       %s\n%s       %s",
             wifi_text, time_text, sd_text, nfc_text);
    if (strcmp(next_text, boot_detail_text) == 0) return;
    strncpy(boot_detail_text, next_text, sizeof(boot_detail_text) - 1);
    boot_detail_text[sizeof(boot_detail_text) - 1] = '\0';
    if (boot_detail_label != nullptr) lv_label_set_text(boot_detail_label, boot_detail_text);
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

void add_header_decorations(lv_obj_t *header)
{
    lv_obj_t *dot = make_shape(header, 13, 13, YELLOW); lv_obj_align(dot, LV_ALIGN_TOP_LEFT, 28, 20);
    dot = make_shape(header, 9, 9, PINK); lv_obj_align(dot, LV_ALIGN_TOP_LEFT, 42, 91);
}

void create_header(lv_obj_t *screen)
{
    create_global_header(screen, "Acceso con tarjeta", false);
}

lv_obj_t *create_card_icon(lv_obj_t *parent)
{
    lv_obj_t *icon = make_shape(parent, 190, 122, 0xEAF4FC, 22);
    lv_obj_set_style_border_width(icon, 1, 0); lv_obj_set_style_border_color(icon, lv_color_hex(BLUE), 0);
    lv_obj_t *stripe = make_shape(icon, 190, 12, NAVY, 0); lv_obj_align(stripe, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_t *label = lv_label_create(icon); lv_label_set_text(label, "NFC");
    lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, 10);
    lv_obj_t *contact = make_shape(icon, 19, 19, GOLD_LIGHT); lv_obj_align(contact, LV_ALIGN_BOTTOM_RIGHT, -18, -17);
    return icon;
}

void ring_opacity_anim_exec(void *object, int32_t value)
{
    lv_obj_set_style_opa(static_cast<lv_obj_t *>(object), static_cast<lv_opa_t>(value), 0);
}

void card_float_anim_exec(void *object, int32_t value) { lv_obj_align(static_cast<lv_obj_t *>(object), LV_ALIGN_CENTER, 0, value); }

void nfc_confirm_exec(void *object, int32_t value)
{
    lv_obj_set_style_border_width(static_cast<lv_obj_t *>(object), value, 0);
}

void start_nfc_confirmation_animation()
{
    if (!visual_effects_enabled || nfc_panel == nullptr) return;
    lv_anim_t confirm; lv_anim_init(&confirm); lv_anim_set_var(&confirm, nfc_panel);
    lv_anim_set_values(&confirm, 2, 8); lv_anim_set_time(&confirm, 180);
    lv_anim_set_playback_time(&confirm, 180); lv_anim_set_exec_cb(&confirm, nfc_confirm_exec);
    lv_anim_start(&confirm);
}

void start_nfc_animations()
{
    if (!visual_effects_enabled) return;

    const bool isolation = home_effect_isolation_running && pantalla_actual == PANTALLA_ESPERA;
    const uint8_t mask = isolation ? home_effect_isolation_mask : HOME_EFFECT_ALL;
    if (mask & HOME_EFFECT_RINGS) {
        lv_anim_t outer; lv_anim_init(&outer); lv_anim_set_var(&outer, nfc_ring_outer); lv_anim_set_values(&outer, 28, 120);
        lv_anim_set_time(&outer, 2100); lv_anim_set_playback_time(&outer, 2100); lv_anim_set_delay(&outer, 520);
        lv_anim_set_repeat_count(&outer, LV_ANIM_REPEAT_INFINITE); lv_anim_set_exec_cb(&outer, ring_opacity_anim_exec); lv_anim_start(&outer);
        lv_anim_t middle; lv_anim_init(&middle); lv_anim_set_var(&middle, nfc_ring_middle); lv_anim_set_values(&middle, 38, 145);
        lv_anim_set_time(&middle, 1900); lv_anim_set_playback_time(&middle, 1900); lv_anim_set_delay(&middle, 260);
        lv_anim_set_repeat_count(&middle, LV_ANIM_REPEAT_INFINITE); lv_anim_set_exec_cb(&middle, ring_opacity_anim_exec); lv_anim_start(&middle);
        lv_anim_t inner; lv_anim_init(&inner); lv_anim_set_var(&inner, nfc_ring_inner); lv_anim_set_values(&inner, 52, 175);
        lv_anim_set_time(&inner, 1700); lv_anim_set_playback_time(&inner, 1700);
        lv_anim_set_repeat_count(&inner, LV_ANIM_REPEAT_INFINITE); lv_anim_set_exec_cb(&inner, ring_opacity_anim_exec); lv_anim_start(&inner);
    }
    if (mask & HOME_EFFECT_CARD) {
        lv_anim_t card; lv_anim_init(&card); lv_anim_set_var(&card, nfc_card_visual); lv_anim_set_values(&card, 0, -6);
        lv_anim_set_time(&card, 1800); lv_anim_set_playback_time(&card, 1800); lv_anim_set_repeat_count(&card, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_exec_cb(&card, card_float_anim_exec); lv_anim_start(&card);
    }
}

void nfc_area_event_cb(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (DEMO_MODE) {
        register_student_activity();
        mostrar_pantalla(PANTALLA_DETECCION);
        return;
    }
    start_nfc_confirmation_animation();
}

void demo_entry_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    selected_student = getDemoStudent();
    if (selected_student == nullptr) return;
    if (ota_maintenance_active.load()) return;
    StudentAccount account = {};
    if (storage_manager.createAccountIfMissing(selected_student->student_id, 125, account) != StorageResult::STORAGE_OK) {
        Serial.println("[Account] No se pudo cargar o inicializar la cuenta demo");
    } else {
        Serial.printf("[Account] Cuenta cargada student_id=%u balance=%lld\n",
                      static_cast<unsigned>(account.student_id), static_cast<long long>(account.balance));
    }
    register_student_activity();
    mostrar_pantalla(PANTALLA_ALUMNO);
}

void format_uid(const uint8_t *uid, uint8_t uid_length, char *buffer, size_t buffer_size)
{
    size_t offset = 0;
    for (uint8_t i = 0; i < uid_length && offset + 4 < buffer_size; ++i) {
        const int written = snprintf(buffer + offset, buffer_size - offset,
                                     i == 0 ? "%02X" : ":%02X", uid[i]);
        if (written < 0) break;
        offset += static_cast<size_t>(written);
    }
    if (offset < buffer_size) buffer[offset] = '\0';
}

// ---- Acceso: pantallas de la maqueta con datos reales ----
void welcome_action_event(banco_ui::WelcomeAction action, void *)
{
    register_student_activity();
    link_card_mode = false;
    mostrar_pantalla(action == banco_ui::WelcomeAction::OPEN_CARD_LOGIN ? PANTALLA_TARJETA
                                                                        : PANTALLA_ACCESO);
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
    actions.title = link_card_mode ? "Vincular mi tarjeta" : "Con tarjeta";
    actions.subtitle = link_card_mode ? "La tarjeta que acerques abrir\xC3\xA1 el men\xC3\xBA del maestro"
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
            banco_ui::card_wait_show_accepted("\xC2\xA1Tarjeta le\xC3\xAD" "da!", "Entrando a tu cuenta");
        } else {
            card_wait_student = 0;
            banco_ui::card_wait_show_rejected("Tarjeta no registrada");
            teacher_notices::add(notice_log::Type::UNKNOWN_CARD);
        }
    }
}

banco_ui::LoginUser login_users[roster::MAX_STUDENTS + 1];

// Solo el maestro tiene clave; los alumnos entran tocando su nombre (solo consultan).
bool login_needs_password(uint32_t user_id, void *) { return user_id == 0; }
bool login_has_password(uint32_t, void *) { return access_control::has_teacher_code(); }
bool login_create_password(uint32_t user_id, const char *password, void *)
{
    return user_id == 0 && access_control::set_teacher_code(password);
}
bool login_verify(uint32_t user_id, const char *password, void *)
{
    return user_id == 0 && access_control::verify_teacher_code(password);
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
    mostrar_pantalla(PANTALLA_INICIO_ALUMNO);
}

void login_locked(uint32_t, void *)
{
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
    case banco_ui::StudentHomeAction::ACHIEVEMENTS:
        show_student_note("Pronto habr\xC3\xA1 logros");
        break;
    }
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
    default:
        break;
    }
}

void teacher_link_card_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    link_card_mode = true;
    mostrar_pantalla(PANTALLA_TARJETA);
}

void teacher_change_code_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    change_code_mode = true;
    mostrar_pantalla(PANTALLA_ACCESO);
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
void add_top_clock(lv_obj_t *screen)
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
    lv_obj_t *coin = lv_img_create(band);
    lv_img_set_src(coin, &banco_ui::art::marca_banco_28);
    lv_obj_align(coin, LV_ALIGN_LEFT_MID, 20, 0);
    lv_obj_t *name = banco_ui::create_label(band, "Banco Escolar", text_color);
    lv_obj_set_style_text_font(name, banco_ui::ui_title_font(), 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 58, 0);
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

void motivation_fade_exec(void *object, int32_t value)
{
    lv_obj_set_style_opa(static_cast<lv_obj_t *>(object), static_cast<lv_opa_t>(value), 0);
}

void motivation_fade_in(lv_obj_t *label)
{
    lv_anim_t fade_in; lv_anim_init(&fade_in); lv_anim_set_var(&fade_in, label); lv_anim_set_values(&fade_in, 0, LV_OPA_COVER);
    lv_anim_set_time(&fade_in, 260); lv_anim_set_exec_cb(&fade_in, motivation_fade_exec); lv_anim_start(&fade_in);
}

void motivation_fade_out_ready(lv_anim_t *anim)
{
    (void)anim;
    motivation_index = (motivation_index + 1) % 4;
    lv_label_set_text(motivation_label, motivation_messages[motivation_index]);
    motivation_fade_in(motivation_label);
}

void motivation_timer(lv_timer_t *timer)
{
    (void)timer;
}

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
        case PANTALLA_ALUMNO_TRANSFERIR: return 0;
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

void create_nfc_area(lv_obj_t *screen)
{
    lv_obj_t *card = lv_obj_create(screen); lv_obj_remove_style_all(card); lv_obj_set_size(card, 764, 266);
    nfc_panel = card;
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 118); apply_arcade_panel_style(card, 0xFFFFFF, 24, BLUE);
    lv_obj_t *visual_column = lv_obj_create(card); lv_obj_remove_style_all(visual_column); lv_obj_set_size(visual_column, 318, 238); lv_obj_align(visual_column, LV_ALIGN_LEFT_MID, 16, 0);
    nfc_ring_outer = make_shape(visual_column, 212, 212, SKY); lv_obj_set_style_bg_opa(nfc_ring_outer, LV_OPA_TRANSP, 0); lv_obj_set_style_border_width(nfc_ring_outer, 3, 0); lv_obj_set_style_border_color(nfc_ring_outer, lv_color_hex(CYAN), 0); lv_obj_align(nfc_ring_outer, LV_ALIGN_CENTER, 0, 0);
    nfc_ring_middle = make_shape(visual_column, 198, 198, SKY); lv_obj_set_style_bg_opa(nfc_ring_middle, LV_OPA_TRANSP, 0); lv_obj_set_style_border_width(nfc_ring_middle, 2, 0); lv_obj_set_style_border_color(nfc_ring_middle, lv_color_hex(ELECTRIC_BLUE), 0); lv_obj_align(nfc_ring_middle, LV_ALIGN_CENTER, 0, 0);
    nfc_ring_inner = make_shape(visual_column, 184, 184, SKY); lv_obj_set_style_bg_opa(nfc_ring_inner, LV_OPA_TRANSP, 0); lv_obj_set_style_border_width(nfc_ring_inner, 2, 0); lv_obj_set_style_border_color(nfc_ring_inner, lv_color_hex(BLUE), 0); lv_obj_align(nfc_ring_inner, LV_ALIGN_CENTER, 0, 0);
    nfc_card_visual = create_card_icon(visual_column); lv_obj_align(nfc_card_visual, LV_ALIGN_CENTER, 0, 0);
    lv_obj_t *info = lv_obj_create(card); lv_obj_remove_style_all(info); lv_obj_set_size(info, 410, 238); lv_obj_align(info, LV_ALIGN_RIGHT_MID, -16, 0); apply_arcade_panel_style(info, 0xF7FBFF, 18, PURPLE, false);
    nfc_message_label = lv_label_create(info); lv_label_set_text(nfc_message_label, "Buscando lector NFC..."); lv_obj_set_style_text_font(nfc_message_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(nfc_message_label, lv_color_hex(INK), 0); lv_obj_set_width(nfc_message_label, 380); lv_obj_set_style_text_align(nfc_message_label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(nfc_message_label, LV_ALIGN_TOP_MID, 0, 36);
    nfc_hint_label = lv_label_create(info); lv_label_set_text(nfc_hint_label, "Esperando respuesta del lector"); lv_obj_set_style_text_font(nfc_hint_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(nfc_hint_label, lv_color_hex(MUTED), 0); lv_obj_set_width(nfc_hint_label, 380); lv_obj_set_style_text_align(nfc_hint_label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(nfc_hint_label, LV_ALIGN_TOP_MID, 0, 82);
    waiting_indicator = make_shape(info, 12, 12, PURPLE); lv_obj_align(waiting_indicator, LV_ALIGN_TOP_MID, -152, 145);
    motivation_label = lv_label_create(info); lv_label_set_text(motivation_label, "Esperando tarjeta..."); lv_obj_set_style_text_font(motivation_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(motivation_label, lv_color_hex(PURPLE), 0); lv_obj_set_width(motivation_label, 300); lv_obj_set_style_text_align(motivation_label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(motivation_label, LV_ALIGN_TOP_MID, 10, 139);
    lv_obj_t *demo_button = lv_obj_create(info); lv_obj_remove_style_all(demo_button); lv_obj_set_size(demo_button, 220, 40); lv_obj_align(demo_button, LV_ALIGN_TOP_MID, 0, 186);
    apply_primary_button_style(demo_button);
    lv_obj_add_flag(demo_button, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(demo_button, arcade_button_feedback_event, LV_EVENT_ALL, nullptr); lv_obj_add_event_cb(demo_button, demo_entry_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *demo_label = lv_label_create(demo_button); lv_label_set_text(demo_label, "ENTRAR A DEMO"); lv_obj_set_style_text_font(demo_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(demo_label, lv_color_hex(0xFFFFFF), 0); lv_obj_center(demo_label);
    if (visual_effects_enabled) start_nfc_animations();
}

void create_status_chip(lv_obj_t *parent, lv_coord_t x, lv_coord_t width, uint32_t bg, uint32_t dot_color, const char *text, lv_obj_t **label_out = nullptr)
{
    lv_obj_t *chip = lv_obj_create(parent); lv_obj_remove_style_all(chip); lv_obj_set_size(chip, width, 44); apply_arcade_badge_style(chip, bg, dot_color); lv_obj_align(chip, LV_ALIGN_LEFT_MID, x, 0);
    lv_obj_t *dot = make_shape(chip, 12, 12, dot_color); lv_obj_align(dot, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_t *label = lv_label_create(chip); lv_label_set_text(label, text); lv_obj_set_width(label, width - 48); lv_obj_set_height(label, 24); lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0); lv_obj_align(label, LV_ALIGN_LEFT_MID, 36, 0);
    if (label_out) *label_out = label;
}

lv_obj_t *create_config_gear_part(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                  lv_coord_t width, lv_coord_t height,
                                  uint32_t color, lv_coord_t radius)
{
    lv_obj_t *part = lv_obj_create(parent);
    lv_obj_remove_style_all(part);
    lv_obj_set_size(part, width, height);
    lv_obj_set_pos(part, x, y);
    lv_obj_set_style_bg_color(part, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(part, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(part, 0, 0);
    lv_obj_set_style_radius(part, radius, 0);
    lv_obj_set_style_opa(part, LV_OPA_COVER, 0);
    lv_obj_clear_flag(part, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_CLICKABLE);
    return part;
}

void create_status_bar(lv_obj_t *screen)
{
    lv_obj_t *bar = lv_obj_create(screen); lv_obj_remove_style_all(bar); lv_obj_set_size(bar, 764, 56); lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -18); apply_arcade_panel_style(bar, 0xF4F8FC, 16, BLUE, false);
    create_status_chip(bar, 12, 172, 0xE4F7EC, GREEN, "Sistema listo");
    create_status_chip(bar, 204, 190, 0xFFF4D8, YELLOW, "NFC pendiente", &nfc_status_label);
    create_status_chip(bar, 414, 226, 0xE8F0FF, BLUE, "Wi-Fi sin conexi\xC3\xB3n", &wifi_status_label);
    lv_obj_t *settings = lv_obj_create(bar); lv_obj_remove_style_all(settings); lv_obj_set_size(settings, 72, 44); lv_obj_set_pos(settings, 668, 6); apply_arcade_button_style(settings, 0xFBEAF2, PINK); lv_obj_add_flag(settings, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(settings, arcade_button_feedback_event, LV_EVENT_ALL, nullptr); lv_obj_add_event_cb(settings, config_event, LV_EVENT_CLICKED, nullptr);
    const uint32_t gear_color = theme_palette().primary_text;
    const lv_coord_t gear_x = (72 - CONFIG_GEAR_SIZE) / 2;
    const lv_coord_t gear_y = (44 - CONFIG_GEAR_SIZE) / 2;
    // Draw each opaque part directly on the existing button. This avoids the
    // canvas and transformed-container render paths that appeared blank on-device.
    create_config_gear_part(settings, gear_x + 13, gear_y + 2, 6, 8, gear_color, 2);
    create_config_gear_part(settings, gear_x + 13, gear_y + 22, 6, 8, gear_color, 2);
    create_config_gear_part(settings, gear_x + 2, gear_y + 13, 8, 6, gear_color, 2);
    create_config_gear_part(settings, gear_x + 22, gear_y + 13, 8, 6, gear_color, 2);
    create_config_gear_part(settings, gear_x + 6, gear_y + 6, 7, 7, gear_color, 2);
    create_config_gear_part(settings, gear_x + 19, gear_y + 6, 7, 7, gear_color, 2);
    create_config_gear_part(settings, gear_x + 6, gear_y + 19, 7, 7, gear_color, 2);
    create_config_gear_part(settings, gear_x + 19, gear_y + 19, 7, 7, gear_color, 2);
    create_config_gear_part(settings, gear_x + 6, gear_y + 6, 20, 20,
                            gear_color, LV_RADIUS_CIRCLE);
    create_config_gear_part(settings, gear_x + 12, gear_y + 12, 8, 8,
                            0xFBEAF2, LV_RADIUS_CIRCLE);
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

void create_student_topbar(lv_obj_t *screen, const char *title, bool show_exit, bool show_profile)
{
    (void)show_profile;
    create_global_header(screen, title, show_exit);
}

void create_demo_avatar(lv_obj_t *parent)
{
    lv_obj_t *avatar = make_shape(parent, 86, 86, SKY); lv_obj_align(avatar, LV_ALIGN_TOP_LEFT, 42, 124);
    lv_obj_t *face = make_shape(avatar, 58, 58, YELLOW); lv_obj_align(face, LV_ALIGN_CENTER, 0, 6);
    lv_obj_t *hair = make_shape(avatar, 56, 22, ORANGE, 11); lv_obj_align(hair, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_t *eye = make_shape(face, 7, 7, INK); lv_obj_align(eye, LV_ALIGN_TOP_LEFT, 17, 25);
    eye = make_shape(face, 7, 7, INK); lv_obj_align(eye, LV_ALIGN_TOP_RIGHT, -17, 25);
    lv_obj_t *smile = make_shape(face, 22, 5, PINK, 3); lv_obj_align(smile, LV_ALIGN_BOTTOM_MID, 0, -13);
}

void balance_appear_exec(void *object, int32_t value)
{
    lv_obj_set_style_opa(static_cast<lv_obj_t *>(object), static_cast<lv_opa_t>(value), 0);
    lv_obj_set_y(static_cast<lv_obj_t *>(object), 112 + (255 - value) / 18);
}

void animate_balance_card(lv_obj_t *balance)
{
    if (!visual_effects_enabled) {
        lv_obj_set_style_opa(balance, LV_OPA_COVER, 0);
        lv_obj_set_y(balance, 24);
        return;
    }
    lv_anim_t appear; lv_anim_init(&appear); lv_anim_set_var(&appear, balance); lv_anim_set_values(&appear, 0, LV_OPA_COVER);
    lv_anim_set_time(&appear, 520); lv_anim_set_exec_cb(&appear, balance_appear_exec); lv_anim_start(&appear);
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

void create_student_menu_button_sized(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t width, lv_coord_t height,
                                      uint32_t color, uint32_t icon_color, const char *title, const char *description, Pantalla target)
{
    (void)color;
    lv_obj_t *button = lv_obj_create(parent); lv_obj_remove_style_all(button); lv_obj_set_size(button, width, height);
    apply_student_surface_style(button, 16);
    lv_obj_align(button, LV_ALIGN_TOP_LEFT, x, y);
    const uint32_t icon_surface = icon_color == ORANGE || icon_color == YELLOW ? 0xFFF6E1 :
                                 icon_color == PURPLE ? 0xF0EFFA : 0xEAF4FC;
    lv_obj_t *icon = make_shape(button, 44, 44, icon_surface, 14);
    lv_obj_set_style_border_width(icon, 1, 0);
    lv_obj_set_style_border_color(icon, lv_color_hex(theme_palette().border), 0);
    lv_obj_align(icon, LV_ALIGN_TOP_LEFT, APP_SPACE_16, (height - 40) / 2);
    if (target == PANTALLA_ACCOUNT_ENTRY) {
        lv_obj_t *plus = lv_label_create(icon);
        lv_label_set_text(plus, "+");
        lv_obj_set_style_text_font(plus, &lv_font_montserrat_26, 0);
        lv_obj_set_style_text_color(plus, lv_color_hex(icon_color), 0);
        lv_obj_center(plus);
    } else {
        lv_obj_t *icon_dot = make_shape(icon, 12, 12, icon_color);
        lv_obj_align(icon_dot, LV_ALIGN_CENTER, 0, 0);
    }
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, title);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_width(label, width - 92);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 72, APP_SPACE_8);
    label = lv_label_create(button);
    lv_label_set_text(label, description);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_set_width(label, width - 92);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 72, 38);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(button, demo_menu_event, LV_EVENT_ALL, reinterpret_cast<void *>(static_cast<uintptr_t>(target)));
}

void create_student_menu_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, uint32_t color, uint32_t icon_color,
                                const char *title, const char *description, Pantalla target)
{
    create_student_menu_button_sized(parent, x, y, 350, 104, color, icon_color, title, description, target);
}

void create_arcade_student_home(lv_obj_t *screen)
{
    create_student_topbar(screen, "Inicio", true, true);
    lv_obj_t *balance = make_content_panel(screen, APP_SPACE_24, 112, 752, 88, 0xE8F0FF);
    apply_student_surface_style(balance, 16);
    lv_obj_t *avatar = make_shape(balance, 52, 52, SKY); lv_obj_align(avatar, LV_ALIGN_LEFT_MID, APP_SPACE_16, 0);
    lv_obj_t *face = make_shape(avatar, 36, 36, YELLOW); lv_obj_align(face, LV_ALIGN_CENTER, 0, 4);
    lv_obj_t *hair = make_shape(face, 34, 14, ORANGE, 8); lv_obj_align(hair, LV_ALIGN_TOP_MID, 0, 7);
    lv_obj_t *eye = make_shape(face, 5, 5, INK); lv_obj_align(eye, LV_ALIGN_TOP_LEFT, 11, 18);
    eye = make_shape(face, 5, 5, INK); lv_obj_align(eye, LV_ALIGN_TOP_RIGHT, -11, 18);
    lv_obj_t *name = lv_label_create(balance); lv_label_set_text(name, selected_student->preferred_name ? selected_student->preferred_name : selected_student->name); lv_obj_set_style_text_font(name, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(name, lv_color_hex(theme_palette().primary_text), 0); lv_obj_align(name, LV_ALIGN_TOP_LEFT, 84, 12);
    char grade_group[24]; snprintf(grade_group, sizeof(grade_group), "%u.\xC2\xBA %s", selected_student->grade, selected_student->group ? selected_student->group : "");
    lv_obj_t *grade = lv_label_create(balance); lv_label_set_text(grade, grade_group); lv_obj_set_style_text_font(grade, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(grade, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_align(grade, LV_ALIGN_TOP_LEFT, 84, 46);
    lv_obj_t *level = lv_label_create(balance); lv_label_set_text(level, selected_student->level ? selected_student->level : "Nivel pendiente"); lv_obj_set_style_text_font(level, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(level, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_align(level, LV_ALIGN_TOP_LEFT, 192, 46);
    lv_obj_t *currency_badge = lv_obj_create(balance); lv_obj_remove_style_all(currency_badge); lv_obj_set_size(currency_badge, 220, 68); lv_obj_align(currency_badge, LV_ALIGN_RIGHT_MID, -APP_SPACE_12, 0); apply_student_surface_style(currency_badge, 14);
    lv_obj_t *coin = make_shape(currency_badge, 36, 36, YELLOW); lv_obj_align(coin, LV_ALIGN_LEFT_MID, APP_SPACE_12, 0);
    lv_obj_t *coin_label = lv_label_create(coin); lv_label_set_text(coin_label, "A"); lv_obj_set_style_text_font(coin_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(coin_label, lv_color_hex(INK), 0); lv_obj_center(coin_label);
    lv_obj_t *caption = lv_label_create(currency_badge); lv_label_set_text(caption, "SALDO"); lv_obj_set_style_text_font(caption, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(caption, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_align(caption, LV_ALIGN_TOP_LEFT, 58, 4);
    balance_demo_label = lv_label_create(currency_badge); lv_label_set_text(balance_demo_label, "DEMO"); lv_obj_set_style_text_font(balance_demo_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(balance_demo_label, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_align(balance_demo_label, LV_ALIGN_TOP_RIGHT, -10, 4);
    balance_amount_label = lv_label_create(currency_badge); lv_obj_set_style_text_font(balance_amount_label, &lv_font_montserrat_26, 0); lv_obj_set_style_text_color(balance_amount_label, lv_color_hex(theme_palette().primary_text), 0); lv_obj_align(balance_amount_label, LV_ALIGN_BOTTOM_LEFT, 58, -7);
    balance_unit_label = lv_label_create(currency_badge); lv_label_set_text(balance_unit_label, CURRENCY_NAME); lv_obj_set_style_text_font(balance_unit_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(balance_unit_label, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_align(balance_unit_label, LV_ALIGN_BOTTOM_RIGHT, -10, -8);
    updateBalanceUI();
    animate_balance_card(balance);
    constexpr lv_coord_t CARD_WIDTH = 368;
    constexpr lv_coord_t CARD_HEIGHT = 72;
    create_student_menu_button_sized(screen, 24, 216, CARD_WIDTH, CARD_HEIGHT, 0xFFFFFF, BLUE, "Mi cuenta", "Consulta tus movimientos", PANTALLA_CUENTA);
    create_student_menu_button_sized(screen, 408, 216, CARD_WIDTH, CARD_HEIGHT, 0xFFFFFF, ORANGE, "Mi progreso", "Mira tu avance escolar", PANTALLA_PROGRESO);
    create_student_menu_button_sized(screen, 24, 304, CARD_WIDTH, CARD_HEIGHT, 0xFFFFFF, GREEN, "Registrar entrada", "Agregar Aureos manualmente", PANTALLA_ACCOUNT_ENTRY);
    create_student_menu_button_sized(screen, 408, 304, CARD_WIDTH, CARD_HEIGHT, 0xFFFFFF, ORANGE, "Registrar salida", "Registrar una salida", PANTALLA_TRANSFERIR);
    create_student_menu_button_sized(screen, 24, 392, CARD_WIDTH, CARD_HEIGHT, 0xFFFFFF, PURPLE, "Mis metas", "Consulta tus metas", PANTALLA_METAS);
    create_student_menu_button_sized(screen, 408, 392, CARD_WIDTH, CARD_HEIGHT, 0xFFFFFF, GREEN, "Logros", "Revisa tus logros", PANTALLA_LOGROS);
}

void create_student_home(lv_obj_t *screen)
{
    create_arcade_student_home(screen);
    return;
    char greeting[96];
    snprintf(greeting, sizeof(greeting), "\xC2\xA1Hola, %s!", selected_student->preferred_name ? selected_student->preferred_name : selected_student->name);
    create_student_topbar(screen, greeting, true, true);
    lv_obj_t *balance = lv_obj_create(screen); lv_obj_remove_style_all(balance); lv_obj_set_size(balance, 180, 108); set_panel_style(balance, lv_color_hex(0xFFF4D8), 24); lv_obj_align(balance, LV_ALIGN_TOP_LEFT, 300, 24);
    char balance_caption[48];
    snprintf(balance_caption, sizeof(balance_caption), "Mis %s", CURRENCY_NAME);
    lv_obj_t *caption = lv_label_create(balance); lv_label_set_text(caption, balance_caption); lv_obj_set_style_text_color(caption, lv_color_hex(ORANGE), 0); lv_obj_align(caption, LV_ALIGN_TOP_LEFT, 22, 14);
    balance_amount_label = lv_label_create(balance); lv_obj_set_style_text_font(balance_amount_label, &lv_font_montserrat_30, 0); lv_obj_set_style_text_color(balance_amount_label, lv_color_hex(INK), 0); lv_obj_align(balance_amount_label, LV_ALIGN_BOTTOM_LEFT, 20, -10);
    balance_unit_label = lv_label_create(balance); lv_label_set_text(balance_unit_label, CURRENCY_NAME); lv_obj_set_style_text_color(balance_unit_label, lv_color_hex(MUTED), 0); lv_obj_align(balance_unit_label, LV_ALIGN_BOTTOM_RIGHT, -16, -20);
    updateBalanceUI();
    animate_balance_card(balance);
    create_student_menu_button_sized(screen, 32, 208, 230, 96, 0xDDF3FF, BLUE, "Mi cuenta", "Consulta tus movimientos", PANTALLA_CUENTA);
    create_student_menu_button_sized(screen, 285, 208, 230, 96, 0xFFF4D8, ORANGE, "Mi progreso", "Mira tu avance escolar", PANTALLA_PROGRESO);
    create_student_menu_button_sized(screen, 538, 208, 230, 96, 0xE8F0FF, BLUE, "Registrar salida", "Restar Aureos", PANTALLA_TRANSFERIR);
    create_student_menu_button_sized(screen, 155, 328, 230, 96, 0xFBEAF2, PURPLE, "Mis metas", "Mira cuánto has avanzado", PANTALLA_METAS);
    create_student_menu_button_sized(screen, 415, 328, 230, 96, 0xE4F7EC, GREEN, "Logros", "Descubre lo que has conseguido", PANTALLA_LOGROS);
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

void config_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    mostrar_pantalla(PANTALLA_CONFIGURACION);
}

void config_theme_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    current_theme = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)) == 1 ? AppTheme::DARK : AppTheme::LIGHT;
    register_student_activity();
    mostrar_pantalla(PANTALLA_CONFIGURACION);
}

void config_performance_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    performance_monitor_enabled = !performance_monitor_enabled;
    register_student_activity();
    mostrar_pantalla(PANTALLA_CONFIGURACION);
}

void config_effects_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    visual_effects_enabled = !visual_effects_enabled;
    register_student_activity();
    mostrar_pantalla(PANTALLA_CONFIGURACION);
}

void config_wifi_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    wifi_manager.cancelPendingConnection();
    wifi_selected_ssid = "";
    wifi_manual_network = false;
    mostrar_pantalla(PANTALLA_WIFI_REDES);
}

void wifi_scan_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (wifi_scan_list) lv_obj_clean(wifi_scan_list);
    wifi_rendered_scan_revision = UINT32_MAX;
    wifi_manager.startScan();
    if (wifi_scan_status_label) {
        lv_label_set_text(wifi_scan_status_label, wifi_manager.isScanInProgress() ?
                          "Escaneando redes..." : "No se pudo iniciar el escaneo.");
    }
}

void wifi_other_network_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    wifi_selected_ssid = "";
    wifi_selected_secured = true;
    wifi_manual_network = true;
    mostrar_pantalla(PANTALLA_WIFI_PASSWORD);
}

void wifi_forget_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED && wifi_manager.hasSavedCredentials()) {
        mostrar_pantalla(PANTALLA_WIFI_OLVIDAR);
    }
}

void wifi_forget_select_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const size_t index = static_cast<size_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    const auto networks = wifi_manager.savedNetworks();
    if (index >= networks.size()) return;
    wifi_forget_ssid = networks[index];
    mostrar_pantalla(PANTALLA_WIFI_OLVIDAR);
}

void wifi_forget_all_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) { wifi_manager.clearCredentials(); mostrar_pantalla(PANTALLA_CONFIGURACION); }
}

void wifi_forget_confirm_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (ota_maintenance_active.load()) return;
    if (!wifi_manager.forgetNetwork(wifi_forget_ssid)) {
        if (wifi_forget_status_label) lv_label_set_text(wifi_forget_status_label, "No se pudo borrar este perfil de NVS.");
        return;
    }
    wifi_forget_ssid = "";
    mostrar_pantalla(PANTALLA_CONFIGURACION);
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

void wifi_password_cancel_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (pantalla_actual == PANTALLA_WIFI_PASSWORD) {
        wifi_selected_ssid = "";
        wifi_manual_network = false;
        mostrar_pantalla(PANTALLA_WIFI_REDES);
    } else if (pantalla_actual == PANTALLA_WIFI_OLVIDAR) {
        mostrar_pantalla(PANTALLA_WIFI_REDES);
    } else if (pantalla_actual == PANTALLA_WIFI_REDES) {
        mostrar_pantalla(PANTALLA_CONFIGURACION);
    }
}

void wifi_connect_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const String ssid = wifi_manual_network && wifi_manual_ssid_textarea ?
        String(lv_textarea_get_text(wifi_manual_ssid_textarea)) : wifi_selected_ssid;
    const String password = wifi_password_textarea ?
        String(lv_textarea_get_text(wifi_password_textarea)) : String();
    if (ssid.length() == 0) {
        if (wifi_connect_status_label) lv_label_set_text(wifi_connect_status_label, "Escribe el nombre de la red.");
        return;
    }
    if (!wifi_manager.connectToNetwork(ssid, password)) {
        if (wifi_connect_status_label) lv_label_set_text(wifi_connect_status_label, "Revisa el nombre o la contraseña.");
        return;
    }
    if (wifi_password_textarea) lv_textarea_set_text(wifi_password_textarea, "");
    if (wifi_manual_ssid_textarea) lv_textarea_set_text(wifi_manual_ssid_textarea, "");
    wifi_selected_ssid = ssid;
    wifi_manual_network = false;
    mostrar_pantalla(PANTALLA_WIFI_PROGRESS);
}

void wifi_textarea_focus_event(lv_event_t *event);

void wifi_progress_cancel_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    wifi_manager.cancelPendingConnection();
    wifi_selected_ssid = "";
    mostrar_pantalla(PANTALLA_WIFI_REDES);
}

void wifi_retry_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (wifi_manager.retryPendingConnection()) mostrar_pantalla(PANTALLA_WIFI_PROGRESS);
}

void wifi_change_network_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    wifi_manager.cancelPendingConnection();
    wifi_selected_ssid = "";
    mostrar_pantalla(PANTALLA_WIFI_REDES);
}

void wifi_correct_password_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    wifi_manager.cancelPendingConnection();
    wifi_manual_network = false;
    mostrar_pantalla(PANTALLA_WIFI_PASSWORD);
}

void wifi_result_cancel_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    wifi_manager.cancelPendingConnection();
    mostrar_pantalla(PANTALLA_CONFIGURACION);
}

void wifi_result_accept_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) mostrar_pantalla(PANTALLA_CONFIGURACION);
}

void create_back_button(lv_obj_t *screen)
{
    lv_obj_t *back = lv_obj_create(screen);
    lv_obj_remove_style_all(back);
    lv_obj_set_size(back, 120, 48);
    lv_obj_align(back, LV_ALIGN_BOTTOM_LEFT, APP_SPACE_24, -APP_SPACE_16);
    apply_button_variant(back, ButtonVariant::SECONDARY);
    lv_obj_t *label = lv_label_create(back);
    lv_label_set_text(label, "Volver");
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(BLUE), 0);
    lv_obj_center(label);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(back, arcade_button_feedback_event, LV_EVENT_ALL, nullptr);
    lv_obj_add_event_cb(back, demo_back_event, LV_EVENT_CLICKED, nullptr);
}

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

void create_theme_option(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, const char *title, AppTheme option)
{
    const bool selected = current_theme == option;
    lv_obj_t *button = lv_obj_create(parent); lv_obj_remove_style_all(button); lv_obj_set_size(button, 150, 40);
    lv_obj_align(button, LV_ALIGN_TOP_LEFT, x, y);
    if (selected) apply_primary_button_style(button);
    else apply_button_variant(button, ButtonVariant::SECONDARY);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(button, config_theme_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<uintptr_t>(option == AppTheme::DARK ? 1 : 0)));
    lv_obj_t *label = lv_label_create(button); lv_label_set_text(label, title); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(selected ? 0xFFFFFF : BLUE), 0); lv_obj_center(label);
}

void create_config_toggle(lv_obj_t *parent, lv_coord_t y, const char *title, const char *description,
                          bool enabled, lv_event_cb_t callback,
                          const lv_font_t *description_font = &lv_font_montserrat_14)
{
    lv_obj_t *row = lv_obj_create(parent); lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 336, 68); lv_obj_align(row, LV_ALIGN_TOP_LEFT, 12, y);
    apply_student_surface_style(row, 12);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(row, callback, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *label = lv_label_create(row); lv_label_set_text(label, title);
    lv_obj_set_width(label, 310); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 12, 4);
    label = lv_label_create(row); lv_label_set_text(label, description);
    lv_obj_set_width(label, 310); lv_obj_set_style_text_font(label, description_font, 0); lv_obj_set_style_text_color(label, lv_color_hex(MUTED), 0);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 12, 25);

    label = lv_label_create(row); lv_label_set_text(label, enabled ? "ACTIVADO" : "DESACTIVADO");
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0); lv_obj_set_style_text_color(label, enabled ? lv_color_hex(GREEN) : lv_color_hex(MUTED), 0);
    lv_obj_set_style_text_color(label, lv_color_hex(enabled ? GREEN : MUTED), 0);
    lv_obj_align(label, LV_ALIGN_BOTTOM_LEFT, 12, -5);
}

lv_obj_t *create_wifi_action_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                    lv_coord_t width, lv_coord_t height,
                                    const char *text, lv_event_cb_t callback,
                                    uint32_t background = 0xDDF3FF,
                                    uint32_t accent = BLUE,
                                    ButtonVariant variant = ButtonVariant::SECONDARY,
                                    void *user_data = nullptr)
{
    lv_obj_t *button = lv_obj_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, width, height);
    lv_obj_set_pos(button, x, y);
    if (variant == ButtonVariant::SECONDARY && background != 0xDDF3FF) {
        apply_arcade_button_style(button, background, accent, true);
    } else {
        apply_button_variant(button, variant, true);
    }
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, arcade_button_feedback_event, LV_EVENT_ALL, nullptr);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, user_data);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(variant == ButtonVariant::PRIMARY ? 0xFFFFFF :
                                                        variant == ButtonVariant::DANGER ? DANGER : INK), 0);
    lv_obj_center(label);
    return button;
}

void admin_navigation_event(lv_event_t *event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t *button = lv_event_get_target(event);
    if (code == LV_EVENT_PRESSED) {
        start_button_press_feedback(button);
    } else if (code == LV_EVENT_PRESS_LOST) {
        end_button_press_feedback(button);
    } else if (code == LV_EVENT_CLICKED) {
        if (button_feedback_uses_outline(button)) end_button_press_feedback(button);
        const Pantalla destination = static_cast<Pantalla>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
        if (destination == PANTALLA_ACTIVITY_SETUP) activity_draft_reset();
        mostrar_pantalla(destination);
    }
}

void open_master_menu_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) mostrar_pantalla(PANTALLA_MASTER_MENU);
}

void open_activity_sessions_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        mostrar_pantalla(PANTALLA_ACTIVITY_SESSIONS);
    }
}

void open_activity_claim_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    activity_claim_feedback[0] = '\0';
    activity_claim_selected_activity_id = 0;
    activity_claim_selected_student_id = 0;
    mostrar_pantalla(PANTALLA_ACTIVITY_CLAIM);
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

void terminal_capture_button_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        // Capture is queued; the current display is copied before any status UI changes.
        lv_obj_t *const current_screen = lv_scr_act();
        if (terminal_capture_request(true)) terminal_capture_previous_screen = current_screen;
    }
}

void master_back_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (pantalla_actual == PANTALLA_MASTER_MENU) {
        activity_draft_reset();
        saved_activity_session_valid = false;
        register_student_activity();
        mostrar_pantalla(PANTALLA_ESPERA);
    } else if (pantalla_actual == PANTALLA_ACTIVITY_DETAIL) {
        mostrar_pantalla(PANTALLA_ACTIVITY_SESSIONS);
    } else if (pantalla_actual == PANTALLA_ACTIVITY_CLAIM_CONFIRM) {
        mostrar_pantalla(PANTALLA_ACTIVITY_CLAIM);
    } else if (pantalla_actual == PANTALLA_ACTIVITY_CLAIMS) {
        mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
    } else if (pantalla_actual == PANTALLA_ACTIVITY_SETUP && activity_edit_mode) {
        activity_edit_mode = false;
        activity_edit_id = 0;
        activity_start_feedback[0] = '\0';
        mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
    } else {
        activity_draft_reset();
        saved_activity_session_valid = false;
        activity_claim_feedback[0] = '\0';
        mostrar_pantalla(PANTALLA_MASTER_MENU);
    }
}

void create_admin_section_card(lv_obj_t *screen, lv_coord_t x, lv_coord_t y,
                               lv_coord_t width, lv_coord_t height, const char *title)
{
    lv_obj_t *card = lv_obj_create(screen);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, width, height);
    lv_obj_set_pos(card, x, y);
    apply_student_surface_style(card, 16);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(theme_palette().border), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *heading = lv_label_create(card);
    lv_label_set_text(heading, title);
    lv_obj_set_style_text_font(heading, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(heading, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 14, 10);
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
        teacher_host::go(teacher_host::View::SETTINGS);
        break;
    case SystemSettingsAction::OPEN_STORAGE: teacher_host::go(teacher_host::View::STORAGE); break;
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

void dev_action(banco_ui::SystemDevAction action, void *)
{
    using banco_ui::SystemDevAction;
    switch (action) {
    case SystemDevAction::BACK: teacher_host::go(teacher_host::View::HOME); break;
    case SystemDevAction::CAPTURE_REQUESTED: {
        // La captura se encola; la pantalla actual se copia antes de cambiar nada.
        lv_obj_t *const current_screen = lv_scr_act();
        if (terminal_capture_request(true)) terminal_capture_previous_screen = current_screen;
        break;
    }
    case SystemDevAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

// Fecha y hora en que se compilo este programa, por ejemplo "17 dic 2026 09:32".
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

void create_dev_view(lv_obj_t *screen)
{
    format_build_date(dev_build_date, sizeof(dev_build_date));
    banco_ui::SystemDevInfo info = {};
    info.capture_state = terminal_capture_busy() ? banco_ui::SystemDevCaptureState::CAPTURING
                                                 : banco_ui::SystemDevCaptureState::READY;
    info.last_capture = nullptr;
    info.build_version = nullptr;  // el programa no lleva numero de version propio todavia
    info.build_date = dev_build_date;
    banco_ui::create_system_dev_screen(screen, info, {dev_action, nullptr});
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
        if (index < 0 || index >= wifi_view_count) break;
        const String ssid = wifi_view_nets[index].name;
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
                    failure == WiFiFailure::WRONG_PASSWORD ? "Clave incorrecta. Escr\xC3\xADbela de nuevo"
                    : failure == WiFiFailure::NO_SIGNAL ? "No se encontr\xC3\xB3 la red o la se\xC3\xB1" "al es d\xC3\xA9" "bil"
                                                        : "Revisa la clave y la se\xC3\xB1" "al de la red");
            }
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
    case banco_ui::TeacherHomeAction::ACCOUNTS: teacher_host::go(teacher_host::View::STUDENTS); break;
    case banco_ui::TeacherHomeAction::FINANCES: teacher_host::go(teacher_host::View::FINANCE); break;
    case banco_ui::TeacherHomeAction::NFC: teacher_host::go(teacher_host::View::CARDS); break;
    case banco_ui::TeacherHomeAction::ACTIVITIES: teacher_host::go(teacher_host::View::ACTIVITIES); break;
    case banco_ui::TeacherHomeAction::SETTINGS: teacher_host::go(teacher_host::View::SETTINGS); break;
    case banco_ui::TeacherHomeAction::STORAGE: teacher_host::go(teacher_host::View::STORAGE); break;
    case banco_ui::TeacherHomeAction::LOGOUT: mostrar_pantalla(PANTALLA_ESPERA); break;
    case banco_ui::TeacherHomeAction::DEV_TOOLS: teacher_host::go(teacher_host::View::DEV); break;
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
    case teacher_host::View::STUDENTS: teacher_students::create(screen); break;
    case teacher_host::View::ACTIVITIES: teacher_activities::create(screen); break;
    case teacher_host::View::STUDENT_FORM: teacher_data::create_form(screen); break;
    case teacher_host::View::EDIT_DATA: teacher_data::create_edit_data(screen); break;
    case teacher_host::View::SETTINGS: create_settings_view(screen); break;
    case teacher_host::View::STORAGE: create_storage_view(screen); break;
    case teacher_host::View::DEV: create_dev_view(screen); break;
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

bool activity_student_id_selected(const std::vector<uint16_t> &ids, uint16_t student_id)
{
    for (uint16_t id : ids) if (id == student_id) return true;
    return false;
}

void activity_draft_reset()
{
    activity_draft = ActivityDraft{};
    activity_start_feedback[0] = '\0';
    activity_start_in_progress = false;
    saved_activity_session_valid = false;
    activity_selection_staged.clear();
    activity_keypad_target = ActivityKeypadTarget::NONE;
    activity_keypad_buffer[0] = '\0';
    activity_keypad_feedback[0] = '\0';
    activity_student_scroll_y = 0;
    activity_keypad_value_label = nullptr;
    activity_keypad_feedback_label = nullptr;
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

bool activity_draft_is_valid()
{
    const ActivityConfiguration configuration = activity_configuration_from_draft();
    const std::vector<uint16_t> registered_ids = registered_activity_student_ids();
    activity_draft.valid = validateActivityConfiguration(configuration, registered_ids) ==
                           ActivityValidationResult::VALID;
    return activity_draft.valid;
}

void activity_format_summary(char *buffer, size_t buffer_size)
{
    char number[24];
    char time[24];
    char participants[40];
    if (activity_draft.activity_number_enabled) {
        snprintf(number, sizeof(number), "%u", static_cast<unsigned>(activity_draft.activity_number));
    } else {
        snprintf(number, sizeof(number), "Sin número");
    }
    if (activity_draft.timed) {
        snprintf(time, sizeof(time), "%u:%02u",
                 static_cast<unsigned>(activity_draft.duration_seconds / 60U),
                 static_cast<unsigned>(activity_draft.duration_seconds % 60U));
    } else {
        snprintf(time, sizeof(time), "Sin tiempo");
    }
    switch (activity_draft.participant_mode) {
        case ActivityParticipantMode::ALL:
            snprintf(participants, sizeof(participants), "Todos");
            break;
        case ActivityParticipantMode::SELECTED:
            snprintf(participants, sizeof(participants), "%u seleccionados",
                     static_cast<unsigned>(activity_draft.selected_student_ids.size()));
            break;
        case ActivityParticipantMode::PARTICIPANTS_DISABLED:
            snprintf(participants, sizeof(participants), "Sin filtro previo");
            break;
    }
    snprintf(buffer, buffer_size, "Actividad: %s   |   Tiempo: %s   |   Recompensa: %lu %s   |   Alumnos: %s",
             number, time, static_cast<unsigned long>(activity_draft.reward_amount), CURRENCY_NAME, participants);
}

void create_activity_summary_blocks(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                    lv_coord_t width, lv_coord_t height, uint8_t columns)
{
    const char *labels[] = {"Actividad", "Tiempo", "Recompensa", "Alumnos"};
    char values[4][40] = {};
    if (activity_draft.activity_number_enabled) {
        snprintf(values[0], sizeof(values[0]), "%u", static_cast<unsigned>(activity_draft.activity_number));
    } else {
        snprintf(values[0], sizeof(values[0]), "Sin número");
    }
    if (activity_draft.timed) {
        snprintf(values[1], sizeof(values[1]), "%u:%02u",
                 static_cast<unsigned>(activity_draft.duration_seconds / 60U),
                 static_cast<unsigned>(activity_draft.duration_seconds % 60U));
    } else {
        snprintf(values[1], sizeof(values[1]), "Sin tiempo");
    }
    snprintf(values[2], sizeof(values[2]), "%lu %s",
             static_cast<unsigned long>(activity_draft.reward_amount), CURRENCY_NAME);
    switch (activity_draft.participant_mode) {
        case ActivityParticipantMode::ALL:
            snprintf(values[3], sizeof(values[3]), "Todos");
            break;
        case ActivityParticipantMode::SELECTED:
            snprintf(values[3], sizeof(values[3]), "%u seleccionados",
                     static_cast<unsigned>(activity_draft.selected_student_ids.size()));
            break;
        case ActivityParticipantMode::PARTICIPANTS_DISABLED:
            snprintf(values[3], sizeof(values[3]), "Sin filtro previo");
            break;
    }

    const lv_coord_t gap = 8;
    const uint8_t rows = static_cast<uint8_t>((4U + columns - 1U) / columns);
    const lv_coord_t cell_width = static_cast<lv_coord_t>((width - gap * (columns - 1U)) / columns);
    const lv_coord_t cell_height = static_cast<lv_coord_t>((height - gap * (rows - 1U)) / rows);
    for (uint8_t i = 0; i < 4; ++i) {
        const uint8_t column = static_cast<uint8_t>(i % columns);
        const uint8_t row_index = static_cast<uint8_t>(i / columns);
        lv_obj_t *card = lv_obj_create(parent);
        lv_obj_remove_style_all(card);
        lv_obj_set_size(card, cell_width, cell_height);
        lv_obj_set_pos(card, x + column * (cell_width + gap), y + row_index * (cell_height + gap));
        lv_obj_set_style_radius(card, 10, 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(card, lv_color_hex(theme_palette().surface), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(theme_palette().border), 0);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t *label = lv_label_create(card);
        lv_label_set_text(label, labels[i]);
        lv_obj_set_style_text_font(label, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(theme_palette().secondary_text), 0);
        lv_obj_set_pos(label, 10, 3);

        lv_obj_t *value = lv_label_create(card);
        lv_label_set_text(value, values[i]);
        lv_obj_set_width(value, cell_width - 20);
        lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(value, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(value, lv_color_hex(theme_palette().primary_text), 0);
        lv_obj_align(value, LV_ALIGN_BOTTOM_LEFT, 10, -2);
    }
}

lv_obj_t *create_activity_control_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                         lv_coord_t width, lv_coord_t height, const char *text,
                                         lv_event_cb_t callback, intptr_t user_data,
                                         ButtonVariant variant = ButtonVariant::SECONDARY,
                                         bool enabled = true)
{
    lv_obj_t *button = lv_obj_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, width, height);
    lv_obj_set_pos(button, x, y);
    apply_button_variant(button, variant, enabled);
    if (variant == ButtonVariant::SECONDARY || !enabled) {
        lv_obj_set_style_bg_color(button, lv_color_hex(theme_palette().surface), 0);
        lv_obj_set_style_border_color(button, lv_color_hex(theme_palette().border), 0);
    }
    if (enabled) {
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, arcade_button_feedback_event, LV_EVENT_ALL, nullptr);
        lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, reinterpret_cast<void *>(user_data));
    } else {
        lv_obj_clear_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_state(button, LV_STATE_DISABLED);
    }
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    const bool numeric_button = text[0] >= '0' && text[0] <= '9' && text[1] == '\0';
    lv_obj_set_style_text_font(label, numeric_button ? &lv_font_montserrat_14 : &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(!enabled ? theme_palette().secondary_text :
                                                        (variant == ButtonVariant::PRIMARY ? 0xFFFFFF : theme_palette().primary_text)), 0);
    lv_obj_set_width(label, width - 8);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);
    return button;
}

void activity_open_keypad(ActivityKeypadTarget target)
{
    activity_keypad_target = target;
    activity_keypad_feedback[0] = '\0';
    uint32_t current_value = 0;
    switch (target) {
        case ActivityKeypadTarget::ACTIVITY_NUMBER: current_value = activity_draft.activity_number; break;
        case ActivityKeypadTarget::TIME_MINUTES: current_value = activity_draft.duration_seconds / 60U; break;
        case ActivityKeypadTarget::TIME_SECONDS: current_value = activity_draft.duration_seconds % 60U; break;
        case ActivityKeypadTarget::REWARD: current_value = activity_draft.reward_amount; break;
        case ActivityKeypadTarget::NONE: break;
    }
    if (current_value > 0) snprintf(activity_keypad_buffer, sizeof(activity_keypad_buffer), "%lu",
                                    static_cast<unsigned long>(current_value));
    else activity_keypad_buffer[0] = '\0';
    mostrar_pantalla(PANTALLA_ACTIVITY_KEYPAD);
}

void activity_number_toggle_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    activity_draft.activity_number_enabled = !activity_draft.activity_number_enabled;
    if (activity_draft.activity_number_enabled && activity_draft.activity_number == 0) activity_draft.activity_number = 1;
    activity_draft_is_valid();
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void activity_number_edit_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED && activity_draft.activity_number_enabled)
        activity_open_keypad(ActivityKeypadTarget::ACTIVITY_NUMBER);
}

void activity_time_mode_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const bool timed = reinterpret_cast<intptr_t>(lv_event_get_user_data(event)) != 0;
    activity_draft.timed = timed;
    if (!timed) activity_draft.duration_seconds = 0;
    activity_draft_is_valid();
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void activity_time_edit_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !activity_draft.timed) return;
    const ActivityKeypadTarget target = reinterpret_cast<intptr_t>(lv_event_get_user_data(event)) == 0
                                           ? ActivityKeypadTarget::TIME_MINUTES
                                           : ActivityKeypadTarget::TIME_SECONDS;
    activity_open_keypad(target);
}

void activity_reward_quick_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const uint32_t increment = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    const uint32_t remaining = MAX_ACTIVITY_REWARD - activity_draft.reward_amount;
    activity_draft.reward_amount += increment > remaining ? remaining : increment;
    activity_draft_is_valid();
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void activity_reward_custom_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) activity_open_keypad(ActivityKeypadTarget::REWARD);
}

void activity_participant_mode_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const ActivityParticipantMode mode = static_cast<ActivityParticipantMode>(
        reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    if (mode == ActivityParticipantMode::SELECTED) {
        activity_selection_staged = activity_draft.selected_student_ids;
        activity_student_scroll_y = 0;
        mostrar_pantalla(PANTALLA_ACTIVITY_STUDENTS);
        return;
    }
    activity_draft.participant_mode = mode;
    activity_draft.selected_student_ids.clear();
    activity_draft_is_valid();
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void activity_student_toggle_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const uint16_t student_id = static_cast<uint16_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    if (getStudentById(student_id) == nullptr) return;
    const lv_obj_t *target = lv_event_get_target(event);
    if (target) activity_student_scroll_y = lv_obj_get_scroll_y(lv_obj_get_parent(target));
    for (size_t i = 0; i < activity_selection_staged.size(); ++i) {
        if (activity_selection_staged[i] == student_id) {
            activity_selection_staged.erase(activity_selection_staged.begin() + static_cast<std::ptrdiff_t>(i));
            mostrar_pantalla(PANTALLA_ACTIVITY_STUDENTS);
            return;
        }
    }
    activity_selection_staged.push_back(student_id);
    mostrar_pantalla(PANTALLA_ACTIVITY_STUDENTS);
}

void activity_student_select_all_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    activity_selection_staged.clear();
    for (size_t i = 0; i < getStudentCount(); ++i) {
        const Student *student = getStudentAtIndex(i);
        if (student) activity_selection_staged.push_back(student->student_id);
    }
    mostrar_pantalla(PANTALLA_ACTIVITY_STUDENTS);
}

void activity_student_clear_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    activity_selection_staged.clear();
    mostrar_pantalla(PANTALLA_ACTIVITY_STUDENTS);
}

void activity_student_confirm_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    activity_draft.selected_student_ids = activity_selection_staged;
    std::sort(activity_draft.selected_student_ids.begin(), activity_draft.selected_student_ids.end());
    activity_draft.participant_mode = ActivityParticipantMode::SELECTED;
    activity_draft_is_valid();
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void activity_student_cancel_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    activity_selection_staged.clear();
    activity_student_scroll_y = 0;
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void activity_keypad_back_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    activity_keypad_target = ActivityKeypadTarget::NONE;
    activity_keypad_buffer[0] = '\0';
    activity_keypad_feedback[0] = '\0';
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void activity_keypad_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const intptr_t action = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (action >= 0 && action <= 9) {
        const size_t length = strlen(activity_keypad_buffer);
        if (length < sizeof(activity_keypad_buffer) - 1) {
            activity_keypad_buffer[length] = static_cast<char>('0' + action);
            activity_keypad_buffer[length + 1] = '\0';
        }
        activity_keypad_feedback[0] = '\0';
        if (activity_keypad_value_label) lv_label_set_text(activity_keypad_value_label,
                                                            activity_keypad_buffer[0] ? activity_keypad_buffer : "0");
        if (activity_keypad_feedback_label) lv_label_set_text(activity_keypad_feedback_label, "");
        return;
    }
    if (action == -1) {
        activity_keypad_buffer[0] = '\0';
        activity_keypad_feedback[0] = '\0';
        if (activity_keypad_value_label) lv_label_set_text(activity_keypad_value_label, "0");
        if (activity_keypad_feedback_label) lv_label_set_text(activity_keypad_feedback_label, "");
        return;
    }
    if (action == -3) {
        activity_keypad_target = ActivityKeypadTarget::NONE;
        activity_keypad_buffer[0] = '\0';
        activity_keypad_feedback[0] = '\0';
        mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
        return;
    }
    if (action != -2) return;

    char *end = nullptr;
    const unsigned long parsed = activity_keypad_buffer[0] ? strtoul(activity_keypad_buffer, &end, 10) : 0;
    if (!activity_keypad_buffer[0] || end == activity_keypad_buffer || *end != '\0') {
        snprintf(activity_keypad_feedback, sizeof(activity_keypad_feedback), "Escribe un número válido.");
        if (activity_keypad_feedback_label) lv_label_set_text(activity_keypad_feedback_label, activity_keypad_feedback);
        return;
    }
    switch (activity_keypad_target) {
        case ActivityKeypadTarget::ACTIVITY_NUMBER:
            if (parsed == 0 || parsed > MAX_ACTIVITY_NUMBER) {
                snprintf(activity_keypad_feedback, sizeof(activity_keypad_feedback), "El límite es de 1 a 9999.");
                if (activity_keypad_feedback_label) lv_label_set_text(activity_keypad_feedback_label, activity_keypad_feedback);
                return;
            }
            activity_draft.activity_number_enabled = true;
            activity_draft.activity_number = static_cast<uint16_t>(parsed);
            break;
        case ActivityKeypadTarget::TIME_MINUTES:
            if (parsed > MAX_ACTIVITY_MINUTES) {
                snprintf(activity_keypad_feedback, sizeof(activity_keypad_feedback), "El límite es 999 minutos.");
                if (activity_keypad_feedback_label) lv_label_set_text(activity_keypad_feedback_label, activity_keypad_feedback);
                return;
            }
            activity_draft.duration_seconds = static_cast<uint32_t>(parsed) * 60U +
                                              activity_draft.duration_seconds % 60U;
            break;
        case ActivityKeypadTarget::TIME_SECONDS:
            if (parsed > MAX_ACTIVITY_SECONDS) {
                snprintf(activity_keypad_feedback, sizeof(activity_keypad_feedback), "Los segundos van de 0 a 59.");
                if (activity_keypad_feedback_label) lv_label_set_text(activity_keypad_feedback_label, activity_keypad_feedback);
                return;
            }
            activity_draft.duration_seconds = (activity_draft.duration_seconds / 60U) * 60U +
                                              static_cast<uint32_t>(parsed);
            break;
        case ActivityKeypadTarget::REWARD:
            if (parsed == 0 || parsed > MAX_ACTIVITY_REWARD) {
                snprintf(activity_keypad_feedback, sizeof(activity_keypad_feedback), "La recompensa va de 1 a 10000.");
                if (activity_keypad_feedback_label) lv_label_set_text(activity_keypad_feedback_label, activity_keypad_feedback);
                return;
            }
            activity_draft.reward_amount = static_cast<uint32_t>(parsed);
            break;
        case ActivityKeypadTarget::NONE:
            mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
            return;
    }
    activity_keypad_target = ActivityKeypadTarget::NONE;
    activity_keypad_buffer[0] = '\0';
    activity_keypad_feedback[0] = '\0';
    activity_draft_is_valid();
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

const char *activity_storage_error_text(ActivityStorageResult result)
{
    switch (result) {
        case ActivityStorageResult::TIME_UNSYNCED:
            return "La hora no está lista. Espera la sincronización; se conserva la configuración.";
        case ActivityStorageResult::INCOMPLETE_TAIL:
            return "Guardado bloqueado: el archivo termina incompleto; la configuración se conserva.";
        case ActivityStorageResult::CORRUPT_DATA:
            return "Guardado bloqueado por un registro inválido; no se borraron datos.";
        case ActivityStorageResult::NOT_READY:
            return "LittleFS no está disponible. La configuración se conserva.";
        case ActivityStorageResult::ID_ERROR:
            return "No se pudo reservar un ID de actividad. La configuración se conserva.";
        case ActivityStorageResult::IO_ERROR:
            return "No se pudo escribir la actividad. La configuración se conserva.";
        case ActivityStorageResult::INVALID_ARGUMENT:
            return "Revisa los campos y participantes seleccionados.";
        default:
            return "No se pudo guardar la actividad. La configuración se conserva.";
    }
}

void activity_start_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED ||
        pantalla_actual != PANTALLA_ACTIVITY_SETUP || activity_start_in_progress) return;
    if (!activity_draft_is_valid()) {
        snprintf(activity_start_feedback, sizeof(activity_start_feedback),
                 "Revisa número, tiempo, recompensa y participantes.");
        mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
        return;
    }

    struct tm local_time = {};
    if (!time_manager.getLocalTime(local_time)) {
        snprintf(activity_start_feedback, sizeof(activity_start_feedback),
                 "%s", activity_storage_error_text(ActivityStorageResult::TIME_UNSYNCED));
        mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
        return;
    }
    time_t epoch = 0;
    time(&epoch);
    if (!activity_edit_mode && epoch < MIN_VALID_ACTIVITY_EPOCH) {
        snprintf(activity_start_feedback, sizeof(activity_start_feedback),
                 "%s", activity_storage_error_text(ActivityStorageResult::TIME_UNSYNCED));
        mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
        return;
    }

    if (ota_maintenance_active.load()) return;
    activity_start_in_progress = true;
    lv_obj_t *button = lv_event_get_target(event);
    if (button != nullptr) lv_obj_add_state(button, LV_STATE_DISABLED);
    ActivitySession created;
    const ActivityConfiguration configuration = activity_configuration_from_draft();
    const std::vector<uint16_t> registered_ids = registered_activity_student_ids();
    const ActivityStorageResult result = activity_edit_mode
        ? activity_storage_manager.updateActiveSession(activity_edit_id, configuration, registered_ids, created)
        : activity_storage_manager.createSession(configuration, registered_ids, static_cast<int64_t>(epoch), created);
    activity_start_in_progress = false;

    if (result == ActivityStorageResult::OK) {
        if (activity_edit_mode) {
            selected_activity_session = created;
            selected_activity_session_valid = true;
            activity_edit_mode = false;
            activity_edit_id = 0;
            snprintf(activity_detail_feedback, sizeof(activity_detail_feedback), "Cambios guardados correctamente.");
            mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
            return;
        }
        saved_activity_session = created;
        saved_activity_session_valid = true;
        activity_start_feedback[0] = '\0';
        mostrar_pantalla(PANTALLA_ACTIVITY_READY);
        return;
    }

    snprintf(activity_start_feedback, sizeof(activity_start_feedback), "%s",
             activity_storage_error_text(result));
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void activity_ready_edit_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void create_activity_setup_screen(lv_obj_t *screen)
{
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    const bool valid = activity_draft_is_valid();
    create_student_topbar(screen, activity_edit_mode ? "Editar actividad" : "Configurar actividad", false, false);

    create_admin_section_card(screen, 24, 108, 364, 104, "Número de actividad");
    create_activity_control_button(screen, 40, 148, 140, 40,
                                   activity_draft.activity_number_enabled ? "Número activo" : "Número opcional",
                                   activity_number_toggle_event, 0,
                                   activity_draft.activity_number_enabled ? ButtonVariant::PRIMARY : ButtonVariant::SECONDARY);
    char number_text[40];
    if (activity_draft.activity_number_enabled) snprintf(number_text, sizeof(number_text), "Editar: %u",
                                                         static_cast<unsigned>(activity_draft.activity_number));
    else snprintf(number_text, sizeof(number_text), "Sin número");
    create_activity_control_button(screen, 188, 148, 184, 40, number_text,
                                   activity_number_edit_event, 0, ButtonVariant::SECONDARY,
                                   activity_draft.activity_number_enabled);

    create_admin_section_card(screen, 408, 108, 368, 104, "Tiempo");
    create_activity_control_button(screen, 424, 144, 164, 34, "Sin tiempo",
                                   activity_time_mode_event, 0,
                                   activity_draft.timed ? ButtonVariant::SECONDARY : ButtonVariant::PRIMARY);
    create_activity_control_button(screen, 596, 144, 164, 34, "Con tiempo",
                                   activity_time_mode_event, 1,
                                   activity_draft.timed ? ButtonVariant::PRIMARY : ButtonVariant::SECONDARY);
    char minutes_text[32];
    char seconds_text[32];
    snprintf(minutes_text, sizeof(minutes_text), "Minutos: %u",
             static_cast<unsigned>(activity_draft.duration_seconds / 60U));
    snprintf(seconds_text, sizeof(seconds_text), "Segundos: %02u",
             static_cast<unsigned>(activity_draft.duration_seconds % 60U));
    create_activity_control_button(screen, 424, 180, 164, 30, minutes_text,
                                   activity_time_edit_event, 0, ButtonVariant::SECONDARY, activity_draft.timed);
    create_activity_control_button(screen, 596, 180, 164, 30, seconds_text,
                                   activity_time_edit_event, 1, ButtonVariant::SECONDARY, activity_draft.timed);

    create_admin_section_card(screen, 24, 220, 364, 124, "Recompensa por alumno");
    const uint32_t quick_amounts[] = {5, 10, 20, 50};
    const char *quick_labels[] = {"+5", "+10", "+20", "+50"};
    for (size_t i = 0; i < 4; ++i) {
        create_activity_control_button(screen, 40 + static_cast<lv_coord_t>(i) * 82, 254, 74, 36,
                                       quick_labels[i], activity_reward_quick_event, quick_amounts[i],
                                       ButtonVariant::PRIMARY);
    }
    char reward_text[48];
    snprintf(reward_text, sizeof(reward_text), "Actual: %lu %s",
             static_cast<unsigned long>(activity_draft.reward_amount), CURRENCY_NAME);
    lv_obj_t *reward_value = lv_label_create(screen);
    lv_label_set_text(reward_value, reward_text);
    lv_obj_set_style_text_font(reward_value, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(reward_value, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_width(reward_value, 202);
    lv_label_set_long_mode(reward_value, LV_LABEL_LONG_DOT);
    lv_obj_align(reward_value, LV_ALIGN_TOP_LEFT, 40, 300);
    create_activity_control_button(screen, 248, 296, 124, 36, "Otra cantidad",
                                   activity_reward_custom_event, 0, ButtonVariant::SECONDARY);

    create_admin_section_card(screen, 408, 220, 368, 124, "Alumnos");
    create_activity_control_button(screen, 424, 254, 104, 38, "Todos",
                                   activity_participant_mode_event, static_cast<intptr_t>(ActivityParticipantMode::ALL),
                                   activity_draft.participant_mode == ActivityParticipantMode::ALL ? ButtonVariant::PRIMARY : ButtonVariant::SECONDARY);
    create_activity_control_button(screen, 532, 254, 104, 38, "Seleccionar",
                                   activity_participant_mode_event, static_cast<intptr_t>(ActivityParticipantMode::SELECTED),
                                   activity_draft.participant_mode == ActivityParticipantMode::SELECTED ? ButtonVariant::PRIMARY : ButtonVariant::SECONDARY);
    create_activity_control_button(screen, 640, 254, 120, 38, "Deshabilitado",
                                   activity_participant_mode_event, static_cast<intptr_t>(ActivityParticipantMode::PARTICIPANTS_DISABLED),
                                   activity_draft.participant_mode == ActivityParticipantMode::PARTICIPANTS_DISABLED ? ButtonVariant::PRIMARY : ButtonVariant::SECONDARY);
    char participants_text[96];
    if (activity_draft.participant_mode == ActivityParticipantMode::SELECTED) {
        snprintf(participants_text, sizeof(participants_text), "%u alumnos seleccionados",
                 static_cast<unsigned>(activity_draft.selected_student_ids.size()));
    } else if (activity_draft.participant_mode == ActivityParticipantMode::PARTICIPANTS_DISABLED) {
        snprintf(participants_text, sizeof(participants_text), "Sin filtro previo de elegibilidad");
    } else {
        snprintf(participants_text, sizeof(participants_text), "Todos los alumnos registrados");
    }
    lv_obj_t *participants = lv_label_create(screen);
    lv_label_set_text(participants, participants_text);
    lv_obj_set_style_text_font(participants, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(participants, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_set_width(participants, 336);
    lv_label_set_long_mode(participants, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(participants, 424, 300);

    create_activity_summary_blocks(screen, 24, 352, 752, 56, 4);

    if (activity_edit_mode && selected_activity_session_valid) {
        ActivitySession preview = selected_activity_session;
        preview.duration_seconds = activity_draft.timed ? activity_draft.duration_seconds : 0;
        time_t preview_epoch = 0;
        time(&preview_epoch);
        struct tm preview_tm = {};
        const ActivityRemainingTime remaining = getActivityRemainingTime(
            preview, static_cast<int64_t>(preview_epoch), time_manager.getLocalTime(preview_tm));
        char preview_text[96];
        if (remaining.state == ActivityRemainingState::UNTIMED) {
            snprintf(preview_text, sizeof(preview_text), "Al guardar: Sin tiempo");
        } else if (remaining.state == ActivityRemainingState::EXPIRED) {
            snprintf(preview_text, sizeof(preview_text), "Al guardar: Tiempo agotado");
        } else if (remaining.state == ActivityRemainingState::PENDING_VALID_TIME) {
            snprintf(preview_text, sizeof(preview_text), "Al guardar: Hora pendiente de verificar");
        } else {
            snprintf(preview_text, sizeof(preview_text), "Al guardar: quedan %lu s",
                     static_cast<unsigned long>(remaining.seconds));
        }
        lv_obj_t *preview_label = lv_label_create(screen);
        lv_label_set_text(preview_label, preview_text);
        lv_obj_set_width(preview_label, 360);
        lv_label_set_long_mode(preview_label, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(preview_label, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(preview_label, lv_color_hex(theme_palette().secondary_text), 0);
        lv_obj_set_pos(preview_label, 160, 422);
    }

    create_action_back_button(screen, master_back_event);
    if (activity_start_feedback[0] != '\0') {
        lv_obj_t *feedback = lv_label_create(screen);
        lv_label_set_text(feedback, activity_start_feedback);
        lv_obj_set_width(feedback, 352);
        lv_label_set_long_mode(feedback, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(feedback, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(feedback, lv_color_hex(DANGER), 0);
        lv_obj_align(feedback, LV_ALIGN_BOTTOM_LEFT, 168, -20);
    }
    lv_obj_t *start = create_activity_control_button(screen, 536, 416, 240, 48,
                                                      activity_edit_mode ? "Guardar cambios" : "Iniciar actividad",
                                                      activity_start_event, 0, ButtonVariant::PRIMARY, valid);
    (void)start;
}

void create_activity_students_screen(lv_obj_t *screen)
{
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    create_student_topbar(screen, "Seleccionar alumnos", false, false);
    lv_obj_t *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 752, 260);
    lv_obj_set_pos(list, 24, 108);
    apply_student_surface_style(list, 14);
    lv_obj_set_style_pad_all(list, 6, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    for (size_t i = 0; i < getStudentCount(); ++i) {
        const Student *student = getStudentAtIndex(i);
        if (!student) continue;
        const bool selected = activity_student_id_selected(activity_selection_staged, student->student_id);
        lv_obj_t *row = lv_obj_create(list);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, 720, 46);
        lv_obj_set_pos(row, 4, static_cast<lv_coord_t>(i * 50));
        apply_student_surface_style(row, 10);
        lv_obj_set_style_border_width(row, selected ? 2 : 1, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(selected ? CYAN : theme_palette().border), 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, arcade_button_feedback_event, LV_EVENT_ALL, nullptr);
        lv_obj_add_event_cb(row, activity_student_toggle_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<uintptr_t>(student->student_id)));
        lv_obj_t *check = lv_obj_create(row);
        lv_obj_remove_style_all(check);
        lv_obj_set_size(check, 30, 30);
        lv_obj_align(check, LV_ALIGN_LEFT_MID, 8, 0);
        lv_obj_set_style_radius(check, 5, 0);
        lv_obj_set_style_bg_opa(check, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(check, lv_color_hex(selected ? BLUE : theme_palette().surface), 0);
        lv_obj_set_style_border_width(check, 1, 0);
        lv_obj_set_style_border_color(check, lv_color_hex(selected ? BLUE : theme_palette().border), 0);
        if (selected) {
            lv_obj_t *mark = lv_label_create(check);
            lv_label_set_text(mark, "X");
            lv_obj_set_style_text_font(mark, &lv_font_montserrat_14, 0);
            lv_obj_set_style_text_color(mark, lv_color_hex(0xFFFFFF), 0);
            lv_obj_center(mark);
        }
        lv_obj_t *name = lv_label_create(row);
        lv_label_set_text(name, student->preferred_name ? student->preferred_name : student->name);
        lv_obj_set_width(name, 520);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(name, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(name, lv_color_hex(theme_palette().primary_text), 0);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 48, 0);
        char grade_group[32];
        snprintf(grade_group, sizeof(grade_group), "%u.º%s%s", static_cast<unsigned>(student->grade),
                 student->group && student->group[0] ? " " : "",
                 student->group ? student->group : "");
        lv_obj_t *grade = lv_label_create(row);
        lv_label_set_text(grade, grade_group);
        lv_obj_set_width(grade, 132);
        lv_label_set_long_mode(grade, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(grade, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(grade, lv_color_hex(theme_palette().secondary_text), 0);
        lv_obj_align(grade, LV_ALIGN_RIGHT_MID, -14, 0);
    }
    lv_obj_scroll_to_y(list, activity_student_scroll_y, LV_ANIM_OFF);
    create_activity_control_button(screen, 24, 376, 200, 36, "Seleccionar todos",
                                   activity_student_select_all_event, 0);
    create_activity_control_button(screen, 236, 376, 160, 36, "Limpiar selección",
                                   activity_student_clear_event, 0);
    create_activity_control_button(screen, 636, 416, 140, 48, "Confirmar",
                                   activity_student_confirm_event, 0, ButtonVariant::PRIMARY);
    create_activity_control_button(screen, 24, 416, 140, 48, "Cancelar",
                                   activity_student_cancel_event, 0);
}

void create_activity_keypad_screen(lv_obj_t *screen)
{
    const char *title = "Cantidad";
    switch (activity_keypad_target) {
        case ActivityKeypadTarget::ACTIVITY_NUMBER: title = "Número de actividad"; break;
        case ActivityKeypadTarget::TIME_MINUTES: title = "Minutos"; break;
        case ActivityKeypadTarget::TIME_SECONDS: title = "Segundos"; break;
        case ActivityKeypadTarget::REWARD: title = "Recompensa en Áureos"; break;
        case ActivityKeypadTarget::NONE: break;
    }
    create_student_topbar(screen, title, false, false);
    lv_obj_t *panel = make_content_panel(screen, 18, 108, 764, 300, theme_palette().surface);
    lv_obj_t *value = lv_label_create(panel);
    activity_keypad_value_label = value;
    lv_label_set_text(value, activity_keypad_buffer[0] ? activity_keypad_buffer : "0");
    lv_obj_set_style_text_font(value, &lv_font_montserrat_30, 0);
    lv_obj_set_style_text_color(value, lv_color_hex(BLUE), 0);
    lv_obj_set_width(value, 740);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(value, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_t *feedback = lv_label_create(panel);
    activity_keypad_feedback_label = feedback;
    lv_label_set_text(feedback, activity_keypad_feedback);
    lv_obj_set_style_text_font(feedback, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(feedback, lv_color_hex(DANGER), 0);
    lv_obj_set_width(feedback, 740);
    lv_obj_set_style_text_align(feedback, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(feedback, LV_ALIGN_TOP_MID, 0, 44);
    const char *digits[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    for (int i = 0; i < 10; ++i) {
        const int row = i < 9 ? i / 3 : 3;
        const int col = i < 9 ? i % 3 : 1;
        create_activity_control_button(panel, 47 + col * 115, 76 + row * 52, 105, 46,
                                       digits[i], activity_keypad_event, i + 1 == 10 ? 0 : i + 1,
                                       ButtonVariant::SECONDARY);
    }
    create_activity_control_button(panel, 450, 232, 95, 46, "Borrar", activity_keypad_event, -1);
    create_activity_control_button(panel, 554, 232, 95, 46, "Aceptar", activity_keypad_event, -2,
                                   ButtonVariant::PRIMARY);
    create_activity_control_button(panel, 658, 232, 95, 46, "Cancelar", activity_keypad_event, -3);
    create_action_back_button(screen, activity_keypad_back_event);
}

void activity_session_participants_text(const ActivitySession &session,
                                        char *buffer, size_t buffer_size)
{
    if (buffer == nullptr || buffer_size == 0) return;
    buffer[0] = '\0';
    if (session.participant_mode == ActivityParticipantMode::ALL) {
        snprintf(buffer, buffer_size, "Todos (%u)",
                 static_cast<unsigned>(session.participant_student_ids.size()));
        return;
    }
    if (session.participant_mode == ActivityParticipantMode::PARTICIPANTS_DISABLED) {
        snprintf(buffer, buffer_size, "Sin filtro previo");
        return;
    }
    size_t used = static_cast<size_t>(snprintf(buffer, buffer_size, "Seleccionados: "));
    for (size_t i = 0; i < session.participant_student_ids.size() && used < buffer_size; ++i) {
        const Student *student = getStudentById(session.participant_student_ids[i]);
        const char *name = student_short_name(student);
        const int written = snprintf(buffer + used, buffer_size - used, "%s%s",
                                     i == 0 ? "" : ", ", name);
        if (written < 0 || static_cast<size_t>(written) >= buffer_size - used) {
            buffer[buffer_size - 1] = '\0';
            break;
        }
        used += static_cast<size_t>(written);
    }
    if (session.participant_student_ids.empty()) {
        snprintf(buffer, buffer_size, "Seleccionados (0)");
    }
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

void create_activity_session_summary_blocks(lv_obj_t *parent, const ActivitySession &session)
{
    char values[4][176] = {};
    snprintf(values[0], sizeof(values[0]), "%s%u",
             session.activity_number_enabled ? "N.º " : "Sin número",
             session.activity_number_enabled ? static_cast<unsigned>(session.activity_number) : 0U);
    if (!session.activity_number_enabled) snprintf(values[0], sizeof(values[0]), "Sin número");
    if (session.duration_seconds == 0) {
        snprintf(values[1], sizeof(values[1]), "Sin tiempo");
    } else {
        snprintf(values[1], sizeof(values[1]), "%lu min %lu s",
                 static_cast<unsigned long>(session.duration_seconds / 60U),
                 static_cast<unsigned long>(session.duration_seconds % 60U));
    }
    snprintf(values[2], sizeof(values[2]), "%lu %s",
             static_cast<unsigned long>(session.reward_amount), CURRENCY_NAME);
    activity_session_participants_text(session, values[3], sizeof(values[3]));
    const char *labels[] = {"Actividad", "Tiempo", "Recompensa", "Participantes"};
    constexpr lv_coord_t gap = 8;
    constexpr lv_coord_t cell_width = 292;
    constexpr lv_coord_t cell_height = 70;
    for (uint8_t i = 0; i < 4; ++i) {
        lv_obj_t *card = lv_obj_create(parent);
        lv_obj_remove_style_all(card);
        lv_obj_set_size(card, cell_width, cell_height);
        lv_obj_set_pos(card, 0 + (i % 2) * (cell_width + gap),
                       0 + (i / 2) * (cell_height + gap));
        lv_obj_set_style_radius(card, 10, 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(card, lv_color_hex(theme_palette().surface), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(theme_palette().border), 0);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *label = lv_label_create(card);
        lv_label_set_text(label, labels[i]);
        lv_obj_set_style_text_font(label, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(theme_palette().secondary_text), 0);
        lv_obj_set_pos(label, 10, 3);
        lv_obj_t *value = lv_label_create(card);
        lv_label_set_text(value, values[i]);
        lv_obj_set_width(value, cell_width - 20);
        lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(value, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(value, lv_color_hex(theme_palette().primary_text), 0);
        lv_obj_align(value, LV_ALIGN_BOTTOM_LEFT, 10, -2);
    }
}

void activity_ready_sessions_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        mostrar_pantalla(PANTALLA_ACTIVITY_SESSIONS);
    }
}

void create_activity_ready_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Actividad guardada", false, false);
    lv_obj_t *panel = make_content_panel(screen, 80, 112, 640, 280, theme_palette().surface);
    lv_obj_set_style_border_width(panel, 2, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(CYAN), 0);
    lv_obj_t *heading = lv_label_create(panel);
    char heading_text[64];
    snprintf(heading_text, sizeof(heading_text), "Sesión guardada · ID %llu",
             static_cast<unsigned long long>(saved_activity_session.id));
    lv_label_set_text(heading, heading_text);
    lv_obj_set_style_text_font(heading, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(heading, lv_color_hex(GREEN), 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 18);
    if (saved_activity_session_valid) {
        create_activity_session_summary_blocks(panel, saved_activity_session);
    }
    lv_obj_t *notice = lv_label_create(panel);
    lv_label_set_text(notice, "Activa. No inicia cobros ni modifica saldos.");
    lv_obj_set_style_text_font(notice, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(notice, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_align(notice, LV_ALIGN_BOTTOM_MID, 0, -14);
    create_activity_control_button(screen, 304, 416, 216, 48, "Ver actividades",
                                   activity_ready_sessions_event, 0, ButtonVariant::SECONDARY);
    create_activity_control_button(screen, 536, 416, 240, 48, "Volver al menú",
                                   master_back_event, 0, ButtonVariant::PRIMARY);
}

void activity_filter_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    activity_list_filter = static_cast<ActivityListFilter>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    mostrar_pantalla(PANTALLA_ACTIVITY_SESSIONS);
}

void activity_list_row_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const uintptr_t index = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
    if (index >= activity_visible_session_ids.size()) return;
    const ActivityStorageResult result = activity_storage_manager.readSession(
        activity_visible_session_ids[index], selected_activity_session);
    selected_activity_session_valid = result == ActivityStorageResult::OK ||
        result == ActivityStorageResult::INCOMPLETE_TAIL || result == ActivityStorageResult::CORRUPT_DATA;
    if (!selected_activity_session_valid) snprintf(activity_detail_feedback, sizeof(activity_detail_feedback),
                                                    "No se pudo leer la actividad.");
    else activity_detail_feedback[0] = '\0';
    mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
}

void activity_close_action_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !selected_activity_session_valid) return;
    const uintptr_t action = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
    if (action == 0) {
        pending_activity_close_status = ActivitySessionStatus::FINISHED;
        snprintf(activity_detail_feedback, sizeof(activity_detail_feedback), "Confirma finalizar ID %llu.",
                 static_cast<unsigned long long>(selected_activity_session.id));
        mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
        return;
    }
    if (action == 1) {
        pending_activity_close_status = ActivitySessionStatus::CANCELLED;
        snprintf(activity_detail_feedback, sizeof(activity_detail_feedback), "Confirma cancelar ID %llu.",
                 static_cast<unsigned long long>(selected_activity_session.id));
        mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
        return;
    }
    if (action == 2) {
        activity_detail_feedback[0] = '\0';
        mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
        return;
    }
    struct tm local_time = {};
    time_t epoch = 0;
    time(&epoch);
    if (!time_manager.getLocalTime(local_time) || epoch < MIN_VALID_ACTIVITY_EPOCH) {
        snprintf(activity_detail_feedback, sizeof(activity_detail_feedback), "No se cerró: hora no válida.");
        mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
        return;
    }
    if (ota_maintenance_active.load()) return;
    ActivitySession updated;
    const ActivityStorageResult result = activity_storage_manager.closeSession(
        selected_activity_session.id, pending_activity_close_status, static_cast<int64_t>(epoch), updated);
    if (result == ActivityStorageResult::OK) {
        selected_activity_session = updated;
        snprintf(activity_detail_feedback, sizeof(activity_detail_feedback), "%s guardada correctamente.",
                 activity_session_status_text(updated.status));
    } else {
        snprintf(activity_detail_feedback, sizeof(activity_detail_feedback), "No se guardó: %s",
                 activity_storage_error_text(result));
    }
    mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
}

void activity_edit_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !selected_activity_session_valid) return;
    bool has_claim = false;
    if (activity_claim_storage_manager.hasClaimForActivity(selected_activity_session.id, has_claim) !=
        ActivityClaimStorageResult::OK || has_claim ||
        !canEditActivityBeforeFirstClaim(selected_activity_session, has_claim)) {
        snprintf(activity_detail_feedback, sizeof(activity_detail_feedback),
                 "No se puede editar: hay un cobro o no se pudo leer su historial.");
        mostrar_pantalla(PANTALLA_ACTIVITY_DETAIL);
        return;
    }
    const ActivitySession &session = selected_activity_session;
    activity_draft.activity_number_enabled = session.activity_number_enabled;
    activity_draft.activity_number = session.activity_number;
    activity_draft.timed = session.duration_seconds > 0;
    activity_draft.duration_seconds = session.duration_seconds;
    activity_draft.reward_amount = session.reward_amount;
    activity_draft.participant_mode = session.participant_mode;
    activity_draft.selected_student_ids = session.participant_mode == ActivityParticipantMode::SELECTED
        ? session.participant_student_ids : std::vector<uint16_t>();
    activity_draft_is_valid();
    activity_edit_mode = true;
    activity_edit_id = session.id;
    activity_start_feedback[0] = '\0';
    mostrar_pantalla(PANTALLA_ACTIVITY_SETUP);
}

void activity_claims_open_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !selected_activity_session_valid) return;
    activity_claims_view_activity_id = selected_activity_session.id;
    mostrar_pantalla(PANTALLA_ACTIVITY_CLAIMS);
}

void create_activity_detail_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Detalle de actividad", false, false);
    if (!selected_activity_session_valid) {
        lv_obj_t *error = lv_label_create(screen);
        lv_label_set_text(error, "No se pudo leer una actividad válida.");
        lv_obj_center(error);
        create_action_back_button(screen, master_back_event);
        return;
    }
    lv_obj_t *panel = make_content_panel(screen, 72, 112, 656, 236, theme_palette().surface);
    create_activity_session_summary_blocks(panel, selected_activity_session);
    char meta[160], timestamp[48];
    time_t started = static_cast<time_t>(selected_activity_session.started_at);
    struct tm started_tm = {};
    if (selected_activity_session.started_at >= MIN_VALID_ACTIVITY_EPOCH && localtime_r(&started, &started_tm))
        strftime(timestamp, sizeof(timestamp), "%d/%m/%Y %H:%M", &started_tm);
    else snprintf(timestamp, sizeof(timestamp), "Hora no disponible");
    snprintf(meta, sizeof(meta), "ID %llu · Inicio: %s · Estado: %s",
             static_cast<unsigned long long>(selected_activity_session.id), timestamp,
             activity_session_status_text(selected_activity_session.status));
    lv_obj_t *label = lv_label_create(screen);
    lv_label_set_text(label, meta); lv_obj_set_width(label, 720); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(theme_palette().primary_text), 0); lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 350);
    lv_obj_t *time_label = lv_label_create(screen);
    lv_obj_set_style_text_font(time_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(time_label, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_align(time_label, LV_ALIGN_TOP_MID, 0, 374);
    ActivityTimeLabel time_entry;
    time_entry.label = time_label; time_entry.session = selected_activity_session;
    snprintf(time_entry.prefix, sizeof(time_entry.prefix), "Tiempo: ");
    activity_time_labels.push_back(time_entry);
    if (activity_detail_feedback[0]) {
        label = lv_label_create(screen); lv_label_set_text(label, activity_detail_feedback);
        lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(DANGER), 0);
        lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 398);
    }
    if (selected_activity_session.status == ActivitySessionStatus::ACTIVE) {
        if (activity_detail_feedback[0] && pending_activity_close_status != ActivitySessionStatus::ACTIVE) {
            create_activity_control_button(screen, 450, 416, 160, 48, "Confirmar",
                activity_close_action_event, 3, ButtonVariant::DANGER);
            create_activity_control_button(screen, 620, 416, 156, 48, "Cancelar",
                activity_close_action_event, 2, ButtonVariant::SECONDARY);
        } else {
            bool has_claim = false;
            const bool claim_read_ok = activity_claim_storage_manager.hasClaimForActivity(
                selected_activity_session.id, has_claim) == ActivityClaimStorageResult::OK;
            create_activity_control_button(screen, 280, 416, 140, 48, "Editar",
                activity_edit_event, 0, ButtonVariant::SECONDARY,
                claim_read_ok && canEditActivityBeforeFirstClaim(selected_activity_session, has_claim));
            create_activity_control_button(screen, 432, 416, 140, 48, "Finalizar",
                activity_close_action_event, 0, ButtonVariant::PRIMARY);
            create_activity_control_button(screen, 584, 416, 192, 48, "Cancelar actividad",
                activity_close_action_event, 1, ButtonVariant::DANGER);
        }
    }
    create_activity_control_button(screen, 148, 416, 120, 48, "Cobros",
        activity_claims_open_event, 0, ButtonVariant::SECONDARY);
    create_action_back_button(screen, master_back_event);
}

void create_activity_sessions_screen(lv_obj_t *screen)
{
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    create_student_topbar(screen, "Actividades", false, false);
    create_activity_control_button(screen, 24, 104, 230, 42, "Activas",
        activity_filter_event, static_cast<intptr_t>(ActivityListFilter::ACTIVE),
        activity_list_filter == ActivityListFilter::ACTIVE ? ButtonVariant::PRIMARY : ButtonVariant::SECONDARY);
    create_activity_control_button(screen, 264, 104, 230, 42, "Finalizadas",
        activity_filter_event, static_cast<intptr_t>(ActivityListFilter::FINISHED),
        activity_list_filter == ActivityListFilter::FINISHED ? ButtonVariant::PRIMARY : ButtonVariant::SECONDARY);
    create_activity_control_button(screen, 504, 104, 272, 42, "Canceladas",
        activity_filter_event, static_cast<intptr_t>(ActivityListFilter::CANCELLED),
        activity_list_filter == ActivityListFilter::CANCELLED ? ButtonVariant::PRIMARY : ButtonVariant::SECONDARY);
    std::vector<ActivitySession> sessions;
    const ActivityStorageResult result = activity_storage_manager.readSessions(sessions);
    lv_obj_t *status_panel = make_content_panel(screen, 24, 152, 752, 40, theme_palette().surface);
    lv_obj_t *status_label = lv_label_create(status_panel);
    char status_text[192];
    if (result == ActivityStorageResult::OK) {
        size_t active_count = 0;
        for (const ActivitySession &session : sessions) {
            if (session.status == ActivitySessionStatus::ACTIVE) ++active_count;
        }
        snprintf(status_text, sizeof(status_text), "%u actividades guardadas · %u activas",
                 static_cast<unsigned>(sessions.size()), static_cast<unsigned>(active_count));
    } else if (result == ActivityStorageResult::INCOMPLETE_TAIL) {
        snprintf(status_text, sizeof(status_text),
                 "El último registro está incompleto. Se conservan las sesiones válidas y se bloquean nuevos guardados.");
    } else if (result == ActivityStorageResult::CORRUPT_DATA) {
        snprintf(status_text, sizeof(status_text),
                 "Se encontró un registro inválido. No se borraron datos y se bloquean nuevos guardados.");
    } else {
        snprintf(status_text, sizeof(status_text), "Almacenamiento de actividades no disponible.");
    }
    lv_label_set_text(status_label, status_text);
    lv_obj_set_width(status_label, 720);
    lv_label_set_long_mode(status_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(status_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(status_label,
        result == ActivityStorageResult::OK ? lv_color_hex(theme_palette().primary_text) : lv_color_hex(DANGER), 0);
    lv_obj_center(status_label);

    lv_obj_t *list = lv_obj_create(screen);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 752, 210);
    lv_obj_set_pos(list, 24, 198);
    apply_student_surface_style(list, 14);
    lv_obj_set_style_pad_all(list, 8, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    activity_visible_session_ids.clear();
    std::sort(sessions.begin(), sessions.end(), [](const ActivitySession &a, const ActivitySession &b) {
        const int64_t a_recent = a.status == ActivitySessionStatus::ACTIVE ? a.started_at : a.closed_at;
        const int64_t b_recent = b.status == ActivitySessionStatus::ACTIVE ? b.started_at : b.closed_at;
        return a_recent != b_recent ? a_recent > b_recent : a.id > b.id;
    });
    std::vector<ActivitySession> filtered;
    const ActivitySessionStatus wanted = activity_list_filter == ActivityListFilter::ACTIVE ? ActivitySessionStatus::ACTIVE :
        activity_list_filter == ActivityListFilter::FINISHED ? ActivitySessionStatus::FINISHED : ActivitySessionStatus::CANCELLED;
    for (const ActivitySession &session : sessions) if (session.status == wanted) filtered.push_back(session);
    if (filtered.empty()) {
        lv_obj_t *empty = lv_label_create(list);
        lv_label_set_text(empty, result == ActivityStorageResult::OK ?
                          "No hay actividades en este filtro." :
                          "No hay sesiones válidas disponibles para mostrar.");
        lv_obj_set_style_text_font(empty, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(theme_palette().secondary_text), 0);
        lv_obj_center(empty);
    }

    for (size_t i = 0; i < filtered.size(); ++i) {
        const ActivitySession &session = filtered[i];
        activity_visible_session_ids.push_back(session.id);
        lv_obj_t *row = lv_obj_create(list);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, 720, 76);
        lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(i * 82));
        apply_student_surface_style(row, 10);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, activity_list_row_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<uintptr_t>(i)));
        char first_line[128];
        if (session.activity_number_enabled) {
            snprintf(first_line, sizeof(first_line), "ID %llu · Actividad %u · %s · %lu %s",
                     static_cast<unsigned long long>(session.id),
                     static_cast<unsigned>(session.activity_number),
                     activity_session_status_text(session.status),
                     static_cast<unsigned long>(session.reward_amount), CURRENCY_NAME);
        } else {
            snprintf(first_line, sizeof(first_line), "ID %llu · Sin número · %s · %lu %s",
                     static_cast<unsigned long long>(session.id),
                     activity_session_status_text(session.status),
                     static_cast<unsigned long>(session.reward_amount), CURRENCY_NAME);
        }
        lv_obj_t *line = lv_label_create(row);
        lv_label_set_text(line, first_line);
        lv_obj_set_width(line, 696);
        lv_label_set_long_mode(line, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(line, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(line, lv_color_hex(theme_palette().primary_text), 0);
        lv_obj_align(line, LV_ALIGN_TOP_LEFT, 10, 4);

        char time_text[64];
        char participants_text[176];
        char second_line[256];
        char started_text[40];
        time_t started_epoch = static_cast<time_t>(session.started_at);
        struct tm started_tm = {};
        if (session.started_at >= MIN_VALID_ACTIVITY_EPOCH && localtime_r(&started_epoch, &started_tm))
            strftime(started_text, sizeof(started_text), "%d/%m/%y %H:%M", &started_tm);
        else snprintf(started_text, sizeof(started_text), "Hora no disponible");
        activity_session_time_text(session, time_text, sizeof(time_text));
        activity_session_participants_text(session, participants_text, sizeof(participants_text));
        snprintf(second_line, sizeof(second_line), "%s · Participantes: %s · %s",
                 started_text, participants_text, time_text);
        line = lv_label_create(row);
        lv_label_set_text(line, second_line);
        lv_obj_set_width(line, 696);
        lv_label_set_long_mode(line, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(line, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(line, lv_color_hex(theme_palette().secondary_text), 0);
        lv_obj_align(line, LV_ALIGN_BOTTOM_LEFT, 10, -4);
        ActivityTimeLabel time_entry;
        time_entry.label = line; time_entry.session = session;
        snprintf(time_entry.prefix, sizeof(time_entry.prefix), "%s · Participantes: %s · ",
                 started_text, participants_text);
        activity_time_labels.push_back(time_entry);
    }
    create_action_back_button(screen, master_back_event);
}

enum class ActivityClaimCheck : uint8_t { READY, ACCOUNT_MISSING, INVALID };

ActivityClaimCheck check_activity_claim_inputs(uint64_t activity_id, uint16_t student_id,
                                               ActivitySession &session, StudentAccount &account,
                                               int64_t &now_epoch, char *message, size_t message_size)
{
    if (!storage_manager.isReady() || activity_claim_startup_result != ActivityClaimStorageResult::OK) {
        snprintf(message, message_size, "Almacenamiento de claims no disponible o requiere revisión.");
        return ActivityClaimCheck::INVALID;
    }
    const Student *student = getStudentById(student_id);
    if (!student || !activity_id) {
        snprintf(message, message_size, "Selecciona un alumno y una actividad válidos.");
        return ActivityClaimCheck::INVALID;
    }
    const ActivityStorageResult session_result = activity_storage_manager.readSession(activity_id, session);
    if (session_result != ActivityStorageResult::OK) {
        snprintf(message, message_size, "No se pudo leer la actividad. No se inició el cobro.");
        return ActivityClaimCheck::INVALID;
    }
    if (session.status != ActivitySessionStatus::ACTIVE) {
        snprintf(message, message_size, "La actividad ya está finalizada o cancelada.");
        return ActivityClaimCheck::INVALID;
    }
    struct tm local_time = {};
    time_t epoch = 0;
    time(&epoch);
    if (!time_manager.isSynchronized() || !time_manager.getLocalTime(local_time) ||
        epoch < MIN_VALID_ACTIVITY_EPOCH) {
        snprintf(message, message_size, "Hora pendiente de verificar. No se admite el cobro.");
        return ActivityClaimCheck::INVALID;
    }
    now_epoch = static_cast<int64_t>(epoch);
    const ActivityEligibility eligibility = getActivityEligibility(session, now_epoch, true);
    if (eligibility != ActivityEligibility::ELIGIBLE) {
        snprintf(message, message_size, "%s", eligibility == ActivityEligibility::EXPIRED
                 ? "Tiempo agotado. No se admite el cobro."
                 : "La actividad no admite cobros en este momento.");
        return ActivityClaimCheck::INVALID;
    }
    const bool participant = session.participant_mode == ActivityParticipantMode::PARTICIPANTS_DISABLED ||
        std::find(session.participant_student_ids.begin(), session.participant_student_ids.end(), student_id) !=
            session.participant_student_ids.end();
    if (!participant) {
        snprintf(message, message_size, "Este alumno no está incluido en la actividad.");
        return ActivityClaimCheck::INVALID;
    }
    bool has_claim = false;
    if (activity_claim_storage_manager.hasClaimForPair(activity_id, student_id, has_claim) !=
        ActivityClaimStorageResult::OK) {
        snprintf(message, message_size, "No se pudo consultar el historial de cobros.");
        return ActivityClaimCheck::INVALID;
    }
    if (has_claim) {
        snprintf(message, message_size, "Este alumno ya tiene un cobro registrado para la actividad.");
        return ActivityClaimCheck::INVALID;
    }
    const StorageResult account_result = storage_manager.getStudentAccount(student_id, account);
    if (account_result == StorageResult::STORAGE_NOT_FOUND) {
        snprintf(message, message_size, "Este alumno no tiene cuenta. Solicita al maestro crearla.");
        return ActivityClaimCheck::ACCOUNT_MISSING;
    }
    if (account_result != StorageResult::STORAGE_OK) {
        snprintf(message, message_size, "No se pudo leer la cuenta del alumno. No se interpreta como cuenta inexistente.");
        return ActivityClaimCheck::INVALID;
    }
    if (session.reward_amount > static_cast<uint64_t>(MAX_ACCOUNT_BALANCE - account.balance)) {
        snprintf(message, message_size, "El saldo excedería el límite permitido.");
        return ActivityClaimCheck::INVALID;
    }
    message[0] = '\0';
    return ActivityClaimCheck::READY;
}

void activity_claim_dropdown_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    lv_obj_t *dropdown = lv_event_get_target(event);
    const size_t selected = lv_dropdown_get_selected(dropdown);
    if (reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)) == 0) {
        if (selected < activity_claim_session_options.size())
            activity_claim_selected_activity_id = activity_claim_session_options[selected];
    } else if (selected < activity_claim_student_options.size()) {
        activity_claim_selected_student_id = activity_claim_student_options[selected];
    }
    activity_claim_feedback[0] = '\0';
    mostrar_pantalla(PANTALLA_ACTIVITY_CLAIM);
}

void activity_claim_continue_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || activity_claim_in_progress) return;
    activity_claim_feedback[0] = '\0';
    mostrar_pantalla(PANTALLA_ACTIVITY_CLAIM_CONFIRM);
}

const char *activity_claim_status_text(ActivityClaimStatus status)
{
    return status == ActivityClaimStatus::PAID ? "Pagado" : "Anulado";
}

void activity_claim_commit_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || activity_claim_in_progress) return;
    if (ota_maintenance_active.load()) return;
    activity_claim_in_progress = true;
    ActivitySession session;
    StudentAccount account;
    int64_t now_epoch = 0;
    char message[192] = {};
    const ActivityClaimCheck check = check_activity_claim_inputs(
        activity_claim_selected_activity_id, activity_claim_selected_student_id,
        session, account, now_epoch, message, sizeof(message));
    if (check != ActivityClaimCheck::READY) {
        if (check == ActivityClaimCheck::ACCOUNT_MISSING) {
            ActivityAccountIssue issue;
            issue.activity_id = activity_claim_selected_activity_id;
            issue.student_id = activity_claim_selected_student_id;
            issue.occurred_at = now_epoch;
            const ActivityClaimStorageResult issue_result =
                activity_claim_storage_manager.recordMissingAccountIssue(issue);
            if (issue_result != ActivityClaimStorageResult::OK)
                snprintf(message, sizeof(message), "Este alumno no tiene cuenta. Solicita al maestro crearla. No se pudo guardar el aviso local.");
        }
        snprintf(activity_claim_feedback, sizeof(activity_claim_feedback), "%s", message);
        activity_claim_in_progress = false;
        mostrar_pantalla(PANTALLA_ACTIVITY_CLAIM_CONFIRM);
        return;
    }

    ActivityClaim claim;
    const ActivityClaimStorageResult reserve_result = activity_claim_storage_manager.reserveClaimId(claim.id);
    if (reserve_result != ActivityClaimStorageResult::OK) {
        snprintf(activity_claim_feedback, sizeof(activity_claim_feedback), "No se pudo reservar el ID del cobro.");
        activity_claim_in_progress = false;
        mostrar_pantalla(PANTALLA_ACTIVITY_CLAIM_CONFIRM);
        return;
    }
    claim.activity_id = session.id;
    claim.student_id = activity_claim_selected_student_id;
    claim.reward_amount = session.reward_amount;
    claim.claimed_at = now_epoch;
    claim.status = ActivityClaimStatus::PAID;
    StudentAccount updated;
    const AccountMovementResult result = storage_manager.applyActivityReward(claim, updated);
    activity_claim_in_progress = false;
    if (result == AccountMovementResult::OK) {
        activity_claim_saved = claim;
        activity_claim_updated_account = updated;
        snprintf(activity_claim_feedback, sizeof(activity_claim_feedback),
                 "Cobro completado. Movimiento ID %llu. Saldo: %lld %s.",
                 static_cast<unsigned long long>(claim.movement_id),
                 static_cast<long long>(updated.balance), CURRENCY_NAME);
    } else if (result == AccountMovementResult::ACCOUNT_NOT_FOUND) {
        ActivityAccountIssue issue;
        issue.activity_id = session.id; issue.student_id = activity_claim_selected_student_id;
        issue.occurred_at = now_epoch;
        const ActivityClaimStorageResult issue_result =
            activity_claim_storage_manager.recordMissingAccountIssue(issue);
        snprintf(activity_claim_feedback, sizeof(activity_claim_feedback),
                 issue_result == ActivityClaimStorageResult::OK
                    ? "Este alumno no tiene cuenta. Solicita al maestro crearla."
                    : "Este alumno no tiene cuenta. No se pudo guardar el aviso local.");
    } else {
        snprintf(activity_claim_feedback, sizeof(activity_claim_feedback),
                 "Cobro no confirmado; revisa el almacenamiento antes de reintentar (código %u).",
                 static_cast<unsigned>(result));
    }
    mostrar_pantalla(PANTALLA_ACTIVITY_CLAIM_CONFIRM);
}

void create_activity_claim_screen(lv_obj_t *screen)
{
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    create_student_topbar(screen, "Cobro real · Acceso DEV", false, false);
    lv_obj_t *badge = make_content_panel(screen, 24, 104, 752, 44, theme_palette().surface);
    lv_obj_t *badge_text = lv_label_create(badge);
    lv_label_set_text(badge_text, "ACCESO DEV · Operación real sobre saldo persistente");
    lv_obj_set_style_text_font(badge_text, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(badge_text, lv_color_hex(ORANGE), 0);
    lv_obj_center(badge_text);

    activity_claim_session_options.clear();
    activity_claim_student_options.clear();
    std::vector<ActivitySession> sessions;
    const ActivityStorageResult session_result = activity_storage_manager.readSessions(sessions);
    String activity_options;
    if (session_result == ActivityStorageResult::OK &&
        activity_claim_startup_result == ActivityClaimStorageResult::OK && storage_manager.isReady()) {
        for (const ActivitySession &session : sessions) {
            if (session.status != ActivitySessionStatus::ACTIVE) continue;
            char option[112];
            if (session.activity_number_enabled)
                snprintf(option, sizeof(option), "ID %llu · N.º %u · %lu %s\n",
                         static_cast<unsigned long long>(session.id),
                         static_cast<unsigned>(session.activity_number),
                         static_cast<unsigned long>(session.reward_amount), CURRENCY_NAME);
            else
                snprintf(option, sizeof(option), "ID %llu · %lu %s\n",
                         static_cast<unsigned long long>(session.id),
                         static_cast<unsigned long>(session.reward_amount), CURRENCY_NAME);
            activity_options += option;
            activity_claim_session_options.push_back(session.id);
        }
    }
    if (activity_claim_session_options.empty()) {
        lv_obj_t *error = lv_label_create(screen);
        lv_label_set_text(error, session_result == ActivityStorageResult::OK
            ? "No hay actividades activas disponibles o el almacenamiento de claims requiere revisión."
            : "No se pudieron leer las actividades; el cobro está bloqueado.");
        lv_obj_set_width(error, 740); lv_label_set_long_mode(error, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(error, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(error, lv_color_hex(DANGER), 0); lv_obj_set_style_text_align(error, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(error, LV_ALIGN_TOP_MID, 0, 170);
        create_action_back_button(screen, master_back_event);
        return;
    }
    if (std::find(activity_claim_session_options.begin(), activity_claim_session_options.end(),
                  activity_claim_selected_activity_id) == activity_claim_session_options.end())
        activity_claim_selected_activity_id = activity_claim_session_options.front();
    if (activity_options.endsWith("\n")) activity_options.remove(activity_options.length() - 1);

    lv_obj_t *activity_label = lv_label_create(screen);
    lv_label_set_text(activity_label, "Actividad activa");
    lv_obj_set_style_text_font(activity_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(activity_label, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_pos(activity_label, 40, 170);
    lv_obj_t *activity_dropdown = lv_dropdown_create(screen);
    lv_obj_set_size(activity_dropdown, 720, 44); lv_obj_set_pos(activity_dropdown, 40, 198);
    lv_dropdown_set_options(activity_dropdown, activity_options.c_str());
    const auto activity_selected = std::find(activity_claim_session_options.begin(), activity_claim_session_options.end(),
                                             activity_claim_selected_activity_id);
    lv_dropdown_set_selected(activity_dropdown, static_cast<uint16_t>(activity_selected - activity_claim_session_options.begin()));
    lv_obj_add_event_cb(activity_dropdown, activity_claim_dropdown_event, LV_EVENT_VALUE_CHANGED,
                        reinterpret_cast<void *>(static_cast<uintptr_t>(0)));

    String student_options;
    for (size_t i = 0; i < getStudentCount(); ++i) {
        const Student *student = getStudentAtIndex(i);
        if (!student || student->student_id == 0) continue;
        student_options += student_short_name(student);
        student_options += "\n";
        activity_claim_student_options.push_back(student->student_id);
    }
    if (activity_claim_student_options.empty()) {
        create_action_back_button(screen, master_back_event);
        return;
    }
    if (std::find(activity_claim_student_options.begin(), activity_claim_student_options.end(),
                  activity_claim_selected_student_id) == activity_claim_student_options.end())
        activity_claim_selected_student_id = activity_claim_student_options.front();
    if (student_options.endsWith("\n")) student_options.remove(student_options.length() - 1);
    lv_obj_t *student_label = lv_label_create(screen);
    lv_label_set_text(student_label, "Alumno"); lv_obj_set_style_text_font(student_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(student_label, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_pos(student_label, 40, 258);
    lv_obj_t *student_dropdown = lv_dropdown_create(screen);
    lv_obj_set_size(student_dropdown, 720, 44); lv_obj_set_pos(student_dropdown, 40, 286);
    lv_dropdown_set_options(student_dropdown, student_options.c_str());
    const auto student_selected = std::find(activity_claim_student_options.begin(), activity_claim_student_options.end(),
                                            activity_claim_selected_student_id);
    lv_dropdown_set_selected(student_dropdown, static_cast<uint16_t>(student_selected - activity_claim_student_options.begin()));
    lv_obj_add_event_cb(student_dropdown, activity_claim_dropdown_event, LV_EVENT_VALUE_CHANGED,
                        reinterpret_cast<void *>(static_cast<uintptr_t>(1)));

    ActivitySession session; StudentAccount account; int64_t now_epoch = 0; char preview[192] = {};
    const ActivityClaimCheck check = check_activity_claim_inputs(activity_claim_selected_activity_id,
        activity_claim_selected_student_id, session, account, now_epoch, preview, sizeof(preview));
    lv_obj_t *summary = make_content_panel(screen, 40, 344, 720, 54, theme_palette().surface);
    char summary_text[192];
    if (check == ActivityClaimCheck::READY)
        snprintf(summary_text, sizeof(summary_text), "Recompensa: %lu %s · Saldo actual: %lld %s",
                 static_cast<unsigned long>(session.reward_amount), CURRENCY_NAME,
                 static_cast<long long>(account.balance), CURRENCY_NAME);
    else snprintf(summary_text, sizeof(summary_text), "%s", preview);
    lv_obj_t *summary_label = lv_label_create(summary); lv_label_set_text(summary_label, summary_text);
    lv_obj_set_width(summary_label, 680); lv_label_set_long_mode(summary_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(summary_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(summary_label, lv_color_hex(check == ActivityClaimCheck::READY
        ? theme_palette().primary_text : DANGER), 0); lv_obj_center(summary_label);
    create_activity_control_button(screen, 536, 416, 240, 48,
        check == ActivityClaimCheck::ACCOUNT_MISSING ? "Registrar aviso" : "Revisar cobro",
        activity_claim_continue_event, 0, ButtonVariant::PRIMARY,
        check == ActivityClaimCheck::READY || check == ActivityClaimCheck::ACCOUNT_MISSING);
    create_action_back_button(screen, master_back_event);
}

void create_activity_claim_confirm_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Confirmar cobro real", false, false);
    lv_obj_t *panel = make_content_panel(screen, 72, 112, 656, 248, theme_palette().surface);
    const bool completed = strncmp(activity_claim_feedback, "Cobro completado", 15) == 0;
    ActivitySession session; StudentAccount account; int64_t now_epoch = 0; char message[192] = {};
    const ActivityClaimCheck check = completed ? ActivityClaimCheck::READY : check_activity_claim_inputs(activity_claim_selected_activity_id,
        activity_claim_selected_student_id, session, account, now_epoch, message, sizeof(message));
    const Student *student = getStudentById(activity_claim_selected_student_id);
    char details[288];
    if (completed) {
        snprintf(details, sizeof(details), "Cobro guardado\nActividad ID %llu\nAlumno: %s\nCantidad: %lu %s\nMovimiento ID %llu\nSaldo nuevo: %lld %s",
                 static_cast<unsigned long long>(activity_claim_saved.activity_id), student_short_name(student),
                 static_cast<unsigned long>(activity_claim_saved.reward_amount), CURRENCY_NAME,
                 static_cast<unsigned long long>(activity_claim_saved.movement_id),
                 static_cast<long long>(activity_claim_updated_account.balance), CURRENCY_NAME);
    } else if (check == ActivityClaimCheck::READY) {
        snprintf(details, sizeof(details), "Actividad ID %llu\nAlumno: %s\nRecompensa: %lu %s\nSaldo actual: %lld %s\nSaldo después: %lld %s",
                 static_cast<unsigned long long>(session.id), student_short_name(student),
                 static_cast<unsigned long>(session.reward_amount), CURRENCY_NAME,
                 static_cast<long long>(account.balance), CURRENCY_NAME,
                 static_cast<long long>(account.balance + session.reward_amount), CURRENCY_NAME);
    } else {
        snprintf(details, sizeof(details), "No se puede confirmar el cobro.\n\n%s", message);
    }
    lv_obj_t *label = lv_label_create(panel); lv_label_set_text(label, details);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(completed ? GREEN : check == ActivityClaimCheck::READY
        ? theme_palette().primary_text : DANGER), 0); lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
    if (activity_claim_feedback[0]) {
        label = lv_label_create(screen); lv_label_set_text(label, activity_claim_feedback);
        lv_obj_set_width(label, 744); lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(strncmp(activity_claim_feedback, "Cobro completado", 15) == 0
            ? GREEN : DANGER), 0); lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 372);
    }
    if ((check == ActivityClaimCheck::READY || check == ActivityClaimCheck::ACCOUNT_MISSING) &&
        activity_claim_feedback[0] == '\0')
        create_activity_control_button(screen, 536, 416, 240, 48,
            check == ActivityClaimCheck::ACCOUNT_MISSING ? "Registrar aviso local" : "Confirmar cobro",
            activity_claim_commit_event, 0, ButtonVariant::PRIMARY);
    create_action_back_button(screen, master_back_event);
}

void create_activity_claims_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Cobros de actividad", false, false);
    char title[72];
    snprintf(title, sizeof(title), "Actividad ID %llu", static_cast<unsigned long long>(activity_claims_view_activity_id));
    lv_obj_t *heading = lv_label_create(screen); lv_label_set_text(heading, title);
    lv_obj_set_style_text_font(heading, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(heading, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 102);
    std::vector<ActivityClaim> claims;
    const ActivityClaimStorageResult result = activity_claim_storage_manager.getClaimsForActivity(
        activity_claims_view_activity_id, claims);
    lv_obj_t *list = lv_obj_create(screen); lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 752, 270); lv_obj_set_pos(list, 24, 132);
    apply_student_surface_style(list, 14); lv_obj_set_style_pad_all(list, 8, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    if (result != ActivityClaimStorageResult::OK || claims.empty()) {
        lv_obj_t *empty = lv_label_create(list);
        lv_label_set_text(empty, result == ActivityClaimStorageResult::OK
            ? "Todavía no hay cobros para esta actividad."
            : "No se pudo leer el historial de cobros; la edición permanece bloqueada.");
        lv_obj_set_width(empty, 700); lv_label_set_long_mode(empty, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(empty, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(result == ActivityClaimStorageResult::OK
            ? theme_palette().secondary_text : DANGER), 0); lv_obj_center(empty);
    }
    std::sort(claims.begin(), claims.end(), [](const ActivityClaim &a, const ActivityClaim &b) {
        return a.claimed_at != b.claimed_at ? a.claimed_at > b.claimed_at : a.id > b.id;
    });
    for (size_t i = 0; i < claims.size(); ++i) {
        const ActivityClaim &claim = claims[i];
        const Student *student = getStudentById(claim.student_id);
        lv_obj_t *row = lv_obj_create(list); lv_obj_remove_style_all(row);
        lv_obj_set_size(row, 720, 58); lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(i * 62));
        apply_student_surface_style(row, 10); lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        char line_text[192];
        snprintf(line_text, sizeof(line_text), "%s · +%lu %s · %s · Movimiento ID %llu",
                 student_short_name(student), static_cast<unsigned long>(claim.reward_amount), CURRENCY_NAME,
                 activity_claim_status_text(claim.status), static_cast<unsigned long long>(claim.movement_id));
        lv_obj_t *line = lv_label_create(row); lv_label_set_text(line, line_text);
        lv_obj_set_width(line, 696); lv_label_set_long_mode(line, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(line, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(line, lv_color_hex(theme_palette().primary_text), 0);
        lv_obj_align(line, LV_ALIGN_TOP_LEFT, 10, 4);
        time_t timestamp = static_cast<time_t>(claim.claimed_at); struct tm local = {}; char date_text[32];
        if (localtime_r(&timestamp, &local)) strftime(date_text, sizeof(date_text), "%d/%m/%Y %H:%M", &local);
        else snprintf(date_text, sizeof(date_text), "Hora no disponible");
        line = lv_label_create(row); lv_label_set_text(line, date_text);
        lv_obj_set_style_text_font(line, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(line, lv_color_hex(theme_palette().secondary_text), 0);
        lv_obj_align(line, LV_ALIGN_BOTTOM_LEFT, 10, -2);
    }
    create_action_back_button(screen, master_back_event);
}

void create_config_screen(lv_obj_t *screen)
{
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    create_student_topbar(screen, "Configuración", false, false);

    lv_obj_t *panel = make_content_panel(screen, 24, 108, 752, 300, 0xE8F7FF);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *left = lv_obj_create(panel); lv_obj_remove_style_all(left); lv_obj_set_size(left, 352, 280); lv_obj_set_pos(left, 12, 10);
    apply_student_surface_style(left, 14); lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *section = lv_label_create(left); lv_label_set_text(section, "APARIENCIA"); lv_obj_set_style_text_font(section, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(section, lv_color_hex(PURPLE), 0); lv_obj_align(section, LV_ALIGN_TOP_LEFT, 14, 8);
    lv_obj_t *hint = lv_label_create(left); lv_label_set_text(hint, "Tema de pantalla"); lv_obj_set_style_text_font(hint, &lv_font_montserrat_14, 0); lv_obj_set_style_text_color(hint, lv_color_hex(INK), 0); lv_obj_align(hint, LV_ALIGN_TOP_LEFT, 14, 30);
    create_theme_option(left, 14, 52, "CLARO", AppTheme::LIGHT);
    create_theme_option(left, 176, 52, "OSCURO", AppTheme::DARK);
    lv_obj_t *theme_state = lv_label_create(left);
    lv_label_set_text(theme_state, current_theme == AppTheme::LIGHT ? "Seleccionado: Claro" : "Seleccionado: Oscuro");
    lv_obj_set_style_text_font(theme_state, &lv_font_montserrat_14, 0); lv_obj_set_style_text_color(theme_state, lv_color_hex(BLUE), 0); lv_obj_align(theme_state, LV_ALIGN_TOP_LEFT, 14, 96);

    create_config_toggle(left, 120, "MONITOR DE RENDIMIENTO", "FPS, RAM y PSRAM", performance_monitor_enabled, config_performance_event);
    create_config_toggle(left, 202, "EFECTOS VISUALES", "Part\xC3\xAD" "culas y animaciones suaves",
                         visual_effects_enabled, config_effects_event, &banco_escolar_font_16);

    lv_obj_t *network = lv_obj_create(panel); lv_obj_remove_style_all(network); lv_obj_set_size(network, 350, 280); lv_obj_set_pos(network, 378, 10); apply_student_surface_style(network, 14); lv_obj_clear_flag(network, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *network_title = lv_label_create(network); lv_label_set_text(network_title, "RED"); lv_obj_set_style_text_font(network_title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(network_title, lv_color_hex(BLUE), 0); lv_obj_set_style_text_opa(network_title, LV_OPA_COVER, 0); lv_obj_align(network_title, LV_ALIGN_TOP_LEFT, 16, 10);
    const char *network_keys[] = {"Estado", "Red", "IP", "Se\xC3\xB1" "al"};
    lv_obj_t **network_values[] = {&wifi_config_state_label, &wifi_config_ssid_label, &wifi_config_ip_label, &wifi_config_rssi_label};
    for (int i = 0; i < 4; ++i) {
        const lv_coord_t y = 42 + i * 32;
        lv_obj_t *key = lv_label_create(network); lv_label_set_text(key, network_keys[i]); lv_obj_set_style_text_font(key, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(key, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_set_style_text_opa(key, LV_OPA_COVER, 0); lv_obj_set_size(key, 76, 28); lv_obj_set_pos(key, 16, y);
        *network_values[i] = lv_label_create(network); lv_label_set_text(*network_values[i], "--"); lv_obj_set_style_text_font(*network_values[i], &banco_escolar_font_16, 0); lv_obj_set_style_text_color(*network_values[i], lv_color_hex(theme_palette().primary_text), 0); lv_obj_set_style_text_opa(*network_values[i], LV_OPA_COVER, 0); lv_obj_set_size(*network_values[i], 238, 28); lv_label_set_long_mode(*network_values[i], LV_LABEL_LONG_DOT); lv_obj_set_pos(*network_values[i], 100, y);
    }
    create_wifi_action_button(network, 14, 172, 320, 44, "CONFIGURAR WI-FI", config_wifi_event,
                              0xDDF3FF, BLUE, ButtonVariant::PRIMARY);
    create_wifi_action_button(network, 14, 222, 320, 44, "ALMACENAMIENTO LOCAL", config_storage_event);

    create_back_button(screen);
    if (teacher_session) {
        create_wifi_action_button(screen, 312, 416, 228, 48, "VINCULAR MI TARJETA", teacher_link_card_event,
                                  0xDDF3FF, BLUE, ButtonVariant::SECONDARY);
        create_wifi_action_button(screen, 552, 416, 224, 48, "CAMBIAR CLAVE", teacher_change_code_event,
                                  0xFFF6E1, ORANGE, ButtonVariant::SECONDARY);
    }
    update_wifi_ui();
}

void format_storage_size(uint64_t bytes, char *buffer, size_t buffer_size)
{
    const StorageSizeFormat formatted = storage_size_format(bytes);
    if (formatted.unit == StorageSizeUnit::BYTES) {
        snprintf(buffer, buffer_size, "%llu B", static_cast<unsigned long long>(formatted.value));
        return;
    }

    const char *unit = storage_size_unit_label(formatted.unit);
    snprintf(buffer, buffer_size, "%llu.%llu %s",
             static_cast<unsigned long long>(formatted.value / 10ULL),
             static_cast<unsigned long long>(formatted.value % 10ULL), unit);
}

uint8_t storage_usage_percent(uint64_t total, uint64_t used)
{
    if (total == 0) return 0;
    const uint64_t safe_used = used > total ? total : used;
    return static_cast<uint8_t>((safe_used * 100) / total);
}

void storage_back_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    register_student_activity();
    storage_status_message = nullptr;
    mostrar_pantalla(PANTALLA_CONFIGURACION);
}

void config_storage_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    register_student_activity();
    storage_status_message = nullptr;
    mostrar_pantalla(PANTALLA_STORAGE_LOCAL);
}

void storage_delete_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !storage_manager.isReady()) return;
    register_student_activity();
    mostrar_pantalla(PANTALLA_STORAGE_CONFIRMAR);
}

void storage_confirm_continue_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    register_student_activity();
    mostrar_pantalla(PANTALLA_STORAGE_CONFIRMAR_FINAL);
}

void storage_confirm_cancel_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    register_student_activity();
    mostrar_pantalla(PANTALLA_STORAGE_LOCAL);
}

void storage_delete_final_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (ota_maintenance_active.load()) return;
    register_student_activity();
    const StorageResult result = storage_manager.clearLocalData();
    storage_status_success = result == StorageResult::STORAGE_OK;
    storage_status_message = storage_status_success ? "Datos locales eliminados" :
                                                      "No se pudieron eliminar los datos";
    if (!storage_status_success) {
        Serial.printf("[Storage] Error en borrado confirmado: resultado %u\n",
                      static_cast<unsigned>(result));
    }
    mostrar_pantalla(PANTALLA_STORAGE_LOCAL);
}

lv_obj_t *create_storage_action_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                       lv_coord_t width, lv_coord_t height,
                                       const char *text, lv_event_cb_t callback,
                                       uint32_t background, uint32_t accent,
                                       bool enabled = true,
                                       ButtonVariant variant = ButtonVariant::SECONDARY)
{
    lv_obj_t *button = create_wifi_action_button(parent, x, y, width, height, text,
                                                  callback, background, accent, variant);
    if (!enabled) {
        lv_obj_clear_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_state(button, LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(button, lv_color_hex(0xD4DDE5), 0);
        lv_obj_set_style_border_color(button, lv_color_hex(0xAAB8C5), 0);
    }
    return button;
}

void create_storage_metric_block(lv_obj_t *screen, lv_coord_t y, const char *title,
                                 const char *state_text, uint32_t state_color,
                                 bool metrics_available, uint64_t total, uint64_t used,
                                 uint64_t free, const char *const captions[3], uint32_t accent)
{
    lv_obj_t *card = make_content_panel(screen, 24, y, 752, 124, 0xE8F7FF);
    lv_obj_t *heading = lv_label_create(card);
    lv_label_set_text(heading, title);
    lv_obj_set_style_text_font(heading, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(heading, lv_color_hex(accent), 0);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 14, 7);

    lv_obj_t *state = lv_label_create(card);
    lv_label_set_text(state, state_text);
    lv_obj_set_style_text_font(state, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(state, lv_color_hex(state_color), 0);
    lv_obj_set_width(state, 330);
    lv_label_set_long_mode(state, LV_LABEL_LONG_DOT);
    lv_obj_align(state, LV_ALIGN_TOP_RIGHT, -14, 8);

    const lv_coord_t columns[] = {16, 260, 504};
    const uint64_t values[] = {total, used, free};
    for (size_t i = 0; i < 3; ++i) {
        lv_obj_t *caption = lv_label_create(card);
        lv_label_set_text(caption, captions[i]);
        lv_obj_set_style_text_font(caption, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(caption, lv_color_hex(MUTED), 0);
        lv_obj_align(caption, LV_ALIGN_TOP_LEFT, columns[i], 34);

        char size_text[24];
        if (metrics_available) format_storage_size(values[i], size_text, sizeof(size_text));
        else snprintf(size_text, sizeof(size_text), "No disponible");
        lv_obj_t *value = lv_label_create(card);
        lv_label_set_text(value, size_text);
        lv_obj_set_style_text_font(value, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(value, lv_color_hex(theme_palette().primary_text), 0);
        lv_obj_set_width(value, 220);
        lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
        lv_obj_align(value, LV_ALIGN_TOP_LEFT, columns[i], 53);
    }

    const uint8_t percent = metrics_available ? storage_usage_percent(total, used) : 0;
    char percent_text[32];
    if (metrics_available) snprintf(percent_text, sizeof(percent_text), "%u%%", static_cast<unsigned>(percent));
    else snprintf(percent_text, sizeof(percent_text), "No disponible");
    lv_obj_t *percent_label = lv_label_create(card);
    lv_label_set_text(percent_label, percent_text);
    lv_obj_set_style_text_font(percent_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(percent_label, lv_color_hex(accent), 0);
    lv_obj_set_width(percent_label, 112);
    lv_obj_align(percent_label, LV_ALIGN_TOP_RIGHT, -14, 88);

    lv_obj_t *bar = lv_bar_create(card);
    lv_obj_set_size(bar, 580, 18);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, percent, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0xC5DCEB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(accent), LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, 9, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, 9, LV_PART_INDICATOR);
    lv_obj_align(bar, LV_ALIGN_TOP_LEFT, 16, 91);
    if (!metrics_available || total == 0) lv_obj_add_state(bar, LV_STATE_DISABLED);
}

const char *sd_state_label(SdState state)
{
    switch (state) {
        case SdState::SD_NOT_PRESENT: return "Estado: No detectada";
        case SdState::SD_MOUNTING: return "Estado: Preparando";
        case SdState::SD_READY: return "Estado: Disponible";
        case SdState::SD_UNMOUNTED: return "Estado: Desmontada";
        case SdState::SD_ERROR: return "Estado: Error de montaje/lectura";
    }
    return "Estado: No disponible";
}

uint32_t sd_state_color(SdState state)
{
    if (state == SdState::SD_READY) return GREEN;
    if (state == SdState::SD_ERROR) return ORANGE;
    return MUTED;
}

void create_storage_screen(lv_obj_t *screen)
{
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    create_wifi_page_header(screen, "ALMACENAMIENTO LOCAL");

    const bool internal_ready = storage_manager.isReady();
    const char *internal_captions[] = {"TOTAL", "USADO", "LIBRE"};
    create_storage_metric_block(screen, 94, "MEMORIA INTERNA",
        internal_ready ? "Estado: Disponible" : "Estado: No disponible",
        internal_ready ? GREEN : ORANGE,
        internal_ready,
        internal_ready ? storage_manager.getTotalBytes() : 0,
        internal_ready ? storage_manager.getUsedBytes() : 0,
        internal_ready ? storage_manager.getFreeBytes() : 0,
        internal_captions, BLUE);

    const SdState sd_state = sd_manager.state();
    const bool sd_ready = sd_manager.isReady();
    char sd_status[96];
    if (sd_state == SdState::SD_ERROR || sd_state == SdState::SD_NOT_PRESENT) {
        snprintf(sd_status, sizeof(sd_status), "%s: %s", sd_state_label(sd_state), sd_manager.errorName());
    } else {
        snprintf(sd_status, sizeof(sd_status), "%s", sd_state_label(sd_state));
    }
    const bool sd_stats_available = sd_ready && sd_manager.filesystemStatsAvailable();
    const char *sd_captions[] = {"FS TOTAL", "FS USADO", "FS LIBRE"};
    create_storage_metric_block(screen, 226, "TARJETA MICROSD",
        sd_status, sd_state_color(sd_state), sd_stats_available,
        sd_manager.totalBytes(), sd_manager.usedBytes(), sd_manager.freeBytes(),
        sd_captions, PURPLE);

    const uint64_t capacity_bytes = sd_manager.cardCapacityBytes();
    char sd_capacity[32] = "No disponible";
    if (capacity_bytes > 0) format_storage_size(capacity_bytes, sd_capacity, sizeof(sd_capacity));
    char root_entries[32] = "No disponible";
    if (sd_ready) snprintf(root_entries, sizeof(root_entries), "%u",
                           static_cast<unsigned>(sd_manager.rootEntryCount()));
    char sd_details[128];
    snprintf(sd_details, sizeof(sd_details), "Tarjeta: %s | Capacidad tarjeta: %s | Elementos en raíz: %s",
             sd_manager.cardTypeName(), sd_capacity, root_entries);
    lv_obj_t *sd_details_label = lv_label_create(screen);
    lv_label_set_text(sd_details_label, sd_details);
    lv_obj_set_style_text_font(sd_details_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(sd_details_label, lv_color_hex(MUTED), 0);
    lv_obj_set_width(sd_details_label, 752);
    lv_label_set_long_mode(sd_details_label, LV_LABEL_LONG_DOT);
    lv_obj_align(sd_details_label, LV_ALIGN_TOP_LEFT, 24, 355);

    lv_obj_t *description = lv_label_create(screen);
    lv_label_set_text(description, storage_status_message != nullptr ? storage_status_message :
        (internal_ready ? (sd_ready ? "MicroSD montada (lectura y escritura sin validar en hardware); LittleFS conserva las cuentas." : "MicroSD no disponible; LittleFS conserva los datos locales.") :
                          "Almacenamiento interno no disponible"));
    lv_obj_set_style_text_font(description, &lv_font_montserrat_14, 0);
    const uint32_t description_color = storage_status_message != nullptr ?
        (storage_status_success ? GREEN : ORANGE) : (internal_ready ? MUTED : ORANGE);
    lv_obj_set_style_text_color(description, lv_color_hex(description_color), 0);
    lv_obj_set_width(description, 752);
    lv_label_set_long_mode(description, LV_LABEL_LONG_DOT);
    lv_obj_align(description, LV_ALIGN_TOP_LEFT, 24, 377);

    create_storage_action_button(screen, 620, 416, 156, 48, "ELIMINAR DATOS",
                                 storage_delete_event, 0xFBEAF2, DANGER, internal_ready,
                                 ButtonVariant::DANGER);
    create_action_back_button(screen, storage_back_event);
}

void create_storage_confirmation_screen(lv_obj_t *screen, bool final_step)
{
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    create_wifi_page_header(screen, final_step ? "CONFIRMACIÓN FINAL" : "ELIMINAR DATOS");

    lv_obj_t *card = make_content_panel(screen, 74, 112, 652, 226, 0xFBEAF2);
    lv_obj_t *message = lv_label_create(card);
    lv_label_set_text(message, final_step ?
        "Esta acción no se puede deshacer.\n¿Seguro que deseas eliminar los datos locales?" :
        "¿Eliminar los datos locales?\nSe borrarán los registros guardados en el almacenamiento interno.");
    lv_obj_set_style_text_font(message, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(message, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_width(message, 580);
    lv_label_set_long_mode(message, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(message, LV_ALIGN_CENTER, 0, 0);

    if (final_step) {
        create_storage_action_button(screen, 204, 370, 180, 50, "CANCELAR",
                                     storage_confirm_cancel_event, 0xE8F7FF, BLUE);
        create_storage_action_button(screen, 416, 370, 180, 50, "ELIMINAR",
                                     storage_delete_final_event, 0xFBEAF2, DANGER, true,
                                     ButtonVariant::DANGER);
    } else {
        create_storage_action_button(screen, 204, 370, 180, 50, "CANCELAR",
                                     storage_confirm_cancel_event, 0xE8F7FF, BLUE);
        create_storage_action_button(screen, 416, 370, 180, 50, "CONTINUAR",
                                     storage_confirm_continue_event, 0xFFF4D8, ORANGE, true,
                                     ButtonVariant::PRIMARY);
    }
}

void create_wifi_page_header(lv_obj_t *screen, const char *title)
{
    lv_obj_t *header = lv_obj_create(screen);
    lv_obj_remove_style_all(header);
    lv_obj_set_size(header, SCREEN_WIDTH, 64);
    apply_arcade_header_style(header);
    lv_obj_t *logo_capsule = lv_obj_create(header);
    lv_obj_remove_style_all(logo_capsule);
    lv_obj_set_size(logo_capsule, 60, 54);
    lv_obj_align(logo_capsule, LV_ALIGN_LEFT_MID, APP_SPACE_24, 0);
    set_panel_style(logo_capsule, lv_color_hex(0xFFFFFF), 12);
    lv_obj_set_style_border_width(logo_capsule, 1, 0);
    lv_obj_set_style_border_color(logo_capsule, lv_color_hex(0xDCE9F4), 0);
    lv_obj_t *logo = lv_img_create(logo_capsule);
    lv_img_set_src(logo, &logo_banco_escolar);
    lv_obj_center(logo);
    lv_obj_t *label = lv_label_create(header);
    lv_label_set_text(label, title);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(HEADER_TEXT), 0);
    lv_obj_set_width(label, 660);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, APP_SPACE_24 + 60 + APP_SPACE_16, 0);
}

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

void create_wifi_network_screen(lv_obj_t *screen)
{
    create_wifi_page_header(screen, "REDES WI-FI");
    create_wifi_action_button(screen, 24, 72, 160, 46, "ESCANEAR", wifi_scan_event);
    create_wifi_action_button(screen, 198, 72, 180, 46, "OTRA RED", wifi_other_network_event,
                              0xFFF4D8, ORANGE);
    if (wifi_manager.hasSavedCredentials()) {
        create_wifi_action_button(screen, 582, 72, 194, 46, "OLVIDAR RED", wifi_forget_event,
                                  0xFBEAF2, PINK);
    }

    wifi_scan_status_label = lv_label_create(screen);
    lv_label_set_text(wifi_scan_status_label, "Toca ESCANEAR para buscar redes.");
    lv_obj_set_style_text_font(wifi_scan_status_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(wifi_scan_status_label, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_set_width(wifi_scan_status_label, 752);
    lv_obj_align(wifi_scan_status_label, LV_ALIGN_TOP_LEFT, 24, 126);

    wifi_scan_list = lv_obj_create(screen);
    lv_obj_remove_style_all(wifi_scan_list);
    lv_obj_set_size(wifi_scan_list, 764, 248);
    lv_obj_set_pos(wifi_scan_list, 18, 154);
    set_panel_style(wifi_scan_list, lv_color_hex(theme_palette().surface), 14);
    lv_obj_set_style_border_width(wifi_scan_list, 1, 0);
    lv_obj_set_style_border_color(wifi_scan_list, lv_color_hex(theme_palette().border), 0);
    lv_obj_set_style_pad_all(wifi_scan_list, 8, 0);
    lv_obj_add_flag(wifi_scan_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(wifi_scan_list, LV_SCROLLBAR_MODE_AUTO);

    create_action_back_button(screen, wifi_password_cancel_event);
    wifi_rendered_scan_revision = UINT32_MAX;
    if (wifi_manager.hasScanCompleted()) update_wifi_setup_ui();
}

void wifi_textarea_focus_event(lv_event_t *event)
{
    if (lv_keyboard_get_textarea(wifi_keyboard) != lv_event_get_target(event)) {
        lv_keyboard_set_textarea(wifi_keyboard, lv_event_get_target(event));
    }
}

void create_wifi_password_screen(lv_obj_t *screen)
{
    // Fixed 800x480 layout: prevent the parent screen from scrolling on focus.
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(screen, LV_SCROLLBAR_MODE_OFF);
    create_wifi_page_header(screen, "CONECTAR A WI-FI");
    lv_obj_t *ssid_label = lv_label_create(screen);
    lv_obj_set_style_text_font(ssid_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(ssid_label, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_t *ssid_value = lv_label_create(screen);
    lv_obj_set_style_text_font(ssid_value, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(ssid_value, lv_color_hex(theme_palette().primary_text), 0);

    if (wifi_manual_network) {
        lv_label_set_text(ssid_label, "Red:");
        lv_obj_set_pos(ssid_label, 20, 68);
        lv_obj_set_size(ssid_label, 48, 24);
        wifi_manual_ssid_textarea = lv_textarea_create(screen);
        lv_obj_set_size(wifi_manual_ssid_textarea, 696, 36);
        lv_obj_set_pos(wifi_manual_ssid_textarea, 80, 60);
        lv_textarea_set_one_line(wifi_manual_ssid_textarea, true);
        lv_textarea_set_max_length(wifi_manual_ssid_textarea, 32);
        lv_textarea_set_placeholder_text(wifi_manual_ssid_textarea, "Nombre de red");
        lv_obj_set_style_text_font(wifi_manual_ssid_textarea, &banco_escolar_font_16, 0);
        lv_obj_add_event_cb(wifi_manual_ssid_textarea, wifi_textarea_focus_event, LV_EVENT_FOCUSED, nullptr);
        lv_obj_add_event_cb(wifi_manual_ssid_textarea, wifi_textarea_focus_event, LV_EVENT_CLICKED, nullptr);
    } else {
        lv_label_set_text(ssid_label, "Red:");
        lv_obj_set_pos(ssid_label, 20, 66);
        lv_obj_set_size(ssid_label, 48, 24);
        lv_label_set_text(ssid_value, wifi_selected_ssid.c_str());
        lv_obj_set_size(ssid_value, 696, 28);
        lv_label_set_long_mode(ssid_value, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(ssid_value, 80, 64);
    }

    lv_obj_t *password_label = lv_label_create(screen);
    lv_label_set_text(password_label, "Contraseña:");
    lv_obj_set_style_text_font(password_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(password_label, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_set_pos(password_label, 20, 106);
    lv_obj_set_size(password_label, 100, 24);
    wifi_password_textarea = lv_textarea_create(screen);
    lv_obj_set_size(wifi_password_textarea, 648, 38);
    lv_obj_set_pos(wifi_password_textarea, 128, 98);
    lv_textarea_set_one_line(wifi_password_textarea, true);
    lv_textarea_set_max_length(wifi_password_textarea, 63);
    lv_textarea_set_password_mode(wifi_password_textarea, true);
    lv_textarea_set_password_bullet(wifi_password_textarea, "*");
    lv_textarea_set_placeholder_text(wifi_password_textarea, "Contraseña de la red");
    lv_obj_set_style_text_font(wifi_password_textarea, &banco_escolar_font_16, 0);
    lv_obj_add_event_cb(wifi_password_textarea, wifi_textarea_focus_event, LV_EVENT_FOCUSED, nullptr);
    lv_obj_add_event_cb(wifi_password_textarea, wifi_textarea_focus_event, LV_EVENT_CLICKED, nullptr);

    create_wifi_action_button(screen, 24, 144, 150, 44, "CANCELAR", wifi_password_cancel_event,
                              0xFBEAF2, PINK);
    create_wifi_action_button(screen, 626, 144, 150, 44, "CONECTAR", wifi_connect_event,
                              0xE4F7EC, GREEN);
    wifi_connect_status_label = lv_label_create(screen);
    lv_label_set_text(wifi_connect_status_label, "");
    lv_obj_set_style_text_font(wifi_connect_status_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(wifi_connect_status_label, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_set_size(wifi_connect_status_label, 420, 28);
    lv_obj_set_pos(wifi_connect_status_label, 190, 152);

    wifi_keyboard = lv_keyboard_create(screen);
    lv_obj_set_size(wifi_keyboard, 772, 276);
    // lv_keyboard's constructor applies BOTTOM_MID alignment; reset it so
    // subsequent LVGL layout passes preserve the explicit fixed coordinates.
    lv_obj_set_align(wifi_keyboard, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(wifi_keyboard, 14, 194);
    lv_obj_set_style_text_font(wifi_keyboard, &banco_escolar_font_16, 0);
    lv_obj_set_style_bg_color(wifi_keyboard, lv_color_hex(theme_palette().surface), 0);
    // LVGL's stock labels use private-use symbols (PUA), absent from the
    // project's ASCII/Latin font. Use clear ASCII labels with matching actions.
    lv_obj_remove_event_cb(wifi_keyboard, lv_keyboard_def_event_cb);
    lv_obj_add_event_cb(wifi_keyboard, wifi_keyboard_ascii_event, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_keyboard_set_map(wifi_keyboard, LV_KEYBOARD_MODE_TEXT_LOWER,
                        wifi_kb_map_lower, wifi_kb_ctrl_lower);
    lv_keyboard_set_map(wifi_keyboard, LV_KEYBOARD_MODE_TEXT_UPPER,
                        wifi_kb_map_upper, wifi_kb_ctrl_upper);
    lv_keyboard_set_map(wifi_keyboard, LV_KEYBOARD_MODE_SPECIAL,
                        wifi_kb_map_special, wifi_kb_ctrl_special);
    lv_keyboard_set_mode(wifi_keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_popovers(wifi_keyboard, true);
    lv_obj_t *initial_textarea = wifi_manual_network ? wifi_manual_ssid_textarea : wifi_password_textarea;
    lv_keyboard_set_textarea(wifi_keyboard, initial_textarea);
    lv_obj_add_state(initial_textarea, LV_STATE_FOCUSED);
}

void create_wifi_progress_screen(lv_obj_t *screen)
{
    create_wifi_page_header(screen, "CONECTANDO A WI-FI");
    WiFiSnapshot snapshot = wifi_manager.snapshot();
    lv_obj_t *ssid = lv_label_create(screen);
    lv_label_set_text_fmt(ssid, "Red: %s", snapshot.ssid);
    lv_obj_set_style_text_font(ssid, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(ssid, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_align(ssid, LV_ALIGN_TOP_LEFT, 32, 102);
    wifi_connect_status_label = lv_label_create(screen);
    lv_label_set_text(wifi_connect_status_label, "Conectando...");
    lv_obj_set_style_text_font(wifi_connect_status_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(wifi_connect_status_label, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_align(wifi_connect_status_label, LV_ALIGN_TOP_LEFT, 32, 156);
    create_wifi_action_button(screen, 24, 420, 170, 44, "CANCELAR", wifi_progress_cancel_event,
                              0xFBEAF2, PINK);
}

void create_wifi_result_screen(lv_obj_t *screen)
{
    const WiFiManualResult result = wifi_manager.manualConnectionResult();
    const WiFiSnapshot snapshot = wifi_manager.snapshot();
    const bool connected = result == WiFiManualResult::SUCCEEDED || result == WiFiManualResult::SAVE_FAILED;
    create_wifi_page_header(screen, connected ? "CONEXION WI-FI" : "NO SE PUDO CONECTAR");

    lv_obj_t *message = lv_label_create(screen);
    lv_label_set_text(message, connected ?
        (result == WiFiManualResult::SUCCEEDED ? "CONEXION EXITOSA" : "Conectada, no se pudo guardar (lista llena o error NVS).") :
        (snapshot.failure == WiFiFailure::WRONG_PASSWORD ? "Contraseña incorrecta. Corrígela e inténtalo de nuevo." :
         snapshot.failure == WiFiFailure::NO_SIGNAL ? "No se encontró la red o la señal es muy débil." :
         "Revisa la contraseña o la señal de la red."));
    lv_obj_set_style_text_font(message, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(message, lv_color_hex(connected ? GREEN : ORANGE), 0);
    lv_obj_align(message, LV_ALIGN_TOP_MID, 0, 94);

    if (connected) {
        lv_obj_t *details = lv_label_create(screen);
        lv_label_set_text_fmt(details, "Red: %s\nIP: %s\nSeñal: %ld dBm",
                              snapshot.ssid, snapshot.ip, static_cast<long>(snapshot.rssi));
        lv_obj_set_style_text_font(details, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(details, lv_color_hex(theme_palette().primary_text), 0);
        lv_obj_set_style_text_line_space(details, 14, 0);
        lv_obj_align(details, LV_ALIGN_TOP_LEFT, 180, 150);
        create_wifi_action_button(screen, 626, 420, 150, 44, "ACEPTAR", wifi_result_accept_event,
                                  0xE4F7EC, GREEN);
    } else {
        create_wifi_action_button(screen, 24, 350, 220, 44, "CORREGIR CONTRASEÑA", wifi_correct_password_event,
                                  0xFFF1D8, ORANGE);
        create_wifi_action_button(screen, 24, 420, 220, 44, "REINTENTAR", wifi_retry_event,
                                  0xE4F7EC, GREEN);
        create_wifi_action_button(screen, 290, 420, 220, 44, "CAMBIAR RED", wifi_change_network_event,
                                  0xDDF3FF, BLUE);
        create_wifi_action_button(screen, 556, 420, 220, 44, "CANCELAR", wifi_result_cancel_event,
                                  0xFBEAF2, PINK);
    }
}

void create_wifi_forget_screen(lv_obj_t *screen)
{
    create_wifi_page_header(screen, "OLVIDAR RED");
    const auto networks = wifi_manager.savedNetworks();
    for (size_t i = 0; i < networks.size(); ++i) {
        char label[48]; snprintf(label, sizeof(label), "OLVIDAR: %s", networks[i].c_str());
        create_wifi_action_button(screen, 24, 76 + static_cast<lv_coord_t>(i * 44), 560, 38, label,
                                  wifi_forget_select_event, 0xFBEAF2, PINK, ButtonVariant::SECONDARY,
                                  reinterpret_cast<void *>(static_cast<uintptr_t>(i)));
    }
    wifi_forget_status_label = lv_label_create(screen);
    lv_label_set_text(wifi_forget_status_label, wifi_forget_ssid.length() ? wifi_forget_ssid.c_str() : "Selecciona una red para olvidar.");
    lv_obj_set_style_text_font(wifi_forget_status_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(wifi_forget_status_label, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_align(wifi_forget_status_label, LV_ALIGN_TOP_MID, 0, 160);
    create_wifi_action_button(screen, 600, 76, 176, 44, "BORRAR TODAS", wifi_forget_all_event, 0xFBEAF2, PINK);
    create_wifi_action_button(screen, 210, 420, 170, 48, "CANCELAR", wifi_password_cancel_event,
                              0xE8F0FF, BLUE);
    create_wifi_action_button(screen, 420, 420, 170, 48, "OLVIDAR", wifi_forget_confirm_event,
                              0xFBEAF2, PINK);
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

void set_content_title(lv_obj_t *parent, const char *title)
{
    lv_obj_t *label = lv_label_create(parent); lv_label_set_text(label, title);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(BLUE), 0);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 24, 18);
}

void create_arcade_account_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Mi cuenta", false, false);
    lv_obj_t *balance = make_content_panel(screen, 24, 112, 300, 278, 0xFFF4D8);
    apply_student_surface_style(balance, 16);
    lv_obj_t *heading = lv_label_create(balance); lv_label_set_text(heading, "Saldo actual"); lv_obj_set_style_text_font(heading, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(heading, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 24, 20);
    lv_obj_t *coin = make_shape(balance, 48, 48, YELLOW); lv_obj_align(coin, LV_ALIGN_TOP_LEFT, 24, 72);
    lv_obj_t *coin_label = lv_label_create(coin); lv_label_set_text(coin_label, "A"); lv_obj_set_style_text_font(coin_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(coin_label, lv_color_hex(INK), 0); lv_obj_center(coin_label);
    StudentAccount persistent_account = {};
    const bool account_valid = selected_student && storage_manager.getStudentAccount(selected_student->student_id, persistent_account) == StorageResult::STORAGE_OK;
    lv_obj_t *amount = lv_label_create(balance); char amount_text[32]; if (account_valid) snprintf(amount_text, sizeof(amount_text), "%lld", static_cast<long long>(persistent_account.balance)); else snprintf(amount_text, sizeof(amount_text), "--");
    lv_label_set_text(amount, amount_text); lv_obj_set_style_text_font(amount, &lv_font_montserrat_30, 0); lv_obj_set_style_text_color(amount, lv_color_hex(theme_palette().primary_text), 0); lv_obj_align(amount, LV_ALIGN_TOP_LEFT, 88, 70);
    lv_obj_t *unit = lv_label_create(balance); lv_label_set_text(unit, CURRENCY_NAME); lv_obj_set_style_text_font(unit, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(unit, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_align(unit, LV_ALIGN_TOP_LEFT, 88, 112);
    lv_obj_t *demo = lv_label_create(balance); lv_label_set_text(demo, account_valid ? "Cuenta persistente" : "Saldo no disponible"); lv_obj_set_style_text_font(demo, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(demo, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_align(demo, LV_ALIGN_BOTTOM_LEFT, 24, -20);

    lv_obj_t *movements = make_content_panel(screen, 340, 112, 436, 278, 0xE8F7FF);
    apply_student_surface_style(movements, 16);
    lv_obj_t *movement_title = lv_label_create(movements); lv_label_set_text(movement_title, "Historial real"); lv_obj_set_style_text_font(movement_title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(movement_title, lv_color_hex(theme_palette().primary_text), 0); lv_obj_align(movement_title, LV_ALIGN_TOP_LEFT, 20, 20);
    char movement_count_text[56];
    if (storage_manager.isReady()) {
        const size_t movement_count = storage_manager.getMovementCount();
        snprintf(movement_count_text, sizeof(movement_count_text), "%u movimiento%s guardado%s",
                 static_cast<unsigned>(movement_count), movement_count == 1 ? "" : "s",
                 movement_count == 1 ? "" : "s");
    } else {
        snprintf(movement_count_text, sizeof(movement_count_text), "Conteo no disponible");
    }
    lv_obj_t *movement_count_label = lv_label_create(movements);
    lv_label_set_text(movement_count_label, movement_count_text);
    lv_obj_set_style_text_font(movement_count_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(movement_count_label, lv_color_hex(BLUE), 0);
    lv_obj_align(movement_count_label, LV_ALIGN_TOP_LEFT, 20, 54);
    lv_obj_t *movement_note = lv_label_create(movements); lv_label_set_text(movement_note, "Movimientos guardados en este dispositivo"); lv_obj_set_style_text_font(movement_note, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(movement_note, lv_color_hex(theme_palette().secondary_text), 0); lv_obj_align(movement_note, LV_ALIGN_TOP_LEFT, 20, 82);
    create_student_menu_button_sized(movements, 16, 148, 404, 78, 0xFFFFFF, BLUE,
                                     "Ver movimientos", "Consulta el historial guardado", PANTALLA_HISTORIAL);
    create_back_button(screen);
}

void create_account_screen(lv_obj_t *screen)
{
    create_arcade_account_screen(screen);
    return;
    create_student_topbar(screen, "Mi cuenta", false, false);
    lv_obj_t *balance = make_content_panel(screen, 40, 120, 300, 228, 0xFFF4D8);
    set_content_title(balance, "Saldo actual");
    lv_obj_t *amount = lv_label_create(balance); char amount_text[20];
    snprintf(amount_text, sizeof(amount_text), "%ld", static_cast<long>(getStudentBalance()));
    lv_label_set_text(amount, amount_text); lv_obj_set_style_text_font(amount, &lv_font_montserrat_30, 0);
    lv_obj_set_style_text_color(amount, lv_color_hex(INK), 0); lv_obj_align(amount, LV_ALIGN_CENTER, 0, 4);
    lv_obj_t *unit = lv_label_create(balance); lv_label_set_text(unit, CURRENCY_NAME);
    lv_obj_set_style_text_font(unit, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(unit, lv_color_hex(ORANGE), 0);
    lv_obj_align(unit, LV_ALIGN_BOTTOM_MID, 0, -54);
    lv_obj_t *demo = lv_label_create(balance); lv_label_set_text(demo, "Dato DEMO");
    lv_obj_set_style_text_color(demo, lv_color_hex(ORANGE), 0); lv_obj_align(demo, LV_ALIGN_BOTTOM_MID, 0, -18);

    lv_obj_t *movements = make_content_panel(screen, 360, 120, 400, 228, 0xE8F7FF);
    set_content_title(movements, "Movimientos de hoy");
    size_t movement_count = 0;
    const StudentMovement *student_movements = getStudentMovements(selected_student->student_id, &movement_count);
    for (size_t i = 0; i < movement_count; ++i) {
        lv_obj_t *row = lv_obj_create(movements); lv_obj_remove_style_all(row); lv_obj_set_size(row, 350, 38);
        lv_obj_align(row, LV_ALIGN_TOP_LEFT, 24, 58 + static_cast<lv_coord_t>(i * 46));
        const uint32_t row_color = student_movements[i].amount >= 0 ? GREEN : ORANGE;
        lv_obj_t *sign = lv_label_create(row); char amount_label[20];
        snprintf(amount_label, sizeof(amount_label), "%+ld", static_cast<long>(student_movements[i].amount));
        lv_label_set_text(sign, amount_label); lv_obj_set_style_text_font(sign, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(sign, lv_color_hex(row_color), 0); lv_obj_align(sign, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_t *reason = lv_label_create(row); lv_label_set_text(reason, student_movements[i].reason);
        lv_obj_set_style_text_font(reason, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(reason, lv_color_hex(INK), 0);
        lv_obj_set_width(reason, 260); lv_label_set_long_mode(reason, LV_LABEL_LONG_DOT); lv_obj_align(reason, LV_ALIGN_LEFT_MID, 54, 0);
    }
    lv_obj_t *note = lv_label_create(movements); lv_label_set_text(note, "Movimientos temporales de demostraci\xC3\xB3n");
    lv_obj_set_style_text_color(note, lv_color_hex(MUTED), 0); lv_obj_align(note, LV_ALIGN_BOTTOM_LEFT, 24, -14);
    create_back_button(screen);
}

void create_progress_card(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                          uint32_t color, uint32_t icon_color, const char *title,
                          const char *description, Pantalla target)
{
    lv_obj_t *card = make_content_panel(parent, x, y, 340, 132, color);
    lv_obj_t *icon = make_shape(card, 42, 42, icon_color); lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 20, 28);
    lv_obj_t *dot = make_shape(icon, 12, 12, 0xFFFFFF); lv_obj_align(dot, LV_ALIGN_CENTER, 0, 0);
    lv_obj_t *label = lv_label_create(card); lv_label_set_text(label, title); lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(INK), 0); lv_obj_align(label, LV_ALIGN_TOP_LEFT, 78, 22);
    label = lv_label_create(card); lv_label_set_text(label, description); lv_obj_set_style_text_color(label, lv_color_hex(MUTED), 0); lv_obj_align(label, LV_ALIGN_TOP_LEFT, 78, 68);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(card, demo_menu_event, LV_EVENT_ALL, reinterpret_cast<void *>(static_cast<uintptr_t>(target)));
}

void create_arcade_progress_module(lv_obj_t *parent, lv_coord_t x, uint32_t background,
                                   uint32_t accent, const char *title, const char *description,
                                   const char *value, const char *detail, Pantalla target)
{
    lv_obj_t *card = make_content_panel(parent, x, 122, 370, 254, background);
    create_arcade_marker(card, 24, 58, 86, accent);
    lv_obj_t *icon = make_shape(card, 42, 42, accent); lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 24, 20);
    lv_obj_t *dot = make_shape(icon, 12, 12, 0xFFFFFF); lv_obj_align(dot, LV_ALIGN_CENTER, 0, 0);
    lv_obj_t *label = lv_label_create(card); lv_label_set_text(label, title); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0); lv_obj_align(label, LV_ALIGN_TOP_LEFT, 82, 24);
    label = lv_label_create(card); lv_label_set_text(label, description); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(MUTED), 0); lv_obj_align(label, LV_ALIGN_TOP_LEFT, 82, 50);
    label = lv_label_create(card); lv_label_set_text(label, value); lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0); lv_obj_set_style_text_color(label, lv_color_hex(accent), 0); lv_obj_align(label, LV_ALIGN_TOP_LEFT, 24, 92);
    label = lv_label_create(card); lv_label_set_text(label, detail); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0); lv_obj_set_width(label, 320); lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP); lv_obj_align(label, LV_ALIGN_TOP_LEFT, 24, 136);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(card, demo_menu_event, LV_EVENT_ALL, reinterpret_cast<void *>(static_cast<uintptr_t>(target)));
}

void create_arcade_progress_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Mi progreso", false, false);
    size_t reading_count = 0; const ReadingRecord *reading = getReadingRecords(selected_student->student_id, &reading_count);
    size_t writing_count = 0; const WritingRecord *writing = getWritingRecords(selected_student->student_id, &writing_count);
    char fluency_value[32] = "Sin registros"; char fluency_detail[64] = "Consulta tus mediciones por fecha";
    if (reading != nullptr && reading_count > 0) { snprintf(fluency_value, sizeof(fluency_value), "%u PPM", reading[reading_count - 1].ppm); snprintf(fluency_detail, sizeof(fluency_detail), "Mejora tu velocidad de lectura"); }
    char dictation_value[32] = "Sin registros"; char dictation_detail[64] = "Consulta tus ejercicios de escritura";
    if (writing != nullptr && writing_count > 0) { const WritingRecord *last = &writing[writing_count - 1]; if (last->applied) snprintf(dictation_value, sizeof(dictation_value), "%d errores", last->errors); else snprintf(dictation_value, sizeof(dictation_value), "N/A"); snprintf(dictation_detail, sizeof(dictation_detail), "Menos errores es mejor"); }
    create_arcade_progress_module(screen, 18, 0xDDF3FF, BLUE, "FLUIDEZ LECTORA", "Palabras por minuto", fluency_value, fluency_detail, PANTALLA_FLUIDEZ);
    create_arcade_progress_module(screen, 412, 0xFFF4D8, ORANGE, "DICTADO", "Seguimiento de errores", dictation_value, dictation_detail, PANTALLA_DICTADO);
    lv_obj_t *hint = lv_label_create(screen); lv_label_set_text(hint, "ELIGE UNA MISIÓN PARA VER MÁS DETALLES"); lv_obj_set_style_text_font(hint, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(hint, lv_color_hex(MUTED), 0); lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 394);
    create_back_button(screen);
}

void create_progress_screen(lv_obj_t *screen)
{
    create_arcade_progress_screen(screen);
    return;
    create_student_topbar(screen, "Mi progreso", false, false);
    create_progress_card(screen, 50, 126, 0xDDF3FF, BLUE, "Fluidez lectora", "Palabras por minuto", PANTALLA_FLUIDEZ);
    create_progress_card(screen, 410, 126, 0xFFF4D8, ORANGE, "Dictado de oraciones", "Seguimiento de errores", PANTALLA_DICTADO);
    lv_obj_t *hint = lv_label_create(screen); lv_label_set_text(hint, "Tus indicadores académicos se mostrarán aquí");
    lv_obj_set_style_text_color(hint, lv_color_hex(MUTED), 0); lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 300);
    create_back_button(screen);
}

void create_month_header(lv_obj_t *screen)
{
    lv_obj_t *month = make_content_panel(screen, 50, 110, 700, 48, 0xE8F0FF);
    lv_obj_t *label = lv_label_create(month); lv_label_set_text(label, "<    Septiembre 2026    >");
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0); lv_obj_center(label);
}

lv_color_t fluency_level_color(ReadingLevel level)
{
    switch (level) {
        case ReadingLevel::RequiresSupport: return lv_color_hex(0xD9534F);
        case ReadingLevel::NearStandard: return lv_color_hex(0xD9A620);
        case ReadingLevel::Standard: return lv_color_hex(GREEN);
        case ReadingLevel::Advanced: return lv_color_hex(BLUE);
    }
    return lv_color_hex(MUTED);
}

void create_fluency_legend_item(lv_obj_t *parent, lv_coord_t x, uint32_t color, const char *text)
{
    lv_obj_t *dot = make_shape(parent, 12, 12, color); lv_obj_align(dot, LV_ALIGN_TOP_LEFT, x, 10);
    lv_obj_t *label = lv_label_create(parent); lv_label_set_text(label, text); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(MUTED), 0); lv_obj_align(label, LV_ALIGN_TOP_LEFT, x + 18, 5);
}

void format_record_date_short(const char *date, char *buffer, size_t buffer_size)
{
    static const char *const months[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
    int day = 0;
    int month = 0;
    if (date != nullptr && sscanf(date, "%d/%d", &day, &month) == 2 && month >= 1 && month <= 12) {
        snprintf(buffer, buffer_size, "%02d %s", day, months[month - 1]);
        return;
    }
    snprintf(buffer, buffer_size, "%s", date ? date : "N/A");
}

void create_fluency_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Fluidez lectora", false, false); create_month_header(screen);
    size_t record_count = 0; const ReadingRecord *records = getReadingRecords(selected_student->student_id, &record_count);
    const uint16_t latest_ppm = records[record_count - 1].ppm;
    const ReadingFluencyEvaluation evaluation = evaluateReadingFluency(selected_student->grade, latest_ppm);
    lv_obj_t *summary = make_content_panel(screen, 50, 168, 700, 62, 0xF7FBFF);
    const char *summary_titles[] = {"ÚLTIMA", "MEJOR", "NIVEL"};
    char summary_values[3][32];
    snprintf(summary_values[0], sizeof(summary_values[0]), "%u PPM", latest_ppm);
    snprintf(summary_values[1], sizeof(summary_values[1]), "%u PPM", latest_ppm);
    snprintf(summary_values[2], sizeof(summary_values[2]), "%s", readingLevelLabel(evaluation.level));
    for (int i = 0; i < 3; ++i) {
        lv_obj_t *card = lv_obj_create(summary); lv_obj_remove_style_all(card); lv_obj_set_size(card, 220, 54);
        lv_obj_align(card, LV_ALIGN_LEFT_MID, 10 + i * 230, 0); set_panel_style(card, lv_color_hex(i == 2 ? 0xEEE8FF : 0xFFFFFF), 12);
        lv_obj_t *title = lv_label_create(card); lv_label_set_text(title, summary_titles[i]); lv_obj_set_style_text_font(title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(title, lv_color_hex(MUTED), 0); lv_obj_align(title, LV_ALIGN_TOP_LEFT, 12, 4);
        lv_obj_t *value = lv_label_create(card); lv_label_set_text(value, summary_values[i]); lv_obj_set_style_text_font(value, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(value, lv_color_hex(INK), 0); lv_obj_align(value, LV_ALIGN_BOTTOM_LEFT, 12, -4);
    }
    lv_obj_t *chart = make_content_panel(screen, 50, 244, 700, 164, 0xF7FBFF);
    create_fluency_legend_item(chart, 12, 0xD9534F, "Apoyo");
    create_fluency_legend_item(chart, 170, 0xD9A620, "Cerca del estándar");
    create_fluency_legend_item(chart, 390, GREEN, "Estándar");
    create_fluency_legend_item(chart, 520, BLUE, "Avanzado");
    uint16_t chart_max = 120;
    for (size_t i = 0; i < record_count; ++i) if (records[i].applied && records[i].ppm > chart_max) chart_max = records[i].ppm;
    const lv_coord_t plot_base = 140;
    const lv_coord_t plot_height = 86;
    const lv_coord_t bar_width = 82;
    for (size_t i = 0; i < record_count; ++i) {
        if (!records[i].applied) continue;
        const lv_coord_t bar_height = static_cast<lv_coord_t>((static_cast<uint32_t>(records[i].ppm) * plot_height) / chart_max);
        const ReadingFluencyEvaluation record_evaluation = evaluateReadingFluency(selected_student->grade, records[i].ppm);
        const lv_coord_t x = 54 + static_cast<lv_coord_t>(i * 154);
        lv_obj_t *bar = lv_obj_create(chart); lv_obj_remove_style_all(bar); lv_obj_set_size(bar, bar_width, bar_height > 4 ? bar_height : 4); set_panel_style(bar, fluency_level_color(record_evaluation.level), 10); lv_obj_align(bar, LV_ALIGN_TOP_LEFT, x, plot_base - (bar_height > 4 ? bar_height : 4));
        char value_text[12]; snprintf(value_text, sizeof(value_text), "%u", records[i].ppm);
        lv_obj_t *value = lv_label_create(chart); lv_label_set_text(value, value_text); lv_obj_set_style_text_font(value, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(value, lv_color_hex(INK), 0); lv_obj_set_width(value, bar_width); lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(value, LV_ALIGN_TOP_LEFT, x, plot_base - bar_height - 22);
        char date_text[12]; format_record_date_short(records[i].date, date_text, sizeof(date_text));
        lv_obj_t *date = lv_label_create(chart); lv_label_set_text(date, date_text); lv_obj_set_style_text_font(date, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(date, lv_color_hex(MUTED), 0); lv_obj_set_width(date, bar_width); lv_obj_set_style_text_align(date, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(date, LV_ALIGN_TOP_LEFT, x, plot_base + 5);
    }
    create_back_button(screen);
}

void create_dictation_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Dictado de oraciones", false, false); create_month_header(screen);
    size_t record_count = 0; const WritingRecord *records = getWritingRecords(selected_student->student_id, &record_count);
    const WritingRecord *latest = nullptr;
    const WritingRecord *best = nullptr;
    for (size_t i = 0; i < record_count; ++i) {
        if (records[i].applied) {
            latest = &records[i];
            if (best == nullptr || records[i].errors < best->errors) best = &records[i];
        }
    }

    lv_obj_t *panel = make_content_panel(screen, 40, 168, 720, 72, 0xFFF4D8);
    const char *summary_titles[] = {"ÚLTIMO", "PALABRAS", "MEJOR"};
    char summary_values[3][40];
    snprintf(summary_values[0], sizeof(summary_values[0]), "%s  ·  %d errores", latest ? latest->date : "Sin registros", latest ? latest->errors : 0);
    snprintf(summary_values[1], sizeof(summary_values[1]), "%u", latest ? latest->total_words : 0);
    snprintf(summary_values[2], sizeof(summary_values[2]), "%d errores  ·  %s", best ? best->errors : 0, best ? best->date : "Sin registros");
    for (int i = 0; i < 3; ++i) {
        lv_obj_t *card = lv_obj_create(panel); lv_obj_remove_style_all(card); lv_obj_set_size(card, 220, 62);
        lv_obj_align(card, LV_ALIGN_LEFT_MID, 10 + i * 230, 0); set_panel_style(card, lv_color_hex(0xFFFFFF), 12);
        lv_obj_t *title = lv_label_create(card); lv_label_set_text(title, summary_titles[i]); lv_obj_set_style_text_font(title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(title, lv_color_hex(MUTED), 0); lv_obj_align(title, LV_ALIGN_TOP_LEFT, 12, 4);
        lv_obj_t *value = lv_label_create(card); lv_label_set_text(value, summary_values[i]); lv_obj_set_style_text_font(value, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(value, lv_color_hex(INK), 0); lv_obj_set_width(value, 194); lv_label_set_long_mode(value, LV_LABEL_LONG_DOT); lv_obj_align(value, LV_ALIGN_BOTTOM_LEFT, 12, -4);
    }

    lv_obj_t *chart = make_content_panel(screen, 40, 252, 720, 156, 0xF7FBFF);
    lv_obj_t *chart_hint = lv_label_create(chart); lv_label_set_text(chart_hint, "Errores · menos es mejor"); lv_obj_set_style_text_font(chart_hint, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(chart_hint, lv_color_hex(MUTED), 0); lv_obj_align(chart_hint, LV_ALIGN_TOP_LEFT, 18, 8);
    uint16_t chart_max = 10;
    for (size_t i = 0; i < record_count; ++i) if (records[i].applied && records[i].errors > chart_max) chart_max = records[i].errors;
    const lv_coord_t plot_base = 124;
    const lv_coord_t plot_height = 76;
    const lv_coord_t date_x[] = {64, 240, 416, 592};
    for (size_t i = 0; i < record_count; ++i) {
        if (records[i].applied) {
            const lv_coord_t bar_height = static_cast<lv_coord_t>((static_cast<uint32_t>(records[i].errors) * plot_height) / chart_max);
            lv_obj_t *bar = lv_obj_create(chart); lv_obj_remove_style_all(bar); lv_obj_set_size(bar, 70, bar_height > 4 ? bar_height : 4); set_panel_style(bar, lv_color_hex(ORANGE), 10); lv_obj_align(bar, LV_ALIGN_TOP_LEFT, date_x[i], plot_base - (bar_height > 4 ? bar_height : 4));
            char value_text[8]; snprintf(value_text, sizeof(value_text), "%d", records[i].errors);
            lv_obj_t *value = lv_label_create(chart); lv_label_set_text(value, value_text); lv_obj_set_style_text_font(value, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(value, lv_color_hex(INK), 0); lv_obj_set_width(value, 70); lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(value, LV_ALIGN_TOP_LEFT, date_x[i], plot_base - bar_height - 22);
        } else {
            lv_obj_t *na = lv_label_create(chart); lv_label_set_text(na, "N/A"); lv_obj_set_style_text_font(na, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(na, lv_color_hex(PURPLE), 0); lv_obj_set_width(na, 70); lv_obj_set_style_text_align(na, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(na, LV_ALIGN_TOP_LEFT, date_x[i], plot_base - 22);
        }
        char date_text[12]; format_record_date_short(records[i].date, date_text, sizeof(date_text));
        lv_obj_t *date = lv_label_create(chart); lv_label_set_text(date, date_text); lv_obj_set_style_text_font(date, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(date, lv_color_hex(MUTED), 0); lv_obj_set_width(date, 70); lv_obj_set_style_text_align(date, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(date, LV_ALIGN_TOP_LEFT, date_x[i], plot_base + 5);
    }
    create_back_button(screen);
}

void create_goals_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Mis metas", false, false);
    lv_obj_t *panel = make_content_panel(screen, 40, 112, 720, 288, 0xFBEAF2);
    set_content_title(panel, "Fluidez lectora");
    size_t record_count = 0; const ReadingRecord *records = getReadingRecords(selected_student->student_id, &record_count);
    const uint16_t latest_ppm = records[record_count - 1].ppm;
    const ReadingFluencyEvaluation evaluation = evaluateReadingFluency(selected_student->grade, latest_ppm);
    char current_text[48]; snprintf(current_text, sizeof(current_text), "Nivel actual:\n%s", readingLevelLabel(evaluation.level));
    lv_obj_t *current = lv_label_create(panel); lv_label_set_text(current, current_text); lv_obj_set_style_text_font(current, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(current, lv_color_hex(INK), 0); lv_obj_align(current, LV_ALIGN_TOP_LEFT, 28, 68);
    char ppm_text[24]; snprintf(ppm_text, sizeof(ppm_text), "%u PPM", latest_ppm);
    lv_obj_t *ppm = lv_label_create(panel); lv_label_set_text(ppm, ppm_text); lv_obj_set_style_text_font(ppm, &lv_font_montserrat_30, 0); lv_obj_set_style_text_color(ppm, lv_color_hex(PURPLE), 0); lv_obj_align(ppm, LV_ALIGN_TOP_RIGHT, -34, 62);
    lv_obj_t *last = lv_label_create(panel); lv_label_set_text(last, "Última medición"); lv_obj_set_style_text_font(last, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(last, lv_color_hex(MUTED), 0); lv_obj_align(last, LV_ALIGN_TOP_RIGHT, -38, 102);
    if (evaluation.has_next_level) {
        char goal_text[80]; snprintf(goal_text, sizeof(goal_text), "Meta: %u PPM\nSiguiente nivel: %s\nTe faltan: %u PPM", evaluation.next_level_ppm, nextReadingLevelLabel(evaluation.level), evaluation.ppm_to_next_level);
        lv_obj_t *goal = lv_label_create(panel); lv_label_set_text(goal, goal_text); lv_obj_set_style_text_font(goal, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(goal, lv_color_hex(INK), 0); lv_obj_align(goal, LV_ALIGN_TOP_LEFT, 28, 140);
        const uint16_t range = evaluation.next_level_ppm > evaluation.level_lower_bound ? evaluation.next_level_ppm - evaluation.level_lower_bound : 1;
        const uint16_t progressed = latest_ppm > evaluation.level_lower_bound ? latest_ppm - evaluation.level_lower_bound : 0;
        const uint8_t progress = static_cast<uint8_t>(progressed >= range ? 100 : (progressed * 100) / range);
        char progress_text[32];
        snprintf(progress_text, sizeof(progress_text), "%u / %u PPM", latest_ppm, evaluation.next_level_ppm);
        lv_obj_t *progress_label = lv_label_create(panel);
        lv_label_set_text(progress_label, progress_text);
        lv_obj_set_style_text_font(progress_label, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(progress_label, lv_color_hex(BLUE), 0);
        lv_obj_align(progress_label, LV_ALIGN_BOTTOM_LEFT, 28, -48);
        lv_obj_t *bar = lv_bar_create(panel); lv_obj_set_size(bar, 656, 16); lv_obj_align(bar, LV_ALIGN_BOTTOM_LEFT, 28, -22); lv_bar_set_range(bar, 0, 100); lv_bar_set_value(bar, progress, LV_ANIM_OFF); lv_obj_set_style_bg_color(bar, lv_color_hex(0xDCE9F4), LV_PART_MAIN); lv_obj_set_style_bg_color(bar, lv_color_hex(CYAN), LV_PART_INDICATOR);
    } else {
        lv_obj_t *goal = lv_label_create(panel); lv_label_set_text(goal, "¡Alcanzaste el nivel Avanzado!"); lv_obj_set_style_text_font(goal, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(goal, lv_color_hex(INK), 0); lv_obj_align(goal, LV_ALIGN_TOP_LEFT, 28, 150);
    }
    create_back_button(screen);
}

void create_achievements_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Logros", false, false);
    lv_obj_t *panel = make_content_panel(screen, 40, 112, 720, 280, 0xEEE8FF);
    lv_obj_t *medal = make_shape(panel, 116, 116, GOLD_LIGHT, 58); lv_obj_align(medal, LV_ALIGN_LEFT_MID, 44, -4);
    lv_obj_set_style_border_width(medal, 3, 0); lv_obj_set_style_border_color(medal, lv_color_hex(YELLOW), 0);
    lv_obj_t *badge = make_shape(medal, 78, 78, NAVY, 39); lv_obj_center(badge);
    lv_obj_t *badge_mark = lv_label_create(badge); lv_label_set_text(badge_mark, "1");
    lv_obj_set_style_text_font(badge_mark, &lv_font_montserrat_26, 0);
    lv_obj_set_style_text_color(badge_mark, lv_color_hex(GOLD_LIGHT), 0); lv_obj_center(badge_mark);
    lv_obj_t *label = lv_label_create(panel); lv_label_set_text(label, "Logro de demostración"); lv_obj_set_style_text_font(label, &banco_escolar_font_26, 0); lv_obj_set_style_text_color(label, lv_color_hex(NAVY), 0); lv_obj_align(label, LV_ALIGN_TOP_LEFT, 208, 62);
    label = lv_label_create(panel); lv_label_set_text(label, "Diseño preparado para futuros logros\nSin reglas automáticas todavía"); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(MUTED), 0); lv_obj_align(label, LV_ALIGN_TOP_LEFT, 208, 110);
    label = lv_label_create(panel); lv_label_set_text(label, "Más logros próximamente"); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(BLUE), 0); lv_obj_align(label, LV_ALIGN_BOTTOM_RIGHT, -24, -20);
    create_back_button(screen);
}

lv_obj_t *create_transfer_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t width, lv_coord_t height,
                                 const char *text, lv_event_cb_t callback, intptr_t user_data = 0,
                                 bool enabled = true,
                                 ButtonVariant variant = ButtonVariant::SECONDARY)
{
    lv_obj_t *button = lv_obj_create(parent); lv_obj_remove_style_all(button); lv_obj_set_size(button, width, height); lv_obj_set_pos(button, x, y);
    apply_button_variant(button, variant, enabled);
    lv_obj_t *label = lv_label_create(button); lv_label_set_text(label, text); const bool is_single_digit = text[0] >= '0' && text[0] <= '9' && text[1] == '\0'; lv_obj_set_style_text_font(label, is_single_digit ? &lv_font_montserrat_30 : &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, enabled ? lv_color_hex(variant == ButtonVariant::PRIMARY ? 0xFFFFFF : variant == ButtonVariant::DANGER ? DANGER : theme_palette().primary_text) : lv_color_hex(MUTED), 0); lv_obj_set_width(label, width - 12); lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_center(label);
    if (enabled) { lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(button, arcade_button_feedback_event, LV_EVENT_ALL, nullptr); lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, reinterpret_cast<void *>(user_data)); }
    return button;
}

bool movement_matches_history_filter(const MovementRecord &movement,
                                     MovementHistoryFilter filter)
{
    switch (filter) {
    case MovementHistoryFilter::ENTRIES: return movement.amount > 0;
    case MovementHistoryFilter::EXITS: return movement.amount < 0;
    case MovementHistoryFilter::PENDING: return !movement.synced;
    case MovementHistoryFilter::ALL: default: return true;
    }
}

bool load_movement_history(uint16_t student_id)
{
    movement_history_records.clear();
    movement_history_student_id = student_id;
    movement_history_cache_valid = true;
    movement_history_cache_read_ok = false;
    if (!storage_manager.isReady()) return false;

    constexpr size_t STORAGE_PAGE_SIZE = 16;
    const size_t total_count = storage_manager.getMovementCount();
    movement_history_records.reserve(total_count < STORAGE_PAGE_SIZE ? total_count : STORAGE_PAGE_SIZE);
    for (size_t offset = 0; offset < total_count; offset += STORAGE_PAGE_SIZE) {
        MovementRecord stored_page[STORAGE_PAGE_SIZE] = {};
        size_t stored_count = 0;
        if (storage_manager.readMovements(offset, stored_page, STORAGE_PAGE_SIZE, stored_count) !=
            StorageResult::STORAGE_OK) {
            movement_history_records.clear();
            return false;
        }
        for (size_t i = 0; i < stored_count; ++i) {
            if (student_id == 0 || stored_page[i].student_id == student_id) {
                movement_history_records.push_back(stored_page[i]);
            }
        }
        if (stored_count < STORAGE_PAGE_SIZE) break;
    }
    movement_history_cache_read_ok = true;
    return true;
}

size_t count_history_filter_matches(MovementHistoryFilter filter,
                                   size_t &entries, size_t &exits, size_t &pending)
{
    size_t count = 0;
    entries = 0;
    exits = 0;
    pending = 0;
    for (const MovementRecord &movement : movement_history_records) {
        if (movement.amount > 0) ++entries;
        else if (movement.amount < 0) ++exits;
        if (!movement.synced) ++pending;
        if (movement_matches_history_filter(movement, filter)) ++count;
    }
    return count;
}

void movement_history_filter_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    movement_history_filter = static_cast<MovementHistoryFilter>(
        reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    movement_history_page = 0;
    mostrar_pantalla(PANTALLA_HISTORIAL);
}

void create_movement_history_filter_button(lv_obj_t *parent, lv_coord_t x,
                                           MovementHistoryFilter filter,
                                           const char *text)
{
    const bool active = movement_history_filter == filter;
    lv_obj_t *button = lv_obj_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, 176, 38);
    lv_obj_set_pos(button, x, 104);
    set_panel_style(button, lv_color_hex(active ? 0xE8F0FF : theme_palette().surface), 12);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(active ? BLUE : theme_palette().border), 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(active ? BLUE : theme_palette().primary_text), 0);
    lv_obj_center(label);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, arcade_button_feedback_event, LV_EVENT_ALL, nullptr);
    lv_obj_add_event_cb(button, movement_history_filter_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(filter)));
}

void movement_history_page_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const intptr_t direction = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (direction < 0 && movement_history_page > 0) --movement_history_page;
    else if (direction > 0) ++movement_history_page;
    mostrar_pantalla(PANTALLA_HISTORIAL);
}

void create_movement_history_pager_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t width,
                                          const char *text, bool enabled, intptr_t direction)
{
    lv_obj_t *button = lv_obj_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, width, 44);
    lv_obj_set_pos(button, x, 2);
    set_panel_style(button, lv_color_hex(enabled ? 0xE8F0FF : theme_palette().surface), 12);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button,
                                  lv_color_hex(enabled ? BLUE : theme_palette().border), 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(label,
                                lv_color_hex(enabled ? theme_palette().primary_text : theme_palette().secondary_text), 0);
    lv_obj_set_width(label, width - 12);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);
    if (enabled) {
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, arcade_button_feedback_event, LV_EVENT_ALL, nullptr);
        lv_obj_add_event_cb(button, movement_history_page_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(direction));
    }
}

void create_movement_history_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Historial de movimientos", false, false);
    const uint16_t filter_student_id = selected_student ? selected_student->student_id : 0;
    if (!movement_history_cache_valid || movement_history_student_id != filter_student_id) {
        load_movement_history(filter_student_id);
    }
    create_movement_history_filter_button(screen, 24, MovementHistoryFilter::ALL, "Todos");
    create_movement_history_filter_button(screen, 216, MovementHistoryFilter::ENTRIES, "Entradas");
    create_movement_history_filter_button(screen, 408, MovementHistoryFilter::EXITS, "Salidas");
    create_movement_history_filter_button(screen, 600, MovementHistoryFilter::PENDING, "Pendientes");

    size_t entries = 0, exits = 0, pending = 0;
    const size_t filtered_count = count_history_filter_matches(
        movement_history_filter, entries, exits, pending);
    constexpr size_t HISTORY_PAGE_CAPACITY = 4;
    const size_t page_count = filtered_count == 0 ? 1 :
        (filtered_count + HISTORY_PAGE_CAPACITY - 1) / HISTORY_PAGE_CAPACITY;
    if (movement_history_page >= page_count) movement_history_page = 0;

    lv_obj_t *summary = lv_obj_create(screen);
    lv_obj_remove_style_all(summary);
    lv_obj_set_size(summary, 752, 36);
    lv_obj_set_pos(summary, 24, 148);
    for (size_t i = 0; i < 3; ++i) {
        const char *labels[] = {"Entradas", "Salidas", "Pendientes"};
        const size_t values[] = {entries, exits, pending};
        const uint32_t accents[] = {GREEN, DANGER, ORANGE};
        lv_obj_t *metric = lv_obj_create(summary);
        lv_obj_remove_style_all(metric);
        lv_obj_set_size(metric, 236, 32);
        lv_obj_align(metric, LV_ALIGN_LEFT_MID, static_cast<lv_coord_t>(i * 250), 0);
        apply_student_surface_style(metric, 10);
        lv_obj_t *label = lv_label_create(metric);
        lv_label_set_text_fmt(label, "%s: %u", labels[i], static_cast<unsigned>(values[i]));
        lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(accents[i]), 0);
        lv_obj_center(label);
    }

    lv_obj_t *panel = make_content_panel(screen, 24, 192, 752, 212, 0xE8F7FF);
    apply_student_surface_style(panel, 16);
    MovementRecord records[HISTORY_PAGE_CAPACITY] = {};
    size_t read_count = 0;
    const size_t page_start = movement_history_page * HISTORY_PAGE_CAPACITY;
    size_t matched_before_page = 0;
    bool has_older = false;
    for (size_t i = movement_history_records.size(); i > 0; --i) {
        const MovementRecord &movement = movement_history_records[i - 1];
        if (!movement_matches_history_filter(movement, movement_history_filter)) continue;
        if (matched_before_page < page_start) {
            ++matched_before_page;
            continue;
        }
        if (read_count == HISTORY_PAGE_CAPACITY) {
            has_older = true;
            break;
        }
        records[read_count++] = movement;
    }

    if (!movement_history_cache_read_ok) {
        lv_obj_t *message = lv_label_create(panel);
        lv_label_set_text(message, "No se pudo leer el historial");
        lv_obj_set_style_text_font(message, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(message, lv_color_hex(MUTED), 0);
        lv_obj_align(message, LV_ALIGN_CENTER, 0, 0);
    } else if (read_count == 0) {
        lv_obj_t *message = lv_label_create(panel);
        const char *empty_message = "Sin movimientos registrados";
        switch (movement_history_filter) {
        case MovementHistoryFilter::ENTRIES: empty_message = "Sin entradas registradas"; break;
        case MovementHistoryFilter::EXITS: empty_message = "Sin salidas registradas"; break;
        case MovementHistoryFilter::PENDING: empty_message = "Sin movimientos pendientes"; break;
        case MovementHistoryFilter::ALL: default: break;
        }
        lv_label_set_text(message, empty_message);
        lv_obj_set_style_text_font(message, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(message, lv_color_hex(MUTED), 0);
        lv_obj_align(message, LV_ALIGN_CENTER, 0, 0);
    } else {
        static const char *const months[] = {
            "Ene", "Feb", "Mar", "Abr", "May", "Jun",
            "Jul", "Ago", "Sep", "Oct", "Nov", "Dic"
        };
        constexpr lv_coord_t row_height = 50;
        constexpr lv_coord_t row_gap = 2;
        const lv_coord_t rows_height = static_cast<lv_coord_t>(read_count) * row_height +
            static_cast<lv_coord_t>(read_count - 1) * row_gap;
        const lv_coord_t first_row_y = static_cast<lv_coord_t>((212 - rows_height) / 2);
        for (size_t i = 0; i < read_count; ++i) {
            const MovementRecord &movement = records[i];
            lv_obj_t *row = lv_obj_create(panel);
            lv_obj_remove_style_all(row);
            lv_obj_set_size(row, 728, row_height);
            lv_obj_align(row, LV_ALIGN_TOP_LEFT, 12,
                         first_row_y + static_cast<lv_coord_t>(i) * (row_height + row_gap));
            apply_student_surface_style(row, 12);

            char fallback[40] = {};
            const char *student_name = movement_student_display_name(
                movement.student_id, fallback, sizeof(fallback));
            char name_and_reason[160];
            snprintf(name_and_reason, sizeof(name_and_reason), "%s  ·  %s", student_name, movement.reason);
            lv_obj_t *name = lv_label_create(row);
            lv_label_set_text(name, name_and_reason);
            lv_obj_set_style_text_font(name, &banco_escolar_font_16, 0);
            lv_obj_set_style_text_color(name, lv_color_hex(INK), 0);
            lv_obj_set_width(name, 390);
            lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
            lv_obj_align(name, LV_ALIGN_TOP_LEFT, 12, 0);

            char amount_text[48];
            snprintf(amount_text, sizeof(amount_text), "%+ld %s",
                     static_cast<long>(movement.amount), CURRENCY_NAME);
            lv_obj_t *amount_badge = lv_obj_create(row);
            lv_obj_remove_style_all(amount_badge);
            lv_obj_set_size(amount_badge, 220, 24);
            lv_obj_align(amount_badge, LV_ALIGN_TOP_RIGHT, -10, 0);
            set_panel_style(amount_badge, lv_color_hex(theme_palette().surface), 8);
            lv_obj_set_style_border_width(amount_badge, 1, 0);
            const uint32_t amount_accent = movement.amount > 0 ? GREEN :
                                           movement.amount < 0 ? DANGER : MUTED;
            lv_obj_set_style_border_color(amount_badge, lv_color_hex(amount_accent), 0);
            lv_obj_t *amount = lv_label_create(amount_badge);
            lv_label_set_text(amount, amount_text);
            lv_obj_set_style_text_font(amount, &banco_escolar_font_16, 0);
            lv_obj_set_style_text_color(amount, lv_color_hex(amount_accent), 0);
            lv_obj_center(amount);

            char date_time[40];
            const time_t timestamp = static_cast<time_t>(movement.timestamp);
            struct tm local_time = {};
            if (movement.timestamp > 0 && localtime_r(&timestamp, &local_time) != nullptr &&
                local_time.tm_mon >= 0 && local_time.tm_mon < 12) {
                snprintf(date_time, sizeof(date_time), "%02d %s %04d  |  %02d:%02d",
                         local_time.tm_mday, months[local_time.tm_mon], local_time.tm_year + 1900,
                         local_time.tm_hour, local_time.tm_min);
            } else {
                snprintf(date_time, sizeof(date_time), "Fecha no disponible");
            }
            lv_obj_t *date = lv_label_create(row);
            lv_label_set_text(date, date_time);
            lv_obj_set_style_text_font(date, &banco_escolar_font_16, 0);
            lv_obj_set_style_text_color(date, lv_color_hex(MUTED), 0);
            lv_obj_set_width(date, 230);
            lv_obj_set_style_text_font(date, &lv_font_montserrat_14, 0);
            lv_obj_align(date, LV_ALIGN_BOTTOM_LEFT, 96, -1);

            const char *type_text = movement.type == StoredMovementType::ENTRY ? "Entrada" : "Salida";
            lv_obj_t *type = lv_label_create(row);
            lv_label_set_text(type, type_text);
            lv_obj_set_style_text_font(type, &lv_font_montserrat_14, 0);
            lv_obj_set_style_text_color(type, lv_color_hex(theme_palette().primary_text), 0);
            lv_obj_set_width(type, 70);
            lv_obj_align(type, LV_ALIGN_BOTTOM_LEFT, 12, -1);

            lv_obj_t *status = lv_obj_create(row);
            lv_obj_remove_style_all(status);
            lv_obj_set_size(status, 96, 16);
            lv_obj_align(status, LV_ALIGN_BOTTOM_RIGHT, -70, -1);
            set_panel_style(status, lv_color_hex(theme_palette().surface), 10);
            lv_obj_set_style_border_width(status, 1, 0);
            lv_obj_set_style_border_color(status, lv_color_hex(theme_palette().border), 0);
            const char *sync_text = movement.synced ? "Sincronizado" : "Pendiente";
            lv_obj_t *status_text = lv_label_create(status);
            lv_label_set_text(status_text, sync_text);
            lv_obj_set_style_text_font(status_text, &lv_font_montserrat_14, 0);
            lv_obj_set_style_text_color(status_text,
                                        lv_color_hex(movement.synced ? theme_palette().secondary_text : ORANGE), 0);
            lv_obj_center(status_text);

            char id_text[24];
            snprintf(id_text, sizeof(id_text), "ID %llu", static_cast<unsigned long long>(movement.id));
            lv_obj_t *id = lv_label_create(row);
            lv_label_set_text(id, id_text);
            lv_obj_set_style_text_font(id, &lv_font_montserrat_14, 0);
            lv_obj_set_style_text_color(id, lv_color_hex(theme_palette().secondary_text), 0);
            lv_obj_set_width(id, 56);
            lv_obj_set_style_text_align(id, LV_TEXT_ALIGN_RIGHT, 0);
            lv_obj_align(id, LV_ALIGN_BOTTOM_RIGHT, -10, -1);
        }
    }

    const bool has_newer = movement_history_page > 0;
    create_back_button(screen);
    lv_obj_t *pager_bar = lv_obj_create(screen);
    lv_obj_remove_style_all(pager_bar);
    lv_obj_set_size(pager_bar, 464, 48);
    apply_student_surface_style(pager_bar, 14);
    lv_obj_align(pager_bar, LV_ALIGN_BOTTOM_RIGHT, -APP_SPACE_24, -APP_SPACE_16);
    create_movement_history_pager_button(pager_bar, 8, 142, "Más recientes", has_newer, -1);
    char page_text[24];
    snprintf(page_text, sizeof(page_text), "Página %u / %u",
             static_cast<unsigned>(movement_history_page + 1),
             static_cast<unsigned>(page_count));
    lv_obj_t *page_label = lv_label_create(pager_bar);
    lv_label_set_text(page_label, page_text);
    lv_obj_set_style_text_font(page_label, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(page_label, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_set_width(page_label, 140);
    lv_obj_set_style_text_align(page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(page_label);
    create_movement_history_pager_button(pager_bar, 314, 142, "Anteriores", has_older, 1);
}

void create_transfer_profile(lv_obj_t *parent, lv_coord_t x, const char *role, const Student *student, uint32_t color)
{
    lv_obj_t *profile = lv_obj_create(parent); lv_obj_remove_style_all(profile); lv_obj_set_size(profile, 300, 76); lv_obj_set_pos(profile, x, 18); apply_arcade_badge_style(profile, color, color == 0xDDF3FF ? BLUE : GREEN);
    lv_obj_t *role_label = lv_label_create(profile); lv_label_set_text(role_label, role); lv_obj_set_style_text_font(role_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(role_label, lv_color_hex(MUTED), 0); lv_obj_align(role_label, LV_ALIGN_TOP_LEFT, 16, 7);
    lv_obj_t *name = lv_label_create(profile); lv_label_set_text(name, student_short_name(student)); lv_obj_set_style_text_font(name, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(name, lv_color_hex(INK), 0); lv_obj_align(name, LV_ALIGN_TOP_LEFT, 16, 30);
    char grade[16]; snprintf(grade, sizeof(grade), "%u.\xC2\xBA %s", student ? student->grade : 0, student && student->group ? student->group : "");
    lv_obj_t *grade_label = lv_label_create(profile); lv_label_set_text(grade_label, grade); lv_obj_set_style_text_font(grade_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(grade_label, lv_color_hex(PURPLE), 0); lv_obj_align(grade_label, LV_ALIGN_TOP_RIGHT, -16, 30);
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

void transfer_receiver_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const Student *receiver = getStudentById(13);
    if (receiver == nullptr || selected_student == nullptr || receiver->student_id == selected_student->student_id) return;
    transfer_sender_id = selected_student->student_id; transfer_receiver_id = receiver->student_id; transfer_receiver_detected = true; transfer_amount = 0; transfer_keypad_buffer[0] = '\0';
    register_student_activity(); mostrar_pantalla(PANTALLA_TRANSFERIR);
}

void transfer_amount_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    register_student_activity(); transfer_set_amount(static_cast<int32_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event))));
    mostrar_pantalla(PANTALLA_TRANSFERIR);
}

void account_entry_amount_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !selected_student) return;
    const intptr_t action = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (action == -4) {
        account_entry_keypad_active = true;
        account_entry_keypad_buffer[0] = '\0';
        account_entry_feedback_text[0] = '\0';
        mostrar_pantalla(PANTALLA_TRANSFER_TECLADO);
        return;
    }
    if (action <= 0) return;
    const uint32_t amount = static_cast<uint32_t>(action);
    if (amount == 0 || amount > MAX_SINGLE_CREDIT) return;
    account_entry_amount = amount;
    account_entry_feedback_text[0] = '\0';
    register_student_activity();
    mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY);
}

void account_entry_continue_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !selected_student) return;
    StudentAccount account = {};
    if (!storage_manager.isReady() ||
        storage_manager.getStudentAccount(selected_student->student_id, account) != StorageResult::STORAGE_OK) {
        snprintf(account_entry_feedback_text, sizeof(account_entry_feedback_text), "Cuenta no disponible; no se creara un saldo automatico.");
        mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY);
        return;
    }
    if (account_entry_amount == 0 || account_entry_amount > MAX_SINGLE_CREDIT) {
        snprintf(account_entry_feedback_text, sizeof(account_entry_feedback_text), "Elige una cantidad de 1 a %ld Aureos.", static_cast<long>(MAX_SINGLE_CREDIT));
        mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY);
        return;
    }
    account_entry_feedback_text[0] = '\0';
    account_entry_confirmation_in_progress = false;
    register_student_activity();
    mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY_CONFIRM);
}

void account_entry_confirm_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED ||
        pantalla_actual != PANTALLA_ACCOUNT_ENTRY_CONFIRM ||
        account_entry_confirmation_in_progress) return;
    if (ota_maintenance_active.load()) return;
    account_entry_confirmation_in_progress = true;
    account_entry_confirm_button = lv_event_get_target(event);
    if (account_entry_confirm_button) lv_obj_add_state(account_entry_confirm_button, LV_STATE_DISABLED);
    register_student_activity();

    if (!selected_student || account_entry_amount == 0 || account_entry_amount > MAX_SINGLE_CREDIT) {
        snprintf(account_entry_feedback_text, sizeof(account_entry_feedback_text), "Cantidad invalida.");
        account_entry_confirmation_in_progress = false;
        mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY_CONFIRM);
        return;
    }
    if (!storage_manager.isReady()) {
        snprintf(account_entry_feedback_text, sizeof(account_entry_feedback_text), "Almacenamiento no disponible.");
        account_entry_confirmation_in_progress = false;
        mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY_CONFIRM);
        return;
    }

    const uint16_t student_id = selected_student->student_id;
    const size_t movement_count_before = storage_manager.getMovementCount();
    StudentAccount updated = {};
    uint64_t created_id = 0;
    Serial.println("[Movement] Guardando entrada individual...");
    const AccountMovementResult result = storage_manager.applyAccountMovement(
        student_id, static_cast<int64_t>(account_entry_amount), StoredMovementType::ENTRY,
        "Entrada manual", StoredRecordOrigin::TERMINAL, updated, &created_id);
    if (result != AccountMovementResult::OK) {
        const char *message = "Error al guardar la entrada.";
        if (result == AccountMovementResult::ACCOUNT_NOT_FOUND) message = "Cuenta no disponible.";
        else if (result == AccountMovementResult::INVALID_AMOUNT) message = "Cantidad invalida o superior al limite de entrada.";
        else if (result == AccountMovementResult::INVALID_TIME) message = "Hora no valida; sincroniza la hora e intenta de nuevo.";
        else if (result == AccountMovementResult::RECOVERY_REQUIRED) message = "Almacenamiento bloqueado por recuperacion. Reinicia el equipo.";
        snprintf(account_entry_feedback_text, sizeof(account_entry_feedback_text), "%s", message);
        Serial.printf("[Movement] Entrada rechazada: %u\n", static_cast<unsigned>(result));
        account_entry_confirmation_in_progress = false;
        mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY_CONFIRM);
        return;
    }

    account_entry_movement_id = created_id;
    account_entry_student_id = student_id;
    account_entry_movement_reload_failed = false;
    MovementRecord persisted = {};
    if (!read_stored_movement_by_id(created_id, persisted) || persisted.student_id != student_id ||
        persisted.amount != static_cast<int32_t>(account_entry_amount) ||
        persisted.type != StoredMovementType::ENTRY || strcmp(persisted.reason, "Entrada manual") != 0 ||
        persisted.origin != StoredRecordOrigin::TERMINAL || persisted.synced) {
        account_entry_movement_reload_failed = true;
    }
    StudentAccount verified = {};
    account_entry_balance = storage_manager.getStudentAccount(student_id, verified) == StorageResult::STORAGE_OK
                                ? verified.balance : updated.balance;
    account_entry_movement_count = storage_manager.getMovementCount();
    movement_history_cache_valid = false;
    account_entry_feedback_text[0] = '\0';
    Serial.printf("[Movement] ID=%llu student_id=%u amount=%ld\n",
                  static_cast<unsigned long long>(created_id), static_cast<unsigned>(student_id),
                  static_cast<long>(account_entry_amount));
    Serial.println("[Movement] Entrada guardada correctamente; synced=false");
    mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY_RESULT);
}

void account_entry_cancel_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    account_entry_feedback_text[0] = '\0';
    account_entry_confirmation_in_progress = false;
    register_student_activity();
    mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY);
}

void account_entry_done_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    account_entry_confirmation_in_progress = false;
    account_entry_keypad_active = false;
    register_student_activity();
    mostrar_pantalla(PANTALLA_ALUMNO);
}

void transfer_keypad_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    register_student_activity();
    const intptr_t action = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    const bool account_entry = account_entry_keypad_active && pantalla_actual == PANTALLA_TRANSFER_TECLADO;
    char *const input_buffer = account_entry ? account_entry_keypad_buffer : transfer_keypad_buffer;
    const size_t input_capacity = account_entry ? sizeof(account_entry_keypad_buffer) : sizeof(transfer_keypad_buffer);
    if (action >= 0 && action <= 9) {
        const size_t length = strlen(input_buffer);
        if (length < input_capacity - 1) {
            input_buffer[length] = static_cast<char>('0' + action); input_buffer[length + 1] = '\0';
        }
        if (transfer_keypad_input_label) lv_label_set_text(transfer_keypad_input_label, input_buffer[0] ? input_buffer : "0");
        return;
    }
    if (action == -1) { input_buffer[0] = '\0'; if (transfer_keypad_input_label) lv_label_set_text(transfer_keypad_input_label, "0"); return; }
    if (action == -2) {
        char *end = nullptr;
        const unsigned long parsed = input_buffer[0] ? strtoul(input_buffer, &end, 10) : 0;
        if (account_entry) {
            if (!input_buffer[0] || end == input_buffer || *end != '\0' || parsed == 0 || parsed > MAX_SINGLE_CREDIT) {
                snprintf(account_entry_feedback_text, sizeof(account_entry_feedback_text), "Usa una cantidad de 1 a %ld Aureos.", static_cast<long>(MAX_SINGLE_CREDIT));
                mostrar_pantalla(PANTALLA_TRANSFER_TECLADO);
                return;
            }
            account_entry_amount = static_cast<uint32_t>(parsed);
            account_entry_keypad_buffer[0] = '\0';
            account_entry_keypad_active = false;
            account_entry_feedback_text[0] = '\0';
            mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY);
            return;
        }
        const uint32_t value = input_buffer[0] ? static_cast<uint32_t>(parsed) : 0;
        const uint32_t balance = getStudentBalance() > 0 ? static_cast<uint32_t>(getStudentBalance()) : 0;
        if (value > balance) {
            transfer_balance_warning = true;
            mostrar_pantalla(PANTALLA_TRANSFER_TECLADO);
            return;
        }
        transfer_amount = value; transfer_balance_warning = false; transfer_keypad_buffer[0] = '\0'; mostrar_pantalla(PANTALLA_TRANSFERIR); return;
    }
    if (account_entry) {
        account_entry_keypad_buffer[0] = '\0';
        account_entry_keypad_active = false;
        account_entry_feedback_text[0] = '\0';
        mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY);
        return;
    }
    if (action == -4) { transfer_keypad_buffer[0] = '\0'; transfer_balance_warning = false; mostrar_pantalla(PANTALLA_TRANSFER_TECLADO); return; }
    transfer_keypad_buffer[0] = '\0'; mostrar_pantalla(PANTALLA_TRANSFERIR);
}

void transfer_continue_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (transfer_sender_id != 0 && transfer_amount > 0) {
        movement_feedback_text[0] = '\0';
        register_student_activity();
        mostrar_pantalla(PANTALLA_TRANSFER_CONFIRMAR);
    }
}

void transfer_confirm_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    register_student_activity();

    const Student *student = getStudentById(transfer_sender_id);
    if (student == nullptr || transfer_amount == 0 ||
        transfer_amount > static_cast<uint32_t>(std::numeric_limits<int32_t>::max()) ||
        transfer_sender_id == 0) {
        snprintf(movement_feedback_text, sizeof(movement_feedback_text),
                 "No se pudo guardar el movimiento.");
        Serial.println("[Movement] Error: operacion o saldo invalidos");
        mostrar_pantalla(PANTALLA_TRANSFER_CONFIRMAR);
        return;
    }

    if (ota_maintenance_active.load()) return;
    const size_t movement_count_before = storage_manager.getMovementCount();
    const int32_t signed_amount = -static_cast<int32_t>(transfer_amount);
    uint64_t created_id = 0;
    StudentAccount updated_account = {};
    Serial.println("[Movement] Guardando salida individual...");
    const AccountMovementResult result = storage_manager.applyAccountMovement(
        transfer_sender_id, signed_amount, StoredMovementType::EXIT,
        "Salida manual", StoredRecordOrigin::TERMINAL, updated_account, &created_id);
    if (result != AccountMovementResult::OK) {
        const char *message = result == AccountMovementResult::INVALID_TIME
                                  ? "No se pudo guardar.\nHora no sincronizada."
                                  : (result == AccountMovementResult::INSUFFICIENT_FUNDS
                                         ? "La salida supera el saldo disponible."
                                         : (result == AccountMovementResult::RECOVERY_REQUIRED
                                                ? "Storage requiere recuperacion. Reinicia el equipo."
                                                : "No se pudo guardar. Intenta de nuevo."));
        snprintf(movement_feedback_text, sizeof(movement_feedback_text), "%s", message);
        Serial.printf("[Movement] Operacion de cuenta rechazada: %u\n", static_cast<unsigned>(result));
        mostrar_pantalla(PANTALLA_TRANSFER_CONFIRMAR);
        return;
    }

    saved_movement_id = created_id;
    saved_movement_student_id = 0;
    saved_movement_reload_failed = false;
    MovementRecord persisted_movement = {};
    if (read_stored_movement_by_id(saved_movement_id, persisted_movement)) {
        saved_movement_student_id = persisted_movement.student_id;
        Serial.printf("[Movement] Releído ID=%llu student_id=%u\n",
                      static_cast<unsigned long long>(saved_movement_id),
                      static_cast<unsigned>(saved_movement_student_id));
    } else {
        saved_movement_student_id = transfer_sender_id;
        saved_movement_reload_failed = true;
        Serial.printf("[Movement] No se pudo releer el movimiento ID=%llu\n",
                      static_cast<unsigned long long>(saved_movement_id));
    }
    saved_movement_count = storage_manager.getMovementCount();
    saved_movement_balance = updated_account.balance;
    movement_feedback_text[0] = '\0';
    Serial.printf("[Movement] ID=%llu student_id=%u amount=%ld count=%u (antes=%u)\n",
                  static_cast<unsigned long long>(created_id),
                  static_cast<unsigned>(transfer_sender_id),
                  static_cast<long>(signed_amount),
                  static_cast<unsigned>(saved_movement_count),
                  static_cast<unsigned>(movement_count_before));
    Serial.println("[Movement] Guardado correctamente; synced=false");
    mostrar_pantalla(PANTALLA_TRANSFER_RESULTADO);
}

void transfer_cancel_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    register_student_activity();
    if (pantalla_actual == PANTALLA_TRANSFER_CONFIRMAR) mostrar_pantalla(PANTALLA_TRANSFERIR);
    else if (pantalla_actual == PANTALLA_TRANSFER_TECLADO && account_entry_keypad_active) {
        account_entry_keypad_buffer[0] = '\0';
        account_entry_keypad_active = false;
        account_entry_feedback_text[0] = '\0';
        mostrar_pantalla(PANTALLA_ACCOUNT_ENTRY);
    }
    else if (pantalla_actual == PANTALLA_TRANSFER_TECLADO) { transfer_keypad_buffer[0] = '\0'; mostrar_pantalla(PANTALLA_TRANSFERIR); }
    else { transfer_clear_state(); mostrar_pantalla(PANTALLA_ALUMNO); }
}

void create_arcade_transfer_screen(lv_obj_t *screen)
{
    char movement_title[48]; snprintf(movement_title, sizeof(movement_title), "Registrar salida de %s", CURRENCY_NAME);
    create_student_topbar(screen, movement_title, false, false);
    const Student *sender = getStudentById(transfer_sender_id ? transfer_sender_id : (selected_student ? selected_student->student_id : 0));
    lv_obj_t *panel = make_content_panel(screen, GRID_MARGIN, 112, SCREEN_WIDTH - (GRID_MARGIN * 2), 282, 0xF7FBFF);
    create_transfer_profile(panel, 46, "ALUMNO", sender, 0xDDF3FF);
    lv_obj_t *balance_title = lv_label_create(panel); lv_label_set_text(balance_title, "SALDO ACTUAL"); lv_obj_set_style_text_font(balance_title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(balance_title, lv_color_hex(MUTED), 0); lv_obj_align(balance_title, LV_ALIGN_TOP_LEFT, 418, 22);
    StudentAccount current_account = {};
    const bool balance_available = storage_manager.getStudentAccount(transfer_sender_id, current_account) == StorageResult::STORAGE_OK;
    char balance_text[40];
    if (balance_available) snprintf(balance_text, sizeof(balance_text), "%lld %s", static_cast<long long>(current_account.balance), CURRENCY_NAME);
    else snprintf(balance_text, sizeof(balance_text), "Saldo no disponible");
    lv_obj_t *balance = lv_label_create(panel); lv_label_set_text(balance, balance_text); lv_obj_set_style_text_font(balance, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(balance, lv_color_hex(ORANGE), 0); lv_obj_align(balance, LV_ALIGN_TOP_LEFT, 418, 50);
    lv_obj_t *amount_title = lv_label_create(panel); lv_label_set_text(amount_title, "SALIDA A REGISTRAR"); lv_obj_set_style_text_font(amount_title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(amount_title, lv_color_hex(MUTED), 0); lv_obj_align(amount_title, LV_ALIGN_TOP_LEFT, 46, 108);
    char amount_text[40]; snprintf(amount_text, sizeof(amount_text), "%lu %s", static_cast<unsigned long>(transfer_amount), CURRENCY_NAME);
    lv_obj_t *amount = lv_label_create(panel); lv_label_set_text(amount, amount_text); lv_obj_set_style_text_font(amount, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(amount, lv_color_hex(PURPLE), 0); lv_obj_set_width(amount, 300); lv_obj_align(amount, LV_ALIGN_TOP_LEFT, 46, 132);
    create_transfer_button(panel, 46, 184, 100, 40, "+5", transfer_amount_event, 5, true, ButtonVariant::PRIMARY);
    create_transfer_button(panel, 158, 184, 100, 40, "+10", transfer_amount_event, 10, true, ButtonVariant::PRIMARY);
    create_transfer_button(panel, 270, 184, 100, 40, "-5", transfer_amount_event, -5, true, ButtonVariant::DANGER);
    create_transfer_button(panel, 382, 184, 100, 40, "-10", transfer_amount_event, -10, true, ButtonVariant::DANGER);
    create_transfer_button(panel, 46, 234, 210, 40, "OTRA CANTIDAD", transfer_keypad_event, -4);
    const bool can_continue = transfer_amount > 0;
    create_transfer_button(panel, 482, 234, 180, 40, "CONTINUAR", transfer_continue_event, 0, can_continue, ButtonVariant::PRIMARY);
    transfer_feedback_label = lv_label_create(panel); lv_label_set_text(transfer_feedback_label, transfer_balance_warning ? "La salida supera el saldo disponible." : ""); lv_obj_set_style_text_font(transfer_feedback_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(transfer_feedback_label, lv_color_hex(ORANGE), 0); lv_obj_set_width(transfer_feedback_label, 420); lv_obj_align(transfer_feedback_label, LV_ALIGN_TOP_LEFT, 46, 162);
    create_back_button(screen);
}

void create_transfer_screen(lv_obj_t *screen)
{
    create_arcade_transfer_screen(screen);
    return;
    char transfer_title[48]; snprintf(transfer_title, sizeof(transfer_title), "Transferir %s", CURRENCY_NAME);
    create_student_topbar(screen, transfer_title, false, false);
    const Student *sender = getStudentById(transfer_sender_id ? transfer_sender_id : (selected_student ? selected_student->student_id : 0));
    const Student *receiver = getStudentById(transfer_receiver_id);
    if (!transfer_receiver_detected || receiver == nullptr) {
        lv_obj_t *panel = make_content_panel(screen, 40, 120, 720, 276, 0xF7FBFF);
        lv_obj_t *title = lv_label_create(panel); lv_label_set_text(title, "Tu saldo"); lv_obj_set_style_text_font(title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(title, lv_color_hex(MUTED), 0); lv_obj_align(title, LV_ALIGN_TOP_LEFT, 28, 22);
        char balance_text[40]; snprintf(balance_text, sizeof(balance_text), "%ld %s", static_cast<long>(getStudentBalance()), CURRENCY_NAME);
        lv_obj_t *balance = lv_label_create(panel); lv_label_set_text(balance, balance_text); lv_obj_set_style_text_font(balance, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(balance, lv_color_hex(INK), 0); lv_obj_align(balance, LV_ALIGN_TOP_LEFT, 28, 54);
        lv_obj_t *icon = make_shape(panel, 108, 72, 0xDDF3FF, 16); lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 44, 112); lv_obj_t *stripe = make_shape(icon, 108, 10, BLUE, 0); lv_obj_align(stripe, LV_ALIGN_TOP_MID, 0, 15); lv_obj_t *icon_text = lv_label_create(icon); lv_label_set_text(icon_text, "NFC"); lv_obj_set_style_text_font(icon_text, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(icon_text, lv_color_hex(INK), 0); lv_obj_center(icon_text);
        lv_obj_t *hint = lv_label_create(panel); lv_label_set_text(hint, "Acerca la tarjeta del compañero"); lv_obj_set_style_text_font(hint, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(hint, lv_color_hex(INK), 0); lv_obj_align(hint, LV_ALIGN_TOP_LEFT, 230, 116);
        create_transfer_button(panel, 230, 164, 430, 44, "SIMULAR TARJETA RECEPTOR", transfer_receiver_event);
    } else {
        lv_obj_t *panel = make_content_panel(screen, 40, 120, 720, 276, 0xF7FBFF);
        create_transfer_profile(panel, 46, "DE", sender, 0xDDF3FF); create_transfer_profile(panel, 374, "PARA", receiver, 0xE4F7EC);
        lv_obj_t *amount_title = lv_label_create(panel); lv_label_set_text(amount_title, "CANTIDAD A TRANSFERIR"); lv_obj_set_style_text_font(amount_title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(amount_title, lv_color_hex(MUTED), 0); lv_obj_align(amount_title, LV_ALIGN_TOP_LEFT, 46, 108);
        char amount_text[40]; snprintf(amount_text, sizeof(amount_text), "%lu %s", static_cast<unsigned long>(transfer_amount), CURRENCY_NAME);
        lv_obj_t *amount = lv_label_create(panel); lv_label_set_text(amount, amount_text); lv_obj_set_style_text_font(amount, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(amount, lv_color_hex(PURPLE), 0); lv_obj_set_width(amount, 300); lv_obj_set_style_text_align(amount, LV_TEXT_ALIGN_LEFT, 0); lv_obj_align(amount, LV_ALIGN_TOP_LEFT, 46, 132);
        create_transfer_button(panel, 46, 184, 100, 38, "+5", transfer_amount_event, 5); create_transfer_button(panel, 158, 184, 100, 38, "+10", transfer_amount_event, 10); create_transfer_button(panel, 270, 184, 100, 38, "-5", transfer_amount_event, -5); create_transfer_button(panel, 382, 184, 100, 38, "-10", transfer_amount_event, -10);
        create_transfer_button(panel, 46, 228, 210, 38, "OTRA CANTIDAD", transfer_keypad_event, -4);
        const bool can_continue = transfer_amount > 0;
        create_transfer_button(panel, 482, 228, 180, 38, "CONTINUAR", transfer_continue_event, 0, can_continue);
        transfer_feedback_label = lv_label_create(panel); lv_label_set_text(transfer_feedback_label, transfer_balance_warning ? "No puedes transferir más de tu saldo." : ""); lv_obj_set_style_text_font(transfer_feedback_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(transfer_feedback_label, lv_color_hex(ORANGE), 0); lv_obj_set_width(transfer_feedback_label, 420); lv_obj_align(transfer_feedback_label, LV_ALIGN_TOP_LEFT, 46, 164);
    }
    create_back_button(screen);
}

void create_arcade_transfer_keypad_screen(lv_obj_t *screen)
{
    const bool account_entry = account_entry_keypad_active;
    create_student_topbar(screen, "Otra cantidad", false, false);
    lv_obj_t *panel = make_content_panel(screen, 18, 108, 764, 300, 0xF7FBFF);
    char *const input_buffer = account_entry ? account_entry_keypad_buffer : transfer_keypad_buffer;
    transfer_keypad_input_label = lv_label_create(panel); lv_label_set_text(transfer_keypad_input_label, input_buffer[0] ? input_buffer : "0"); lv_obj_set_style_text_font(transfer_keypad_input_label, &lv_font_montserrat_30, 0); lv_obj_set_style_text_color(transfer_keypad_input_label, lv_color_hex(account_entry ? GREEN : PURPLE), 0); lv_obj_set_width(transfer_keypad_input_label, 740); lv_obj_set_style_text_align(transfer_keypad_input_label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(transfer_keypad_input_label, LV_ALIGN_TOP_MID, 0, 6);
    const char *feedback = account_entry ? account_entry_feedback_text : (transfer_balance_warning ? "No puedes transferir más de tu saldo." : "");
    transfer_feedback_label = lv_label_create(panel); lv_label_set_text(transfer_feedback_label, feedback); lv_obj_set_style_text_font(transfer_feedback_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(transfer_feedback_label, lv_color_hex(ORANGE), 0); lv_obj_set_width(transfer_feedback_label, 740); lv_obj_set_style_text_align(transfer_feedback_label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(transfer_feedback_label, LV_ALIGN_TOP_MID, 0, 48);
    const char *digits[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    for (int i = 0; i < 10; ++i) {
        const int row = i < 9 ? i / 3 : 3;
        const int col = i < 9 ? i % 3 : 1;
        const int x = 47 + col * 115;
        const int y = 76 + row * 52;
        create_transfer_button(panel, x, y, 105, 46, digits[i], transfer_keypad_event, i + 1 == 10 ? 0 : i + 1);
    }
    create_transfer_button(panel, 450, 232, 95, 46, "BORRAR", transfer_keypad_event, -1);
    create_transfer_button(panel, 554, 232, 95, 46, "ACEPTAR", transfer_keypad_event, -2);
    create_transfer_button(panel, 658, 232, 95, 46, "CANCELAR", transfer_keypad_event, -3);
    if (account_entry) create_action_back_button(screen, transfer_cancel_event);
}

void create_transfer_keypad_screen(lv_obj_t *screen)
{
    create_arcade_transfer_keypad_screen(screen);
    return;
    create_student_topbar(screen, "Otra cantidad", false, false);
    lv_obj_t *panel = make_content_panel(screen, 100, 112, 600, 300, 0xF7FBFF);
    transfer_keypad_input_label = lv_label_create(panel); lv_label_set_text(transfer_keypad_input_label, transfer_keypad_buffer[0] ? transfer_keypad_buffer : "0"); lv_obj_set_style_text_font(transfer_keypad_input_label, &lv_font_montserrat_30, 0); lv_obj_set_style_text_color(transfer_keypad_input_label, lv_color_hex(PURPLE), 0); lv_obj_set_width(transfer_keypad_input_label, 560); lv_obj_set_style_text_align(transfer_keypad_input_label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(transfer_keypad_input_label, LV_ALIGN_TOP_MID, 0, 16);
    transfer_feedback_label = lv_label_create(panel); lv_label_set_text(transfer_feedback_label, transfer_balance_warning ? "No puedes transferir más de tu saldo." : ""); lv_obj_set_style_text_font(transfer_feedback_label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(transfer_feedback_label, lv_color_hex(ORANGE), 0); lv_obj_set_width(transfer_feedback_label, 560); lv_obj_set_style_text_align(transfer_feedback_label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(transfer_feedback_label, LV_ALIGN_TOP_MID, 0, 204);
    const char *digits[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    for (int i = 0; i < 10; ++i) { const int row = i < 9 ? i / 3 : 3; const int col = i < 9 ? i % 3 : 1; create_transfer_button(panel, 150 + col * 82, 62 + row * 42, 68, 34, digits[i], transfer_keypad_event, i + 1 == 10 ? 0 : i + 1); }
    create_transfer_button(panel, 70, 236, 130, 38, "BORRAR", transfer_keypad_event, -1); create_transfer_button(panel, 235, 236, 130, 38, "ACEPTAR", transfer_keypad_event, -2); create_transfer_button(panel, 400, 236, 130, 38, "CANCELAR", transfer_keypad_event, -3);
}

void create_arcade_transfer_confirm_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Confirmar salida", false, false);
    const Student *sender = getStudentById(transfer_sender_id);
    StudentAccount account = {};
    const bool account_valid = storage_manager.getStudentAccount(transfer_sender_id, account) == StorageResult::STORAGE_OK;
    const int64_t current_balance = account_valid ? account.balance : 0;
    lv_obj_t *panel = make_content_panel(screen, 118, 112, 564, 282, 0xFFF4D8);
    char confirmation_title[48]; snprintf(confirmation_title, sizeof(confirmation_title), "SALIDA INDIVIDUAL DE %s", CURRENCY_NAME);
    lv_obj_t *title = lv_label_create(panel); lv_label_set_text(title, confirmation_title); lv_obj_set_style_text_font(title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(title, lv_color_hex(ORANGE), 0); lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);
    lv_obj_t *from = lv_label_create(panel); char from_text[64]; snprintf(from_text, sizeof(from_text), "Alumno: %s", student_short_name(sender)); lv_label_set_text(from, from_text); lv_obj_set_style_text_font(from, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(from, lv_color_hex(INK), 0); lv_obj_align(from, LV_ALIGN_TOP_MID, 0, 62);
    char text[160];
    if (account_valid) snprintf(text, sizeof(text), "Salida: %lu %s\nSaldo actual: %lld %s\nSaldo después: %lld %s", static_cast<unsigned long>(transfer_amount), CURRENCY_NAME, static_cast<long long>(current_balance), CURRENCY_NAME, static_cast<long long>(current_balance - static_cast<int64_t>(transfer_amount)), CURRENCY_NAME);
    else snprintf(text, sizeof(text), "Saldo persistente no disponible.\nNo se puede confirmar la salida.");
    lv_obj_t *details = lv_label_create(panel); lv_label_set_text(details, text); lv_obj_set_style_text_font(details, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(details, lv_color_hex(INK), 0); lv_obj_set_style_text_align(details, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_width(details, 480); lv_obj_align(details, LV_ALIGN_TOP_MID, 0, 116);
    if (movement_feedback_text[0] != '\0') {
        lv_obj_t *feedback = lv_label_create(panel); lv_label_set_text(feedback, movement_feedback_text); lv_obj_set_style_text_font(feedback, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(feedback, lv_color_hex(ORANGE), 0); lv_obj_set_style_text_align(feedback, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_width(feedback, 480); lv_obj_align(feedback, LV_ALIGN_TOP_MID, 0, 184);
    }
    create_transfer_button(panel, 72, 222, 190, 42, "CONFIRMAR", transfer_confirm_event, 1);
    create_transfer_button(panel, 302, 222, 190, 42, "CANCELAR", transfer_cancel_event, 0);
    create_back_button(screen);
}

void create_transfer_confirm_screen(lv_obj_t *screen)
{
    create_arcade_transfer_confirm_screen(screen);
    return;
    create_student_topbar(screen, "Confirmar transferencia", false, false);
    const Student *sender = getStudentById(transfer_sender_id); const Student *receiver = getStudentById(transfer_receiver_id);
    lv_obj_t *panel = make_content_panel(screen, 90, 116, 620, 292, 0xFFF4D8);
    char text[240]; snprintf(text, sizeof(text), "De: %s\nPara: %s\n\nCantidad: %lu %s\nSaldo actual: %ld %s\nSaldo después: %ld %s", student_short_name(sender), student_short_name(receiver), static_cast<unsigned long>(transfer_amount), CURRENCY_NAME, static_cast<long>(getStudentBalance()), CURRENCY_NAME, static_cast<long>(getStudentBalance() - transfer_amount), CURRENCY_NAME);
    lv_obj_t *label = lv_label_create(panel); lv_label_set_text(label, text); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0); lv_obj_align(label, LV_ALIGN_TOP_LEFT, 34, 28);
    create_transfer_button(panel, 86, 222, 190, 42, "CONFIRMAR", transfer_confirm_event, 1); create_transfer_button(panel, 344, 222, 190, 42, "CANCELAR", transfer_cancel_event, 0);
}

void create_arcade_transfer_result_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Movimiento local", false, false);
    lv_obj_t *panel = make_content_panel(screen, 150, 126, 500, 246, 0xE4F7EC);
    lv_obj_t *title = lv_label_create(panel); lv_label_set_text(title, "MOVIMIENTO GUARDADO EN LITTLEFS"); lv_obj_set_style_text_font(title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(title, lv_color_hex(GREEN), 0); lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 18);
    char name_fallback[40];
    const char *student_name = movement_student_display_name(
        saved_movement_student_id, name_fallback, sizeof(name_fallback));
    const char *reload_status = saved_movement_reload_failed
                                    ? "\nNo se pudo releer el registro"
                                    : "";
    char text[224]; snprintf(text, sizeof(text), "%s\nSalida: -%lu %s\nSaldo actual: %lld %s\nID: %llu  |  Movimientos: %u\nPendiente de sincronizacion%s", student_name, static_cast<unsigned long>(transfer_amount), CURRENCY_NAME, static_cast<long long>(saved_movement_balance), CURRENCY_NAME, static_cast<unsigned long long>(saved_movement_id), static_cast<unsigned>(saved_movement_count), reload_status);
    lv_obj_t *label = lv_label_create(panel); lv_label_set_text(label, text); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0); lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_width(label, 440); lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 72);
    create_transfer_button(panel, 120, 178, 260, 42, "VOLVER AL INICIO", transfer_cancel_event, 0);
}

void create_transfer_result_screen(lv_obj_t *screen)
{
    create_arcade_transfer_result_screen(screen);
    return;
    create_student_topbar(screen, "Transferencia demo", false, false);
    const Student *sender = getStudentById(transfer_sender_id); const Student *receiver = getStudentById(transfer_receiver_id);
    lv_obj_t *panel = make_content_panel(screen, 120, 132, 560, 220, 0xE4F7EC);
    lv_obj_t *title = lv_label_create(panel); lv_label_set_text(title, "TRANSFERENCIA DEMO"); lv_obj_set_style_text_font(title, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(title, lv_color_hex(GREEN), 0); lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 28);
    char text[120]; snprintf(text, sizeof(text), "%s  ->  %s\n%lu %s\n\nSimulación completada", student_short_name(sender), student_short_name(receiver), static_cast<unsigned long>(transfer_amount), CURRENCY_NAME);
    lv_obj_t *label = lv_label_create(panel); lv_label_set_text(label, text); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0); lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_width(label, 480); lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 74);
    create_transfer_button(panel, 150, 164, 260, 42, "VOLVER AL INICIO", transfer_cancel_event, 0);
}

void create_account_entry_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Registrar entrada", false, false);
    lv_obj_t *panel = make_content_panel(screen, 24, 112, 752, 282, theme_palette().surface);
    const char *name = selected_student ? student_short_name(selected_student) : "Alumno no disponible";
    lv_obj_t *student = lv_label_create(panel); lv_label_set_text(student, name);
    lv_obj_set_style_text_font(student, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(student, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_align(student, LV_ALIGN_TOP_LEFT, 28, 18);
    char grade_text[32];
    snprintf(grade_text, sizeof(grade_text), "%u.\xC2\xBA %s",
             selected_student ? selected_student->grade : 0,
             selected_student && selected_student->group ? selected_student->group : "");
    lv_obj_t *grade = lv_label_create(panel); lv_label_set_text(grade, grade_text);
    lv_obj_set_style_text_font(grade, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(grade, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_align(grade, LV_ALIGN_TOP_LEFT, 28, 46);

    StudentAccount account = {};
    const bool account_available = selected_student && storage_manager.isReady() &&
        storage_manager.getStudentAccount(selected_student->student_id, account) == StorageResult::STORAGE_OK;
    char balance_text[64];
    if (account_available) snprintf(balance_text, sizeof(balance_text), "Saldo actual: %lld %s", static_cast<long long>(account.balance), CURRENCY_NAME);
    else snprintf(balance_text, sizeof(balance_text), "Saldo no disponible");
    lv_obj_t *balance = lv_label_create(panel); lv_label_set_text(balance, balance_text);
    lv_obj_set_style_text_font(balance, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(balance, lv_color_hex(account_available ? theme_palette().secondary_text : ORANGE), 0);
    lv_obj_align(balance, LV_ALIGN_TOP_RIGHT, -28, 22);

    char amount_text[64];
    snprintf(amount_text, sizeof(amount_text), "Entrada seleccionada: +%lu %s",
             static_cast<unsigned long>(account_entry_amount), CURRENCY_NAME);
    lv_obj_t *amount = lv_label_create(panel); lv_label_set_text(amount, amount_text);
    lv_obj_set_style_text_font(amount, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(amount, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_align(amount, LV_ALIGN_TOP_LEFT, 28, 94);

    constexpr lv_coord_t QUICK_W = 112;
    create_transfer_button(panel, 28, 142, QUICK_W, 44, "+5", account_entry_amount_event, 5, true, ButtonVariant::PRIMARY);
    create_transfer_button(panel, 152, 142, QUICK_W, 44, "+10", account_entry_amount_event, 10, true, ButtonVariant::PRIMARY);
    create_transfer_button(panel, 276, 142, QUICK_W, 44, "+20", account_entry_amount_event, 20, true, ButtonVariant::PRIMARY);
    create_transfer_button(panel, 400, 142, QUICK_W, 44, "+50", account_entry_amount_event, 50, true, ButtonVariant::PRIMARY);
    create_transfer_button(panel, 28, 202, 190, 44, "OTRA CANTIDAD", account_entry_amount_event, -4,
                           account_available, ButtonVariant::SECONDARY);
    const bool can_continue = account_available && account_entry_amount > 0 && account_entry_amount <= MAX_SINGLE_CREDIT;
    create_transfer_button(panel, 548, 202, 176, 44, "CONTINUAR", account_entry_continue_event, 0,
                           can_continue, ButtonVariant::PRIMARY);
    if (account_entry_feedback_text[0]) {
        lv_obj_t *feedback = lv_label_create(panel); lv_label_set_text(feedback, account_entry_feedback_text);
        lv_obj_set_style_text_font(feedback, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(feedback, lv_color_hex(ORANGE), 0);
        lv_obj_set_width(feedback, 320); lv_label_set_long_mode(feedback, LV_LABEL_LONG_WRAP);
        lv_obj_align(feedback, LV_ALIGN_TOP_LEFT, 232, 204);
    }
    create_back_button(screen);
}

void create_account_entry_confirm_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Confirmar entrada", false, false);
    lv_obj_t *panel = make_content_panel(screen, 118, 112, 564, 282, theme_palette().surface);
    const char *name = selected_student ? student_short_name(selected_student) : "Alumno no disponible";
    char title_text[96];
    snprintf(title_text, sizeof(title_text), "Agregar %lu %s a %s",
             static_cast<unsigned long>(account_entry_amount), CURRENCY_NAME, name);
    lv_obj_t *title = lv_label_create(panel); lv_label_set_text(title, title_text);
    lv_obj_set_style_text_font(title, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_width(title, 500); lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 24);

    StudentAccount account = {};
    const bool account_available = selected_student && storage_manager.isReady() &&
        storage_manager.getStudentAccount(selected_student->student_id, account) == StorageResult::STORAGE_OK;
    const bool balance_safe = account_available && account_entry_amount > 0 &&
        account_entry_amount <= MAX_SINGLE_CREDIT && account.balance <= MAX_ACCOUNT_BALANCE - account_entry_amount;
    char details_text[144];
    if (balance_safe) {
        snprintf(details_text, sizeof(details_text), "Saldo actual: %lld %s\nNuevo saldo: %lld %s",
                 static_cast<long long>(account.balance), CURRENCY_NAME,
                 static_cast<long long>(account.balance + account_entry_amount), CURRENCY_NAME);
    } else {
        snprintf(details_text, sizeof(details_text), "%s",
                 account_available ? "La cantidad supera el limite permitido." : "Cuenta no disponible.");
    }
    lv_obj_t *details = lv_label_create(panel); lv_label_set_text(details, details_text);
    lv_obj_set_style_text_font(details, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(details, lv_color_hex(theme_palette().secondary_text), 0);
    lv_obj_set_style_text_align(details, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(details, 500); lv_obj_align(details, LV_ALIGN_TOP_MID, 0, 94);
    if (account_entry_feedback_text[0]) {
        lv_obj_t *feedback = lv_label_create(panel); lv_label_set_text(feedback, account_entry_feedback_text);
        lv_obj_set_style_text_font(feedback, &banco_escolar_font_16, 0);
        lv_obj_set_style_text_color(feedback, lv_color_hex(ORANGE), 0);
        lv_obj_set_width(feedback, 500); lv_obj_set_style_text_align(feedback, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(feedback, LV_LABEL_LONG_WRAP); lv_obj_align(feedback, LV_ALIGN_TOP_MID, 0, 158);
    }
    account_entry_confirm_button = create_transfer_button(panel, 76, 218, 190, 42,
        "CONFIRMAR", account_entry_confirm_event, 0, balance_safe && !account_entry_confirmation_in_progress,
        ButtonVariant::PRIMARY);
    create_transfer_button(panel, 298, 218, 190, 42, "CANCELAR", account_entry_cancel_event, 0,
                           !account_entry_confirmation_in_progress, ButtonVariant::SECONDARY);
    create_back_button(screen);
}

void create_account_entry_result_screen(lv_obj_t *screen)
{
    create_student_topbar(screen, "Entrada registrada", false, false);
    lv_obj_t *panel = make_content_panel(screen, 150, 126, 500, 246, theme_palette().surface);
    lv_obj_t *title = lv_label_create(panel); lv_label_set_text(title, "ENTRADA GUARDADA EN LITTLEFS");
    lv_obj_set_style_text_font(title, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(GREEN), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 18);
    const Student *student = getStudentById(account_entry_student_id);
    char details_text[224];
    snprintf(details_text, sizeof(details_text), "%s\n+%lu %s registrados\nSaldo actual: %lld %s\nID: %llu | Movimientos: %u%s",
             student_short_name(student), static_cast<unsigned long>(account_entry_amount), CURRENCY_NAME,
             static_cast<long long>(account_entry_balance), CURRENCY_NAME,
             static_cast<unsigned long long>(account_entry_movement_id),
             static_cast<unsigned>(account_entry_movement_count),
             account_entry_movement_reload_failed ? "\nNo se pudo verificar la relectura" : "");
    lv_obj_t *details = lv_label_create(panel); lv_label_set_text(details, details_text);
    lv_obj_set_style_text_font(details, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_color(details, lv_color_hex(theme_palette().primary_text), 0);
    lv_obj_set_style_text_align(details, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(details, 460); lv_label_set_long_mode(details, LV_LABEL_LONG_WRAP);
    lv_obj_align(details, LV_ALIGN_TOP_MID, 0, 64);
    create_transfer_button(panel, 120, 184, 260, 42, "VOLVER AL INICIO", account_entry_done_event, 0,
                           true, ButtonVariant::PRIMARY);
}

void demo_detection_timer_cb(lv_timer_t *timer)
{
    lv_timer_del(timer); demo_detection_timer = nullptr; register_student_activity(); mostrar_pantalla(PANTALLA_ALUMNO);
}

void create_detection_screen(lv_obj_t *screen)
{
    lv_obj_t *panel = lv_obj_create(screen); lv_obj_remove_style_all(panel); lv_obj_set_size(panel, 520, 280); set_panel_style(panel, lv_color_hex(0xE8F7FF), 30); lv_obj_center(panel);
    lv_obj_t *ring = make_shape(panel, 108, 108, SKY); lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0); lv_obj_set_style_border_width(ring, 6, 0); lv_obj_set_style_border_color(ring, lv_color_hex(BLUE), 0); lv_obj_align(ring, LV_ALIGN_TOP_MID, 0, 28);
    char greeting[96]; snprintf(greeting, sizeof(greeting), "\xC2\xA1" "Buenos d\xC3\xAD" "as, %s!", selected_student->preferred_name ? selected_student->preferred_name : selected_student->name);
    lv_obj_t *label = lv_label_create(panel); lv_label_set_text(label, greeting); lv_obj_set_style_text_font(label, &banco_escolar_font_16, 0); lv_obj_set_style_text_color(label, lv_color_hex(INK), 0); lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -72);
    label = lv_label_create(panel); lv_label_set_text(label, "Entrada registrada"); lv_obj_set_style_text_color(label, lv_color_hex(GREEN), 0); lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -42);
    char date_text[48];
    char time_text[16];
    obtener_texto_fecha_hora(date_text, sizeof(date_text), time_text, sizeof(time_text));
    label = lv_label_create(panel); lv_label_set_text(label, time_text); lv_obj_set_style_text_color(label, lv_color_hex(PURPLE), 0); lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -16);
    demo_detection_timer = lv_timer_create(demo_detection_timer_cb, 1000, nullptr);
}

bool is_back_navigation(Pantalla from, Pantalla to)
{
    if (to == PANTALLA_ALUMNO) {
        return from == PANTALLA_CUENTA || from == PANTALLA_PROGRESO ||
               from == PANTALLA_METAS || from == PANTALLA_LOGROS ||
               from == PANTALLA_TRANSFER_RESULTADO || from == PANTALLA_ACCOUNT_ENTRY_RESULT;
    }
    if (to == PANTALLA_CUENTA) return from == PANTALLA_HISTORIAL;
    if (to == PANTALLA_PROGRESO) {
        return from == PANTALLA_FLUIDEZ || from == PANTALLA_DICTADO;
    }
    if (to == PANTALLA_TRANSFERIR) {
        return from == PANTALLA_TRANSFER_TECLADO || from == PANTALLA_TRANSFER_CONFIRMAR;
    }
    if (to == PANTALLA_ACCOUNT_ENTRY) {
        return from == PANTALLA_TRANSFER_TECLADO || from == PANTALLA_ACCOUNT_ENTRY_CONFIRM;
    }
    if (to == PANTALLA_CONFIGURACION) return from == PANTALLA_MASTER_MENU;
    if (to == PANTALLA_MASTER_MENU) return from == PANTALLA_ACTIVITY_SETUP ||
        from == PANTALLA_ACTIVITY_READY || from == PANTALLA_ACTIVITY_SESSIONS;
    if (to == PANTALLA_ACTIVITY_SETUP) {
        return from == PANTALLA_ACTIVITY_STUDENTS || from == PANTALLA_ACTIVITY_KEYPAD ||
               from == PANTALLA_ACTIVITY_READY;
    }
    return false;
}

void mostrar_pantalla(Pantalla pantalla)
{
    if (transition_in_progress) return;
    if (pantalla == PANTALLA_ESPERA) {
        teacher_session = false; link_card_mode = false; change_code_mode = false;
        session_student_id = 0;
    }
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
        case PANTALLA_ALUMNO_TRANSFERIR: create_student_session_screen(next_screen, pantalla); break;
        case PANTALLA_DETECCION: create_detection_screen(next_screen); break;
        case PANTALLA_ALUMNO: create_student_home(next_screen); break;
        case PANTALLA_CUENTA: create_account_screen(next_screen); break;
        case PANTALLA_HISTORIAL: create_movement_history_screen(next_screen); break;
        case PANTALLA_PROGRESO: create_progress_screen(next_screen); break;
        case PANTALLA_FLUIDEZ: create_fluency_screen(next_screen); break;
        case PANTALLA_DICTADO: create_dictation_screen(next_screen); break;
        case PANTALLA_METAS: create_goals_screen(next_screen); break;
        case PANTALLA_LOGROS: create_achievements_screen(next_screen); break;
        case PANTALLA_ENTRADA: create_detection_screen(next_screen); break;
        case PANTALLA_CONFIGURACION: create_config_screen(next_screen); break;
        case PANTALLA_WIFI_REDES: create_wifi_network_screen(next_screen); break;
        case PANTALLA_WIFI_PASSWORD: create_wifi_password_screen(next_screen); break;
        case PANTALLA_WIFI_PROGRESS: create_wifi_progress_screen(next_screen); break;
        case PANTALLA_WIFI_RESULT: create_wifi_result_screen(next_screen); break;
        case PANTALLA_WIFI_OLVIDAR: create_wifi_forget_screen(next_screen); break;
        case PANTALLA_STORAGE_LOCAL: create_storage_screen(next_screen); break;
        case PANTALLA_STORAGE_CONFIRMAR: create_storage_confirmation_screen(next_screen, false); break;
        case PANTALLA_STORAGE_CONFIRMAR_FINAL: create_storage_confirmation_screen(next_screen, true); break;
        case PANTALLA_TRANSFERIR: create_transfer_screen(next_screen); break;
        case PANTALLA_TRANSFER_TECLADO: create_transfer_keypad_screen(next_screen); break;
        case PANTALLA_TRANSFER_CONFIRMAR: create_transfer_confirm_screen(next_screen); break;
        case PANTALLA_TRANSFER_RESULTADO: create_transfer_result_screen(next_screen); break;
        case PANTALLA_ACCOUNT_ENTRY: create_account_entry_screen(next_screen); break;
        case PANTALLA_ACCOUNT_ENTRY_CONFIRM: create_account_entry_confirm_screen(next_screen); break;
        case PANTALLA_ACCOUNT_ENTRY_RESULT: create_account_entry_result_screen(next_screen); break;
        case PANTALLA_MASTER_MENU: create_master_menu_screen(next_screen); break;
        case PANTALLA_ACTIVITY_SETUP: create_activity_setup_screen(next_screen); break;
        case PANTALLA_ACTIVITY_STUDENTS: create_activity_students_screen(next_screen); break;
        case PANTALLA_ACTIVITY_KEYPAD: create_activity_keypad_screen(next_screen); break;
        case PANTALLA_ACTIVITY_READY: create_activity_ready_screen(next_screen); break;
        case PANTALLA_ACTIVITY_SESSIONS: create_activity_sessions_screen(next_screen); break;
        case PANTALLA_ACTIVITY_DETAIL: create_activity_detail_screen(next_screen); break;
        case PANTALLA_ACTIVITY_CLAIM: create_activity_claim_screen(next_screen); break;
        case PANTALLA_ACTIVITY_CLAIM_CONFIRM: create_activity_claim_confirm_screen(next_screen); break;
        case PANTALLA_ACTIVITY_CLAIMS: create_activity_claims_screen(next_screen); break;
    }
    if (access_screen) banco_ui::refresh_button_contrast(next_screen);
    if (access_screen) add_top_clock(next_screen);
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
        const bool disconnected_without_attempt =
            wifi_state == WiFiState::DISCONNECTED && elapsed >= 800;
        const bool connection_timeout = elapsed >= 13000;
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
        } else if (wifi_state == WiFiState::ERROR || disconnected_without_attempt ||
                   connection_timeout) {
            set_boot_progress(76, "Wi-Fi no disponible; continuando");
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
    boot_detail_label = nullptr;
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
    lv_obj_set_width(box, 520);
    lv_obj_set_style_text_font(box, &banco_escolar_font_16, 0);
    lv_obj_set_style_text_align(box, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(box, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(0x1F2A44), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(box, 12, 0);
    lv_obj_set_style_pad_all(box, 12, 0);
    lv_obj_align(box, LV_ALIGN_BOTTOM_MID, 0, -72);
    lv_obj_del_delayed(box, 3000);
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
    Serial.println("BANCO ESCOLAR");
    Serial.println("Sistema iniciado");
    Serial.print("Serial: ");
    Serial.print(SERIAL_BAUD_RATE);
    Serial.println(" baudios");
    Serial.println("================================");
    set_boot_progress(5, "Consola serial iniciada");
    time_manager.begin();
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

