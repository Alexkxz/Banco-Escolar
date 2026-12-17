#include "card_wait_screen.h"

#include <new>
#include <string.h>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

constexpr uint32_t WAIT_WINDOW_MS = 5000;
constexpr uint32_t RESULT_MS = 2500;
constexpr lv_coord_t RING_SIZE = 212;

enum class Mode : uint8_t { WAITING, VERIFYING, NOT_REGISTERED, CARD_READ };

struct CardWaitState {
    lv_obj_t *ring = nullptr;
    lv_obj_t *card_icon = nullptr;
    lv_obj_t *seconds = nullptr;
    lv_obj_t *badge = nullptr;
    lv_obj_t *badge_label = nullptr;
    lv_obj_t *title = nullptr;
    lv_obj_t *detail = nullptr;
    lv_obj_t *cancel = nullptr;
    lv_obj_t *demo_missing = nullptr;
    lv_obj_t *demo_read = nullptr;
    lv_timer_t *timer = nullptr;
    CardWaitActions actions;
    Mode mode = Mode::WAITING;
    uint32_t mode_started = 0;
    uint32_t last_seconds = 0;
    bool finished = false;
    lv_coord_t text_x = 352;   // right-hand column where the messages are centred
    lv_coord_t text_w = 376;
};

CardWaitState *s_open = nullptr;  // the screen on display

// Message sizes. The 32 px font with accents is pending; until then the title keeps the 26 px one.
const lv_font_t *title_font() { return ui_title_font(); }
const lv_font_t *detail_font() { return ui_body_font(); }

// The title, the detail and (while waiting) the button are centred as one group in the right column.
void relayout(CardWaitState *state)
{
    constexpr lv_coord_t PANEL_H = 262, GAP = 14, BUTTON_GAP = 24, BUTTON_H = 56;
    const lv_coord_t title_h = lv_font_get_line_height(title_font());
    const lv_coord_t detail_h = lv_font_get_line_height(detail_font());
    const bool button = !lv_obj_has_flag(state->cancel, LV_OBJ_FLAG_HIDDEN);
    lv_coord_t group = static_cast<lv_coord_t>(title_h + GAP + detail_h);
    if (button) group = static_cast<lv_coord_t>(group + BUTTON_GAP + BUTTON_H);
    const lv_coord_t top = static_cast<lv_coord_t>((PANEL_H - group) / 2);
    lv_obj_set_pos(state->title, state->text_x, top);
    lv_obj_set_pos(state->detail, state->text_x, static_cast<lv_coord_t>(top + title_h + GAP));
    if (button)
        lv_obj_set_pos(state->cancel, static_cast<lv_coord_t>(state->text_x + (state->text_w - 260) / 2),
                       static_cast<lv_coord_t>(top + title_h + GAP + detail_h + BUTTON_GAP));
}

void set_ring_color(CardWaitState *state, uint32_t color)
{
    lv_obj_set_style_arc_color(state->ring, lv_color_hex(color), LV_PART_INDICATOR);
}

// Blue -> green -> yellow -> orange -> red as the window runs out (progress 0..1000).
lv_color_t progress_color(uint32_t progress)
{
    static const uint32_t STOPS[] = {0x3B82F6, 0x3DBB78, 0xFACC15, 0xF97316, 0xEF4444};
    if (progress >= 1000) return lv_color_hex(STOPS[4]);
    const uint32_t segment = progress / 250;          // 0..3
    const uint32_t within = (progress % 250) * 255 / 250;
    return lv_color_mix(lv_color_hex(STOPS[segment + 1]), lv_color_hex(STOPS[segment]),
                        static_cast<uint8_t>(within));
}

void set_seconds_text(CardWaitState *state, uint32_t seconds)
{
    char text[8];
    lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(seconds));
    lv_label_set_text(state->seconds, text);
    char detail[40];
    lv_snprintf(detail, sizeof(detail), "Tienes %u segundo%s", static_cast<unsigned>(seconds),
                seconds == 1 ? "" : "s");
    lv_label_set_text(state->detail, detail);
    state->last_seconds = seconds;
}

void set_mode(CardWaitState *state, Mode mode)
{
    state->mode = mode;
    state->mode_started = lv_tick_get();
    const bool waiting = mode == Mode::WAITING;
    if (waiting) {
        lv_obj_clear_flag(state->card_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(state->seconds, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(state->badge, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(state->cancel, LV_OBJ_FLAG_HIDDEN);
        relayout(state);
        return;
    }
    lv_obj_add_flag(state->card_icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(state->seconds, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(state->badge, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(state->cancel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(state->demo_missing, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(state->demo_read, LV_OBJ_FLAG_HIDDEN);
    lv_arc_set_value(state->ring, 100);
    if (mode == Mode::NOT_REGISTERED) {
        set_ring_color(state, COLOR_RED);
        lv_obj_set_style_bg_color(state->badge, lv_color_hex(COLOR_RED_PALE), 0);
        lv_obj_set_style_border_color(state->badge, lv_color_hex(COLOR_RED), 0);
        lv_label_set_text(state->badge_label, "!");
        lv_obj_set_style_text_font(state->badge_label, ui_title_font(), 0);
        lv_obj_set_style_text_color(state->badge_label, lv_color_hex(COLOR_RED), 0);
        lv_label_set_text(state->title, "Tarjeta no registrada"); // caller may replace it
        lv_label_set_text(state->detail, "Volviendo al inicio...");
    } else {
        set_ring_color(state, COLOR_GREEN);
        lv_obj_set_style_bg_color(state->badge, lv_color_hex(COLOR_GREEN_PALE), 0);
        lv_obj_set_style_border_color(state->badge, lv_color_hex(COLOR_GREEN), 0);
        lv_label_set_text(state->badge_label, LV_SYMBOL_OK);
        lv_obj_set_style_text_font(state->badge_label, &lv_font_montserrat_26, 0);
        lv_obj_set_style_text_color(state->badge_label, lv_color_hex(COLOR_GREEN), 0);
        lv_label_set_text(state->title, "\xC2\xA1" "Tarjeta le\xC3\xAD" "da!");
        lv_label_set_text(state->detail, "Alumno de ejemplo \xC2\xB7 entrando (demo)"); // caller may replace it
    }
    relayout(state);
}

void finish(CardWaitState *state, CardWaitAction action)
{
    if (state->finished) return;
    state->finished = true;
    if (state->timer != nullptr) lv_timer_pause(state->timer);
    if (state->actions.action != nullptr) state->actions.action(action, state->actions.context);
}

void timer_cb(lv_timer_t *timer)
{
    auto *state = static_cast<CardWaitState *>(timer->user_data);
    if (state == nullptr || state->finished) return;
    const uint32_t elapsed = lv_tick_elaps(state->mode_started);
    if (state->mode == Mode::VERIFYING) return;  // the countdown stays where it was
    if (state->mode == Mode::WAITING) {
        if (elapsed >= WAIT_WINDOW_MS) { finish(state, CardWaitAction::BACK_TO_START); return; }
        const uint32_t remaining = WAIT_WINDOW_MS - elapsed;
        lv_arc_set_value(state->ring, static_cast<int16_t>(remaining * 100U / WAIT_WINDOW_MS));
        const lv_color_t color = progress_color(elapsed * 1000U / WAIT_WINDOW_MS);
        lv_obj_set_style_arc_color(state->ring, color, LV_PART_INDICATOR);
        lv_obj_set_style_text_color(state->seconds, color, 0);
        const uint32_t seconds = (remaining + 999U) / 1000U;
        if (seconds != state->last_seconds) set_seconds_text(state, seconds);
    } else if (elapsed >= RESULT_MS) {
        finish(state, state->mode == Mode::CARD_READ ? CardWaitAction::CARD_READ
                                                     : CardWaitAction::BACK_TO_START);
    }
}

void button_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<CardWaitState *>(lv_event_get_user_data(event));
    if (state == nullptr || state->finished) return;
    lv_obj_t *target = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (target == state->cancel) finish(state, CardWaitAction::BACK_TO_START);
    else if (target == state->demo_missing) set_mode(state, Mode::NOT_REGISTERED);
    else if (target == state->demo_read) set_mode(state, Mode::CARD_READ);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<CardWaitState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    if (s_open == state) s_open = nullptr;
    if (state->timer != nullptr) lv_timer_del(state->timer);
    state->~CardWaitState();
    lv_mem_free(state);
}

lv_obj_t *add_button(lv_obj_t *parent, CardWaitState *state, const char *text, bool primary,
                     lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *button = create_button(parent, text, primary);
    make_button_solid(button);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    if (primary) {
        lv_obj_set_style_bg_color(button, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    }
    lv_obj_add_event_cb(button, button_event, LV_EVENT_CLICKED, state);
    return button;
}

void draw_wait_card(lv_obj_t *parent, lv_obj_t *ring)
{
    (void)ring;
    lv_obj_t *image = lv_img_create(parent); // art card with waves (Lote 1)
    lv_img_set_src(image, &art::icono_tarjeta_nfc);
    lv_obj_center(image);
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
}

} // namespace

lv_obj_t *create_card_wait_screen(lv_obj_t *screen, CardWaitActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, actions.title != nullptr ? actions.title : "Con tarjeta",
                        actions.subtitle != nullptr ? actions.subtitle
                                                    : "Lector NFC \xC2\xB7 vista de dise\xC3\xB1o");

    void *memory = lv_mem_alloc(sizeof(CardWaitState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) CardWaitState();
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    lv_obj_t *panel = create_panel(screen, 752, 262);
    lv_obj_set_pos(panel, 24, 124);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_set_style_radius(panel, 24, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(panel, 2, 0);
    lv_obj_set_style_clip_corner(panel, true, 0);
    const uint32_t title_color = COLOR_NAVY;
    const uint32_t detail_color = COLOR_MUTED;
    const uint32_t ring_back = COLOR_BORDER;

    // Ring: 360 degrees starting at the top; the value is the share of time left.
    state->ring = lv_arc_create(panel);
    lv_obj_remove_style_all(state->ring);
    lv_obj_set_size(state->ring, RING_SIZE, RING_SIZE);
    lv_obj_set_pos(state->ring, 69, 25);
    lv_obj_clear_flag(state->ring, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_rotation(state->ring, 270);
    lv_arc_set_bg_angles(state->ring, 0, 360);
    lv_arc_set_range(state->ring, 0, 100);
    lv_arc_set_value(state->ring, 100);
    lv_obj_set_style_arc_width(state->ring, 22, LV_PART_MAIN);
    lv_obj_set_style_arc_color(state->ring, lv_color_hex(ring_back), LV_PART_MAIN);
    lv_obj_set_style_arc_width(state->ring, 22, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(state->ring, true, LV_PART_INDICATOR);
    set_ring_color(state, COLOR_BLUE);

    state->card_icon = lv_obj_create(panel);
    lv_obj_remove_style_all(state->card_icon);
    lv_obj_set_size(state->card_icon, 96, 96);
    lv_obj_set_pos(state->card_icon, 175 - 48, 52); // card + number are centred as one group
    lv_obj_clear_flag(state->card_icon, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    draw_wait_card(state->card_icon, state->ring);

    state->seconds = create_label(panel, "5", COLOR_TEXT);
    lv_obj_set_style_text_font(state->seconds, &lv_font_montserrat_48, 0);
    lv_obj_set_width(state->seconds, 60);
    lv_obj_set_style_text_align(state->seconds, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(state->seconds, 175 - 30, 138);

    state->badge = lv_obj_create(panel);
    lv_obj_remove_style_all(state->badge);
    lv_obj_set_size(state->badge, 84, 84);
    lv_obj_set_pos(state->badge, 175 - 42, 131 - 42);
    lv_obj_set_style_radius(state->badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(state->badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(state->badge, 3, 0);
    lv_obj_clear_flag(state->badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(state->badge, LV_OBJ_FLAG_HIDDEN);
    state->badge_label = create_label(state->badge, "", COLOR_TEXT);
    lv_obj_center(state->badge_label);

    state->title = create_label(panel, "Acerca tu tarjeta", title_color);
    lv_obj_set_style_text_font(state->title, title_font(), 0);
    set_single_line_label(state->title, state->text_w);
    lv_obj_set_style_text_align(state->title, LV_TEXT_ALIGN_CENTER, 0);
    state->detail = create_label(panel, "", detail_color);
    lv_obj_set_style_text_font(state->detail, detail_font(), 0);
    set_single_line_label(state->detail, state->text_w);
    lv_obj_set_style_text_align(state->detail, LV_TEXT_ALIGN_CENTER, 0);

    state->cancel = add_button(panel, state, "Cancelar", true, 410, 118, 260, 56);
    state->demo_missing = add_button(panel, state, "Demo: no registrada", false, 352, 192, 184, 48);
    state->demo_read = add_button(panel, state, "Demo: tarjeta le\xC3\xAD" "da", false, 544, 192, 184, 48);

    set_seconds_text(state, WAIT_WINDOW_MS / 1000U);
    set_mode(state, Mode::WAITING);
    if (!actions.demo) {
        lv_obj_add_flag(state->demo_missing, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(state->demo_read, LV_OBJ_FLAG_HIDDEN);
    }
    s_open = state;
    state->timer = lv_timer_create(timer_cb, 50, state);
    return screen;
}

namespace {
// A result can arrive while the window is waiting or while the card is being checked.
bool expects_result()
{
    return s_open != nullptr && !s_open->finished &&
           (s_open->mode == Mode::WAITING || s_open->mode == Mode::VERIFYING);
}
} // namespace

void card_wait_show_verifying()
{
    if (s_open == nullptr || s_open->finished || s_open->mode != Mode::WAITING) return;
    s_open->mode = Mode::VERIFYING;
    lv_label_set_text(s_open->title, "Verificando tarjeta...");
    lv_label_set_text(s_open->detail, "Un momento");
    lv_obj_add_flag(s_open->cancel, LV_OBJ_FLAG_HIDDEN);
    relayout(s_open);
}

void card_wait_show_accepted(const char *title, const char *detail)
{
    if (!expects_result()) return;
    set_mode(s_open, Mode::CARD_READ);
    if (title != nullptr) lv_label_set_text(s_open->title, title);
    if (detail != nullptr) lv_label_set_text(s_open->detail, detail);
}

void card_wait_show_rejected(const char *title)
{
    if (!expects_result()) return;
    set_mode(s_open, Mode::NOT_REGISTERED);
    if (title != nullptr) lv_label_set_text(s_open->title, title);
}

void card_wait_set_reader_ready(bool ready)
{
    if (s_open == nullptr || s_open->finished || s_open->mode != Mode::WAITING) return;
    const char *text = ready ? "Acerca tu tarjeta" : "Lector no detectado";
    if (strcmp(lv_label_get_text(s_open->title), text) != 0) lv_label_set_text(s_open->title, text);
}

} // namespace banco_ui
