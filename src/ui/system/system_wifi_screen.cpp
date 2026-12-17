#include "system_wifi_screen.h"

#include <new>
#include <string.h>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t ROWS_PER_PAGE = 4;
constexpr lv_coord_t ROW_H = 52;
constexpr lv_coord_t ROW_STEP = 58;
constexpr lv_coord_t BODY_Y = 116;
constexpr lv_coord_t BODY_H = 276;
constexpr uint8_t MAX_LEN = 32;
constexpr uint8_t MIN_LEN = 8;
constexpr uint8_t SECRET_SECONDS = 10;

constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t ORANGE_SOLID = 0xC2410C;
constexpr uint32_t ORANGE_PRESSED = 0x9A3412;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;
constexpr uint32_t RED_SOLID = 0xD32F2F;
constexpr uint32_t RED_PRESSED = 0xB71C1C;

enum Step : uint8_t { STEP_LIST = 0, STEP_KEY = 1, STEP_RESULT = 2 };
enum class Result : uint8_t { CONNECTING, SUCCESS, FAILURE };
enum KeyKind : intptr_t { KEY_CHAR = 0, KEY_SHIFT, KEY_MODE, KEY_BACKSPACE, KEY_SPACE, KEY_CONNECT };

constexpr uint8_t ROW1_COUNT = 10;
constexpr uint8_t ROW2_COUNT = 9;
constexpr uint8_t ROW3_COUNT = 7;
constexpr uint8_t CHAR_KEYS = ROW1_COUNT + ROW2_COUNT + ROW3_COUNT;

const char *const LOWER_ROWS[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
const char *const UPPER_ROWS[3] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
const char *const SYMBOL_ROWS[3] = {"1234567890", "@#%&-_+=/", ".,?!:;'"};
const char *const STEP_TEXT[3] = {"1  Redes", "2  Clave", "3  Resultado"};

struct WifiState {
    SystemWifiInfo info{};
    SystemWifiActions actions{nullptr, nullptr};
    Step step = STEP_LIST;
    Result result = Result::CONNECTING;
    uint16_t page = 0;
    int32_t selected = -1;
    int32_t forget_index = -1;
    uint32_t forgotten_mask = 0;
    char text[MAX_LEN + 1] = {0};
    uint8_t len = 0;
    bool show = false;
    bool upper = false;
    bool symbols = false;
    char message[96] = {0};  // detalle del resultado
    bool manual = false;     // red oculta: el nombre se escribe en el paso 2
    bool naming = false;     // escribiendo el nombre (antes de la clave)
    char manual_name[33] = {0};

    lv_obj_t *pills[3] = {nullptr, nullptr, nullptr};
    lv_obj_t *subtitle = nullptr;
    lv_obj_t *pages[3] = {nullptr, nullptr, nullptr};
    lv_obj_t *back = nullptr;
    lv_obj_t *pager = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *prev = nullptr;
    lv_obj_t *next = nullptr;
    lv_obj_t *scan_button = nullptr;
    lv_obj_t *other_button = nullptr;

    lv_obj_t *field_label = nullptr;
    lv_obj_t *show_button = nullptr;
    lv_obj_t *char_keys[CHAR_KEYS] = {nullptr};
    lv_obj_t *shift_key = nullptr;
    lv_obj_t *mode_key = nullptr;
    lv_obj_t *connect_key = nullptr;

    lv_obj_t *spinner = nullptr;
    lv_obj_t *badge = nullptr;
    lv_obj_t *badge_mark = nullptr;
    lv_obj_t *result_title = nullptr;
    lv_obj_t *result_detail = nullptr;
    lv_obj_t *retry_button = nullptr;
    lv_obj_t *done_button = nullptr;

    lv_obj_t *popup = nullptr;
    lv_obj_t *popup_text = nullptr;
    lv_obj_t *secret_overlay = nullptr;  // ventana de "Ver clave"
    lv_obj_t *secret_label = nullptr;
    lv_obj_t *secret_hint = nullptr;
    lv_timer_t *secret_timer = nullptr;
    uint8_t secret_left = 0;
    lv_obj_t *guard_label = nullptr;
};

// ---------------------------------------------------------------- helpers

void send_action(WifiState *state, SystemWifiAction action, int32_t index)
{
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(action, index, state->actions.context);
}

void set_hidden(lv_obj_t *obj, bool hidden)
{
    if (obj == nullptr) return;
    if (hidden) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t *plain_object(lv_obj_t *parent, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return obj;
}

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                     lv_coord_t h, uint32_t color, uint32_t pressed)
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

WifiState *s_open = nullptr;        // la pantalla abierta
const char *s_password = nullptr;   // clave, solo durante CONNECT_REQUESTED

const SystemWifiNetwork *network_at(const WifiState *state, int32_t index)
{
    if (state->info.networks == nullptr || index < 0 || index >= state->info.network_count)
        return nullptr;
    return &state->info.networks[index];
}

bool is_connected(const WifiState *state, int32_t index)
{
    const SystemWifiNetwork *network = network_at(state, index);
    if (network == nullptr || !network->connected) return false;
    if (index < 32 && ((state->forgotten_mask >> index) & 1u) != 0) return false;
    return true;
}

const char *selected_name(const WifiState *state)
{
    if (state->manual) return state->manual_name;
    const SystemWifiNetwork *network = network_at(state, state->selected);
    return (network != nullptr && network->name != nullptr) ? network->name : "";
}

void key_subtitle(WifiState *state)
{
    char text[112];
    if (state->naming) {
        lv_snprintf(text, sizeof(text), "Red oculta  -  escribe el nombre exacto de la red");
    } else {
        lv_snprintf(text, sizeof(text), "Red: %s  -  clave de al menos %u caracteres",
                    selected_name(state), static_cast<unsigned>(MIN_LEN));
    }
    lv_label_set_text(state->subtitle, text);
}

void clear_secret(WifiState *state)
{
    memset(state->text, 0, sizeof(state->text));
    state->len = 0;
    if (state->field_label != nullptr) lv_label_set_text(state->field_label, "");
    state->show = false;
    state->upper = false;
    state->symbols = false;
}

// ---------------------------------------------------------------- step 1: list

void draw_signal(lv_obj_t *row, uint8_t signal, uint32_t active_color)
{
    lv_obj_t *box = plain_object(row, 34, 28);
    lv_obj_align(box, LV_ALIGN_LEFT_MID, 16, 0);
    for (int i = 0; i < 4; ++i) {
        const lv_coord_t h = static_cast<lv_coord_t>(7 + i * 7);
        lv_obj_t *bar = plain_object(box, 6, h);
        lv_obj_set_pos(bar, static_cast<lv_coord_t>(i * 9), static_cast<lv_coord_t>(28 - h));
        lv_obj_set_style_radius(bar, 2, 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(bar,
            lv_color_hex(i < signal ? active_color : COLOR_BORDER), 0);
    }
}

void draw_padlock(lv_obj_t *row, lv_coord_t x)
{
    lv_obj_t *group = plain_object(row, 20, 24);
    lv_obj_align(group, LV_ALIGN_LEFT_MID, x, 0);
    lv_obj_t *shackle = plain_object(group, 12, 14);
    lv_obj_set_pos(shackle, 4, 0);
    lv_obj_set_style_radius(shackle, 6, 0);
    lv_obj_set_style_border_width(shackle, 2, 0);
    lv_obj_set_style_border_color(shackle, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_t *body = plain_object(group, 20, 14);
    lv_obj_set_pos(body, 0, 9);
    lv_obj_set_style_radius(body, 3, 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(body, lv_color_hex(COLOR_GOLD), 0);
}

void set_step(WifiState *state, Step step);
void start_connecting(WifiState *state);
void refresh_list(WifiState *state);

void row_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (state == nullptr) return;
    const int32_t index = static_cast<int32_t>(
        reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    const SystemWifiNetwork *network = network_at(state, index);
    if (network == nullptr || is_connected(state, index)) return;
    state->selected = index;
    if (network->secure && !network->saved) {
        set_step(state, STEP_KEY);
    } else {
        set_step(state, STEP_RESULT);  // primero la pantalla; el resultado llega despues
        send_action(state, SystemWifiAction::CONNECT_REQUESTED, index);
    }
}

void forget_button_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (state == nullptr) return;
    state->forget_index = static_cast<int32_t>(
        reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    char text[112];
    const SystemWifiNetwork *network = network_at(state, state->forget_index);
    lv_snprintf(text, sizeof(text), "Se quitará la red guardada \"%s\". Tendrás que escribir la clave otra vez.",
                (network != nullptr && network->name != nullptr) ? network->name : "");
    lv_label_set_text(state->popup_text, text);
    set_hidden(state->popup, false);
    lv_obj_move_foreground(state->popup);
    if (state->guard_label != nullptr) lv_obj_move_foreground(state->guard_label);
}

void view_button_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (state == nullptr) return;
    send_action(state, SystemWifiAction::SHOW_PASSWORD_REQUESTED,
                static_cast<int32_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event))));
}

void add_row(WifiState *state, lv_obj_t *list, int32_t index, uint8_t slot)
{
    const SystemWifiNetwork &network = state->info.networks[index];
    const bool connected = is_connected(state, index);
    const bool known = connected || network.saved;
    lv_obj_t *row = create_panel(list, 752, ROW_H);
    lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(slot * ROW_STEP));
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_radius(row, 14, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(connected ? COLOR_GREEN_PALE : COLOR_SURFACE), 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(COLOR_BUTTON_PRESSED), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(row, lv_color_hex(connected ? COLOR_GREEN : COLOR_BORDER), 0);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(row, state);
    lv_obj_add_event_cb(row, row_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(index)));

    draw_signal(row, network.signal, connected ? COLOR_GREEN : COLOR_BLUE);

    lv_obj_t *name = create_label(row, network.name != nullptr ? network.name : "", COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_title_font(), 0);
    set_single_line_label(name, 330);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 68, 0);

    if (network.secure) {
        draw_padlock(row, 414);
    } else {
        lv_obj_t *open = create_label(row, "Abierta", COLOR_MUTED);
        set_single_line_label(open, 80);
        lv_obj_align(open, LV_ALIGN_LEFT_MID, 410, 0);
    }

    if (known) {
        lv_obj_t *tag = plain_object(row, 92, 30);
        lv_obj_align(tag, LV_ALIGN_LEFT_MID, 444, 0);
        lv_obj_set_style_radius(tag, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(tag, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(tag, lv_color_hex(connected ? COLOR_GREEN : COLOR_BLUE), 0);
        lv_obj_t *tag_text = create_label(tag, connected ? "Conectada" : "Guardada", COLOR_BACKGROUND);
        lv_obj_center(tag_text);

        if (network.secure) {
            lv_obj_t *view = add_button(row, "Ver clave", 544, 8, 96, 36, SLATE_SOLID, SLATE_PRESSED);
            lv_obj_set_user_data(view, state);
            lv_obj_add_event_cb(view, view_button_event, LV_EVENT_CLICKED,
                                reinterpret_cast<void *>(static_cast<intptr_t>(index)));
        }
        lv_obj_t *forget = add_button(row, "Olvidar", 648, 8, 96, 36, RED_SOLID, RED_PRESSED);
        lv_obj_set_user_data(forget, state);
        lv_obj_add_event_cb(forget, forget_button_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(index)));
    }
}

void refresh_list(WifiState *state)
{
    const uint16_t total = state->info.network_count;
    const uint16_t pages = total == 0 ? 1 : (total + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
    if (state->page >= pages) state->page = pages - 1;

    lv_obj_clean(state->pages[STEP_LIST]);
    if (total == 0 || state->info.networks == nullptr) {
        lv_obj_t *empty = create_label(state->pages[STEP_LIST],
            state->info.scanning ? "Buscando redes..." : "No se encontraron redes", COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_center(empty);
    } else {
        const uint16_t first = static_cast<uint16_t>(state->page * ROWS_PER_PAGE);
        for (uint8_t slot = 0; slot < ROWS_PER_PAGE && first + slot < total; ++slot)
            add_row(state, state->pages[STEP_LIST], static_cast<int32_t>(first + slot), slot);
    }

    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(state->page + 1),
                static_cast<unsigned>(pages));
    lv_label_set_text(state->page_label, text);
    if (state->page == 0) lv_obj_add_state(state->prev, LV_STATE_DISABLED);
    else lv_obj_clear_state(state->prev, LV_STATE_DISABLED);
    if (state->page + 1 >= pages) lv_obj_add_state(state->next, LV_STATE_DISABLED);
    else lv_obj_clear_state(state->next, LV_STATE_DISABLED);
}

void pager_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (state == nullptr) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (delta < 0 && state->page > 0) --state->page;
    else if (delta > 0) ++state->page; // refresh_list() clamps to the last page
    refresh_list(state);
}

// ---------------------------------------------------------------- step 2: password

void refresh_field(WifiState *state)
{
    if (state->len == 0) {
        lv_label_set_text(state->field_label, state->naming ? "Escribe el nombre de la red" : "Escribe la clave");
        lv_obj_set_style_text_color(state->field_label, lv_color_hex(COLOR_MUTED), 0);
    } else {
        char shown[MAX_LEN + 1];
        if (state->show || state->naming) {
            memcpy(shown, state->text, sizeof(shown));
        } else {
            memset(shown, '*', state->len);
            shown[state->len] = '\0';
        }
        lv_label_set_text(state->field_label, shown);
        memset(shown, 0, sizeof(shown));
        lv_obj_set_style_text_color(state->field_label, lv_color_hex(COLOR_TEXT), 0);
    }
    lv_obj_t *show_text = lv_obj_get_child(state->show_button, 0);
    lv_label_set_text(show_text, state->show ? "Ocultar" : "Mostrar");
    set_hidden(state->show_button, state->naming);
    lv_label_set_text(lv_obj_get_child(state->connect_key, 0), state->naming ? "Siguiente" : "Conectar");
    if (state->len >= (state->naming ? 1 : MIN_LEN)) lv_obj_clear_state(state->connect_key, LV_STATE_DISABLED);
    else lv_obj_add_state(state->connect_key, LV_STATE_DISABLED);
}

void apply_keyboard(WifiState *state)
{
    const char *const *rows = state->symbols ? SYMBOL_ROWS : (state->upper ? UPPER_ROWS : LOWER_ROWS);
    const uint8_t counts[3] = {ROW1_COUNT, ROW2_COUNT, ROW3_COUNT};
    uint8_t key = 0;
    for (uint8_t row = 0; row < 3; ++row) {
        for (uint8_t i = 0; i < counts[row]; ++i, ++key) {
            char text[2] = {rows[row][i], '\0'};
            lv_label_set_text(lv_obj_get_child(state->char_keys[key], 0), text);
        }
    }
    lv_label_set_text(lv_obj_get_child(state->mode_key, 0), state->symbols ? "ABC" : "123");
    set_hidden(state->shift_key, state->symbols);
    lv_obj_set_style_bg_color(state->shift_key,
        lv_color_hex(state->upper ? BLUE_SOLID : SLATE_SOLID), LV_PART_MAIN);
}

void key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_event_get_user_data(event));
    lv_obj_t *button = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (state == nullptr || button == nullptr) return;
    const intptr_t kind = reinterpret_cast<intptr_t>(lv_obj_get_user_data(button));

    switch (kind) {
    case KEY_CHAR: {
        const char *text = lv_label_get_text(lv_obj_get_child(button, 0));
        if (text != nullptr && text[0] != '\0' && state->len < MAX_LEN) {
            state->text[state->len++] = text[0];
            state->text[state->len] = '\0';
        }
        if (state->upper && !state->symbols) { state->upper = false; apply_keyboard(state); }
        break;
    }
    case KEY_SPACE:
        if (state->len < MAX_LEN) { state->text[state->len++] = ' '; state->text[state->len] = '\0'; }
        break;
    case KEY_BACKSPACE:
        if (state->len > 0) state->text[--state->len] = '\0';
        break;
    case KEY_SHIFT:
        if (!state->symbols) { state->upper = !state->upper; apply_keyboard(state); }
        break;
    case KEY_MODE:
        state->symbols = !state->symbols;
        state->upper = false;
        apply_keyboard(state);
        break;
    case KEY_CONNECT:
        if (state->naming) {
            if (state->len >= 1) {
                memcpy(state->manual_name, state->text, sizeof(state->manual_name));
                state->naming = false;
                memset(state->text, 0, sizeof(state->text));
                state->len = 0;
                key_subtitle(state);
            }
            break;
        }
        if (state->len >= MIN_LEN) {
            char password[MAX_LEN + 1];
            memcpy(password, state->text, sizeof(password));
            set_step(state, STEP_RESULT); // wipes the text typed here
            s_password = password;
            send_action(state, SystemWifiAction::CONNECT_REQUESTED, state->manual ? -2 : state->selected);
            s_password = nullptr;
            memset(password, 0, sizeof(password));
            return;
        }
        break;
    default: break;
    }
    refresh_field(state);
}

void toggle_show_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    state->show = !state->show;
    refresh_field(state);
}

lv_obj_t *add_key(WifiState *state, lv_obj_t *parent, KeyKind kind, lv_coord_t x, lv_coord_t y,
                  lv_coord_t w, const char *text, uint32_t color, uint32_t pressed)
{
    lv_obj_t *key = add_button(parent, text, x, y, w, 44, color, pressed);
    lv_obj_set_style_border_width(key, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(key, 10, LV_PART_MAIN);
    lv_obj_set_user_data(key, reinterpret_cast<void *>(static_cast<intptr_t>(kind)));
    lv_obj_add_event_cb(key, key_event, LV_EVENT_CLICKED, state);
    return key;
}

void build_password_page(WifiState *state, lv_obj_t *page)
{
    lv_obj_t *field = create_panel(page, 752, 52);
    lv_obj_set_pos(field, 0, 0);
    lv_obj_set_style_pad_all(field, 0, 0);
    lv_obj_set_style_radius(field, 14, 0);
    lv_obj_set_style_border_color(field, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(field, 2, 0);
    state->field_label = create_label(field, "", COLOR_TEXT);
    lv_obj_set_style_text_font(state->field_label, ui_title_font(), 0);
    set_single_line_label(state->field_label, 560);
    lv_obj_align(state->field_label, LV_ALIGN_LEFT_MID, 16, 0);
    state->show_button = add_button(field, "Mostrar", 588, 6, 150, 36, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(state->show_button, toggle_show_event, LV_EVENT_CLICKED, state);

    const lv_coord_t base_y = 62;
    const lv_coord_t step_y = 48;
    const lv_coord_t key_w = 71;
    const lv_coord_t pitch = 75;
    uint8_t key = 0;
    for (uint8_t i = 0; i < ROW1_COUNT; ++i, ++key) {
        state->char_keys[key] = add_key(state, page, KEY_CHAR,
            static_cast<lv_coord_t>(3 + i * pitch), base_y, key_w, "a", COLOR_BUTTON_SECONDARY,
            COLOR_BUTTON_PRESSED);
        lv_obj_set_style_text_font(lv_obj_get_child(state->char_keys[key], 0), ui_title_font(), 0);
    }
    for (uint8_t i = 0; i < ROW2_COUNT; ++i, ++key) {
        state->char_keys[key] = add_key(state, page, KEY_CHAR,
            static_cast<lv_coord_t>(40 + i * pitch), static_cast<lv_coord_t>(base_y + step_y),
            key_w, "a", COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        lv_obj_set_style_text_font(lv_obj_get_child(state->char_keys[key], 0), ui_title_font(), 0);
    }
    const lv_coord_t row3_y = static_cast<lv_coord_t>(base_y + 2 * step_y);
    state->shift_key = add_key(state, page, KEY_SHIFT, 3, row3_y, 112, "Mayús", SLATE_SOLID,
                               SLATE_PRESSED);
    for (uint8_t i = 0; i < ROW3_COUNT; ++i, ++key) {
        state->char_keys[key] = add_key(state, page, KEY_CHAR,
            static_cast<lv_coord_t>(119 + i * pitch), row3_y, key_w, "a", COLOR_BUTTON_SECONDARY,
            COLOR_BUTTON_PRESSED);
        lv_obj_set_style_text_font(lv_obj_get_child(state->char_keys[key], 0), ui_title_font(), 0);
    }
    lv_obj_t *backspace = add_key(state, page, KEY_BACKSPACE, 644, row3_y, 105, "", SLATE_SOLID,
                                  SLATE_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(backspace, 0), &lv_font_montserrat_16, 0);
    lv_label_set_text(lv_obj_get_child(backspace, 0), LV_SYMBOL_BACKSPACE);

    const lv_coord_t row4_y = static_cast<lv_coord_t>(base_y + 3 * step_y);
    state->mode_key = add_key(state, page, KEY_MODE, 3, row4_y, 140, "123", SLATE_SOLID,
                              SLATE_PRESSED);
    add_key(state, page, KEY_SPACE, 147, row4_y, 424, "Espacio", COLOR_BUTTON_SECONDARY,
            COLOR_BUTTON_PRESSED);
    state->connect_key = add_key(state, page, KEY_CONNECT, 575, row4_y, 174, "Conectar",
                                 GREEN_SOLID, GREEN_PRESSED);
}

// ---------------------------------------------------------------- step 3: result

void apply_result(WifiState *state)
{
    const bool connecting = state->result == Result::CONNECTING;
    const bool success = state->result == Result::SUCCESS;
    set_hidden(state->spinner, !connecting);
    set_hidden(state->badge, connecting);
    char detail[96];

    if (connecting) {
        lv_label_set_text(state->result_title, "Conectando...");
        lv_obj_set_style_text_color(state->result_title, lv_color_hex(COLOR_TEXT), 0);
        lv_snprintf(detail, sizeof(detail), "Red: %s", selected_name(state));
        set_hidden(state->retry_button, true);
        set_hidden(state->done_button, true);
    } else {
        const uint32_t vivid = success ? COLOR_GREEN : COLOR_RED;
        lv_obj_set_style_bg_color(state->badge, lv_color_hex(success ? COLOR_GREEN_PALE : COLOR_RED_PALE), 0);
        lv_obj_set_style_border_color(state->badge, lv_color_hex(vivid), 0);
        lv_label_set_text(state->badge_mark, success ? LV_SYMBOL_OK : LV_SYMBOL_CLOSE);
        lv_obj_set_style_text_color(state->badge_mark, lv_color_hex(vivid), 0);
        lv_obj_center(state->badge_mark);
        lv_label_set_text(state->result_title, success ? "Conectado" : "No se pudo conectar");
        lv_obj_set_style_text_color(state->result_title, lv_color_hex(vivid), 0);
        if (success) lv_snprintf(detail, sizeof(detail), "Red: %s", selected_name(state));
        else lv_snprintf(detail, sizeof(detail), "%s",
                         state->message[0] != '\0' ? state->message : "Revisa la clave e inténtalo de nuevo");

        set_hidden(state->retry_button, success);
        set_hidden(state->done_button, false);
        lv_obj_set_x(state->done_button, success ? 276 : 392);
        lv_obj_set_style_bg_color(state->done_button,
            lv_color_hex(success ? GREEN_SOLID : SLATE_SOLID), LV_PART_MAIN);
        lv_obj_set_style_bg_color(state->done_button,
            lv_color_hex(success ? GREEN_PRESSED : SLATE_PRESSED), LV_PART_MAIN | LV_STATE_PRESSED);
    }
    lv_label_set_text(state->result_detail, detail);
}

void start_connecting(WifiState *state)
{
    state->result = Result::CONNECTING;
    state->message[0] = '\0';
    apply_result(state);
}

void retry_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    const SystemWifiNetwork *network = network_at(state, state->selected);
    if (state->manual || (network != nullptr && network->secure && !network->saved)) {
        set_step(state, STEP_KEY);  // la clave no se conserva: se escribe otra vez
        return;
    }
    start_connecting(state);
    send_action(state, SystemWifiAction::CONNECT_REQUESTED, state->selected);
}

void done_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    send_action(static_cast<WifiState *>(lv_event_get_user_data(event)), SystemWifiAction::DONE, -1);
}

void other_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    state->manual = true;
    state->naming = true;
    state->selected = -1;
    memset(state->manual_name, 0, sizeof(state->manual_name));
    set_step(state, STEP_KEY);
}

void scan_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    send_action(static_cast<WifiState *>(lv_event_get_user_data(event)), SystemWifiAction::SCAN_REQUESTED, -1);
}

void build_result_page(WifiState *state, lv_obj_t *page)
{
    state->spinner = lv_spinner_create(page, 1000, 60);
    lv_obj_set_size(state->spinner, 96, 96);
    lv_obj_set_pos(state->spinner, 328, 20);
    lv_obj_set_style_arc_width(state->spinner, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_width(state->spinner, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(state->spinner, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_arc_color(state->spinner, lv_color_hex(COLOR_BLUE), LV_PART_INDICATOR);
    lv_obj_clear_flag(state->spinner, LV_OBJ_FLAG_CLICKABLE);

    state->badge = plain_object(page, 96, 96);
    lv_obj_set_pos(state->badge, 328, 20);
    lv_obj_set_style_radius(state->badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(state->badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(state->badge, 4, 0);
    state->badge_mark = create_label(state->badge, LV_SYMBOL_OK, COLOR_GREEN);
    lv_obj_set_style_text_font(state->badge_mark, &lv_font_montserrat_26, 0);
    lv_obj_center(state->badge_mark);

    state->result_title = create_label(page, "", COLOR_TEXT);
    lv_obj_set_style_text_font(state->result_title, ui_title_font(), 0);
    set_single_line_label(state->result_title, 640);
    lv_obj_set_style_text_align(state->result_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(state->result_title, 56, 134);
    state->result_detail = create_label(page, "", COLOR_MUTED);
    set_single_line_label(state->result_detail, 640);
    lv_obj_set_style_text_align(state->result_detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(state->result_detail, 56, 172);

    state->retry_button = add_button(page, "Reintentar", 176, 212, 200, 52, ORANGE_SOLID, ORANGE_PRESSED);
    lv_obj_add_event_cb(state->retry_button, retry_event, LV_EVENT_CLICKED, state);
    state->done_button = add_button(page, "Listo", 276, 212, 200, 52, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_add_event_cb(state->done_button, done_event, LV_EVENT_CLICKED, state);
}

// ---------------------------------------------------------------- steps

void update_pills(WifiState *state)
{
    for (int i = 0; i < 3; ++i) {
        const bool active = i == state->step;
        const bool done = i < state->step;
        const uint32_t fill = active ? BLUE_SOLID : (done ? COLOR_GREEN_PALE : COLOR_SURFACE);
        const uint32_t edge = active ? COLOR_BLUE : (done ? COLOR_GREEN : COLOR_BORDER);
        lv_obj_set_style_bg_color(state->pills[i], lv_color_hex(fill), 0);
        lv_obj_set_style_border_color(state->pills[i], lv_color_hex(edge), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(state->pills[i], 0),
            lv_color_hex(active ? 0xFFFFFF : uint32_t(done ? COLOR_GREEN : COLOR_MUTED)), 0);
    }
}

void set_step(WifiState *state, Step step)
{
    if (step != STEP_KEY) clear_secret(state); // the typed key never outlives step 2
    if (step == STEP_LIST) {
        state->manual = false;
        state->naming = false;
        memset(state->manual_name, 0, sizeof(state->manual_name));
    }
    state->step = step;
    for (int i = 0; i < 3; ++i) set_hidden(state->pages[i], i != step);
    set_hidden(state->pager, step != STEP_LIST);
    set_hidden(state->scan_button, step != STEP_LIST);
    set_hidden(state->other_button, step != STEP_LIST);
    update_pills(state);

    char text[112];
    switch (step) {
    case STEP_LIST:
        lv_label_set_text(state->subtitle, "Elige una red disponible");
        break;
    case STEP_KEY:
        key_subtitle(state);
        apply_keyboard(state);
        refresh_field(state);
        break;
    case STEP_RESULT:
        lv_label_set_text(state->subtitle, "Estado de la conexión");
        start_connecting(state);
        break;
    }
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    if (state->step == STEP_LIST) {
        send_action(state, SystemWifiAction::BACK, -1);
        return;
    }
    if (state->step == STEP_RESULT && state->result == Result::CONNECTING)
        send_action(state, SystemWifiAction::CANCEL_REQUESTED, -1);
    set_step(state, STEP_LIST);
}

void popup_confirm_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    const int32_t index = state->forget_index;
    if (index >= 0 && index < 32) state->forgotten_mask |= (1u << index); // hasta que llegue la lista nueva
    state->forget_index = -1;
    set_hidden(state->popup, true);
    send_action(state, SystemWifiAction::FORGET_REQUESTED, index);
    refresh_list(state);
}

void popup_cancel_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    state->forget_index = -1;
    set_hidden(state->popup, true);
}

void build_popup(WifiState *state, lv_obj_t *screen)
{
    state->popup = lv_obj_create(screen);
    lv_obj_remove_style_all(state->popup);
    lv_obj_set_size(state->popup, 800, 480);
    lv_obj_set_pos(state->popup, 0, 0);
    lv_obj_set_style_bg_color(state->popup, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(state->popup, LV_OPA_60, 0);
    lv_obj_clear_flag(state->popup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(state->popup, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(state->popup, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *dialog = create_panel(state->popup, 480, 220);
    lv_obj_set_pos(dialog, 160, 130);
    lv_obj_set_style_border_color(dialog, lv_color_hex(COLOR_RED), 0);
    lv_obj_set_style_border_width(dialog, 2, 0);
    lv_obj_t *title = create_label(dialog, "¿Olvidar esta red?", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 440);
    lv_obj_set_pos(title, 0, 0);
    state->popup_text = create_label(dialog, "", COLOR_MUTED);
    lv_obj_set_width(state->popup_text, 440);
    lv_obj_set_pos(state->popup_text, 0, 48);
    lv_obj_t *confirm = add_button(dialog, "Confirmar", 0, 136, 212, 48, RED_SOLID, RED_PRESSED);
    lv_obj_add_event_cb(confirm, popup_confirm_event, LV_EVENT_CLICKED, state);
    lv_obj_t *cancel = add_button(dialog, "Cancelar", 228, 136, 212, 48, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(cancel, popup_cancel_event, LV_EVENT_CLICKED, state);
}

// ---------------------------------------------------------------- "Ver clave"

void close_secret(WifiState *state)
{
    if (state->secret_timer != nullptr) {
        lv_timer_del(state->secret_timer);
        state->secret_timer = nullptr;
    }
    if (state->secret_label != nullptr) lv_label_set_text(state->secret_label, "");
    if (state->secret_overlay != nullptr) lv_obj_del(state->secret_overlay);
    state->secret_overlay = nullptr;
    state->secret_label = nullptr;
    state->secret_hint = nullptr;
}

void secret_hint_text(WifiState *state)
{
    char text[40];
    lv_snprintf(text, sizeof(text), "Se oculta en %u s", static_cast<unsigned>(state->secret_left));
    if (state->secret_hint != nullptr) lv_label_set_text(state->secret_hint, text);
}

void secret_tick(lv_timer_t *timer)
{
    auto *state = static_cast<WifiState *>(timer->user_data);
    if (state == nullptr) return;
    if (state->secret_left > 0) --state->secret_left;
    if (state->secret_left == 0) close_secret(state);
    else secret_hint_text(state);
}

void secret_close_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<WifiState *>(lv_event_get_user_data(event));
    if (state != nullptr) close_secret(state);
}

lv_obj_t *add_pager_button(WifiState *state, lv_obj_t *parent, const char *symbol, lv_coord_t x,
                           intptr_t delta)
{
    lv_obj_t *button = add_button(parent, "", x, 0, 64, 44, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    lv_label_set_text(label, symbol);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0);
    lv_obj_set_style_border_width(button, 1, LV_PART_MAIN);
    lv_obj_set_user_data(button, state);
    lv_obj_add_event_cb(button, pager_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(delta));
    return button;
}

void idle_timeout(void *context)
{
    send_action(static_cast<WifiState *>(context), SystemWifiAction::TIMEOUT, -1);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<WifiState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    if (s_open == state) s_open = nullptr;
    close_secret(state);
    memset(state->text, 0, sizeof(state->text));
    state->~WifiState();
    lv_mem_free(state);
}

} // namespace

lv_obj_t *create_system_wifi_screen(lv_obj_t *screen, const SystemWifiInfo &info,
                                    SystemWifiActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(WifiState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) WifiState();
    state->info = info;
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    lv_obj_t *heading = create_label(screen, "Wi-Fi", COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 300);
    lv_obj_set_pos(heading, 28, 52);
    for (int i = 0; i < 3; ++i) {
        lv_obj_t *pill = plain_object(screen, 112, 32);
        lv_obj_set_pos(pill, static_cast<lv_coord_t>(416 + i * 124), 52);
        lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(pill, 1, 0);
        lv_obj_t *text = create_label(pill, STEP_TEXT[i], COLOR_MUTED);
        lv_obj_center(text);
        state->pills[i] = pill;
    }
    state->subtitle = create_label(screen, "", COLOR_MUTED);
    set_single_line_label(state->subtitle, 744);
    lv_obj_set_pos(state->subtitle, 30, 90);

    for (int i = 0; i < 3; ++i) {
        lv_obj_t *page = plain_object(screen, 752, BODY_H);
        lv_obj_set_pos(page, 24, BODY_Y);
        state->pages[i] = page;
    }
    build_password_page(state, state->pages[STEP_KEY]);
    build_result_page(state, state->pages[STEP_RESULT]);

    state->back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_add_event_cb(state->back, back_event, LV_EVENT_CLICKED, state);

    state->pager = plain_object(screen, 240, 44);
    lv_obj_set_pos(state->pager, 536, 400);
    state->prev = add_pager_button(state, state->pager, LV_SYMBOL_LEFT, 0, -1);
    style_pager_button(state->prev);
    state->next = add_pager_button(state, state->pager, LV_SYMBOL_RIGHT, 176, 1);
    style_pager_button(state->next);
    state->page_label = create_label(state->pager, "1 / 1", COLOR_TEXT);
    lv_obj_set_width(state->page_label, 112);
    lv_obj_set_style_text_align(state->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(state->page_label, LV_ALIGN_CENTER, 0, 0);

    state->scan_button = add_button(screen, "Buscar redes", 150, 50, 150, 36, SLATE_SOLID, SLATE_PRESSED);
    lv_obj_add_event_cb(state->scan_button, scan_event, LV_EVENT_CLICKED, state);
    state->other_button = add_button(screen, "Otra red", 308, 50, 100, 36, SLATE_SOLID, SLATE_PRESSED);
    lv_obj_add_event_cb(state->other_button, other_event, LV_EVENT_CLICKED, state);

    build_popup(state, screen);
    refresh_list(state);
    set_step(state, STEP_LIST);
    state->guard_label = start_student_idle_guard(screen, 196, 404, 350, idle_timeout, state);
    s_open = state;
    return screen;
}

const char *system_wifi_password() { return s_password; }

const char *system_wifi_manual_name() { return s_open != nullptr ? s_open->manual_name : ""; }

void system_wifi_show_password(const char *network, const char *password)
{
    WifiState *state = s_open;
    if (state == nullptr) return;
    close_secret(state);
    lv_obj_t *screen = lv_obj_get_screen(state->back);
    state->secret_overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(state->secret_overlay);
    lv_obj_set_size(state->secret_overlay, 800, 480);
    lv_obj_set_style_bg_color(state->secret_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(state->secret_overlay, LV_OPA_60, 0);
    lv_obj_add_flag(state->secret_overlay, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *dialog = create_panel(state->secret_overlay, 560, 250);
    lv_obj_set_pos(dialog, 120, 115);
    lv_obj_set_style_border_color(dialog, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(dialog, 2, 0);
    char title_text[72];
    lv_snprintf(title_text, sizeof(title_text), "Clave de %s", network != nullptr ? network : "");
    lv_obj_t *title = create_label(dialog, title_text, COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 520);
    lv_obj_set_pos(title, 0, 0);
    state->secret_label = create_label(dialog, password != nullptr ? password : "Esta red no tiene clave guardada",
                                       password != nullptr ? COLOR_TEXT : COLOR_MUTED);
    lv_obj_set_style_text_font(state->secret_label, ui_title_font(), 0);
    lv_label_set_long_mode(state->secret_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(state->secret_label, 520);
    lv_obj_set_pos(state->secret_label, 0, 52);
    state->secret_hint = create_label(dialog, "", COLOR_MUTED);
    lv_obj_set_pos(state->secret_hint, 0, 150);
    lv_obj_t *close = add_button(dialog, "Ocultar", 160, 176, 200, 48, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_add_event_cb(close, secret_close_event, LV_EVENT_CLICKED, state);
    state->secret_left = SECRET_SECONDS;
    secret_hint_text(state);
    state->secret_timer = lv_timer_create(secret_tick, 1000, state);
}

bool system_wifi_list_visible() { return s_open != nullptr && s_open->step == STEP_LIST; }

void system_wifi_show_result(bool success, const char *detail)
{
    WifiState *state = s_open;
    if (state == nullptr || state->step != STEP_RESULT || state->result != Result::CONNECTING) return;
    state->result = success ? Result::SUCCESS : Result::FAILURE;
    lv_snprintf(state->message, sizeof(state->message), "%s", detail != nullptr ? detail : "");
    apply_result(state);
}

void system_wifi_update(const SystemWifiInfo &info)
{
    WifiState *state = s_open;
    if (state == nullptr) return;
    state->info = info;
    state->forgotten_mask = 0;
    refresh_list(state);
}

} // namespace banco_ui
