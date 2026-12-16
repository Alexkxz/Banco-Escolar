#include "student_goals_screen.h"

#include <new>
#include <cstring>

#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t GOALS_PER_PAGE = 2;
constexpr lv_coord_t CARD_WIDTH = 752;
constexpr lv_coord_t CARD_HEIGHT = 144;
constexpr lv_coord_t CARD_STEP = 152;

struct GoalsState {
    StudentGoalsInfo info{};
    StudentGoalsActions actions{nullptr, nullptr};
    lv_obj_t *list = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *previous = nullptr;
    lv_obj_t *next = nullptr;
    uint16_t page = 0;
};

void fill_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
}

void add_goal_card(lv_obj_t *list, const StudentGoal &goal, uint8_t slot)
{
    const bool done = goal.percent >= 100;
    const uint8_t percent = goal.percent > 100 ? 100 : goal.percent;
    const uint32_t vivid = done ? COLOR_GREEN : (percent >= 75 ? COLOR_GOLD : COLOR_BLUE);

    lv_obj_t *card = create_panel(list, CARD_WIDTH, CARD_HEIGHT);
    lv_obj_set_pos(card, 0, static_cast<lv_coord_t>(slot) * CARD_STEP);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 20, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(done ? COLOR_GREEN_PALE : COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(done ? COLOR_GREEN : COLOR_BORDER), 0);
    lv_obj_set_style_border_width(card, done ? 2 : 1, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = create_label(card, goal.title != nullptr ? goal.title : "", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 400);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 20, 10);

    lv_obj_t *level = create_label(card, goal.level_text != nullptr ? goal.level_text : "",
                                   COLOR_MUTED);
    set_single_line_label(level, 440);
    lv_obj_align(level, LV_ALIGN_TOP_LEFT, 20, 46);

    lv_obj_t *value = create_label(card, goal.current_text != nullptr ? goal.current_text : "",
                                   vivid);
    lv_obj_set_style_text_font(value, ui_title_font(), 0);
    set_single_line_label(value, 270);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(value, LV_ALIGN_TOP_RIGHT, -20, 10);

    lv_obj_t *goal_caption = create_label(card, goal.goal_text != nullptr ? goal.goal_text : "",
                                          COLOR_MUTED);
    set_single_line_label(goal_caption, 270);
    lv_obj_set_style_text_align(goal_caption, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(goal_caption, LV_ALIGN_TOP_RIGHT, -20, 46);

    lv_obj_t *bar = lv_bar_create(card);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 600, 22);
    lv_obj_set_pos(bar, 20, 78);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, percent, LV_ANIM_OFF);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_BACKGROUND), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(bar, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bar, lv_color_hex(vivid), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);

    char percent_text[12];
    lv_snprintf(percent_text, sizeof(percent_text), "%u", static_cast<unsigned>(percent));
    const size_t length = std::strlen(percent_text);
    percent_text[length] = '%';
    percent_text[length + 1] = '\0';
    lv_obj_t *percent_label = create_label(card, percent_text, vivid);
    lv_obj_set_style_text_font(percent_label, ui_title_font(), 0);
    set_single_line_label(percent_label, 100);
    lv_obj_set_style_text_align(percent_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(percent_label, LV_ALIGN_TOP_RIGHT, -20, 72);

    if (done) {
        lv_obj_t *check = create_label(card, LV_SYMBOL_OK, COLOR_GREEN);
        lv_obj_set_style_text_font(check, &lv_font_montserrat_26, 0);
        lv_obj_align(check, LV_ALIGN_TOP_LEFT, 20, 108);
        lv_obj_t *won = create_label(card, "Meta lograda", COLOR_GREEN);
        lv_obj_set_style_text_font(won, ui_title_font(), 0);
        set_single_line_label(won, 300);
        lv_obj_align(won, LV_ALIGN_TOP_LEFT, 56, 106);
    } else {
        lv_obj_t *tip = create_label(card, goal.tip != nullptr ? goal.tip : "", COLOR_TEXT);
        set_single_line_label(tip, 712);
        lv_obj_align(tip, LV_ALIGN_TOP_LEFT, 20, 112);
    }
}

void refresh(GoalsState *state)
{
    const uint16_t total = state->info.goal_count;
    const uint16_t pages = total == 0 ? 1 : (total + GOALS_PER_PAGE - 1) / GOALS_PER_PAGE;
    if (state->page >= pages) state->page = pages - 1;

    lv_obj_clean(state->list);
    if (total == 0 || state->info.goals == nullptr) {
        lv_obj_t *empty = create_label(state->list, "Aún no tienes metas", COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_center(empty);
    } else {
        const uint16_t first = static_cast<uint16_t>(state->page * GOALS_PER_PAGE);
        for (uint8_t slot = 0; slot < GOALS_PER_PAGE && first + slot < total; ++slot)
            add_goal_card(state->list, state->info.goals[first + slot], slot);
    }

    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(state->page + 1),
                static_cast<unsigned>(pages));
    lv_label_set_text(state->page_label, text);
    if (state->page == 0) lv_obj_add_state(state->previous, LV_STATE_DISABLED);
    else lv_obj_clear_state(state->previous, LV_STATE_DISABLED);
    if (state->page + 1 >= pages) lv_obj_add_state(state->next, LV_STATE_DISABLED);
    else lv_obj_clear_state(state->next, LV_STATE_DISABLED);
}

void pager_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<GoalsState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (state == nullptr) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (delta < 0 && state->page > 0) --state->page;
    else if (delta > 0) ++state->page; // refresh() clamps to the last page
    refresh(state);
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<GoalsState *>(lv_event_get_user_data(event));
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(StudentGoalsAction::BACK, state->actions.context);
}

void idle_timeout(void *context)
{
    auto *state = static_cast<GoalsState *>(context);
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(StudentGoalsAction::TIMEOUT, state->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<GoalsState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~GoalsState(); lv_mem_free(state); }
}

lv_obj_t *add_pager_button(lv_obj_t *parent, const char *symbol, lv_coord_t x, intptr_t delta,
                           GoalsState *state)
{
    lv_obj_t *button = create_button(parent, "");
    lv_obj_set_size(button, 64, 44);
    lv_obj_set_pos(button, x, 0);
    fill_button(button);
    lv_obj_t *label = create_label(button, symbol, COLOR_TEXT);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0);
    lv_obj_center(label);
    lv_obj_set_user_data(button, state);
    lv_obj_add_event_cb(button, pager_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(delta));
    return button;
}

} // namespace

lv_obj_t *create_student_goals_screen(lv_obj_t *screen, const StudentGoalsInfo &info,
                                      StudentGoalsActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Mis metas");

    void *memory = lv_mem_alloc(sizeof(GoalsState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) GoalsState();
    state->info = info;
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    state->list = lv_obj_create(screen);
    lv_obj_remove_style_all(state->list);
    lv_obj_set_size(state->list, CARD_WIDTH, GOALS_PER_PAGE * CARD_STEP);
    lv_obj_set_pos(state->list, 24, 90);
    lv_obj_clear_flag(state->list, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *back = create_button(screen, "Regresar");
    lv_obj_set_size(back, 160, 44);
    lv_obj_set_pos(back, 24, 400);
    lv_obj_set_style_pad_all(back, 0, LV_PART_MAIN);
    fill_button(back);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, state);

    lv_obj_t *pager = lv_obj_create(screen);
    lv_obj_remove_style_all(pager);
    lv_obj_set_size(pager, 240, 44);
    lv_obj_set_pos(pager, 536, 400);
    lv_obj_clear_flag(pager, LV_OBJ_FLAG_SCROLLABLE);
    state->previous = add_pager_button(pager, LV_SYMBOL_LEFT, 0, -1, state);
    style_pager_button(state->previous);
    state->next = add_pager_button(pager, LV_SYMBOL_RIGHT, 176, 1, state);
    style_pager_button(state->next);
    state->page_label = create_label(pager, "1 / 1", COLOR_TEXT);
    lv_obj_set_width(state->page_label, 112);
    lv_obj_set_style_text_align(state->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(state->page_label, LV_ALIGN_CENTER, 0, 0);

    refresh(state);
    start_student_idle_guard(screen, 196, 406, 330, idle_timeout, state);
    return screen;
}

} // namespace banco_ui
