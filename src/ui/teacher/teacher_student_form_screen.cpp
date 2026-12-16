#include "teacher_student_form_screen.h"

#include <new>
#include <string.h>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t PIN_LENGTH = 8;
constexpr size_t NAME_MAX_CHARS = 40;   // real names reach about 36
constexpr size_t NAME_MAX_BYTES = 96;   // room for accented letters (2 bytes each)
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

// ---- on-screen text keyboard (letters, n with tilde, accented vowels) ----
constexpr size_t KEY_COUNT = 33;
struct KeyDef { const char *lower; const char *upper; };
const KeyDef KEYS[KEY_COUNT] = {
    {"q", "Q"}, {"w", "W"}, {"e", "E"}, {"r", "R"}, {"t", "T"},
    {"y", "Y"}, {"u", "U"}, {"i", "I"}, {"o", "O"}, {"p", "P"},
    {"a", "A"}, {"s", "S"}, {"d", "D"}, {"f", "F"}, {"g", "G"},
    {"h", "H"}, {"j", "J"}, {"k", "K"}, {"l", "L"}, {"ñ", "Ñ"},
    {"z", "Z"}, {"x", "X"}, {"c", "C"}, {"v", "V"}, {"b", "B"},
    {"n", "N"}, {"m", "M"},
    {"á", "Á"}, {"é", "É"}, {"í", "Í"}, {"ó", "Ó"}, {"ú", "Ú"}, {"ü", "Ü"},
};
constexpr intptr_t CODE_SHIFT = 100;
constexpr intptr_t CODE_BACKSPACE = 101;
constexpr intptr_t CODE_CLEAR = 102;
constexpr intptr_t CODE_SPACE = 103;
constexpr intptr_t CODE_ACCEPT = 104;
constexpr intptr_t CODE_CANCEL = 105;
constexpr lv_coord_t KB_ROW_Y[5] = {64, 118, 172, 226, 280};

// ---- field steppers on the form ----
constexpr intptr_t STEP_GRADE_DOWN = 1;
constexpr intptr_t STEP_GRADE_UP = 2;
constexpr intptr_t STEP_GROUP_DOWN = 3;
constexpr intptr_t STEP_GROUP_UP = 4;
constexpr intptr_t STEP_LIST_DOWN = 5;
constexpr intptr_t STEP_LIST_UP = 6;

enum class PinMode : uint8_t { STUDENT, TEACHER };

struct FormState {
    TeacherStudentFormInfo info{};
    TeacherStudentFormActions actions{nullptr, nullptr};

    // draft values of the form (example data only)
    char name[NAME_MAX_BYTES + 1] = {};
    uint8_t grade = 1;
    char group = 'A';
    uint8_t list_number = 1;
    bool pin_set = false;
    bool pin_changed = false;

    // form widgets
    lv_obj_t *avatar_label = nullptr;
    lv_obj_t *avatar_image = nullptr;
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

    // name keyboard
    char draft[NAME_MAX_BYTES + 1] = {};
    bool upper = true;
    lv_obj_t *draft_label = nullptr;
    lv_obj_t *key_labels[KEY_COUNT] = {};
    lv_obj_t *shift = nullptr;
    lv_obj_t *kb_accept = nullptr;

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

// First character of up to two words, UTF-8 aware, ASCII letters upper-cased.
void make_initials(const char *name, char *out, size_t size)
{
    out[0] = '\0';
    if (name == nullptr || size < 9) return;
    size_t used = 0;
    bool word_start = true;
    uint8_t words = 0;
    for (const char *p = name; *p != '\0' && words < 2;) {
        const uint8_t lead = static_cast<uint8_t>(*p);
        const size_t len = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        if (lead == ' ') { word_start = true; ++p; continue; }
        if (word_start && used + len < size) {
            for (size_t i = 0; i < len && p[i] != '\0'; ++i) out[used++] = p[i];
            if (len == 1 && out[used - 1] >= 'a' && out[used - 1] <= 'z') out[used - 1] -= 32;
            out[used] = '\0';
            ++words;
            word_start = false;
        }
        size_t advance = 0;
        while (advance < len && p[advance] != '\0') ++advance; // never step past the terminator
        p += advance != 0 ? advance : 1;
    }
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
    char initials[12];
    make_initials(s->name, initials, sizeof(initials));
    const bool named = initials[0] != '\0';
    lv_label_set_text(s->avatar_label, named ? "" : "?");
    if (s->avatar_image != nullptr) {
        if (named) lv_obj_clear_flag(s->avatar_image, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(s->avatar_image, LV_OBJ_FLAG_HIDDEN);
    }

    const bool has_name = s->name[0] != '\0';
    lv_label_set_text(s->name_label, has_name ? s->name : "Toca para escribir");
    lv_obj_set_style_text_font(s->name_label, ui_title_font(), 0);
    set_name_label(s->name_label, has_name ? s->name : "Toca para escribir", 364, 40);
    lv_obj_set_style_text_color(s->name_label, lv_color_hex(has_name ? COLOR_TEXT : COLOR_MUTED), 0);

    lv_label_set_text_fmt(s->grade_label, "%u.º", static_cast<unsigned>(s->grade));
    char group[2] = {s->group, '\0'};
    if (s->group_label != nullptr) lv_label_set_text(s->group_label, group);
    lv_label_set_text_fmt(s->list_label, "%u", static_cast<unsigned>(s->list_number));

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
    s->draft_label = nullptr;
    s->shift = nullptr;
    s->kb_accept = nullptr;
    memset(s->key_labels, 0, sizeof(s->key_labels));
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

void refresh_draft(FormState *s)
{
    if (s->draft_label == nullptr) return;
    char text[NAME_MAX_BYTES + 3];
    lv_snprintf(text, sizeof(text), "%s_", s->draft);
    lv_label_set_text(s->draft_label, text);
    set_enabled(s->kb_accept, s->draft[0] != '\0');
}

void refresh_keys(FormState *s)
{
    for (size_t i = 0; i < KEY_COUNT; ++i) {
        if (s->key_labels[i] == nullptr) continue;
        lv_label_set_text_static(s->key_labels[i], s->upper ? KEYS[i].upper : KEYS[i].lower);
    }
    if (s->shift != nullptr)
        lv_obj_set_style_bg_color(s->shift, lv_color_hex(s->upper ? BLUE_SOLID : SLATE_SOLID),
                                  LV_PART_MAIN);
}

// After deleting, capitals come back at the start of a word.
void auto_capitalize(FormState *s)
{
    const size_t length = strlen(s->draft);
    s->upper = length == 0 || s->draft[length - 1] == ' ';
    refresh_keys(s);
}

void name_key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->overlay == nullptr) return;
    const intptr_t code = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    const size_t length = strlen(s->draft);

    if (code >= 0 && code < static_cast<intptr_t>(KEY_COUNT)) {
        const char *glyph = s->upper ? KEYS[code].upper : KEYS[code].lower;
        const size_t add = strlen(glyph);
        size_t chars = 0;
        for (size_t i = 0; i < length; ++i)
            if ((static_cast<uint8_t>(s->draft[i]) & 0xC0) != 0x80) ++chars;
        if (chars < NAME_MAX_CHARS && length + add <= NAME_MAX_BYTES) {
            memcpy(s->draft + length, glyph, add + 1);
        }
        if (s->upper) { s->upper = false; refresh_keys(s); }
    } else if (code == CODE_SHIFT) {
        s->upper = !s->upper;
        refresh_keys(s);
    } else if (code == CODE_BACKSPACE) {
        erase_last_char(s->draft);
        auto_capitalize(s);
    } else if (code == CODE_CLEAR) {
        s->draft[0] = '\0';
        auto_capitalize(s);
    } else if (code == CODE_SPACE) {
        if (length > 0 && s->draft[length - 1] != ' ' && length + 1 <= NAME_MAX_BYTES) {
            s->draft[length] = ' ';
            s->draft[length + 1] = '\0';
            s->upper = true;
            refresh_keys(s);
        }
    } else if (code == CODE_ACCEPT) {
        // Trim trailing spaces and keep the typed text as the (example) display name.
        size_t end = length;
        while (end > 0 && s->draft[end - 1] == ' ') s->draft[--end] = '\0';
        if (end == 0) return;
        memcpy(s->name, s->draft, end + 1);
        close_overlay(s);
        refresh_form(s);
        return;
    } else if (code == CODE_CANCEL) {
        close_overlay(s);
        return;
    }
    refresh_draft(s);
}

lv_obj_t *add_kb_key(FormState *s, lv_obj_t *window, const char *text, intptr_t code, lv_coord_t x,
                     lv_coord_t y, lv_coord_t w, uint32_t color, uint32_t pressed)
{
    lv_obj_t *key = add_button(window, text, x, y, w, 48, color, pressed);
    lv_obj_set_user_data(key, s);
    lv_obj_add_event_cb(key, name_key_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(code));
    return key;
}

void open_name_keyboard(FormState *s)
{
    if (s->overlay != nullptr) return;
    lv_obj_t *window = open_window(s, 760, 338, 56, COLOR_BLUE);
    memcpy(s->draft, s->name, sizeof(s->draft));
    s->upper = s->draft[0] == '\0';

    lv_obj_t *display = create_panel(window, 728, 48);
    lv_obj_set_pos(display, 16, 8);
    lv_obj_set_style_pad_all(display, 0, 0);
    lv_obj_set_style_radius(display, 12, 0);
    lv_obj_set_style_border_color(display, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_clear_flag(display, LV_OBJ_FLAG_SCROLLABLE);
    s->draft_label = create_label(display, "", COLOR_TEXT);
    lv_obj_set_style_text_font(s->draft_label, ui_title_font(), 0);
    set_single_line_label(s->draft_label, 700);
    lv_obj_set_style_text_align(s->draft_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s->draft_label);

    for (size_t i = 0; i < KEY_COUNT; ++i) {
        lv_coord_t x;
        lv_coord_t y;
        if (i < 10) { x = static_cast<lv_coord_t>(16 + i * 73); y = KB_ROW_Y[0]; }
        else if (i < 20) { x = static_cast<lv_coord_t>(16 + (i - 10) * 73); y = KB_ROW_Y[1]; }
        else if (i < 27) { x = static_cast<lv_coord_t>(121 + (i - 20) * 73); y = KB_ROW_Y[2]; }
        else { x = static_cast<lv_coord_t>(16 + (i - 27) * 73); y = KB_ROW_Y[3]; }
        lv_obj_t *key = add_kb_key(s, window, KEYS[i].lower, static_cast<intptr_t>(i), x, y, 68,
                                   COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        s->key_labels[i] = lv_obj_get_child(key, 0);
        lv_obj_set_style_text_font(s->key_labels[i], ui_title_font(), 0);
    }
    s->shift = add_kb_key(s, window, "Mayús", CODE_SHIFT, 16, KB_ROW_Y[2], 100, SLATE_SOLID,
                          SLATE_PRESSED);
    add_kb_key(s, window, "Borrar", CODE_BACKSPACE, 632, KB_ROW_Y[2], 112, RED_SOLID, RED_PRESSED);
    add_kb_key(s, window, "Limpiar", CODE_CLEAR, 454, KB_ROW_Y[3], 290, SLATE_SOLID, SLATE_PRESSED);
    add_kb_key(s, window, "Cancelar", CODE_CANCEL, 16, KB_ROW_Y[4], 170, SLATE_SOLID, SLATE_PRESSED);
    add_kb_key(s, window, "Espacio", CODE_SPACE, 191, KB_ROW_Y[4], 363, COLOR_BUTTON_SECONDARY,
               COLOR_BUTTON_PRESSED);
    s->kb_accept = add_kb_key(s, window, "Aceptar", CODE_ACCEPT, 559, KB_ROW_Y[4], 185, GREEN_SOLID,
                              GREEN_PRESSED);
    refresh_keys(s);
    refresh_draft(s);
}

// ---- numeric key pad (8 digits, masked) ----

void refresh_pin(FormState *s)
{
    if (s->pin_accept == nullptr) return;
    for (uint8_t i = 0; i < PIN_LENGTH; ++i)
        lv_obj_set_style_bg_color(s->dots[i],
            lv_color_hex(i < s->length ? COLOR_GOLD : COLOR_BORDER), 0);
    set_enabled(s->pin_accept, s->length == PIN_LENGTH);
    if (s->mode == PinMode::TEACHER)
        lv_label_set_text(s->pin_message, s->length == PIN_LENGTH ? "Ejemplo: la clave no se verifica"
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
    close_overlay(s);
    if (s->actions.action != nullptr)
        s->actions.action(TeacherStudentFormAction::DELETE_CONFIRMED, s->actions.context);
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
    const bool teacher = mode == PinMode::TEACHER;
    lv_obj_t *window = open_window(s, 640, 336, 56, teacher ? COLOR_RED : COLOR_GOLD);

    char text[64];
    if (teacher) lv_snprintf(text, sizeof(text), "Eliminar a %s", s->name);
    else lv_snprintf(text, sizeof(text), "Clave del alumno");
    lv_obj_t *title = create_label(window, text, teacher ? COLOR_RED : COLOR_TEXT);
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
    lv_obj_set_style_border_color(display, lv_color_hex(teacher ? COLOR_RED : COLOR_GOLD), 0);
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

    s->pin_accept = add_button(window, teacher ? "Eliminar" : "Aceptar", 420, 182, 196, 56,
                               teacher ? RED_SOLID : GREEN_SOLID, teacher ? RED_PRESSED : GREEN_PRESSED);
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
    if (s != nullptr && s->actions.action != nullptr)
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

constexpr lv_coord_t ROW_Y0 = 100;
constexpr lv_coord_t ROW_PITCH = 54;
constexpr lv_coord_t FIELD_X = 384;

lv_coord_t row_y(int row) { return static_cast<lv_coord_t>(ROW_Y0 + row * ROW_PITCH); }

void add_row_label(lv_obj_t *screen, const char *text, int row)
{
    lv_obj_t *label = create_label(screen, text, COLOR_TEXT);
    set_single_line_label(label, 186);
    lv_obj_set_pos(label, 190, row_y(row) + 14);
}

// Tappable field that looks like an input box; returns the button, `text` is its first child.
lv_obj_t *add_field(lv_obj_t *screen, int row, lv_coord_t width, lv_obj_t **text_out)
{
    lv_obj_t *field = create_button(screen, "");
    paint_button(field, COLOR_SURFACE, COLOR_BLUE_PALE);
    lv_obj_set_style_border_color(field, lv_color_hex(COLOR_BLUE), LV_PART_MAIN);
    lv_obj_set_style_border_width(field, 1, LV_PART_MAIN);
    lv_obj_set_size(field, width, 48);
    lv_obj_set_pos(field, FIELD_X, row_y(row));
    lv_obj_t *label = lv_obj_get_child(field, 0);
    lv_obj_set_style_text_font(label, ui_title_font(), 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(label, width - 28);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);
    *text_out = label;
    return field;
}

lv_obj_t *add_stepper(FormState *s, lv_obj_t *screen, const char *text, lv_coord_t x, int row,
                      intptr_t code)
{
    lv_obj_t *button = add_button(screen, text, x, row_y(row), 56, 48, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(button, 0), ui_title_font(), 0);
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, step_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(code));
    return button;
}

lv_obj_t *add_value_label(lv_obj_t *screen, lv_coord_t x, int row)
{
    lv_obj_t *label = create_label(screen, "", COLOR_GOLD);
    lv_obj_set_style_text_font(label, ui_title_font(), 0);
    lv_obj_set_width(label, 64);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(label, x, row_y(row) + 9);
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

    // Heading.
    lv_obj_t *title = create_label(screen, info.editing ? "Editar alumno" : "Alta de alumno", COLOR_NAVY);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 500);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 28, 52);

    // Avatar preview (96 px) on the left.
    lv_obj_t *avatar = lv_obj_create(screen);
    lv_obj_remove_style_all(avatar);
    lv_obj_set_size(avatar, 96, 96);
    lv_obj_set_pos(avatar, 40, 108);
    lv_obj_set_style_radius(avatar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(avatar, lv_color_hex(COLOR_BLUE_PALE), 0);
    lv_obj_set_style_bg_opa(avatar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(avatar, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(avatar, 3, 0);
    lv_obj_clear_flag(avatar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    s->avatar_label = create_label(avatar, "", COLOR_BLUE);
    lv_obj_set_style_text_font(s->avatar_label, ui_title_font(), 0);
    lv_obj_center(s->avatar_label);
    s->avatar_image = lv_img_create(avatar); // art avatar until the SD photo / gender field exists
    lv_img_set_src(s->avatar_image, &art::avatar_alumno_128);
    lv_img_set_zoom(s->avatar_image, static_cast<uint16_t>(256 * 90 / 128));
    lv_obj_center(s->avatar_image);
    lv_obj_clear_flag(s->avatar_image, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s->avatar_image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *caption = create_label(screen, "Vista previa", COLOR_MUTED);
    lv_obj_set_width(caption, 136);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(caption, 20, 212);

    // Row 0: display name (opens the keyboard).
    add_row_label(screen, "Nombre para mostrar", 0);
    lv_obj_t *name_field = add_field(screen, 0, 392, &s->name_label);
    lv_obj_add_event_cb(name_field, name_field_event, LV_EVENT_CLICKED, s);

    // Row 1: grade and group.
    add_row_label(screen, s->group != '\0' ? "Grado y grupo" : "Grado", 1);
    add_stepper(s, screen, "-", FIELD_X, 1, STEP_GRADE_DOWN);
    s->grade_label = add_value_label(screen, FIELD_X + 56, 1);
    add_stepper(s, screen, "+", FIELD_X + 120, 1, STEP_GRADE_UP);
    if (s->group != '\0') {
        add_stepper(s, screen, "-", FIELD_X + 208, 1, STEP_GROUP_DOWN);
        s->group_label = add_value_label(screen, FIELD_X + 264, 1);
        add_stepper(s, screen, "+", FIELD_X + 328, 1, STEP_GROUP_UP);
    }

    // Row 2: list number.
    add_row_label(screen, "Número de lista", 2);
    add_stepper(s, screen, "-", FIELD_X, 2, STEP_LIST_DOWN);
    s->list_label = add_value_label(screen, FIELD_X + 56, 2);
    add_stepper(s, screen, "+", FIELD_X + 120, 2, STEP_LIST_UP);
    char limit[16];
    lv_snprintf(limit, sizeof(limit), "de %u", static_cast<unsigned>(max_list));
    lv_obj_t *limit_label = create_label(screen, limit, COLOR_MUTED);
    lv_obj_set_pos(limit_label, FIELD_X + 196, row_y(2) + 14);

    // Row 3: avatar file (example text only, not editable here).
    add_row_label(screen, "Archivo de avatar", 3);
    lv_obj_t *file_box = create_panel(screen, 392, 48);
    lv_obj_set_pos(file_box, FIELD_X, row_y(3));
    lv_obj_set_style_pad_all(file_box, 0, 0);
    lv_obj_set_style_radius(file_box, 14, 0);
    lv_obj_clear_flag(file_box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *file_label = create_label(file_box, info.avatar_file != nullptr ? info.avatar_file : "",
                                        COLOR_MUTED);
    set_single_line_label(file_label, 364);
    lv_obj_set_style_text_align(file_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(file_label);

    // Row 4: 8-digit password (masked, own key pad).
    add_row_label(screen, "Clave de 8 dígitos", 4);
    lv_obj_t *pin_field = add_field(screen, 4, 392, &s->pin_label);
    lv_obj_add_event_cb(pin_field, pin_field_event, LV_EVENT_CLICKED, s);
    s->pin_hint = create_label(pin_field, "", COLOR_MUTED);
    set_single_line_label(s->pin_hint, 170);
    lv_obj_set_style_text_align(s->pin_hint, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(s->pin_hint, LV_ALIGN_RIGHT_MID, -14, 0);

    // Delete (edit mode only), top right.
    if (info.editing) {
        lv_obj_t *remove = add_button(screen, "Eliminar alumno", 556, 50, 220, 44, RED_SOLID, RED_PRESSED);
        lv_obj_add_event_cb(remove, delete_event, LV_EVENT_CLICKED, s);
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
