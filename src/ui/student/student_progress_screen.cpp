#include "student_progress_screen.h"

#include <new>

#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint32_t COLOR_ORANGE = 0xF97316;
constexpr lv_coord_t CARD_W = 240;
constexpr lv_coord_t CARD_H = 292;
constexpr lv_coord_t CARD_Y = 94;

struct ProgressState {
    StudentProgressActions actions{nullptr, nullptr};
};

void fire(ProgressState *state, StudentProgressAction action)
{
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(action, state->actions.context);
}

void card_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<ProgressState *>(lv_event_get_user_data(event));
    lv_obj_t *target = static_cast<lv_obj_t *>(lv_event_get_target(event));
    fire(state, static_cast<StudentProgressAction>(
                    reinterpret_cast<intptr_t>(lv_obj_get_user_data(target))));
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    fire(static_cast<ProgressState *>(lv_event_get_user_data(event)), StudentProgressAction::BACK);
}

void idle_timeout(void *context)
{
    fire(static_cast<ProgressState *>(context), StudentProgressAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<ProgressState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~ProgressState(); lv_mem_free(state); }
}

void make_static(lv_obj_t *obj)
{
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
}

lv_obj_t *plain_box(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                    uint32_t color, lv_coord_t radius)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, w, h);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_style_radius(box, radius, 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    make_static(box);
    return box;
}

// Badge drawn with code: rising bars, a book-like stack of lines or the pencil symbol.
enum class Badge : uint8_t { FLUENCY, COMPREHENSION, DICTATION };

void add_badge(lv_obj_t *card, uint32_t accent, Badge kind)
{
    lv_obj_t *badge = plain_box(card, 88, 12, 58, 58, accent, LV_RADIUS_CIRCLE);
    if (kind == Badge::FLUENCY) {
        for (int i = 0; i < 3; ++i) {
            const lv_coord_t h = static_cast<lv_coord_t>(12 + i * 9);
            plain_box(badge, static_cast<lv_coord_t>(13 + i * 12), static_cast<lv_coord_t>(43 - h),
                      8, h, 0xFFFFFF, 2);
        }
        return;
    }
    lv_obj_t *symbol = create_label(badge, kind == Badge::DICTATION ? LV_SYMBOL_EDIT : LV_SYMBOL_LIST,
                                    0xFFFFFF);
    lv_obj_set_style_text_font(symbol, &lv_font_montserrat_30, 0);
    lv_obj_center(symbol);
}

void add_line(lv_obj_t *card, const char *text, uint32_t color, const lv_font_t *font, lv_coord_t y)
{
    lv_obj_t *label = create_label(card, text, color);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_width(label, 228);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(label, 3, y);
}

void add_card(lv_obj_t *screen, lv_coord_t x, uint32_t accent, uint32_t pale, const char *title,
              const char *value, const char *unit, const char *phrase, StudentProgressAction open,
              Badge kind, ProgressState *state)
{
    lv_obj_t *card = create_panel(screen, CARD_W, CARD_H);
    lv_obj_set_pos(card, x, CARD_Y);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 24, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(pale), 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_BUTTON_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(card, lv_color_hex(accent), 0);
    lv_obj_set_style_border_width(card, 3, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(card, reinterpret_cast<void *>(static_cast<intptr_t>(open)));
    lv_obj_add_event_cb(card, card_event, LV_EVENT_CLICKED, state);

    add_badge(card, accent, kind);
    add_line(card, title, COLOR_TEXT, ui_title_font(), 76);
    if (value != nullptr) {
        add_line(card, value, accent, &lv_font_montserrat_48, 112);
        add_line(card, unit != nullptr ? unit : "", COLOR_TEXT, ui_body_font(), 168);
    } else {
        add_line(card, "Sin dato", COLOR_MUTED, ui_title_font(), 130);
    }
    add_line(card, phrase != nullptr ? phrase : "", COLOR_MUTED, ui_body_font(), 196);

    lv_obj_t *pill = plain_box(card, 17, 230, 200, 44, accent, 16);
    lv_obj_t *pill_text = create_label(pill, "Ver detalle", 0xFFFFFF);
    lv_obj_set_style_text_font(pill_text, ui_title_font(), 0);
    lv_obj_center(pill_text);
}

} // namespace

lv_obj_t *create_student_progress_screen(lv_obj_t *screen, const StudentProgressInfo &info,
                                         StudentProgressActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(ProgressState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) ProgressState();
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    lv_obj_t *title = create_label(screen, "Mi progreso", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 744);
    lv_obj_set_pos(title, 28, 56);

    add_card(screen, 24, COLOR_BLUE, COLOR_BLUE_PALE, "Fluidez", info.fluency_value,
             info.fluency_unit, info.fluency_phrase, StudentProgressAction::OPEN_FLUENCY,
             Badge::FLUENCY, state);
    add_card(screen, 280, COLOR_GREEN, COLOR_GREEN_PALE, "Comprensión", info.comprehension_value,
             info.comprehension_unit, info.comprehension_phrase,
             StudentProgressAction::OPEN_COMPREHENSION, Badge::COMPREHENSION, state);
    add_card(screen, 536, COLOR_ORANGE, light_theme() ? 0xFFE8D6 : 0x40281A, "Dictado",
             info.dictation_value, info.dictation_unit, info.dictation_phrase,
             StudentProgressAction::OPEN_DICTATION, Badge::DICTATION, state);

    lv_obj_t *back = create_button(screen, "Regresar");
    lv_obj_set_size(back, 160, 44);
    lv_obj_set_pos(back, 24, 400);
    lv_obj_set_style_pad_all(back, 0, LV_PART_MAIN);
    make_button_solid(back);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, state);

    start_student_idle_guard(screen, 196, 404, 350, idle_timeout, state);
    return screen;
}

} // namespace banco_ui
