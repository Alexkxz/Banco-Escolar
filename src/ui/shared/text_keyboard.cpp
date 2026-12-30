#include "text_keyboard.h"

#include <new>
#include <string.h>

#include "ui_theme.h"

namespace banco_ui {
namespace {

constexpr size_t BUFFER_BYTES = 64;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t RED_SOLID = 0xD32F2F;
constexpr uint32_t RED_PRESSED = 0x9F1D1D;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;

// Distribucion como la de una computadora: numeros, tres filas de letras (con Mayus y Borrar a los lados),
// una fila con acento, u con dieresis y signos, y abajo Cancelar / Espacio / Aceptar.
constexpr size_t KEY_COUNT = 45;
struct KeyDef { const char *lower; const char *upper; };
const KeyDef KEYS[KEY_COUNT] = {
    {"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"}, {"5", "5"},
    {"6", "6"}, {"7", "7"}, {"8", "8"}, {"9", "9"}, {"0", "0"},
    {"q", "Q"}, {"w", "W"}, {"e", "E"}, {"r", "R"}, {"t", "T"},
    {"y", "Y"}, {"u", "U"}, {"i", "I"}, {"o", "O"}, {"p", "P"},
    {"a", "A"}, {"s", "S"}, {"d", "D"}, {"f", "F"}, {"g", "G"},
    {"h", "H"}, {"j", "J"}, {"k", "K"}, {"l", "L"}, {"ñ", "Ñ"},
    {"z", "Z"}, {"x", "X"}, {"c", "C"}, {"v", "V"}, {"b", "B"},
    {"n", "N"}, {"m", "M"},
    {"ü", "Ü"},
    {".", "."}, {",", ","}, {"-", "-"}, {"'", "'"}, {":", ":"}, {"(", "("}, {")", ")"},
};
constexpr size_t FIRST_LETTER = 10;  // las teclas de letra (con Mayus) van de la 10 a la 37
constexpr size_t LAST_LETTER = 37;
// Tecla de acento (como en un teclado normal): se toca primero y la siguiente vocal sale acentuada.
struct AccentDef { const char *plain; const char *accented; };
const AccentDef ACCENTS[] = {
    {"a", "á"}, {"e", "é"}, {"i", "í"}, {"o", "ó"}, {"u", "ú"},
    {"A", "Á"}, {"E", "É"}, {"I", "Í"}, {"O", "Ó"}, {"U", "Ú"},
};
constexpr intptr_t CODE_ACCENT = 106;
constexpr intptr_t CODE_SHIFT = 100;
constexpr intptr_t CODE_BACKSPACE = 101;
constexpr intptr_t CODE_CLEAR = 102;
constexpr intptr_t CODE_SPACE = 103;
constexpr intptr_t CODE_ACCEPT = 104;
constexpr intptr_t CODE_CANCEL = 105;
constexpr lv_coord_t ROW_Y[6] = {64, 118, 172, 226, 280, 334};

struct KeyboardState {
    TextKeyboardConfig config{};
    char draft[BUFFER_BYTES] = {};
    bool upper = true;
    bool accent = false;  // la proxima vocal lleva acento
    lv_obj_t *accent_key = nullptr;
    lv_obj_t *overlay = nullptr;
    lv_obj_t *draft_label = nullptr;
    lv_obj_t *key_labels[KEY_COUNT] = {};
    lv_obj_t *shift = nullptr;
    lv_obj_t *accept = nullptr;
};

void refresh_draft(KeyboardState *s)
{
    char text[BUFFER_BYTES + 2];
    lv_snprintf(text, sizeof(text), "%s_", s->draft);
    lv_label_set_text(s->draft_label, text);
    if (s->draft[0] != '\0') lv_obj_clear_state(s->accept, LV_STATE_DISABLED);
    else lv_obj_add_state(s->accept, LV_STATE_DISABLED);
}

void refresh_accent(KeyboardState *s)
{
    lv_obj_set_style_bg_color(s->accent_key, lv_color_hex(s->accent ? BLUE_SOLID : SLATE_SOLID), LV_PART_MAIN);
}

void refresh_keys(KeyboardState *s)
{
    for (size_t i = 0; i < KEY_COUNT; ++i)
        lv_label_set_text_static(s->key_labels[i], s->upper ? KEYS[i].upper : KEYS[i].lower);
    lv_obj_set_style_bg_color(s->shift, lv_color_hex(s->upper ? BLUE_SOLID : SLATE_SOLID), LV_PART_MAIN);
}

// After deleting, capitals come back where typing would have had them.
void auto_capitalize(KeyboardState *s)
{
    const size_t length = strlen(s->draft);
    s->upper = length == 0 || (s->config.capitalize_words && s->draft[length - 1] == ' ');
    refresh_keys(s);
}

void erase_last_char(char *text)
{
    size_t length = strlen(text);
    if (length == 0) return;
    --length;
    while (length > 0 && (static_cast<uint8_t>(text[length]) & 0xC0) == 0x80) --length;
    text[length] = '\0';
}

void key_event(lv_event_t *event)
{
    // Las teclas de texto actuan al TOCAR (como un teclado de verdad): LV_EVENT_CLICKED se pierde si el toque dura
    // mas de ~0,4 s o se mueve un poco. Aceptar y Cancelar actuan al soltar; Borrar repite al mantenerlo.
    if (event == nullptr) return;
    const lv_event_code_t trigger = lv_event_get_code(event);
    if (trigger != LV_EVENT_PRESSED && trigger != LV_EVENT_RELEASED && trigger != LV_EVENT_LONG_PRESSED_REPEAT) return;
    auto *s = static_cast<KeyboardState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t code = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    const size_t length = strlen(s->draft);

    if (code >= 0 && code < static_cast<intptr_t>(KEY_COUNT)) {
        const char *glyph = s->upper ? KEYS[code].upper : KEYS[code].lower;
        if (s->accent) {  // vocal con acento
            for (const AccentDef &accent : ACCENTS)
                if (strcmp(glyph, accent.plain) == 0) { glyph = accent.accented; break; }
            s->accent = false;
            refresh_accent(s);
        }
        const size_t add = strlen(glyph);
        size_t chars = 0;
        for (size_t i = 0; i < length; ++i)
            if ((static_cast<uint8_t>(s->draft[i]) & 0xC0) != 0x80) ++chars;
        if (chars < s->config.max_chars && length + add <= s->config.max_bytes)
            memcpy(s->draft + length, glyph, add + 1);
        if (s->upper && code >= static_cast<intptr_t>(FIRST_LETTER) && code <= static_cast<intptr_t>(LAST_LETTER)) {
            s->upper = false;  // Mayus vale para una letra
            refresh_keys(s);
        }
    } else if (code == CODE_ACCENT) {
        s->accent = !s->accent;
        refresh_accent(s);
        return;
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
        if (length > 0 && s->draft[length - 1] != ' ' && length + 1 <= s->config.max_bytes) {
            s->draft[length] = ' ';
            s->draft[length + 1] = '\0';
            if (s->config.capitalize_words) { s->upper = true; refresh_keys(s); }
        }
    } else if (code == CODE_ACCEPT) {
        size_t end = length;
        while (end > 0 && s->draft[end - 1] == ' ') s->draft[--end] = '\0';
        if (end == 0) return;
        if (s->config.accept != nullptr) s->config.accept(s->draft, s->config.context);
        lv_obj_del(s->overlay); // frees `s`; safe from a child callback in LVGL 8
        return;
    } else if (code == CODE_CANCEL) {
        if (s->config.cancel != nullptr) s->config.cancel(s->config.context);
        lv_obj_del(s->overlay);
        return;
    }
    refresh_draft(s);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<KeyboardState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~KeyboardState(); lv_mem_free(state); }
}

lv_obj_t *add_key(KeyboardState *s, lv_obj_t *window, const char *text, intptr_t code, lv_coord_t x,
                  lv_coord_t y, lv_coord_t w, uint32_t color, uint32_t pressed)
{
    const bool on_release = code == CODE_ACCEPT || code == CODE_CANCEL || code == CODE_CLEAR;
    lv_obj_t *key = create_button(window, text);
    lv_obj_set_size(key, w, 48);
    lv_obj_set_pos(key, x, y);
    make_button_solid(key);
    lv_obj_set_style_bg_color(key, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(key, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_pad_all(key, 0, LV_PART_MAIN);
    lv_obj_set_user_data(key, s);
    lv_obj_add_event_cb(key, key_event, on_release ? LV_EVENT_RELEASED : LV_EVENT_PRESSED, reinterpret_cast<void *>(code));
    if (code == CODE_BACKSPACE) lv_obj_add_event_cb(key, key_event, LV_EVENT_LONG_PRESSED_REPEAT, reinterpret_cast<void *>(code));
    return key;
}

} // namespace

lv_obj_t *open_text_keyboard(lv_obj_t *screen, const TextKeyboardConfig &config)
{
    if (screen == nullptr) return nullptr;
    void *memory = lv_mem_alloc(sizeof(KeyboardState));
    if (memory == nullptr) return nullptr;
    auto *s = new (memory) KeyboardState();
    s->config = config;
    if (s->config.max_bytes >= BUFFER_BYTES) s->config.max_bytes = BUFFER_BYTES - 1;
    if (config.initial != nullptr) lv_snprintf(s->draft, sizeof(s->draft), "%s", config.initial);
    s->upper = s->draft[0] == '\0';

    s->overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(s->overlay);
    lv_obj_set_size(s->overlay, 800, 480);
    lv_obj_set_pos(s->overlay, 0, 0);
    lv_obj_set_style_bg_color(s->overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s->overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(s->overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->overlay, LV_OBJ_FLAG_CLICKABLE); // swallows taps, does not close
    lv_obj_add_event_cb(s->overlay, free_state_event, LV_EVENT_DELETE, s);

    lv_obj_t *window = create_panel(s->overlay, 760, 396);
    lv_obj_set_pos(window, 20, 36);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_clear_flag(window, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *display = create_panel(window, 728, 48);
    lv_obj_set_pos(display, 16, 8);
    lv_obj_set_style_pad_all(display, 0, 0);
    lv_obj_set_style_radius(display, 12, 0);
    lv_obj_set_style_border_color(display, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_clear_flag(display, LV_OBJ_FLAG_SCROLLABLE);
    s->draft_label = create_label(display, "", COLOR_TEXT);
    lv_obj_set_style_text_font(s->draft_label, ui_title_font(), 0);
    set_single_line_label(s->draft_label, 560);
    lv_obj_set_style_text_align(s->draft_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s->draft_label);

    for (size_t i = 0; i < KEY_COUNT; ++i) {
        lv_coord_t x;
        lv_coord_t y;
        if (i < 10) { x = static_cast<lv_coord_t>(16 + i * 73); y = ROW_Y[0]; }
        else if (i < 20) { x = static_cast<lv_coord_t>(16 + (i - 10) * 73); y = ROW_Y[1]; }
        else if (i < 30) { x = static_cast<lv_coord_t>(16 + (i - 20) * 73); y = ROW_Y[2]; }
        else if (i < 37) { x = static_cast<lv_coord_t>(121 + (i - 30) * 73); y = ROW_Y[3]; }
        else if (i == 37) { x = 121; y = ROW_Y[4]; }  // u con dieresis
        else { x = static_cast<lv_coord_t>(194 + (i - 38) * 73); y = ROW_Y[4]; }
        lv_obj_t *key = add_key(s, window, KEYS[i].lower, static_cast<intptr_t>(i), x, y, 68,
                                COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        s->key_labels[i] = lv_obj_get_child(key, 0);
        lv_obj_set_style_text_font(s->key_labels[i], ui_title_font(), 0);
    }
    s->shift = add_key(s, window, "Mayús", CODE_SHIFT, 16, ROW_Y[3], 100, SLATE_SOLID, SLATE_PRESSED);
    add_key(s, window, "Borrar", CODE_BACKSPACE, 632, ROW_Y[3], 112, RED_SOLID, RED_PRESSED);
    s->accent_key = add_key(s, window, "\xC2\xB4 Acento", CODE_ACCENT, 16, ROW_Y[4], 100, SLATE_SOLID, SLATE_PRESSED);
    add_key(s, window, "Cancelar", CODE_CANCEL, 16, ROW_Y[5], 170, SLATE_SOLID, SLATE_PRESSED);
    add_key(s, window, "Espacio", CODE_SPACE, 191, ROW_Y[5], 363, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    s->accept = add_key(s, window, "Aceptar", CODE_ACCEPT, 559, ROW_Y[5], 185, GREEN_SOLID, GREEN_PRESSED);
    // Vaciar todo el texto: boton pequeno dentro del campo, lejos de Espacio.
    lv_obj_t *clear = add_key(s, display, LV_SYMBOL_CLOSE, CODE_CLEAR, 664, 5, 54, SLATE_SOLID, SLATE_PRESSED);
    lv_obj_set_size(clear, 54, 38);
    refresh_keys(s);
    refresh_draft(s);
    return s->overlay;
}

} // namespace banco_ui
