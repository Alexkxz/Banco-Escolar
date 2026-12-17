#include "teacher_nfc_screen.h"

#include <new>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t ROWS_PER_PAGE = 4;
constexpr uint8_t MAX_STUDENTS = 40;
constexpr lv_coord_t ROW_Y = 96;
constexpr lv_coord_t ROW_PITCH = 72;
constexpr uint32_t WAIT_WINDOW_MS = 5000;
constexpr uint32_t SUCCESS_MS = 1500;
constexpr uint32_t USED_MS = 2500;
constexpr lv_coord_t RING_SIZE = 170;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t ORANGE_SOLID = 0xC2410C;
constexpr uint32_t ORANGE_PRESSED = 0x9A3412;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;
constexpr ThemeColor AMBER_PALE{ColorToken::GOLD_PALE};
constexpr const char *EXAMPLE_UID = "XX XX XX XX";

enum class Mode : uint8_t { WAITING, VERIFYING, SUCCESS, USED };

struct Row {
    lv_obj_t *panel = nullptr;
    lv_obj_t *initials = nullptr;
    lv_obj_t *name = nullptr;
    lv_obj_t *uid = nullptr;
    lv_obj_t *chip = nullptr;
    lv_obj_t *chip_label = nullptr;
    lv_obj_t *link = nullptr;
    lv_obj_t *change = nullptr;
    lv_obj_t *remove = nullptr;
};

struct NfcState {
    TeacherNfcInfo info{};
    TeacherNfcActions actions{nullptr, nullptr};
    uint8_t count = 0;
    bool linked[MAX_STUDENTS] = {false};
    const char *uid[MAX_STUDENTS] = {nullptr};
    uint8_t page = 0;
    Row rows[ROWS_PER_PAGE];
    lv_obj_t *prev = nullptr;
    lv_obj_t *next = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *empty = nullptr;
    lv_obj_t *warning = nullptr;
    // Reader chip
    lv_obj_t *reader_chip = nullptr;
    lv_obj_t *reader_dot = nullptr;
    lv_obj_t *reader_label = nullptr;
    // "Quitar" confirmation (real mode)
    lv_obj_t *confirm = nullptr;
    lv_obj_t *confirm_yes = nullptr;
    lv_obj_t *confirm_no = nullptr;
    // "Acerca la tarjeta" window
    lv_obj_t *overlay = nullptr;
    lv_obj_t *title = nullptr;
    lv_obj_t *ring = nullptr;
    lv_obj_t *seconds = nullptr;
    lv_obj_t *symbol = nullptr;
    lv_obj_t *detail = nullptr;
    lv_obj_t *result = nullptr;
    lv_obj_t *demo_read = nullptr;
    lv_obj_t *demo_used = nullptr;
    lv_obj_t *cancel = nullptr;
    lv_timer_t *timer = nullptr;
    Mode mode = Mode::WAITING;
    uint32_t mode_started = 0;
    uint32_t last_seconds = 0;
    uint8_t target = 0;
    lv_obj_t *screen = nullptr;
};

NfcState *s_open = nullptr;  // the screen on display

void paint_button(lv_obj_t *button, uint32_t color, uint32_t pressed)
{
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
}

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h, uint32_t color, uint32_t pressed)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    paint_button(button, color, pressed);
    return button;
}

void set_enabled(lv_obj_t *button, bool enabled)
{
    if (button == nullptr) return;
    if (enabled) lv_obj_clear_state(button, LV_STATE_DISABLED);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
}

void set_shown(lv_obj_t *obj, bool shown)
{
    if (obj == nullptr) return;
    if (shown) lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

void notify(NfcState *s, TeacherNfcAction action, uint8_t index)
{
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(action, index, s->actions.context);
}

uint8_t page_count(const NfcState *s)
{
    return s->count == 0 ? 1 : static_cast<uint8_t>((s->count + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
}

void refresh(NfcState *s)
{
    for (uint8_t r = 0; r < ROWS_PER_PAGE; ++r) {
        Row &row = s->rows[r];
        const uint16_t index = static_cast<uint16_t>(s->page * ROWS_PER_PAGE + r);
        if (index >= s->count) {
            lv_obj_add_flag(row.panel, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const TeacherNfcStudent &student = s->info.students[index];
        const bool linked = s->linked[index];
        lv_obj_clear_flag(row.panel, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(row.initials, student.initials != nullptr ? student.initials : "");
        lv_label_set_text(row.name, student.name != nullptr ? student.name : "");
        lv_obj_set_style_text_font(row.name, ui_title_font(), 0);
        set_name_label(row.name, student.name, 248, 44);

        char text[40];
        if (linked && !s->info.demo) lv_snprintf(text, sizeof(text), "Tarjeta registrada");
        else if (linked) lv_snprintf(text, sizeof(text), "UID: %s", s->uid[index] != nullptr ? s->uid[index] : EXAMPLE_UID);
        else lv_snprintf(text, sizeof(text), "Sin tarjeta");
        lv_label_set_text(row.uid, text);
        lv_obj_set_style_text_color(row.uid, lv_color_hex(linked ? COLOR_GREEN : COLOR_MUTED), 0);

        lv_label_set_text(row.chip_label, linked ? "Vinculada" : "Sin vincular");
        lv_obj_set_style_text_color(row.chip_label, lv_color_hex(linked ? COLOR_GREEN : COLOR_GOLD), 0);
        lv_obj_set_style_bg_color(row.chip, lv_color_hex(linked ? COLOR_GREEN_PALE : AMBER_PALE), 0);
        lv_obj_set_style_border_color(row.chip, lv_color_hex(linked ? COLOR_GREEN : COLOR_GOLD), 0);

        set_shown(row.link, !linked);
        set_shown(row.change, linked);
        set_shown(row.remove, linked);
    }
    set_shown(s->empty, s->count == 0);

    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->page + 1),
                static_cast<unsigned>(page_count(s)));
    lv_label_set_text(s->page_label, text);
    set_enabled(s->prev, s->page > 0);
    set_enabled(s->next, s->page + 1 < page_count(s));
}

// ---- "Acerca la tarjeta" window ----
void stop_timer(NfcState *s)
{
    if (s->timer != nullptr) lv_timer_del(s->timer);
    s->timer = nullptr;
}

void close_window(NfcState *s)
{
    stop_timer(s);
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
    s->title = nullptr;
    s->ring = s->seconds = s->symbol = s->detail = s->result = nullptr;
    s->demo_read = s->demo_used = s->cancel = nullptr;
}

lv_color_t progress_color(uint32_t progress) // 0..1000: blue to red
{
    return lv_color_mix(lv_color_hex(0xEF4444), lv_color_hex(0x3B82F6),
                        static_cast<uint8_t>(progress > 1000 ? 255 : progress * 255 / 1000));
}

void set_seconds(NfcState *s, uint32_t seconds)
{
    char text[8];
    lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(seconds));
    lv_label_set_text(s->seconds, text);
    char detail[40];
    lv_snprintf(detail, sizeof(detail), "Tienes %u segundo%s", static_cast<unsigned>(seconds),
                seconds == 1 ? "" : "s");
    lv_label_set_text(s->detail, detail);
    s->last_seconds = seconds;
}

void set_mode(NfcState *s, Mode mode)
{
    s->mode = mode;
    s->mode_started = lv_tick_get();
    if (mode == Mode::WAITING) {
        lv_arc_set_value(s->ring, 100);
        lv_obj_set_style_arc_color(s->ring, lv_color_hex(COLOR_BLUE), LV_PART_INDICATOR);
        lv_obj_set_style_text_color(s->seconds, lv_color_hex(COLOR_BLUE), 0);
        set_shown(s->seconds, true);
        set_shown(s->symbol, false);
        set_shown(s->result, false);
        set_shown(s->detail, true);
        set_shown(s->demo_read, true);
        set_shown(s->demo_used, true);
        set_shown(s->cancel, true);
        set_seconds(s, WAIT_WINDOW_MS / 1000U);
        return;
    }
    const bool ok = mode == Mode::SUCCESS;
    const uint32_t color = ok ? COLOR_GREEN : COLOR_RED;
    lv_arc_set_value(s->ring, 100);
    lv_obj_set_style_arc_color(s->ring, lv_color_hex(color), LV_PART_INDICATOR);
    set_shown(s->seconds, false);
    set_shown(s->detail, false);
    set_shown(s->symbol, true);
    lv_label_set_text(s->symbol, ok ? LV_SYMBOL_OK : "!");
    lv_obj_set_style_text_font(s->symbol, ok ? &lv_font_montserrat_26 : ui_title_font(), 0);
    lv_obj_set_style_text_color(s->symbol, lv_color_hex(color), 0);
    lv_label_set_text(s->result, ok ? "Tarjeta vinculada" : "Esa tarjeta ya pertenece a otro alumno");
    lv_obj_set_style_text_color(s->result, lv_color_hex(color), 0);
    set_shown(s->result, true);
    set_shown(s->demo_read, false);
    set_shown(s->demo_used, false);
    set_shown(s->cancel, !ok);
}

void timer_cb(lv_timer_t *timer)
{
    auto *s = static_cast<NfcState *>(timer->user_data);
    if (s == nullptr || s->overlay == nullptr) return;
    if (s->mode == Mode::VERIFYING) return;
    const uint32_t elapsed = lv_tick_elaps(s->mode_started);
    if (s->mode == Mode::WAITING) {
        if (elapsed >= WAIT_WINDOW_MS) { close_window(s); return; }
        const uint32_t remaining = WAIT_WINDOW_MS - elapsed;
        lv_arc_set_value(s->ring, static_cast<int16_t>(remaining * 100U / WAIT_WINDOW_MS));
        const lv_color_t color = progress_color(elapsed * 1000U / WAIT_WINDOW_MS);
        lv_obj_set_style_arc_color(s->ring, color, LV_PART_INDICATOR);
        lv_obj_set_style_text_color(s->seconds, color, 0);
        const uint32_t seconds = (remaining + 999U) / 1000U;
        if (seconds != s->last_seconds) set_seconds(s, seconds);
    } else if (s->mode == Mode::SUCCESS) {
        if (elapsed >= SUCCESS_MS) close_window(s);
    } else if (elapsed >= USED_MS) {
        set_mode(s, Mode::WAITING); // try again
    }
}

void window_button_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<NfcState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay == nullptr) return;
    lv_obj_t *target = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (target == s->cancel) {
        close_window(s);
    } else if (target == s->demo_read) {
        if (s->target < s->count) {
            s->linked[s->target] = true;
            s->uid[s->target] = EXAMPLE_UID;
            refresh(s);
        }
        set_mode(s, Mode::SUCCESS);
    } else if (target == s->demo_used) {
        set_mode(s, Mode::USED);
    }
}

lv_obj_t *add_dim_layer(lv_obj_t *screen)
{
    lv_obj_t *layer = lv_obj_create(screen);
    lv_obj_remove_style_all(layer);
    lv_obj_set_size(layer, 800, 480);
    lv_obj_set_pos(layer, 0, 0);
    lv_obj_set_style_bg_color(layer, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(layer, LV_OPA_60, 0);
    lv_obj_clear_flag(layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(layer, LV_OBJ_FLAG_CLICKABLE); // swallows taps
    return layer;
}

const char *window_title(const NfcState *s)
{
    return !s->info.demo && s->info.reader_state == TeacherNfcReaderState::DISCONNECTED
               ? "Lector no detectado" : "Acerca la tarjeta";
}

// ---- "Quitar" confirmation (real mode) ----
void close_confirm(NfcState *s)
{
    if (s->confirm != nullptr) lv_obj_del(s->confirm);
    s->confirm = s->confirm_yes = s->confirm_no = nullptr;
}

void confirm_button_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<NfcState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->confirm == nullptr) return;
    const bool accepted = lv_event_get_target(event) == s->confirm_yes;
    const uint8_t index = s->target;
    close_confirm(s);
    if (accepted && index < s->count) notify(s, TeacherNfcAction::REMOVE_REQUESTED, index);
}

void open_confirm(NfcState *s, uint8_t index)
{
    if (s->overlay != nullptr || s->confirm != nullptr || index >= s->count) return;
    s->target = index;
    s->confirm = add_dim_layer(s->screen);

    lv_obj_t *window = create_panel(s->confirm, 520, 250);
    lv_obj_set_pos(window, 140, 105);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_radius(window, 24, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(window, 2, 0);

    lv_obj_t *title = create_label(window, "\xC2\xBF" "Quitar la tarjeta?", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 472);
    lv_obj_set_pos(title, 24, 22);

    const char *name = s->info.students[index].name != nullptr ? s->info.students[index].name : "";
    lv_obj_t *who = create_label(window, name, COLOR_GOLD);
    set_name_label(who, name, 472, 40);
    lv_obj_set_pos(who, 24, 68);

    lv_obj_t *detail = create_label(window, "Ya no podr\xC3\xA1 entrar con esa tarjeta.", COLOR_MUTED);
    set_single_line_label(detail, 472);
    lv_obj_set_pos(detail, 24, 116);

    s->confirm_no = add_button(window, "Cancelar", 24, 170, 226, 56, BLUE_SOLID, BLUE_PRESSED);
    s->confirm_yes = add_button(window, "Quitar", 270, 170, 226, 56, ORANGE_SOLID, ORANGE_PRESSED);
    lv_obj_add_event_cb(s->confirm_no, confirm_button_event, LV_EVENT_CLICKED, s);
    lv_obj_add_event_cb(s->confirm_yes, confirm_button_event, LV_EVENT_CLICKED, s);
    refresh_button_contrast(window);

    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
}

// ---- "Acerca la tarjeta" window (opening) ----
void open_window(NfcState *s, lv_obj_t *screen, uint8_t index)
{
    if (s->overlay != nullptr || s->confirm != nullptr || index >= s->count) return;
    s->target = index;

    s->overlay = add_dim_layer(screen);

    lv_obj_t *window = create_panel(s->overlay, 600, 310);
    lv_obj_set_pos(window, 100, 60);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_radius(window, 24, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(window, 2, 0);

    s->ring = lv_arc_create(window);
    lv_obj_remove_style_all(s->ring);
    lv_obj_set_size(s->ring, RING_SIZE, RING_SIZE);
    lv_obj_set_pos(s->ring, 30, 70);
    lv_obj_clear_flag(s->ring, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_rotation(s->ring, 270);
    lv_arc_set_bg_angles(s->ring, 0, 360);
    lv_arc_set_range(s->ring, 0, 100);
    lv_arc_set_value(s->ring, 100);
    lv_obj_set_style_arc_width(s->ring, 18, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s->ring, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_arc_width(s->ring, 18, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s->ring, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s->ring, lv_color_hex(COLOR_BLUE), LV_PART_INDICATOR);

    s->seconds = create_label(window, "5", COLOR_BLUE);
    lv_obj_set_style_text_font(s->seconds, &lv_font_montserrat_48, 0);
    lv_obj_set_width(s->seconds, 80);
    lv_obj_set_style_text_align(s->seconds, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->seconds, 75, 128); // centre of the ring is (115, 155)

    s->symbol = create_label(window, "", COLOR_GREEN);
    lv_obj_set_style_text_font(s->symbol, &lv_font_montserrat_26, 0);
    lv_obj_set_width(s->symbol, 80);
    lv_obj_set_style_text_align(s->symbol, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->symbol, 75, 140);
    lv_obj_add_flag(s->symbol, LV_OBJ_FLAG_HIDDEN);

    s->title = create_label(window, window_title(s), COLOR_TEXT);
    lv_obj_set_style_text_font(s->title, ui_title_font(), 0);
    set_single_line_label(s->title, 340);
    lv_obj_set_pos(s->title, 230, 22);

    char text[96];
    const char *name = s->info.students[index].name != nullptr ? s->info.students[index].name : "";
    lv_snprintf(text, sizeof(text), "Vincular a: %s", name);
    lv_obj_t *who = create_label(window, text, COLOR_GOLD);
    set_name_label(who, text, 340, 40);
    lv_obj_set_pos(who, 230, 60);

    s->detail = create_label(window, "", COLOR_MUTED);
    set_single_line_label(s->detail, 340);
    lv_obj_set_pos(s->detail, 230, 98);
    s->result = create_label(window, "", COLOR_GREEN);
    lv_obj_set_style_text_font(s->result, ui_title_font(), 0);
    lv_obj_set_width(s->result, 340);
    lv_obj_set_pos(s->result, 230, 94);
    lv_obj_add_flag(s->result, LV_OBJ_FLAG_HIDDEN);

    if (s->info.demo) {
        s->demo_read = add_button(window, "Demo: le\xC3\xAD" "da", 230, 170, 164, 48,
                                  GREEN_SOLID, GREEN_PRESSED);
        s->demo_used = add_button(window, "Demo: ya usada", 406, 170, 164, 48,
                                  ORANGE_SOLID, ORANGE_PRESSED);
        lv_obj_add_event_cb(s->demo_read, window_button_event, LV_EVENT_CLICKED, s);
        lv_obj_add_event_cb(s->demo_used, window_button_event, LV_EVENT_CLICKED, s);
    }
    s->cancel = add_button(window, "Cancelar", 230, 238, 340, 52, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(s->cancel, window_button_event, LV_EVENT_CLICKED, s);

    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
    set_mode(s, Mode::WAITING);
    s->timer = lv_timer_create(timer_cb, 50, s);
}

// ---- Main screen events ----
NfcState *state_of(lv_event_t *event)
{
    return static_cast<NfcState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
}

void link_event(lv_event_t *event) // "Vincular" and "Cambiar"
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    NfcState *s = state_of(event);
    if (s == nullptr) return;
    const uint8_t row = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    const uint16_t index = static_cast<uint16_t>(s->page * ROWS_PER_PAGE + row);
    if (index >= s->count) return;
    notify(s, TeacherNfcAction::LINK_REQUESTED, static_cast<uint8_t>(index));
    open_window(s, s->screen, static_cast<uint8_t>(index));
}

void remove_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    NfcState *s = state_of(event);
    if (s == nullptr) return;
    const uint8_t row = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    const uint16_t index = static_cast<uint16_t>(s->page * ROWS_PER_PAGE + row);
    if (index >= s->count) return;
    if (!s->info.demo) { // the caller removes it and then reports with teacher_nfc_set_linked()
        open_confirm(s, static_cast<uint8_t>(index));
        return;
    }
    s->linked[index] = false;
    s->uid[index] = nullptr;
    refresh(s);
    notify(s, TeacherNfcAction::REMOVE_REQUESTED, static_cast<uint8_t>(index));
}

void page_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    NfcState *s = state_of(event);
    if (s == nullptr) return;
    const bool forward = lv_event_get_user_data(event) != nullptr;
    if (forward && s->page + 1 < page_count(s)) ++s->page;
    else if (!forward && s->page > 0) --s->page;
    refresh(s);
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    notify(state_of(event), TeacherNfcAction::BACK, 0);
}

void idle_timeout(void *context)
{
    notify(static_cast<NfcState *>(context), TeacherNfcAction::TIMEOUT, 0);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<NfcState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    if (s_open == s) s_open = nullptr;
    if (s->timer != nullptr) lv_timer_del(s->timer);
    s->~NfcState();
    lv_mem_free(s);
}

void paint_reader_chip(NfcState *s)
{
    uint32_t color = COLOR_MUTED;
    uint32_t pale = COLOR_SURFACE;
    const char *text = "Lector sin comprobar";
    if (s->info.reader_state == TeacherNfcReaderState::CONNECTED) {
        color = COLOR_GREEN; pale = COLOR_GREEN_PALE; text = "Lector conectado";
    } else if (s->info.reader_state == TeacherNfcReaderState::DISCONNECTED) {
        color = COLOR_RED; pale = COLOR_RED_PALE; text = "Lector desconectado";
    }
    lv_obj_set_style_bg_color(s->reader_chip, lv_color_hex(pale), 0);
    lv_obj_set_style_border_color(s->reader_chip, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(s->reader_dot, lv_color_hex(color), 0);
    lv_obj_set_style_text_color(s->reader_label, lv_color_hex(color), 0);
    lv_label_set_text(s->reader_label, text);
}

void add_reader_chip(lv_obj_t *screen, NfcState *s)
{
    s->reader_chip = create_panel(screen, 232, 34);
    lv_obj_set_pos(s->reader_chip, 544, 50);
    lv_obj_set_style_pad_all(s->reader_chip, 0, 0);
    lv_obj_set_style_radius(s->reader_chip, 17, 0);
    lv_obj_set_style_border_width(s->reader_chip, 2, 0);
    s->reader_dot = lv_obj_create(s->reader_chip);
    lv_obj_remove_style_all(s->reader_dot);
    lv_obj_set_size(s->reader_dot, 12, 12);
    lv_obj_align(s->reader_dot, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_set_style_radius(s->reader_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s->reader_dot, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s->reader_dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    s->reader_label = create_label(s->reader_chip, "", COLOR_MUTED);
    set_single_line_label(s->reader_label, 180);
    lv_obj_align(s->reader_label, LV_ALIGN_LEFT_MID, 36, 0);
    paint_reader_chip(s);
}

lv_obj_t *add_row_button(lv_obj_t *panel, NfcState *s, const char *text, lv_coord_t x, lv_coord_t w,
                         uint32_t color, uint32_t pressed, lv_event_cb_t cb, uint8_t row)
{
    lv_obj_t *button = add_button(panel, text, x, 11, w, 44, color, pressed);
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(row)));
    return button;
}

void build_row(lv_obj_t *screen, NfcState *s, uint8_t index)
{
    Row &row = s->rows[index];
    row.panel = create_panel(screen, 752, 66);
    lv_obj_set_pos(row.panel, 24, ROW_Y + index * ROW_PITCH);
    lv_obj_set_style_pad_all(row.panel, 0, 0);
    lv_obj_set_style_radius(row.panel, 14, 0);

    lv_obj_t *badge = lv_obj_create(row.panel);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 42, 42);
    lv_obj_set_pos(badge, 12, 12);
    lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(COLOR_BLUE_PALE), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(badge, 1, 0);
    lv_obj_set_style_border_color(badge, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    row.initials = create_label(badge, "", COLOR_TEXT);
    lv_obj_center(row.initials);

    row.name = create_label(row.panel, "", COLOR_TEXT);
    lv_obj_set_style_text_font(row.name, ui_title_font(), 0);
    set_single_line_label(row.name, 240);
    lv_obj_set_pos(row.name, 66, 1);
    row.uid = create_label(row.panel, "", COLOR_MUTED);
    set_single_line_label(row.uid, 240);
    lv_obj_set_pos(row.uid, 66, 44);

    row.chip = create_panel(row.panel, 130, 30);
    lv_obj_set_pos(row.chip, 320, 18);
    lv_obj_set_style_pad_all(row.chip, 0, 0);
    lv_obj_set_style_radius(row.chip, 15, 0);
    lv_obj_set_style_border_width(row.chip, 1, 0);
    row.chip_label = create_label(row.chip, "", COLOR_MUTED);
    lv_obj_center(row.chip_label);

    row.link = add_row_button(row.panel, s, "Vincular", 470, 266, BLUE_SOLID, BLUE_PRESSED,
                              link_event, index);
    row.change = add_row_button(row.panel, s, "Cambiar", 470, 126, BLUE_SOLID, BLUE_PRESSED,
                                link_event, index);
    row.remove = add_row_button(row.panel, s, "Quitar", 608, 128, ORANGE_SOLID, ORANGE_PRESSED,
                                remove_event, index);
}

} // namespace

lv_obj_t *create_teacher_nfc_screen(lv_obj_t *screen, const TeacherNfcInfo &info,
                                    TeacherNfcActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(NfcState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) NfcState();
    s->info = info;
    s->actions = actions;
    s->screen = screen;
    s->count = (info.students == nullptr) ? 0
               : (info.student_count > MAX_STUDENTS ? MAX_STUDENTS : info.student_count);
    for (uint8_t i = 0; i < s->count; ++i) {
        s->linked[i] = info.students[i].linked;
        s->uid[i] = info.students[i].uid_partial;
    }
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    create_page_heading(screen, "Tarjetas NFC");
    add_reader_chip(screen, s);

    for (uint8_t i = 0; i < ROWS_PER_PAGE; ++i) build_row(screen, s, i);

    s->empty = create_label(screen, info.empty_text != nullptr ? info.empty_text
                                                              : "Sin alumnos para mostrar", COLOR_MUTED);
    set_single_line_label(s->empty, 752);
    lv_obj_set_style_text_align(s->empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->empty, 24, 200);

    lv_obj_t *back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_set_user_data(back, s);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, nullptr);

    s->prev = add_button(screen, LV_SYMBOL_LEFT, 560, 400, 64, 44, SLATE_SOLID, SLATE_PRESSED);
    style_pager_button(s->prev);
    lv_obj_set_style_text_font(lv_obj_get_child(s->prev, 0), &lv_font_montserrat_16, 0);
    lv_obj_set_user_data(s->prev, s);
    lv_obj_add_event_cb(s->prev, page_event, LV_EVENT_CLICKED, nullptr);
    s->page_label = create_label(screen, "1 / 1", COLOR_TEXT);
    set_single_line_label(s->page_label, 80);
    lv_obj_set_style_text_align(s->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->page_label, 632, 413);
    s->next = add_button(screen, LV_SYMBOL_RIGHT, 712, 400, 64, 44, SLATE_SOLID, SLATE_PRESSED);
    style_pager_button(s->next);
    lv_obj_set_style_text_font(lv_obj_get_child(s->next, 0), &lv_font_montserrat_16, 0);
    lv_obj_set_user_data(s->next, s);
    lv_obj_add_event_cb(s->next, page_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(1));

    refresh(s);
    s->warning = start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    s_open = s;
    return screen;
}

bool teacher_nfc_waiting()
{
    return s_open != nullptr && s_open->overlay != nullptr &&
           (s_open->mode == Mode::WAITING || s_open->mode == Mode::VERIFYING);
}

void teacher_nfc_show_verifying()
{
    if (!teacher_nfc_waiting() || s_open->mode != Mode::WAITING) return;
    s_open->mode = Mode::VERIFYING; // the countdown stays where it was
    lv_label_set_text(s_open->detail, "Verificando tarjeta...");
    lv_disp_trig_activity(nullptr);
}

void teacher_nfc_show_linked()
{
    if (!teacher_nfc_waiting() || s_open->target >= s_open->count) return;
    s_open->linked[s_open->target] = true;
    s_open->uid[s_open->target] = nullptr;
    refresh(s_open);
    set_mode(s_open, Mode::SUCCESS);
    lv_disp_trig_activity(nullptr); // presenting a card counts as activity
}

void teacher_nfc_show_rejected(const char *message)
{
    if (!teacher_nfc_waiting()) return;
    set_mode(s_open, Mode::USED);
    if (message != nullptr) lv_label_set_text(s_open->result, message);
    lv_disp_trig_activity(nullptr);
}

void teacher_nfc_set_linked(uint8_t index, bool linked)
{
    if (s_open == nullptr || index >= s_open->count) return;
    s_open->linked[index] = linked;
    s_open->uid[index] = nullptr;
    refresh(s_open);
}

void teacher_nfc_set_reader_state(TeacherNfcReaderState state)
{
    if (s_open == nullptr || s_open->info.reader_state == state) return;
    s_open->info.reader_state = state;
    paint_reader_chip(s_open);
    if (s_open->overlay != nullptr) lv_label_set_text(s_open->title, window_title(s_open));
}

} // namespace banco_ui
