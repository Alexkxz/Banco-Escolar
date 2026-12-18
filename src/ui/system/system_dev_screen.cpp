#include "system_dev_screen.h"

#include <new>
#include <stdint.h>
#include <string.h>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;

const char *const WEEKDAYS[7] = {"lunes", "martes", "miércoles", "jueves", "viernes", "sábado", "domingo"};
constexpr int8_t DEFAULT_HOUR = 20; // valor de arranque razonable al tocar +/- desde «Sin definir»
constexpr int8_t DEFAULT_WEEKDAY = 6; // domingo
constexpr uint8_t MAX_BACKUPS = 14;

const char *const LABEL_DATA = "Respaldar datos ahora";
const char *const LABEL_CONFIG = "Respaldar configuración ahora";
const char *const LABEL_VERIFY = "Verificar último respaldo";
const char *const LABEL_BUSY = "Trabajando...";

enum Code : uint8_t {
    C_BACK, C_DATA, C_CONFIG, C_VERIFY, C_TAB, C_DAILY_SW, C_WEEKLY_SW,
    C_D_HOUR, C_D_MIN, C_W_DAY, C_W_HOUR, C_W_MIN
};

struct DevState {
    SystemDevActions actions{nullptr, nullptr};
    SystemBackupSettings settings{};
    bool busy = false;

    lv_obj_t *groups[2] = {};
    lv_obj_t *tabs[2] = {};
    lv_obj_t *back = nullptr;
    lv_obj_t *version = nullptr;

    // Pestaña «Estado y botones»
    lv_obj_t *last_daily = nullptr;
    lv_obj_t *result = nullptr;
    lv_obj_t *count = nullptr;
    lv_obj_t *last_weekly = nullptr;
    lv_obj_t *pending = nullptr;
    lv_obj_t *btn_data = nullptr;
    lv_obj_t *btn_config = nullptr;
    lv_obj_t *btn_verify = nullptr;

    // Pestaña «Horarios»
    lv_obj_t *daily_switch = nullptr;
    lv_obj_t *daily_state = nullptr;
    lv_obj_t *daily_hint = nullptr;
    lv_obj_t *daily_time = nullptr;
    lv_obj_t *weekly_switch = nullptr;
    lv_obj_t *weekly_state = nullptr;
    lv_obj_t *weekly_hint = nullptr;
    lv_obj_t *weekly_day = nullptr;
    lv_obj_t *weekly_time = nullptr;
};

const lv_obj_flag_t NOT_INTERACTIVE = static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h, uint32_t color, uint32_t pressed)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    return button;
}

lv_obj_t *add_card(lv_obj_t *parent, lv_coord_t y, lv_coord_t h, uint32_t border)
{
    lv_obj_t *card = create_panel(parent, 752, h);
    lv_obj_set_pos(card, 24, y);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

lv_obj_t *add_group(lv_obj_t *screen)
{
    lv_obj_t *group = lv_obj_create(screen);
    lv_obj_remove_style_all(group);
    lv_obj_set_size(group, 800, 292);
    lv_obj_set_pos(group, 0, 80);
    lv_obj_clear_flag(group, NOT_INTERACTIVE);
    return group;
}

// Cambia el texto solo si es distinto: evita repintar cada segundo sin necesidad.
void set_text(lv_obj_t *label, const char *text)
{
    if (label == nullptr) return;
    if (text == nullptr) text = "-";
    const char *current = lv_label_get_text(label);
    if (current == nullptr || strcmp(current, text) != 0) lv_label_set_text(label, text);
}

void set_visible(lv_obj_t *obj, bool visible)
{
    if (obj == nullptr) return;
    if (visible) lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

void set_enabled(lv_obj_t *obj, bool enabled)
{
    if (obj == nullptr) return;
    if (enabled) lv_obj_clear_state(obj, LV_STATE_DISABLED);
    else lv_obj_add_state(obj, LV_STATE_DISABLED);
}

void format_time(char *out, size_t size, int8_t hour, int8_t minute)
{
    if (hour < 0) lv_snprintf(out, size, "Sin definir");
    else lv_snprintf(out, size, "%02d:%02d", hour, minute < 0 ? 0 : minute);
}

bool daily_defined(const SystemBackupSettings &v) { return v.daily_hour >= 0; }
bool weekly_defined(const SystemBackupSettings &v) { return v.weekly_weekday >= 0 && v.weekly_hour >= 0; }

// Refleja los ajustes en los controles; no avisa a nadie.
void refresh_settings(DevState *s)
{
    SystemBackupSettings &v = s->settings;
    if (v.daily_hour >= 0 && v.daily_minute < 0) v.daily_minute = 0;
    if (v.weekly_hour >= 0 && v.weekly_minute < 0) v.weekly_minute = 0;
    const bool daily_ok = daily_defined(v);
    const bool weekly_ok = weekly_defined(v);
    // Mientras el horario no esté definido no se puede activar el respaldo.
    if (!daily_ok) v.daily_enabled = false;
    if (!weekly_ok) v.weekly_enabled = false;

    char text[24];
    format_time(text, sizeof(text), v.daily_hour, v.daily_minute);
    set_text(s->daily_time, text);
    format_time(text, sizeof(text), v.weekly_hour, v.weekly_minute);
    set_text(s->weekly_time, text);
    set_text(s->weekly_day, v.weekly_weekday >= 0 ? WEEKDAYS[v.weekly_weekday % 7] : "Sin día");

    if (v.daily_enabled) lv_obj_add_state(s->daily_switch, LV_STATE_CHECKED);
    else lv_obj_clear_state(s->daily_switch, LV_STATE_CHECKED);
    if (v.weekly_enabled) lv_obj_add_state(s->weekly_switch, LV_STATE_CHECKED);
    else lv_obj_clear_state(s->weekly_switch, LV_STATE_CHECKED);
    set_enabled(s->daily_switch, daily_ok);
    set_enabled(s->weekly_switch, weekly_ok);
    set_visible(s->daily_hint, !daily_ok);
    set_visible(s->weekly_hint, !weekly_ok);
    set_text(s->daily_state, v.daily_enabled ? "Activo" : "Apagado");
    set_text(s->weekly_state, v.weekly_enabled ? "Activo" : "Apagado");
}

void refresh_buttons(DevState *s)
{
    lv_obj_t *const buttons[3] = {s->btn_data, s->btn_config, s->btn_verify};
    const char *const labels[3] = {LABEL_DATA, LABEL_CONFIG, LABEL_VERIFY};
    for (int i = 0; i < 3; ++i) {
        if (buttons[i] == nullptr) continue;
        set_enabled(buttons[i], !s->busy);
        set_text(lv_obj_get_child(buttons[i], 0), s->busy ? LABEL_BUSY : labels[i]);
    }
}

void apply_info(DevState *s, const SystemDevInfo &info)
{
    set_text(s->last_daily, info.last_daily != nullptr ? info.last_daily : "Nunca");
    const char *result = info.last_result != nullptr ? info.last_result : "-";
    set_text(s->result, result);
    lv_obj_set_style_text_color(s->result, lv_color_hex(info.last_result_ok ? COLOR_GREEN : COLOR_RED), 0);
    char text[24];
    lv_snprintf(text, sizeof(text), "%u de %u", static_cast<unsigned>(info.backup_count), static_cast<unsigned>(MAX_BACKUPS));
    set_text(s->count, text);
    set_text(s->last_weekly, info.last_weekly != nullptr ? info.last_weekly : "Nunca");

    const bool pending = info.pending_text != nullptr && info.pending_text[0] != '\0';
    if (pending) set_text(s->pending, info.pending_text);
    set_visible(s->pending, pending);

    char build[96];
    const char *date = info.build_date != nullptr ? info.build_date : "-";
    if (info.build_version != nullptr) lv_snprintf(build, sizeof(build), "v%s · %s", info.build_version, date);
    else lv_snprintf(build, sizeof(build), "%s", date);
    set_text(s->version, build);

    s->busy = info.busy;
    refresh_buttons(s);
}

void show_tab(DevState *s, int index)
{
    for (int i = 0; i < 2; ++i) {
        const bool selected = i == index;
        set_visible(s->groups[i], selected);
        lv_obj_set_style_bg_color(s->tabs[i], lv_color_hex(selected ? BLUE_SOLID : COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
        lv_obj_set_style_text_color(s->tabs[i], lv_color_hex(selected ? 0xFFFFFF : COLOR_TEXT), LV_PART_MAIN);
    }
}

void notify_action(DevState *s, SystemDevAction action)
{
    if (s->actions.action != nullptr) s->actions.action(action, nullptr, s->actions.context);
}

void notify_settings(DevState *s)
{
    refresh_settings(s);
    if (s->actions.action != nullptr)
        s->actions.action(SystemDevAction::SETTINGS_CHANGED, &s->settings, s->actions.context);
}

// Desde «Sin definir», el primer toque en +/- pasa a un valor razonable (20:00) sin sumar el paso.
void step_hour(int8_t &hour, int8_t &minute, int delta)
{
    if (hour < 0) { hour = DEFAULT_HOUR; minute = 0; return; }
    if (minute < 0) minute = 0;
    hour = static_cast<int8_t>((hour + delta + 24) % 24);
}

void step_minute(int8_t &hour, int8_t &minute, int delta)
{
    if (hour < 0) { hour = DEFAULT_HOUR; minute = 0; return; }
    if (minute < 0) minute = 0;
    minute = static_cast<int8_t>((minute + delta + 60) % 60);
}

void dev_event(lv_event_t *event)
{
    if (event == nullptr) return;
    const lv_event_code_t event_code = lv_event_get_code(event);
    if (event_code != LV_EVENT_CLICKED && event_code != LV_EVENT_VALUE_CHANGED) return;
    lv_obj_t *target = static_cast<lv_obj_t *>(lv_event_get_target(event));
    auto *s = static_cast<DevState *>(lv_obj_get_user_data(target));
    if (s == nullptr) return;
    const uintptr_t data = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
    const uint8_t code = static_cast<uint8_t>(data >> 8);
    const int8_t extra = static_cast<int8_t>(data & 0xFF);
    SystemBackupSettings &v = s->settings;

    switch (code) {
    case C_BACK: notify_action(s, SystemDevAction::BACK); break;
    case C_DATA: if (!s->busy) notify_action(s, SystemDevAction::BACKUP_DATA_NOW); break;
    case C_CONFIG: if (!s->busy) notify_action(s, SystemDevAction::BACKUP_CONFIG_NOW); break;
    case C_VERIFY: if (!s->busy) notify_action(s, SystemDevAction::VERIFY_LAST); break;
    case C_TAB: show_tab(s, extra == 0 ? 0 : 1); break;
    case C_DAILY_SW:
        v.daily_enabled = daily_defined(v) && lv_obj_has_state(target, LV_STATE_CHECKED);
        notify_settings(s);
        break;
    case C_WEEKLY_SW:
        v.weekly_enabled = weekly_defined(v) && lv_obj_has_state(target, LV_STATE_CHECKED);
        notify_settings(s);
        break;
    case C_D_HOUR: step_hour(v.daily_hour, v.daily_minute, extra); notify_settings(s); break;
    case C_D_MIN: step_minute(v.daily_hour, v.daily_minute, extra); notify_settings(s); break;
    case C_W_DAY:
        v.weekly_weekday = v.weekly_weekday < 0 ? DEFAULT_WEEKDAY
                                                : static_cast<int8_t>((v.weekly_weekday + extra + 7) % 7);
        notify_settings(s);
        break;
    case C_W_HOUR: step_hour(v.weekly_hour, v.weekly_minute, extra); notify_settings(s); break;
    case C_W_MIN: step_minute(v.weekly_hour, v.weekly_minute, extra); notify_settings(s); break;
    default: break;
    }
}

void bind(lv_obj_t *obj, DevState *s, Code code, lv_event_code_t event_code = LV_EVENT_CLICKED, int extra = 0)
{
    lv_obj_set_user_data(obj, s);
    lv_obj_add_event_cb(obj, dev_event, event_code,
                        reinterpret_cast<void *>((static_cast<uintptr_t>(code) << 8) | (static_cast<uintptr_t>(extra) & 0xFF)));
}

void idle_timeout(void *context)
{
    auto *s = static_cast<DevState *>(context);
    if (s != nullptr) notify_action(s, SystemDevAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<DevState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    s->~DevState();
    lv_mem_free(s);
}

lv_obj_t *add_row(lv_obj_t *card, const char *caption, lv_coord_t y, lv_obj_t **value)
{
    lv_obj_t *name = create_label(card, caption, COLOR_MUTED);
    set_single_line_label(name, 340);
    lv_obj_set_pos(name, 20, y);
    *value = create_label(card, "", COLOR_TEXT);
    set_single_line_label(*value, 366);
    lv_obj_set_pos(*value, 366, y);
    return name;
}

lv_obj_t *add_action_button(lv_obj_t *parent, DevState *s, const char *text, lv_coord_t x, lv_coord_t y,
                            Code code)
{
    lv_obj_t *button = add_button(parent, text, x, y, 370, 44, BLUE_SOLID, BLUE_PRESSED);
    bind(button, s, code);
    return button;
}

void build_status_tab(DevState *s, lv_obj_t *group)
{
    lv_obj_t *card = add_card(group, 50, 136, COLOR_BLUE);
    add_row(card, "Último respaldo diario", 8, &s->last_daily);
    add_row(card, "Resultado", 34, &s->result);
    add_row(card, "Respaldos guardados", 60, &s->count);
    add_row(card, "Último respaldo semanal de configuración", 86, &s->last_weekly);
    s->pending = create_label(card, "", COLOR_GOLD);
    set_single_line_label(s->pending, 712);
    lv_obj_set_pos(s->pending, 20, 110);
    lv_obj_add_flag(s->pending, LV_OBJ_FLAG_HIDDEN);

    s->btn_data = add_action_button(group, s, LABEL_DATA, 24, 194, C_DATA);
    s->btn_config = add_action_button(group, s, LABEL_CONFIG, 406, 194, C_CONFIG);
    s->btn_verify = add_action_button(group, s, LABEL_VERIFY, 24, 244, C_VERIFY);

    // La restauración todavía no existe: el botón nunca se activa y no tiene acción.
    lv_obj_t *restore = add_button(group, "Restaurar (próximamente)", 406, 244, 370, 44,
                                   COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_state(restore, LV_STATE_DISABLED);
}

void style_switch(lv_obj_t *sw)
{
    lv_obj_set_size(sw, 70, 36);
    lv_obj_set_style_bg_color(sw, lv_color_hex(COLOR_BUTTON_DISABLED), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, lv_color_hex(COLOR_GREEN), LV_PART_INDICATOR | LV_STATE_CHECKED);
}

// Tarjeta de horario: interruptor + hora; el semanal añade el día. Devuelve la tarjeta.
void build_schedule_card(DevState *s, lv_obj_t *group, bool weekly, lv_coord_t y)
{
    lv_obj_t *card = add_card(group, y, 114, COLOR_BLUE);
    lv_obj_t *title = create_label(card, weekly ? "Respaldo semanal" : "Respaldo diario", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 250);
    lv_obj_set_pos(title, 20, 10);

    lv_obj_t *hint = create_label(card, "Define el horario para activarlo", COLOR_GOLD);
    set_single_line_label(hint, 290);
    lv_obj_set_pos(hint, 270, 16);
    lv_obj_t *state = create_label(card, "", COLOR_MUTED);
    set_single_line_label(state, 90);
    lv_obj_set_style_text_align(state, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(state, 566, 16);

    lv_obj_t *sw = lv_switch_create(card);
    style_switch(sw);
    lv_obj_set_pos(sw, 662, 8);
    bind(sw, s, weekly ? C_WEEKLY_SW : C_DAILY_SW, LV_EVENT_VALUE_CHANGED);

    // Fila de controles (y = 58)
    const lv_coord_t row = 58;
    if (weekly) {
        lv_obj_t *prev = add_button(card, LV_SYMBOL_LEFT, 20, row, 48, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
        lv_obj_set_style_text_font(lv_obj_get_child(prev, 0), &lv_font_montserrat_16, 0);
        bind(prev, s, C_W_DAY, LV_EVENT_CLICKED, -1);
        s->weekly_day = create_label(card, "", COLOR_TEXT);
        lv_obj_set_style_text_font(s->weekly_day, ui_title_font(), 0);
        set_single_line_label(s->weekly_day, 134);
        lv_obj_set_style_text_align(s->weekly_day, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s->weekly_day, 68, row + 7);
        lv_obj_t *next = add_button(card, LV_SYMBOL_RIGHT, 204, row, 48, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
        lv_obj_set_style_text_font(lv_obj_get_child(next, 0), &lv_font_montserrat_16, 0);
        bind(next, s, C_W_DAY, LV_EVENT_CLICKED, 1);
    } else {
        lv_obj_t *every = create_label(card, "Todos los días", COLOR_MUTED);
        set_single_line_label(every, 232);
        lv_obj_set_pos(every, 20, row + 13);
    }

    lv_obj_t *h_minus = add_button(card, "-1 h", 266, row, 76, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    bind(h_minus, s, weekly ? C_W_HOUR : C_D_HOUR, LV_EVENT_CLICKED, -1);
    lv_obj_t *h_plus = add_button(card, "+1 h", 342, row, 76, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    bind(h_plus, s, weekly ? C_W_HOUR : C_D_HOUR, LV_EVENT_CLICKED, 1);

    lv_obj_t *time = create_label(card, "", COLOR_TEXT);
    lv_obj_set_style_text_font(time, ui_title_font(), 0);
    set_single_line_label(time, 150);
    lv_obj_set_style_text_align(time, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(time, 418, row + 7);

    lv_obj_t *m_minus = add_button(card, "-5 min", 574, row, 76, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    bind(m_minus, s, weekly ? C_W_MIN : C_D_MIN, LV_EVENT_CLICKED, -5);
    lv_obj_t *m_plus = add_button(card, "+5 min", 654, row, 76, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    bind(m_plus, s, weekly ? C_W_MIN : C_D_MIN, LV_EVENT_CLICKED, 5);

    if (weekly) {
        s->weekly_switch = sw; s->weekly_state = state; s->weekly_hint = hint; s->weekly_time = time;
    } else {
        s->daily_switch = sw; s->daily_state = state; s->daily_hint = hint; s->daily_time = time;
    }
}

DevState *state_of(lv_obj_t *screen)
{
    if (screen == nullptr) return nullptr;
    return static_cast<DevState *>(lv_obj_get_event_user_data(screen, free_state_event));
}

} // namespace

lv_obj_t *create_system_dev_screen(lv_obj_t *screen, const SystemDevInfo &info,
                                   SystemDevActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(DevState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) DevState();
    s->actions = actions;
    s->settings = info.settings;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    lv_obj_t *heading = create_label(screen, "Respaldos", COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 752);
    lv_obj_set_pos(heading, 24, 46);

    s->groups[0] = add_group(screen);
    build_status_tab(s, s->groups[0]);
    s->groups[1] = add_group(screen);
    build_schedule_card(s, s->groups[1], false, 50);
    build_schedule_card(s, s->groups[1], true, 172);

    // Pestañas (encima de los grupos, siempre visibles).
    s->tabs[0] = add_button(screen, "Estado y botones", 24, 80, 240, 44, BLUE_SOLID, BLUE_PRESSED);
    bind(s->tabs[0], s, C_TAB, LV_EVENT_CLICKED, 0);
    s->tabs[1] = add_button(screen, "Horarios", 272, 80, 240, 44, BLUE_SOLID, BLUE_PRESSED);
    bind(s->tabs[1], s, C_TAB, LV_EVENT_CLICKED, 1);

    // Aviso permanente: nunca se muestran contraseñas.
    lv_obj_t *notice = create_label(screen, "El respaldo de configuración incluye datos de Wi-Fi", COLOR_MUTED);
    set_single_line_label(notice, 752);
    lv_obj_set_pos(notice, 24, 374);

    s->back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    bind(s->back, s, C_BACK);

    s->version = create_label(screen, "", COLOR_MUTED);
    set_single_line_label(s->version, 230);
    lv_obj_set_style_text_align(s->version, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(s->version, 546, 412);

    refresh_settings(s);
    apply_info(s, info);
    show_tab(s, 0);

    start_student_idle_guard(screen, 196, 404, 340, idle_timeout, s);
    return screen;
}

void system_dev_update(lv_obj_t *screen, const SystemDevInfo &info)
{
    DevState *s = state_of(screen);
    if (s == nullptr) return;
    apply_info(s, info);
}

} // namespace banco_ui
