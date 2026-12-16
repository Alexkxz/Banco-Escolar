#include "system_time_screen.h"

#include <new>
#include <stdio.h>
#include <string.h>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;

const char *const ZONES[] = {"Noroeste (UTC-8)", "Pacífico (UTC-7)", "Centro (UTC-6)", "Sureste (UTC-5)"};
constexpr uint8_t ZONE_COUNT = sizeof(ZONES) / sizeof(ZONES[0]);
const char *const MONTHS[12] = {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio",
                                "agosto", "septiembre", "octubre", "noviembre", "diciembre"};
const char *const WEEKDAYS[7] = {"domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado"};

enum Field : uint8_t { DAY, MONTH, YEAR, HOUR, MINUTE, FIELD_COUNT };

struct TimeState {
    SystemTimeActions actions{nullptr, nullptr};
    SystemTimeValues values{};
    SystemTimeValues draft{};
    const char *last_sync_text = nullptr;
    bool editing = false;

    lv_obj_t *normal_group = nullptr;  // cards + action buttons
    lv_obj_t *edit_group = nullptr;    // manual editor
    lv_obj_t *back = nullptr;
    lv_obj_t *time_label = nullptr;
    lv_obj_t *date_label = nullptr;
    lv_obj_t *sync_label = nullptr;
    lv_obj_t *chip = nullptr;
    lv_obj_t *chip_label = nullptr;
    lv_obj_t *zone_label = nullptr;
    lv_obj_t *format_buttons[2] = {};  // 24 h, 12 h
    lv_obj_t *field_values[FIELD_COUNT] = {};
};

bool leap(unsigned year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

uint8_t days_in(unsigned year, uint8_t month)
{
    static const uint8_t DAYS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && leap(year) ? 29 : DAYS[(month - 1) % 12];
}

uint8_t weekday(unsigned year, uint8_t month, uint8_t day) // 0 = domingo
{
    static const uint8_t T[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 3) --year;
    return static_cast<uint8_t>((year + year / 4 - year / 100 + year / 400 + T[(month - 1) % 12] + day) % 7);
}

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

lv_obj_t *add_group(lv_obj_t *screen)
{
    lv_obj_t *group = lv_obj_create(screen);
    lv_obj_remove_style_all(group);
    lv_obj_set_size(group, 800, 300);
    lv_obj_set_pos(group, 0, 80);
    lv_obj_clear_flag(group, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return group;
}

void notify(TimeState *s, SystemTimeAction action)
{
    if (s->actions.action != nullptr) s->actions.action(action, &s->values, s->actions.context);
}

void refresh(TimeState *s)
{
    const SystemTimeValues &v = s->values;
    char text[48];
    if (v.source == SystemTimeSource::UNSYNCED) {
        lv_label_set_text(s->time_label, "--:--");
        lv_label_set_text(s->date_label, "Sin hora válida");
    } else {
        if (v.format24) {
            lv_snprintf(text, sizeof(text), "%02u:%02u", v.hour, v.minute);
        } else {
            const unsigned hour12 = v.hour % 12 == 0 ? 12 : v.hour % 12;
            lv_snprintf(text, sizeof(text), "%u:%02u %s", hour12, v.minute, v.hour < 12 ? "a. m." : "p. m.");
        }
        lv_label_set_text(s->time_label, text);
        lv_snprintf(text, sizeof(text), "%s %u de %s de %u", WEEKDAYS[weekday(v.year, v.month, v.day)],
                    v.day, MONTHS[(v.month - 1) % 12], v.year);
        lv_label_set_text(s->date_label, text);
    }
    uint32_t color = COLOR_GOLD, pale = COLOR_GOLD_PALE;
    const char *chip_text = "Sin sincronizar";
    if (v.source == SystemTimeSource::INTERNET) { color = COLOR_GREEN; pale = COLOR_GREEN_PALE; chip_text = "Por internet"; }
    else if (v.source == SystemTimeSource::MANUAL) { color = COLOR_BLUE; pale = COLOR_BLUE_PALE; chip_text = "Ajuste manual"; }
    lv_obj_set_style_bg_color(s->chip, lv_color_hex(pale), 0);
    lv_obj_set_style_border_color(s->chip, lv_color_hex(color), 0);
    lv_obj_set_style_text_color(s->chip_label, lv_color_hex(color), 0);
    lv_label_set_text(s->chip_label, chip_text);
    lv_snprintf(text, sizeof(text), "Última sincronización: %s",
                s->last_sync_text != nullptr ? s->last_sync_text : "nunca");
    lv_label_set_text(s->sync_label, text);
    lv_label_set_text(s->zone_label, ZONES[v.zone_index % ZONE_COUNT]);
    for (int i = 0; i < 2; ++i) {
        const bool selected = (i == 0) == v.format24;
        lv_obj_set_style_bg_color(s->format_buttons[i], lv_color_hex(selected ? BLUE_SOLID : COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
        lv_obj_set_style_text_color(s->format_buttons[i], lv_color_hex(selected ? 0xFFFFFF : COLOR_TEXT), LV_PART_MAIN);
    }
}

void refresh_fields(TimeState *s)
{
    const SystemTimeValues &d = s->draft;
    char text[16];
    lv_snprintf(text, sizeof(text), "%02u", d.day); lv_label_set_text(s->field_values[DAY], text);
    lv_label_set_text(s->field_values[MONTH], MONTHS[(d.month - 1) % 12]);
    lv_snprintf(text, sizeof(text), "%u", d.year); lv_label_set_text(s->field_values[YEAR], text);
    lv_snprintf(text, sizeof(text), "%02u", d.hour); lv_label_set_text(s->field_values[HOUR], text);
    lv_snprintf(text, sizeof(text), "%02u", d.minute); lv_label_set_text(s->field_values[MINUTE], text);
}

void show_editor(TimeState *s, bool on)
{
    s->editing = on;
    if (on) {
        lv_obj_add_flag(s->normal_group, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->back, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s->edit_group, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(s->normal_group, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s->back, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->edit_group, LV_OBJ_FLAG_HIDDEN);
    }
}

// Event user data: (code << 8) | extra, with the state in the object user data.
enum Code : uint8_t { C_BACK, C_SYNC, C_EDIT, C_SAVE, C_CANCEL, C_ZONE, C_FORMAT, C_STEP };

void step_field(TimeState *s, Field field, int delta)
{
    SystemTimeValues &d = s->draft;
    switch (field) {
    case DAY: { const int n = days_in(d.year, d.month); d.day = static_cast<uint8_t>(((d.day - 1 + delta + n) % n) + 1); break; }
    case MONTH: d.month = static_cast<uint8_t>(((d.month - 1 + delta + 12) % 12) + 1); break;
    case YEAR: { int y = d.year + delta; if (y < 2024) y = 2024; if (y > 2099) y = 2099; d.year = static_cast<uint16_t>(y); break; }
    case HOUR: d.hour = static_cast<uint8_t>((d.hour + delta + 24) % 24); break;
    case MINUTE: d.minute = static_cast<uint8_t>((d.minute + delta + 60) % 60); break;
    default: break;
    }
    if (d.day > days_in(d.year, d.month)) d.day = days_in(d.year, d.month);
    refresh_fields(s);
}

void button_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<TimeState *>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const uintptr_t data = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
    const uint8_t code = static_cast<uint8_t>(data >> 8);
    const int8_t extra = static_cast<int8_t>(data & 0xFF);
    switch (code) {
    case C_BACK: notify(s, SystemTimeAction::BACK); break;
    case C_SYNC: // demo: pretends the internet answered; the real firmware reports the result
        s->values.source = SystemTimeSource::INTERNET;
        s->last_sync_text = "Hoy, hace un momento";
        refresh(s);
        notify(s, SystemTimeAction::SYNC_NOW);
        break;
    case C_EDIT:
        s->draft = s->values;
        if (s->values.source == SystemTimeSource::UNSYNCED) { s->draft.year = 2026; s->draft.month = 1; s->draft.day = 1; s->draft.hour = 8; s->draft.minute = 0; }
        refresh_fields(s);
        show_editor(s, true);
        break;
    case C_SAVE:
        s->values = s->draft;
        s->values.source = SystemTimeSource::MANUAL;
        refresh(s);
        show_editor(s, false);
        notify(s, SystemTimeAction::SET_MANUAL);
        break;
    case C_CANCEL: show_editor(s, false); break;
    case C_ZONE:
        s->values.zone_index = static_cast<uint8_t>((s->values.zone_index + ZONE_COUNT + extra) % ZONE_COUNT);
        refresh(s);
        notify(s, SystemTimeAction::CHANGE_ZONE);
        break;
    case C_FORMAT:
        s->values.format24 = extra != 0;
        refresh(s);
        notify(s, SystemTimeAction::CHANGE_FORMAT);
        break;
    case C_STEP: step_field(s, static_cast<Field>((extra >> 1) & 7), (extra & 1) ? -1 : 1); break;
    }
}

void bind(lv_obj_t *button, TimeState *s, Code code, int extra = 0)
{
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, button_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>((static_cast<uintptr_t>(code) << 8) | (static_cast<uintptr_t>(extra) & 0xFF)));
}

void idle_timeout(void *context)
{
    auto *s = static_cast<TimeState *>(context);
    if (s != nullptr) notify(s, SystemTimeAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<TimeState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    s->~TimeState();
    lv_mem_free(s);
}

lv_obj_t *card(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *panel = create_panel(parent, w, h);
    lv_obj_set_pos(panel, x, y);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_set_style_border_width(panel, 2, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    return panel;
}

void build_normal(TimeState *s, lv_obj_t *group)
{
    // Clock card.
    lv_obj_t *clock = card(group, 24, 12, 368, 196);
    lv_obj_set_style_border_color(clock, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_t *caption = create_label(clock, "Hora actual", COLOR_MUTED);
    lv_obj_set_pos(caption, 20, 18);
    s->chip = lv_obj_create(clock);
    lv_obj_remove_style_all(s->chip);
    lv_obj_set_size(s->chip, 148, 34);
    lv_obj_set_pos(s->chip, 200, 12);
    lv_obj_set_style_radius(s->chip, 17, 0);
    lv_obj_set_style_bg_opa(s->chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s->chip, 2, 0);
    lv_obj_clear_flag(s->chip, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    s->chip_label = create_label(s->chip, "", COLOR_GOLD);
    set_single_line_label(s->chip_label, 136);
    lv_obj_set_style_text_align(s->chip_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s->chip_label);

    s->time_label = create_label(clock, "", COLOR_TEXT);
    lv_obj_set_style_text_font(s->time_label, &lv_font_montserrat_48, 0);
    set_single_line_label(s->time_label, 328);
    lv_obj_set_pos(s->time_label, 20, 62);
    s->date_label = create_label(clock, "", COLOR_TEXT);
    set_single_line_label(s->date_label, 328); // body font: the long date fits on one line
    lv_obj_set_pos(s->date_label, 20, 128);
    s->sync_label = create_label(clock, "", COLOR_MUTED);
    set_single_line_label(s->sync_label, 328);
    lv_obj_set_pos(s->sync_label, 20, 160);

    // Settings card.
    lv_obj_t *settings = card(group, 408, 12, 368, 196);
    lv_obj_t *zone_caption = create_label(settings, "Zona horaria", COLOR_MUTED);
    lv_obj_set_pos(zone_caption, 20, 14);
    lv_obj_t *left = add_button(settings, LV_SYMBOL_LEFT, 20, 42, 52, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_set_style_text_font(lv_obj_get_child(left, 0), &lv_font_montserrat_16, 0);
    bind(left, s, C_ZONE, -1);
    lv_obj_t *right = add_button(settings, LV_SYMBOL_RIGHT, 296, 42, 52, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_set_style_text_font(lv_obj_get_child(right, 0), &lv_font_montserrat_16, 0);
    bind(right, s, C_ZONE, 1);
    s->zone_label = create_label(settings, "", COLOR_TEXT);
    lv_obj_set_style_text_font(s->zone_label, ui_title_font(), 0);
    set_single_line_label(s->zone_label, 212);
    lv_obj_set_style_text_align(s->zone_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->zone_label, 78, 52);

    lv_obj_t *format_caption = create_label(settings, "Formato de hora", COLOR_MUTED);
    lv_obj_set_pos(format_caption, 20, 108);
    s->format_buttons[0] = add_button(settings, "24 horas", 20, 138, 160, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    bind(s->format_buttons[0], s, C_FORMAT, 1);
    s->format_buttons[1] = add_button(settings, "12 horas", 188, 138, 160, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    bind(s->format_buttons[1], s, C_FORMAT, 0);

    lv_obj_t *sync = add_button(group, "Sincronizar ahora", 24, 224, 368, 56, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(sync, 0), ui_title_font(), 0);
    bind(sync, s, C_SYNC);
    lv_obj_t *manual = add_button(group, "Ajustar manualmente", 408, 224, 368, 56, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_set_style_text_font(lv_obj_get_child(manual, 0), ui_title_font(), 0);
    bind(manual, s, C_EDIT);
}

void build_editor(TimeState *s, lv_obj_t *group)
{
    static const char *const NAMES[FIELD_COUNT] = {"Día", "Mes", "Año", "Hora", "Minuto"};
    static const lv_coord_t WIDTHS[FIELD_COUNT] = {120, 200, 140, 120, 120};
    lv_obj_t *panel = card(group, 24, 4, 752, 232);
    lv_obj_set_style_border_color(panel, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_t *note = create_label(panel, "Ajusta la fecha y la hora con los botones", COLOR_MUTED);
    lv_obj_set_pos(note, 20, 10);
    lv_coord_t x = 20;
    for (int i = 0; i < FIELD_COUNT; ++i) {
        const lv_coord_t w = WIDTHS[i];
        const lv_coord_t gap = (752 - 40 - (120 + 200 + 140 + 120 + 120)) / (FIELD_COUNT - 1);
        lv_obj_t *name = create_label(panel, NAMES[i], COLOR_MUTED);
        set_single_line_label(name, w);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(name, x, 40);
        lv_obj_t *up = add_button(panel, LV_SYMBOL_UP, x, 66, w, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
        lv_obj_set_style_text_font(lv_obj_get_child(up, 0), &lv_font_montserrat_16, 0);
        bind(up, s, C_STEP, (i << 1));
        s->field_values[i] = create_label(panel, "", COLOR_TEXT);
        lv_obj_set_style_text_font(s->field_values[i], &lv_font_montserrat_30, 0);
        set_single_line_label(s->field_values[i], w);
        lv_obj_set_style_text_align(s->field_values[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s->field_values[i], x, 122);
        lv_obj_t *down = add_button(panel, LV_SYMBOL_DOWN, x, 170, w, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
        lv_obj_set_style_text_font(lv_obj_get_child(down, 0), &lv_font_montserrat_16, 0);
        bind(down, s, C_STEP, (i << 1) | 1);
        x = static_cast<lv_coord_t>(x + w + gap);
    }
    lv_obj_t *save = add_button(group, "Guardar", 24, 250, 368, 56, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(save, 0), ui_title_font(), 0);
    bind(save, s, C_SAVE);
    lv_obj_t *cancel = add_button(group, "Cancelar", 408, 250, 368, 56, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_set_style_text_font(lv_obj_get_child(cancel, 0), ui_title_font(), 0);
    bind(cancel, s, C_CANCEL);
}

} // namespace

lv_obj_t *create_system_time_screen(lv_obj_t *screen, const SystemTimeInfo &info, SystemTimeActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(TimeState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) TimeState();
    s->actions = actions;
    s->values = info.values;
    s->last_sync_text = info.last_sync_text;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    lv_obj_t *heading = create_label(screen, "Hora y fecha", COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 752);
    lv_obj_set_pos(heading, 24, 52);

    s->normal_group = add_group(screen);
    build_normal(s, s->normal_group);
    s->edit_group = add_group(screen);
    build_editor(s, s->edit_group);
    lv_obj_add_flag(s->edit_group, LV_OBJ_FLAG_HIDDEN);

    s->back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    bind(s->back, s, C_BACK);

    refresh(s);
    start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
