#include "teacher_activity_wizard_screen.h"

#include <new>
#include <stdio.h>
#include <string.h>

#include "../shared/text_keyboard.h"
#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t MAX_STUDENTS = 64;
constexpr uint8_t CELLS_PER_PAGE = 8;
constexpr uint8_t MAX_DIGITS = 4;
constexpr uint16_t MIN_MINUTES = 1;
constexpr uint16_t MAX_MINUTES = 120;
constexpr int MINUTE_JUMP = 5;  // the -5 / +5 buttons
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;

// El nombre cabe en el registro de la actividad (40 bytes con el fin de cadena).
constexpr size_t NAME_MAX_CHARS = 30;
constexpr size_t NAME_MAX_BYTES = 39;

enum class Kind : uint8_t { NONE, REWARD, CHARGE };

struct WizState {
    TeacherActivityWizardInfo info{};
    TeacherActivityWizardActions actions{nullptr, nullptr};
    uint8_t step = 1; // 1..3
    uint8_t student_total = 0;
    uint8_t selected[MAX_STUDENTS] = {0};
    bool timed = false;
    uint16_t minutes = 20;
    uint16_t page = 0;
    char digits[MAX_DIGITS + 1] = {0};

    lv_obj_t *indicator = nullptr;
    lv_obj_t *body = nullptr;
    lv_obj_t *back_button = nullptr;
    lv_obj_t *next_button = nullptr;
    lv_obj_t *overlay = nullptr;
    lv_obj_t *warning = nullptr;
    bool saved = false;
    char name[NAME_MAX_BYTES + 1] = {0};  // typed with "Cambiar"; empty: default name
    Kind kind = Kind::NONE;      // the teacher must choose it

    // step 1
    lv_obj_t *name_label = nullptr;
    lv_obj_t *chip_reward = nullptr;
    lv_obj_t *chip_charge = nullptr;
    lv_obj_t *chip_untimed = nullptr;
    lv_obj_t *chip_timed = nullptr;
    lv_obj_t *minus = nullptr;
    lv_obj_t *plus = nullptr;
    lv_obj_t *minus_jump = nullptr;
    lv_obj_t *plus_jump = nullptr;
    lv_obj_t *minutes_panel = nullptr;
    lv_obj_t *minutes_number = nullptr;
    // step 2
    lv_obj_t *grid = nullptr;
    lv_obj_t *counter = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *page_prev = nullptr;
    lv_obj_t *page_next = nullptr;
    lv_obj_t *cell[CELLS_PER_PAGE] = {nullptr};
    lv_obj_t *mark[CELLS_PER_PAGE] = {nullptr};
    // step 3
    lv_obj_t *pad_display = nullptr;
    lv_obj_t *sum_amount = nullptr;
    lv_obj_t *sum_total = nullptr;
};

const char *activity_name(const WizState *s)
{
    if (s->name[0] != '\0') return s->name;
    return s->info.default_name != nullptr ? s->info.default_name : "Actividad de ejemplo";
}

uint16_t selected_count(const WizState *s)
{
    uint16_t count = 0;
    for (uint8_t i = 0; i < s->student_total; ++i)
        if (s->selected[i] != 0) ++count;
    return count;
}

uint32_t amount_of(const WizState *s)
{
    uint32_t value = 0;
    for (const char *p = s->digits; *p != '\0'; ++p) value = value * 10 + static_cast<uint32_t>(*p - '0');
    return value;
}

uint16_t page_count(const WizState *s)
{
    return s->student_total == 0 ? 1
        : static_cast<uint16_t>((s->student_total + CELLS_PER_PAGE - 1) / CELLS_PER_PAGE);
}

void set_enabled(lv_obj_t *button, bool enabled)
{
    if (button == nullptr) return;
    if (enabled) lv_obj_clear_state(button, LV_STATE_DISABLED);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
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

void set_button_text(lv_obj_t *button, const char *text)
{
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != nullptr) lv_label_set_text(label, text);
}

void set_button_font(lv_obj_t *button, const lv_font_t *font)
{
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != nullptr) lv_obj_set_style_text_font(label, font, 0);
}

lv_obj_t *add_circle(lv_obj_t *parent, lv_coord_t size, uint32_t fill, uint32_t border)
{
    lv_obj_t *circle = lv_obj_create(parent);
    lv_obj_remove_style_all(circle);
    lv_obj_set_size(circle, size, size);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(circle, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(circle, 2, 0);
    lv_obj_set_style_border_color(circle, lv_color_hex(border), 0);
    lv_obj_clear_flag(circle, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return circle;
}

// ---- Navigation state ----
void update_nav(WizState *s)
{
    set_button_text(s->back_button, s->step == 1 ? "Regresar" : "Atr\xC3\xA1s");
    set_button_text(s->next_button, s->step == 3 ? "Guardar" : "Siguiente");
    lv_obj_set_style_bg_color(s->next_button,
        lv_color_hex(s->step == 3 ? GREEN_SOLID : BLUE_SOLID), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s->next_button,
        lv_color_hex(s->step == 3 ? GREEN_PRESSED : BLUE_PRESSED), LV_PART_MAIN | LV_STATE_PRESSED);
    bool ok = true;
    if (s->step == 1) ok = s->kind != Kind::NONE;
    else if (s->step == 2) ok = selected_count(s) > 0;
    else if (s->step == 3) ok = amount_of(s) > 0;
    set_enabled(s->next_button, ok);
}

void build_indicator(WizState *s)
{
    static const char *const TITLES[3] = {"Datos y tiempo", "Alumnos", "Monto y resumen"};
    lv_obj_clean(s->indicator);
    for (uint8_t i = 0; i < 3; ++i) {
        const uint8_t number = static_cast<uint8_t>(i + 1);
        const bool current = number == s->step;
        const bool done = number < s->step;
        const lv_coord_t x = static_cast<lv_coord_t>(i * 256);
        lv_obj_t *circle = add_circle(s->indicator, 36,
            current ? BLUE_SOLID : (done ? COLOR_GREEN_PALE : COLOR_SURFACE),
            current ? COLOR_BLUE : (done ? COLOR_GREEN : COLOR_BORDER));
        lv_obj_set_pos(circle, x, 2);
        if (done) {
            lv_obj_t *check = create_label(circle, LV_SYMBOL_OK, COLOR_GREEN);
            lv_obj_set_style_text_font(check, &lv_font_montserrat_16, 0);
            lv_obj_center(check);
        } else {
            char text[4];
            lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(number));
            lv_obj_t *num = create_label(circle, text, current ? COLOR_TEXT : COLOR_MUTED);
            lv_obj_set_style_text_font(num, ui_title_font(), 0);
            lv_obj_center(num);
        }
        lv_obj_t *label = create_label(s->indicator, TITLES[i],
                                       current ? COLOR_TEXT : COLOR_MUTED);
        set_single_line_label(label, 190);
        lv_obj_set_pos(label, static_cast<lv_coord_t>(x + 46), 11);
    }
}

// ---- Step 1 ----
void refresh_time(WizState *s)
{
    const bool timed = s->timed;
    lv_obj_set_style_bg_color(s->chip_untimed, lv_color_hex(!timed ? BLUE_SOLID : COLOR_BUTTON_SECONDARY),
                              LV_PART_MAIN);
    lv_obj_set_style_border_color(s->chip_untimed, lv_color_hex(!timed ? COLOR_BLUE : COLOR_BORDER),
                                  LV_PART_MAIN);
    lv_obj_set_style_bg_color(s->chip_timed, lv_color_hex(timed ? BLUE_SOLID : COLOR_BUTTON_SECONDARY),
                              LV_PART_MAIN);
    lv_obj_set_style_border_color(s->chip_timed, lv_color_hex(timed ? COLOR_BLUE : COLOR_BORDER),
                                  LV_PART_MAIN);
    char text[12];
    lv_snprintf(text, sizeof(text), "%u min", static_cast<unsigned>(s->minutes));
    lv_label_set_text(s->minutes_number, text);
    lv_obj_set_style_text_color(s->minutes_number, lv_color_hex(timed ? COLOR_GOLD : COLOR_MUTED), 0);
    set_enabled(s->minus, timed && s->minutes > MIN_MINUTES);
    set_enabled(s->minus_jump, timed && s->minutes > MIN_MINUTES);
    set_enabled(s->plus, timed && s->minutes < MAX_MINUTES);
    set_enabled(s->plus_jump, timed && s->minutes < MAX_MINUTES);
}

void timed_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    s->timed = reinterpret_cast<intptr_t>(lv_event_get_user_data(event)) != 0;
    refresh_time(s);
}

void minutes_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || !s->timed) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    int minutes = static_cast<int>(s->minutes) + static_cast<int>(delta);
    if (minutes < MIN_MINUTES) minutes = MIN_MINUTES;
    if (minutes > MAX_MINUTES) minutes = MAX_MINUTES;
    s->minutes = static_cast<uint16_t>(minutes);
    refresh_time(s);
}

// ---- Name and kind ----
void close_overlay(WizState *s)
{
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
}

void name_accepted(const char *text, void *context)
{
    auto *s = static_cast<WizState *>(context);
    lv_snprintf(s->name, sizeof(s->name), "%s", text);
    s->overlay = nullptr;  // the keyboard deletes itself
    if (s->name_label != nullptr) lv_label_set_text(s->name_label, s->name);
}

void name_cancelled(void *context) { static_cast<WizState *>(context)->overlay = nullptr; }

void change_name_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    // Empieza vacio si todavia tiene el nombre sugerido, para escribir directo.
    const TextKeyboardConfig config = {s->name, NAME_MAX_CHARS, NAME_MAX_BYTES, false,
                                       name_accepted, name_cancelled, s};
    s->overlay = open_text_keyboard(lv_obj_get_screen(s->body), config);
    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
}

void refresh_kind(WizState *s)
{
    lv_obj_t *const chips[] = {s->chip_reward, s->chip_charge};
    for (uint8_t i = 0; i < 2; ++i) {
        const bool active = static_cast<uint8_t>(s->kind) == i + 1;
        lv_obj_set_style_bg_color(chips[i], lv_color_hex(active ? BLUE_SOLID : COLOR_BUTTON_SECONDARY),
                                  LV_PART_MAIN);
        lv_obj_set_style_border_color(chips[i], lv_color_hex(active ? COLOR_BLUE : COLOR_BORDER),
                                      LV_PART_MAIN);
    }
    update_nav(s);
}

void kind_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    s->kind = static_cast<Kind>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    refresh_kind(s);
}

void build_step1(WizState *s)
{
    lv_obj_t *caption = create_label(s->body, "Nombre de la actividad", COLOR_MUTED);
    lv_obj_set_pos(caption, 0, 0);

    lv_obj_t *field = create_panel(s->body, 752, 48);
    lv_obj_set_pos(field, 0, 22);
    lv_obj_set_style_pad_all(field, 0, 0);
    lv_obj_set_style_radius(field, 14, 0);
    lv_obj_set_style_border_color(field, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(field, 2, 0);
    s->name_label = create_label(field, activity_name(s), COLOR_TEXT);
    lv_obj_set_style_text_font(s->name_label, ui_title_font(), 0);
    set_single_line_label(s->name_label, 560);
    lv_obj_align(s->name_label, LV_ALIGN_LEFT_MID, 18, 0);
    lv_obj_t *change = add_button(field, "Cambiar", 596, 4, 140, 38, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(change, change_name_event, LV_EVENT_CLICKED, s);

    lv_obj_t *kind_caption = create_label(s->body, "Tipo de actividad (elige uno)", COLOR_MUTED);
    lv_obj_set_pos(kind_caption, 0, 78);
    s->chip_reward = add_button(s->body, "Premio: el alumno gana", 0, 100, 370, 52,
                                COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    s->chip_charge = add_button(s->body, "Cobro: el alumno paga", 382, 100, 370, 52,
                                COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_t *const kind_chips[] = {s->chip_reward, s->chip_charge};
    for (uint8_t i = 0; i < 2; ++i) {
        lv_obj_set_style_border_width(kind_chips[i], 2, LV_PART_MAIN);
        set_button_font(kind_chips[i], ui_title_font());
        lv_obj_set_user_data(kind_chips[i], s);
        lv_obj_add_event_cb(kind_chips[i], kind_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(i + 1)));
    }

    lv_obj_t *time_caption = create_label(s->body, "Tiempo de la actividad", COLOR_MUTED);
    lv_obj_set_pos(time_caption, 0, 162);
    s->chip_untimed = add_button(s->body, "Sin tiempo", 0, 184, 160, 52,
                                 COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    s->chip_timed = add_button(s->body, "Con tiempo", 168, 184, 160, 52,
                               COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_set_style_border_width(s->chip_untimed, 2, LV_PART_MAIN);
    lv_obj_set_style_border_width(s->chip_timed, 2, LV_PART_MAIN);
    set_button_font(s->chip_untimed, ui_title_font());
    set_button_font(s->chip_timed, ui_title_font());
    lv_obj_set_user_data(s->chip_untimed, s);
    lv_obj_set_user_data(s->chip_timed, s);
    lv_obj_add_event_cb(s->chip_untimed, timed_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(0));
    lv_obj_add_event_cb(s->chip_timed, timed_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(1));

    // -5  -1  [ N min ]  +1  +5
    struct Step { lv_obj_t **button; const char *text; lv_coord_t x; int delta; };
    const Step steps[] = {{&s->minus_jump, "-5", 344, -MINUTE_JUMP}, {&s->minus, "-1", 414, -1},
                          {&s->plus, "+1", 614, 1}, {&s->plus_jump, "+5", 684, MINUTE_JUMP}};
    for (const Step &step : steps) {
        lv_obj_t *button = add_button(s->body, step.text, step.x, 184, 64, 52,
                                      COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        set_button_font(button, ui_title_font());
        lv_obj_set_style_border_width(button, 1, LV_PART_MAIN);
        lv_obj_set_user_data(button, s);
        lv_obj_add_event_cb(button, minutes_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(step.delta)));
        *step.button = button;
    }

    s->minutes_panel = create_panel(s->body, 124, 52);
    lv_obj_set_pos(s->minutes_panel, 484, 184);
    lv_obj_set_style_pad_all(s->minutes_panel, 0, 0);
    lv_obj_set_style_radius(s->minutes_panel, 14, 0);
    s->minutes_number = create_label(s->minutes_panel, "20 min", COLOR_GOLD);
    lv_obj_set_style_text_font(s->minutes_number, ui_title_font(), 0);
    lv_obj_center(s->minutes_number);
    lv_obj_t *hint = create_label(s->body,
        "Al terminar el tiempo recibes un aviso; t\xC3\xBA decides cu\xC3\xA1ndo finalizarla.", COLOR_MUTED);
    lv_obj_set_pos(hint, 0, 248);

    refresh_time(s);
    refresh_kind(s);
}

// ---- Step 2 ----
void style_cell(WizState *s, uint8_t slot, bool on)
{
    lv_obj_set_style_bg_color(s->cell[slot], lv_color_hex(on ? COLOR_GREEN_PALE : COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(s->cell[slot], lv_color_hex(on ? COLOR_GREEN : COLOR_BORDER), 0);
    lv_obj_set_style_border_width(s->cell[slot], on ? 2 : 1, 0);
    lv_obj_set_style_opa(s->mark[slot], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

void refresh_counter(WizState *s)
{
    char text[40];
    lv_snprintf(text, sizeof(text), "Seleccionados: %u de %u",
                static_cast<unsigned>(selected_count(s)), static_cast<unsigned>(s->student_total));
    lv_label_set_text(s->counter, text);
    update_nav(s);
}

void cell_event(lv_event_t *event);

void build_grid(WizState *s)
{
    lv_obj_clean(s->grid);
    for (uint8_t i = 0; i < CELLS_PER_PAGE; ++i) { s->cell[i] = nullptr; s->mark[i] = nullptr; }
    const uint16_t pages = page_count(s);
    if (s->page >= pages) s->page = static_cast<uint16_t>(pages - 1);

    for (uint8_t slot = 0; slot < CELLS_PER_PAGE; ++slot) {
        const uint16_t index = static_cast<uint16_t>(s->page * CELLS_PER_PAGE + slot);
        if (index >= s->student_total) break;
        const TeacherActivityWizardStudent &student = s->info.students[index];

        lv_obj_t *cell = create_panel(s->grid, 176, 112);
        lv_obj_set_pos(cell, static_cast<lv_coord_t>((slot % 4) * 192),
                       static_cast<lv_coord_t>((slot / 4) * 124));
        lv_obj_set_style_pad_all(cell, 0, 0);
        lv_obj_set_style_radius(cell, 16, 0);
        lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(cell, s);
        lv_obj_add_event_cb(cell, cell_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(slot)));
        s->cell[slot] = cell;

        lv_obj_t *avatar = add_circle(cell, 52, COLOR_BLUE_PALE, COLOR_BLUE);
        lv_obj_align(avatar, LV_ALIGN_TOP_MID, 0, 10);
        lv_obj_t *initials = create_label(avatar, student.initials != nullptr ? student.initials : "", COLOR_TEXT);
        lv_obj_set_style_text_font(initials, ui_title_font(), 0);
        lv_obj_center(initials);

        lv_obj_t *name = create_label(cell, student.name != nullptr ? student.name : "", COLOR_TEXT);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        set_name_label(name, student.name, 160, 40);
        lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, -6);

        // Casilla en la esquina superior derecha.
        lv_obj_t *box = lv_obj_create(cell);
        lv_obj_remove_style_all(box);
        lv_obj_set_size(box, 28, 28);
        lv_obj_align(box, LV_ALIGN_TOP_RIGHT, -8, 8);
        lv_obj_set_style_radius(box, 8, 0);
        lv_obj_set_style_bg_color(box, lv_color_hex(COLOR_BACKGROUND), 0);
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(box, 2, 0);
        lv_obj_set_style_border_color(box, lv_color_hex(COLOR_MUTED), 0);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *tick = create_label(box, LV_SYMBOL_OK, COLOR_GREEN);
        lv_obj_set_style_text_font(tick, &lv_font_montserrat_16, 0);
        lv_obj_center(tick);
        s->mark[slot] = tick;

        style_cell(s, slot, s->selected[index] != 0);
    }

    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->page + 1),
                static_cast<unsigned>(pages));
    lv_label_set_text(s->page_label, text);
    set_enabled(s->page_prev, s->page > 0);
    set_enabled(s->page_next, s->page + 1 < pages);
}

void cell_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const uint8_t slot = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    if (slot >= CELLS_PER_PAGE) return;
    const uint16_t index = static_cast<uint16_t>(s->page * CELLS_PER_PAGE + slot);
    if (index >= s->student_total) return;
    s->selected[index] = s->selected[index] != 0 ? 0 : 1;
    style_cell(s, slot, s->selected[index] != 0);
    refresh_counter(s);
}

void select_all_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const uint8_t value = reinterpret_cast<intptr_t>(lv_event_get_user_data(event)) != 0 ? 1 : 0;
    for (uint8_t i = 0; i < s->student_total; ++i) s->selected[i] = value;
    build_grid(s);
    refresh_counter(s);
}

void wizard_page_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (delta < 0 && s->page > 0) --s->page;
    else if (delta > 0 && s->page + 1 < page_count(s)) ++s->page;
    build_grid(s);
}

void build_step2(WizState *s)
{
    s->counter = create_label(s->body, "", COLOR_TEXT);
    lv_obj_set_style_text_font(s->counter, ui_title_font(), 0);
    set_single_line_label(s->counter, 330);
    lv_obj_set_pos(s->counter, 0, 6);

    s->page_prev = add_button(s->body, LV_SYMBOL_LEFT, 336, 0, 56, 40,
                              COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    style_pager_button(s->page_prev);
    set_button_font(s->page_prev, &lv_font_montserrat_26);
    s->page_label = create_label(s->body, "1 / 1", COLOR_MUTED);
    set_single_line_label(s->page_label, 64);
    lv_obj_set_style_text_align(s->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->page_label, 396, 10);
    s->page_next = add_button(s->body, LV_SYMBOL_RIGHT, 464, 0, 56, 40,
                              COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    style_pager_button(s->page_next);
    set_button_font(s->page_next, &lv_font_montserrat_26);
    lv_obj_set_user_data(s->page_prev, s);
    lv_obj_set_user_data(s->page_next, s);
    lv_obj_add_event_cb(s->page_prev, wizard_page_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(-1));
    lv_obj_add_event_cb(s->page_next, wizard_page_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(1));

    lv_obj_t *all = add_button(s->body, "Todos", 532, 0, 104, 40, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_t *none = add_button(s->body, "Ninguno", 648, 0, 104, 40, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_set_user_data(all, s);
    lv_obj_set_user_data(none, s);
    lv_obj_add_event_cb(all, select_all_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(1));
    lv_obj_add_event_cb(none, select_all_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(0));

    s->grid = lv_obj_create(s->body);
    lv_obj_remove_style_all(s->grid);
    lv_obj_set_size(s->grid, 752, 236);
    lv_obj_set_pos(s->grid, 0, 52);
    lv_obj_clear_flag(s->grid, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    build_grid(s);
    refresh_counter(s);
}

// ---- Step 3 ----
void refresh_amount(WizState *s)
{
    const uint32_t amount = amount_of(s);
    const uint32_t count = selected_count(s);
    lv_label_set_text(s->pad_display, s->digits[0] == '\0' ? "0" : s->digits);
    lv_obj_set_style_text_color(s->pad_display,
        lv_color_hex(s->digits[0] == '\0' ? COLOR_MUTED : COLOR_TEXT), 0);
    char text[40];
    lv_snprintf(text, sizeof(text), "%u \xC3\x81" "ureos", static_cast<unsigned>(amount));
    lv_label_set_text(s->sum_amount, text);
    lv_snprintf(text, sizeof(text), "%u \xC3\x81" "ureos", static_cast<unsigned>(amount * count));
    lv_label_set_text(s->sum_total, text);
    update_nav(s);
}

void pad_key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t key = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    size_t length = strlen(s->digits);
    if (key == 10) { if (length > 0) s->digits[length - 1] = '\0'; }
    else if (key == 11) s->digits[0] = '\0';
    else if (length < MAX_DIGITS && !(length == 0 && key == 0)) {
        s->digits[length] = static_cast<char>('0' + key);
        s->digits[length + 1] = '\0';
    }
    refresh_amount(s);
}

lv_obj_t *add_summary_row(lv_obj_t *panel, const char *caption, const char *value,
                          uint8_t row, uint32_t value_color)
{
    lv_obj_t *left = create_label(panel, caption, COLOR_MUTED);
    set_single_line_label(left, 110);
    lv_obj_set_pos(left, 14, static_cast<lv_coord_t>(10 + row * 30));
    lv_obj_t *right = create_label(panel, value, value_color);
    set_single_line_label(right, 206);
    lv_obj_set_style_text_align(right, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(right, 132, static_cast<lv_coord_t>(10 + row * 30));
    return right;
}

void build_step3(WizState *s)
{
    static const char *const KEY_TEXT[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9",
                                             "Borrar", "0", "Limpiar"};
    static const intptr_t KEY_CODE[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 11};
    for (int i = 0; i < 12; ++i) {
        lv_obj_t *key = add_button(s->body, KEY_TEXT[i],
                                   static_cast<lv_coord_t>((i % 3) * 128),
                                   static_cast<lv_coord_t>((i / 3) * 62), 120, 56,
                                   COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        lv_obj_set_user_data(key, s);
        lv_obj_add_event_cb(key, pad_key_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(KEY_CODE[i]));
    }

    lv_obj_t *caption = create_label(s->body, s->kind == Kind::REWARD ? "Cada alumno gana"
                                                                      : "Cada alumno paga", COLOR_MUTED);
    lv_obj_set_pos(caption, 400, 0);
    lv_obj_t *display = create_panel(s->body, 352, 70);
    lv_obj_set_pos(display, 400, 22);
    lv_obj_set_style_pad_all(display, 0, 0);
    lv_obj_set_style_radius(display, 14, 0);
    lv_obj_set_style_border_color(display, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(display, 2, 0);
    s->pad_display = create_label(display, "0", COLOR_MUTED);
    lv_obj_set_style_text_font(s->pad_display, &lv_font_montserrat_48, 0);
    lv_obj_center(s->pad_display);

    lv_obj_t *summary = create_panel(s->body, 352, 166);
    lv_obj_set_pos(summary, 400, 104);
    lv_obj_set_style_pad_all(summary, 0, 0);
    lv_obj_set_style_radius(summary, 14, 0);

    char text[40];
    add_summary_row(summary, "Actividad", activity_name(s), 0, COLOR_TEXT);
    lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(selected_count(s)));
    add_summary_row(summary, "Alumnos", text, 1, COLOR_TEXT);
    if (s->timed) lv_snprintf(text, sizeof(text), "%u min", static_cast<unsigned>(s->minutes));
    else lv_snprintf(text, sizeof(text), "Sin tiempo");
    add_summary_row(summary, "Tiempo", text, 2, COLOR_TEXT);
    s->sum_amount = add_summary_row(summary, "Por alumno", "0", 3, COLOR_GOLD);
    s->sum_total = add_summary_row(summary, "Total", "0", 4, COLOR_GREEN);

    refresh_amount(s);
}

// ---- Steps ----
void show_step(WizState *s)
{
    lv_obj_clean(s->body);
    s->chip_untimed = s->chip_timed = s->minus = s->plus = nullptr;
    s->minus_jump = s->plus_jump = nullptr;
    s->name_label = s->chip_reward = s->chip_charge = nullptr;
    s->minutes_panel = s->minutes_number = nullptr;
    s->grid = s->counter = s->page_label = s->page_prev = s->page_next = nullptr;
    s->pad_display = s->sum_amount = s->sum_total = nullptr;
    for (uint8_t i = 0; i < CELLS_PER_PAGE; ++i) { s->cell[i] = nullptr; s->mark[i] = nullptr; }
    build_indicator(s);
    if (s->step == 1) build_step1(s);
    else if (s->step == 2) build_step2(s);
    else build_step3(s);
    update_nav(s);
}

void saved_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->saved) return;
    s->saved = true;
    if (s->actions.action != nullptr)
        s->actions.action(TeacherActivityWizardAction::SAVED, selected_count(s), amount_of(s),
                          s->actions.context);
}

void open_saved_window(WizState *s, lv_obj_t *screen)
{
    if (s->overlay != nullptr) return;
    s->overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(s->overlay);
    lv_obj_set_size(s->overlay, 800, 480);
    lv_obj_set_pos(s->overlay, 0, 0);
    lv_obj_set_style_bg_color(s->overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s->overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(s->overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->overlay, LV_OBJ_FLAG_CLICKABLE); // absorbe toques

    lv_obj_t *window = create_panel(s->overlay, 580, 290);
    lv_obj_set_pos(window, 110, 90);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_GREEN), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_set_style_pad_all(window, 0, 0);

    lv_obj_t *badge = add_circle(window, 72, COLOR_GREEN_PALE, COLOR_GREEN);
    lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_t *check = create_label(badge, LV_SYMBOL_OK, COLOR_GREEN);
    lv_obj_set_style_text_font(check, &lv_font_montserrat_26, 0);
    lv_obj_center(check);

    lv_obj_t *title = create_label(window, "Actividad guardada", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 108);
    lv_obj_t *note = create_label(window, s->kind == Kind::REWARD
        ? "Activa. Ning\xC3\xBAn saldo cambia hasta que pagues a cada alumno."
        : "Activa. Ning\xC3\xBAn saldo cambia hasta que cobres a cada alumno.", COLOR_GOLD);
    lv_obj_set_width(note, 520);
    lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(note, LV_ALIGN_TOP_MID, 0, 152);

    lv_obj_t *view = add_button(window, "Ver actividades", 160, 208, 260, 56, BLUE_SOLID, BLUE_PRESSED);
    set_button_font(view, ui_title_font());
    lv_obj_add_event_cb(view, saved_event, LV_EVENT_CLICKED, s);
    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
}

void next_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    if (s->step < 3) {
        ++s->step;
        show_step(s);
    } else if (amount_of(s) > 0 && selected_count(s) > 0 && s->kind != Kind::NONE) {
        if (s->actions.save != nullptr) {
            TeacherActivityWizardDraft draft = {activity_name(s), s->kind == Kind::REWARD,
                                                static_cast<uint16_t>(s->timed ? s->minutes : 0),
                                                amount_of(s), 0};
            for (uint8_t i = 0; i < s->student_total; ++i)
                if (s->selected[i] != 0) draft.selected |= 1ULL << i;
            if (!s->actions.save(draft, s->actions.context)) return;
        }
        open_saved_window(s, lv_obj_get_screen(s->next_button));
    }
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    if (s->step > 1) {
        --s->step;
        show_step(s);
    } else if (s->actions.action != nullptr) {
        s->actions.action(TeacherActivityWizardAction::BACK, 0, 0, s->actions.context);
    }
}

void idle_timeout(void *context)
{
    auto *s = static_cast<WizState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherActivityWizardAction::TIMEOUT, 0, 0, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~WizState(); lv_mem_free(s); }
}

} // namespace

lv_obj_t *create_teacher_activity_wizard_screen(lv_obj_t *screen,
                                                const TeacherActivityWizardInfo &info,
                                                TeacherActivityWizardActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(WizState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) WizState();
    s->info = info;
    s->actions = actions;
    s->student_total = info.students == nullptr ? 0
        : static_cast<uint8_t>(info.student_count > MAX_STUDENTS ? MAX_STUDENTS : info.student_count);
    s->minutes = info.default_minutes < MIN_MINUTES ? 20
        : (info.default_minutes > MAX_MINUTES ? MAX_MINUTES : info.default_minutes);
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    s->indicator = lv_obj_create(screen);
    lv_obj_remove_style_all(s->indicator);
    lv_obj_set_size(s->indicator, 752, 40);
    lv_obj_set_pos(s->indicator, 24, 52);
    lv_obj_clear_flag(s->indicator, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    s->body = lv_obj_create(screen);
    lv_obj_remove_style_all(s->body);
    lv_obj_set_size(s->body, 752, 290);
    lv_obj_set_pos(s->body, 24, 102);
    lv_obj_clear_flag(s->body, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    s->back_button = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_add_event_cb(s->back_button, back_event, LV_EVENT_CLICKED, s);
    s->next_button = add_button(screen, "Siguiente", 556, 396, 220, 52, BLUE_SOLID, BLUE_PRESSED);
    set_button_font(s->next_button, ui_title_font());
    lv_obj_add_event_cb(s->next_button, next_event, LV_EVENT_CLICKED, s);

    show_step(s);
    s->warning = start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
