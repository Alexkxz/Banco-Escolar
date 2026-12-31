#include "teacher_student_form_screen.h"

#include <new>
#include <string.h>

#include "../shared/student_avatar.h"
#include "../shared/text_keyboard.h"
#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t PIN_LENGTH = 8;
constexpr size_t NAME_MAX_CHARS = 40;   // real names reach about 36
constexpr size_t NAME_MAX_BYTES = 63;   // what the roster keeps (roster::NAME_BYTES - 1)
constexpr uint8_t GRADE_MAX = 6;
constexpr char GROUP_LAST = 'F';

constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t RED_SOLID = 0xD32F2F;
constexpr uint32_t RED_PRESSED = 0x9F1D1D;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;

// ---- field steppers on the form ----
constexpr intptr_t STEP_GRADE_DOWN = 1;
constexpr intptr_t STEP_GRADE_UP = 2;
constexpr intptr_t STEP_GROUP_DOWN = 3;
constexpr intptr_t STEP_GROUP_UP = 4;
constexpr intptr_t STEP_LIST_DOWN = 5;
constexpr intptr_t STEP_LIST_UP = 6;

enum class PinMode : uint8_t { STUDENT, TEACHER, RESET_CODE }; // TEACHER: eliminar; RESET: restablecer clave

struct FormState {
    TeacherStudentFormInfo info{};
    TeacherStudentFormActions actions{nullptr, nullptr, nullptr, nullptr};

    // draft values of the form (example data only)
    char name[NAME_MAX_BYTES + 1] = {};
    uint8_t grade = 1;
    char group = 'A';
    uint8_t list_number = 1;
    bool pin_set = false;
    bool pin_changed = false;

    // form widgets
    lv_obj_t *preview_name = nullptr;
    lv_obj_t *preview_detail = nullptr;
    lv_obj_t *name_label = nullptr;
    lv_obj_t *grade_label = nullptr;
    lv_obj_t *group_label = nullptr;
    lv_obj_t *list_label = nullptr;
    lv_obj_t *pin_label = nullptr;
    lv_obj_t *pin_hint = nullptr;
    lv_obj_t *save = nullptr;
    lv_obj_t *warning = nullptr;

    // overlay (name keyboard or key pad)
    lv_obj_t *overlay = nullptr;
    lv_obj_t *window = nullptr;

    // numeric key pad (student password or teacher password)
    PinMode mode = PinMode::STUDENT;
    char digits[PIN_LENGTH + 1] = {};
    uint8_t length = 0;
    lv_obj_t *dots[PIN_LENGTH] = {};
    lv_obj_t *pin_message = nullptr;
    lv_obj_t *pin_accept = nullptr;
};

// ---- helpers ----

void paint_button(lv_obj_t *button, uint32_t color, uint32_t pressed)
{
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
}

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                     lv_coord_t h, uint32_t color, uint32_t pressed)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    paint_button(button, color, pressed);
    return button;
}

void set_enabled(lv_obj_t *button, bool enabled)
{
    if (button == nullptr) return;
    if (enabled) lv_obj_clear_state(button, LV_STATE_DISABLED);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
}

// Removes the last UTF-8 character of a buffer.
void erase_last_char(char *text)
{
    size_t length = strlen(text);
    if (length == 0) return;
    --length;
    while (length > 0 && (static_cast<uint8_t>(text[length]) & 0xC0) == 0x80) --length;
    text[length] = '\0';
}

// ---- form refresh ----

void refresh_form(FormState *s)
{
    const bool has_name = s->name[0] != '\0';
    lv_label_set_text(s->name_label, has_name ? s->name : "Toca para escribir");
    lv_obj_set_style_text_font(s->name_label, ui_title_font(), 0);
    set_name_label(s->name_label, has_name ? s->name : "Toca para escribir", 444, 48);
    lv_obj_set_style_text_color(s->name_label, lv_color_hex(has_name ? COLOR_TEXT : COLOR_MUTED), 0);

    lv_label_set_text_fmt(s->grade_label, "%u.º", static_cast<unsigned>(s->grade));
    char group[2] = {s->group, '\0'};
    if (s->group_label != nullptr) lv_label_set_text(s->group_label, group);
    lv_label_set_text_fmt(s->list_label, "%u", static_cast<unsigned>(s->list_number));

    lv_label_set_text(s->preview_name, has_name ? s->name : "Sin nombre");
    lv_obj_set_style_text_font(s->preview_name, ui_title_font(), 0);
    set_name_label(s->preview_name, has_name ? s->name : "Sin nombre", 232, 52);
    lv_label_set_text_fmt(s->preview_detail, "%u.\xC2\xBA%s%s  \xC2\xB7  Lista %u", static_cast<unsigned>(s->grade),
                          s->group != '\0' ? " " : "", group, static_cast<unsigned>(s->list_number));

    if (s->info.real) {  // students have no password
        set_enabled(s->save, has_name);
        return;
    }
    if (s->pin_set) {
        lv_label_set_text(s->pin_label, "********");
        lv_obj_align(s->pin_label, LV_ALIGN_CENTER, -40, 0);
        lv_obj_set_style_text_color(s->pin_label, lv_color_hex(COLOR_TEXT), 0);
        lv_label_set_text(s->pin_hint, s->pin_changed ? "Clave nueva" : "Toca para cambiar");
        lv_obj_clear_flag(s->pin_hint, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_label_set_text(s->pin_label, "Toca para definir");
        lv_obj_align(s->pin_label, LV_ALIGN_CENTER, 0, 0);
        lv_obj_set_style_text_color(s->pin_label, lv_color_hex(COLOR_MUTED), 0);
        lv_obj_add_flag(s->pin_hint, LV_OBJ_FLAG_HIDDEN);
    }
    set_enabled(s->save, has_name && s->pin_set);
}

// ---- overlay window ----

void close_overlay(FormState *s)
{
    if (s->overlay != nullptr) lv_obj_del(s->overlay); // safe from a child callback in LVGL 8
    s->overlay = nullptr;
    s->window = nullptr;
    memset(s->dots, 0, sizeof(s->dots));
    s->pin_message = nullptr;
    s->pin_accept = nullptr;
    memset(s->digits, 0, sizeof(s->digits));
    s->length = 0;
}

lv_obj_t *open_window(FormState *s, lv_coord_t w, lv_coord_t h, lv_coord_t y, uint32_t border)
{
    s->overlay = lv_obj_create(lv_obj_get_parent(s->save));
    lv_obj_remove_style_all(s->overlay);
    lv_obj_set_size(s->overlay, 800, 480);
    lv_obj_set_pos(s->overlay, 0, 0);
    lv_obj_set_style_bg_color(s->overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s->overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(s->overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->overlay, LV_OBJ_FLAG_CLICKABLE); // swallows taps, does not close

    s->window = create_panel(s->overlay, w, h);
    lv_obj_set_pos(s->window, (800 - w) / 2, y);
    lv_obj_set_style_border_color(s->window, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(s->window, 2, 0);
    lv_obj_set_style_pad_all(s->window, 0, 0);
    lv_obj_clear_flag(s->window, LV_OBJ_FLAG_SCROLLABLE);
    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
    return s->window;
}

// ---- name keyboard ----

void name_accepted(const char *text, void *context)
{
    auto *s = static_cast<FormState *>(context);
    lv_snprintf(s->name, sizeof(s->name), "%s", text);
    s->overlay = nullptr;  // the keyboard deletes itself
    refresh_form(s);
}

void name_cancelled(void *context) { static_cast<FormState *>(context)->overlay = nullptr; }

void open_name_keyboard(FormState *s)
{
    if (s->overlay != nullptr) return;
    const TextKeyboardConfig config = {s->name, NAME_MAX_CHARS, NAME_MAX_BYTES, true,
                                       name_accepted, name_cancelled, s};
    s->overlay = open_text_keyboard(lv_obj_get_parent(s->save), config);
    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
}

// ---- numeric key pad (8 digits, masked) ----

void refresh_pin(FormState *s)
{
    if (s->pin_accept == nullptr) return;
    for (uint8_t i = 0; i < PIN_LENGTH; ++i)
        lv_obj_set_style_bg_color(s->dots[i],
            lv_color_hex(i < s->length ? COLOR_GOLD : COLOR_BORDER), 0);
    set_enabled(s->pin_accept, s->length == PIN_LENGTH);
    if (s->mode != PinMode::STUDENT)
        lv_label_set_text(s->pin_message, s->length == PIN_LENGTH && s->actions.verify_code == nullptr
                                              ? "Ejemplo: la clave no se verifica"
                                              : "Escribe la clave del maestro");
    else
        lv_label_set_text(s->pin_message, "Escribe 8 números");
}

void pin_key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->overlay == nullptr) return;
    const intptr_t key = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (key == 10) {
        if (s->length > 0) s->digits[--s->length] = '\0';
    } else if (key == 11) {
        memset(s->digits, 0, sizeof(s->digits));
        s->length = 0;
    } else if (key >= 0 && key <= 9 && s->length < PIN_LENGTH) {
        s->digits[s->length++] = static_cast<char>('0' + key);
        s->digits[s->length] = '\0';
    }
    refresh_pin(s);
}

void pin_accept_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay == nullptr || s->length != PIN_LENGTH) return;
    if (s->mode == PinMode::STUDENT) {
        s->pin_set = true; // example only: the digits themselves are discarded
        s->pin_changed = true;
        close_overlay(s);
        refresh_form(s);
        return;
    }
    if (s->actions.verify_code != nullptr && !s->actions.verify_code(s->digits, s->actions.context)) {
        memset(s->digits, 0, sizeof(s->digits));
        s->length = 0;
        refresh_pin(s);
        lv_label_set_text(s->pin_message, "Clave incorrecta");
        return;
    }
    const TeacherStudentFormAction confirmed = s->mode == PinMode::RESET_CODE
                                                   ? TeacherStudentFormAction::RESET_CODE_CONFIRMED
                                                   : TeacherStudentFormAction::DELETE_CONFIRMED;
    close_overlay(s);
    if (s->actions.action != nullptr) s->actions.action(confirmed, s->actions.context);
}

void overlay_cancel_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s != nullptr) close_overlay(s);
}

void open_pin_window(FormState *s, PinMode mode)
{
    if (s->overlay != nullptr) return;
    s->mode = mode;
    memset(s->digits, 0, sizeof(s->digits));
    s->length = 0;
    const bool reset = mode == PinMode::RESET_CODE;
    const bool teacher = mode != PinMode::STUDENT;
    const uint32_t accent = reset ? COLOR_BLUE : COLOR_RED;
    lv_obj_t *window = open_window(s, 640, 336, 56, teacher ? accent : COLOR_GOLD);

    char text[96];
    if (reset) lv_snprintf(text, sizeof(text), "Restablecer la clave de %s", s->name);
    else if (teacher) lv_snprintf(text, sizeof(text), "Eliminar a %s", s->name);
    else lv_snprintf(text, sizeof(text), "Clave del alumno");
    lv_obj_t *title = create_label(window, text, teacher ? accent : COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 590);
    lv_obj_set_pos(title, 24, 12);

    static const char *const KEY_TEXT[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9",
                                             "Borrar", "0", "Limpiar"};
    static const intptr_t KEY_CODE[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 11};
    for (int i = 0; i < 12; ++i) {
        lv_obj_t *key = add_button(window, KEY_TEXT[i], static_cast<lv_coord_t>(24 + (i % 3) * 128),
                                   static_cast<lv_coord_t>(56 + (i / 3) * 60), 120, 54,
                                   COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        if (i < 9 || i == 10) lv_obj_set_style_text_font(lv_obj_get_child(key, 0), ui_title_font(), 0);
        lv_obj_set_user_data(key, s);
        lv_obj_add_event_cb(key, pin_key_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(KEY_CODE[i]));
    }

    lv_obj_t *display = create_panel(window, 196, 56);
    lv_obj_set_pos(display, 420, 56);
    lv_obj_set_style_pad_all(display, 0, 0);
    lv_obj_set_style_border_color(display, lv_color_hex(teacher ? accent : COLOR_GOLD), 0);
    lv_obj_clear_flag(display, LV_OBJ_FLAG_SCROLLABLE);
    for (uint8_t i = 0; i < PIN_LENGTH; ++i) {
        lv_obj_t *dot = lv_obj_create(display);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 16, 16);
        lv_obj_set_pos(dot, static_cast<lv_coord_t>(11 + i * 22), 20);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        s->dots[i] = dot;
    }
    s->pin_message = create_label(window, "", COLOR_MUTED);
    lv_obj_set_width(s->pin_message, 196);
    lv_obj_set_style_text_align(s->pin_message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->pin_message, 420, 118);

    s->pin_accept = add_button(window, reset ? "Restablecer" : teacher ? "Eliminar" : "Aceptar", 420, 182, 196, 56,
                               reset ? BLUE_SOLID : teacher ? RED_SOLID : GREEN_SOLID,
                               reset ? BLUE_PRESSED : teacher ? RED_PRESSED : GREEN_PRESSED);
    lv_obj_add_event_cb(s->pin_accept, pin_accept_event, LV_EVENT_CLICKED, s);
    lv_obj_t *cancel = add_button(window, "Cancelar", 420, 248, 196, 56, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(cancel, overlay_cancel_event, LV_EVENT_CLICKED, s);
    refresh_pin(s);
}

// ---- form events ----

void name_field_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s != nullptr) open_name_keyboard(s);
}

void pin_field_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s != nullptr) open_pin_window(s, PinMode::STUDENT);
}

void delete_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s != nullptr) open_pin_window(s, PinMode::TEACHER);
}

void reset_code_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s != nullptr) open_pin_window(s, PinMode::RESET_CODE);
}

void step_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t code = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    const uint8_t max_list = s->info.max_list_number == 0 ? 30 : s->info.max_list_number;
    if (code == STEP_GRADE_DOWN && s->grade > 1) --s->grade;
    else if (code == STEP_GRADE_UP && s->grade < GRADE_MAX) ++s->grade;
    else if (code == STEP_GROUP_DOWN && s->group > 'A') --s->group;
    else if (code == STEP_GROUP_UP && s->group < GROUP_LAST) ++s->group;
    else if (code == STEP_LIST_DOWN && s->list_number > 1) --s->list_number;
    else if (code == STEP_LIST_UP && s->list_number < max_list) ++s->list_number;
    refresh_form(s);
}

void save_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    if (s->actions.save != nullptr)
        s->actions.save(s->name, s->grade, s->list_number, s->actions.context);
    else if (s->actions.action != nullptr)
        s->actions.action(TeacherStudentFormAction::SAVED, s->actions.context);
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherStudentFormAction::BACK, s->actions.context);
}

void idle_timeout(void *context)
{
    auto *s = static_cast<FormState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherStudentFormAction::TIMEOUT, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    memset(s->digits, 0, sizeof(s->digits));
    s->~FormState();
    lv_mem_free(s);
}

// ---- form construction ----

constexpr lv_coord_t FIELD_X = 304;
constexpr lv_coord_t FIELD_W = 472;
constexpr lv_coord_t NAME_Y = 124;
constexpr lv_coord_t GRADE_Y = 210;
constexpr lv_coord_t LIST_Y = 276;
constexpr lv_coord_t EXTRA_Y = 336;

void add_caption(lv_obj_t *screen, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w)
{
    lv_obj_t *label = create_label(screen, text, COLOR_MUTED);
    set_single_line_label(label, w);
    lv_obj_set_pos(label, x, y);
}

// Tappable field that looks like an input box; returns the button, `text` is its first child.
lv_obj_t *add_field(lv_obj_t *screen, lv_coord_t y, lv_obj_t **text_out)
{
    lv_obj_t *field = create_button(screen, "");
    paint_button(field, COLOR_SURFACE, COLOR_BLUE_PALE);
    lv_obj_set_style_border_color(field, lv_color_hex(COLOR_BLUE), LV_PART_MAIN);
    lv_obj_set_style_border_width(field, 1, LV_PART_MAIN);
    lv_obj_set_size(field, FIELD_W, 56);
    lv_obj_set_pos(field, FIELD_X, y);
    lv_obj_t *label = lv_obj_get_child(field, 0);
    lv_obj_set_style_text_font(label, ui_title_font(), 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(label, FIELD_W - 28);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);
    *text_out = label;
    return field;
}

lv_obj_t *add_stepper(FormState *s, lv_obj_t *screen, const char *text, lv_coord_t x, lv_coord_t y,
                      intptr_t code)
{
    lv_obj_t *button = add_button(screen, text, x, y, 64, 52, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(button, 0), ui_title_font(), 0);
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, step_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(code));
    return button;
}

lv_obj_t *add_value_label(lv_obj_t *screen, lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *label = create_label(screen, "", COLOR_GOLD);
    lv_obj_set_style_text_font(label, ui_title_font(), 0);
    lv_obj_set_width(label, 80);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(label, x, y + 12);
    return label;
}

} // namespace

lv_obj_t *create_teacher_student_form_screen(lv_obj_t *screen, const TeacherStudentFormInfo &info,
                                             TeacherStudentFormActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(FormState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) FormState();
    s->info = info;
    s->actions = actions;
    lv_snprintf(s->name, sizeof(s->name), "%s", info.display_name != nullptr ? info.display_name : "");
    s->grade = info.grade < 1 ? 1 : (info.grade > GRADE_MAX ? GRADE_MAX : info.grade);
    s->group = (info.group >= 'A' && info.group <= GROUP_LAST) ? info.group : '\0'; // '\0' = no groups
    const uint8_t max_list = info.max_list_number == 0 ? 30 : info.max_list_number;
    s->list_number = info.list_number < 1 ? 1 : (info.list_number > max_list ? max_list : info.list_number);
    s->pin_set = info.has_pin;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    // Vista previa del alumno: foto grande y sus datos.
    lv_obj_t *card = create_panel(screen, 256, 332);
    lv_obj_set_pos(card, 24, 60);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_border_width(card, 3, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *avatar = student_avatar_create(card, 180, info.photo);
    lv_obj_align(avatar, LV_ALIGN_TOP_MID, 0, 12);
    s->preview_name = create_label(card, "", COLOR_TEXT);
    lv_obj_set_style_text_align(s->preview_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s->preview_name, LV_ALIGN_TOP_MID, 0, 200);
    s->preview_detail = create_label(card, "", COLOR_MUTED);
    lv_obj_set_width(s->preview_detail, 240);
    lv_obj_set_style_text_align(s->preview_detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s->preview_detail, LV_ALIGN_TOP_MID, 0, 258);
    if (info.editing) {
        lv_obj_t *state = create_label(card, info.card_linked ? "Tarjeta vinculada" : "Sin tarjeta",
                                       info.card_linked ? COLOR_GREEN : COLOR_GOLD);
        lv_obj_align(state, LV_ALIGN_BOTTOM_MID, 0, -10);
    }

    lv_obj_t *title = create_label(screen, info.editing ? "Editar alumno" : "Alta de alumno", COLOR_NAVY);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, FIELD_W);
    lv_obj_set_pos(title, FIELD_X, 62);

    add_caption(screen, "Nombre (toca para escribir)", FIELD_X, NAME_Y - 22, FIELD_W);
    lv_obj_t *name_field = add_field(screen, NAME_Y, &s->name_label);
    lv_obj_add_event_cb(name_field, name_field_event, LV_EVENT_CLICKED, s);

    add_caption(screen, "Grado", FIELD_X, GRADE_Y - 22, 224);
    add_stepper(s, screen, "-", FIELD_X, GRADE_Y, STEP_GRADE_DOWN);
    s->grade_label = add_value_label(screen, FIELD_X + 68, GRADE_Y);
    add_stepper(s, screen, "+", FIELD_X + 152, GRADE_Y, STEP_GRADE_UP);
    if (s->group != '\0') {
        add_caption(screen, "Grupo", FIELD_X + 256, GRADE_Y - 22, 216);
        add_stepper(s, screen, "-", FIELD_X + 256, GRADE_Y, STEP_GROUP_DOWN);
        s->group_label = add_value_label(screen, FIELD_X + 324, GRADE_Y);
        add_stepper(s, screen, "+", FIELD_X + 408, GRADE_Y, STEP_GROUP_UP);
    }

    // Numero de lista: el dinero, la tarjeta y la foto lo siguen, asi que no cambia al editar.
    const bool fixed_number = info.real && info.editing;
    add_caption(screen, fixed_number ? "N\xC3\xBAmero de lista (no se puede cambiar)"
                        : info.real ? "N\xC3\xBAmero de lista (despu\xC3\xA9s no se cambia)" : "N\xC3\xBAmero de lista",
                FIELD_X, LIST_Y + 14, 250);
    if (!fixed_number) add_stepper(s, screen, "-", FIELD_X + 256, LIST_Y, STEP_LIST_DOWN);
    s->list_label = add_value_label(screen, FIELD_X + 324, LIST_Y);
    if (!fixed_number) add_stepper(s, screen, "+", FIELD_X + 408, LIST_Y, STEP_LIST_UP);

    if (!info.real) { // demostracion: clave de 8 digitos con su propio teclado
        lv_obj_t *pin_field = add_field(screen, EXTRA_Y, &s->pin_label);
        lv_obj_add_event_cb(pin_field, pin_field_event, LV_EVENT_CLICKED, s);
        s->pin_hint = create_label(pin_field, "", COLOR_MUTED);
        set_single_line_label(s->pin_hint, 170);
        lv_obj_set_style_text_align(s->pin_hint, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(s->pin_hint, LV_ALIGN_RIGHT_MID, -14, 0);
    }

    // Acciones delicadas, separadas de "Guardar".
    if (info.editing && info.real) {
        lv_obj_t *remove = add_button(screen, "Eliminar alumno", FIELD_X + 240, EXTRA_Y, 232, 48, RED_SOLID, RED_PRESSED);
        lv_obj_add_event_cb(remove, delete_event, LV_EVENT_CLICKED, s);
        if (info.has_pin) {
            lv_obj_t *reset = add_button(screen, "Restablecer clave", FIELD_X, EXTRA_Y, 232, 48, BLUE_SOLID, BLUE_PRESSED);
            lv_obj_add_event_cb(reset, reset_code_event, LV_EVENT_CLICKED, s);
        }
    }

    // Bottom row: cancel, idle warning, save.
    lv_obj_t *cancel = add_button(screen, "Cancelar", 24, 400, 160, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(cancel, back_event, LV_EVENT_CLICKED, s);
    s->save = add_button(screen, "Guardar", 556, 396, 220, 52, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(s->save, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(s->save, save_event, LV_EVENT_CLICKED, s);

    refresh_form(s);
    s->warning = start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
