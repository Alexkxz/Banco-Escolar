#include "student_account_screen.h"

#include <new>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t ROWS_PER_PAGE = 4;
constexpr lv_coord_t ROW_HEIGHT = 46;
constexpr lv_coord_t ROW_STEP = 50;

enum class Filter : uint8_t { ALL, ENTRIES, EXITS, COUNT };

struct AccountState {
    StudentAccountInfo info{};
    StudentAccountActions actions{nullptr, nullptr};
    lv_obj_t *list = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *chips[static_cast<int>(Filter::COUNT)] = {nullptr, nullptr, nullptr};
    lv_obj_t *previous = nullptr;
    lv_obj_t *next = nullptr;
    Filter filter = Filter::ALL;
    uint16_t page = 0;
};

bool matches(const StudentMovement &movement, Filter filter)
{
    switch (filter) {
    case Filter::ENTRIES: return movement.amount > 0;
    case Filter::EXITS: return movement.amount < 0;
    default: return true;
    }
}

uint16_t count_matches(const AccountState *state)
{
    uint16_t count = 0;
    for (uint16_t i = 0; i < state->info.movement_count; ++i)
        if (matches(state->info.movements[i], state->filter)) ++count;
    return count;
}

void fill_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
}

void add_row(lv_obj_t *list, const StudentMovement &movement, uint8_t slot)
{
    const bool entry = movement.amount > 0;
    const uint32_t vivid = entry ? COLOR_GREEN : COLOR_RED;
    lv_obj_t *row = create_panel(list, 752, ROW_HEIGHT);
    lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(slot) * ROW_STEP);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_radius(row, 14, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(entry ? COLOR_GREEN_PALE : COLOR_RED_PALE), 0);
    lv_obj_set_style_border_color(row, lv_color_hex(vivid), 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *sign = lv_obj_create(row);
    lv_obj_remove_style_all(sign);
    lv_obj_set_size(sign, 32, 32);
    lv_obj_align(sign, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_set_style_radius(sign, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(sign, lv_color_hex(vivid), 0);
    lv_obj_set_style_bg_opa(sign, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sign, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *mark = create_label(sign, entry ? "+" : "-", COLOR_BACKGROUND);
    lv_obj_set_style_text_font(mark, ui_title_font(), 0);
    lv_obj_center(mark);

    lv_obj_t *reason = create_label(row, movement.reason, COLOR_TEXT);
    set_single_line_label(reason, 380);
    lv_obj_align(reason, LV_ALIGN_LEFT_MID, 56, 0);
    lv_obj_t *when = create_label(row, movement.when, COLOR_MUTED);
    set_single_line_label(when, 150);
    lv_obj_align(when, LV_ALIGN_RIGHT_MID, -150, 0);

    char amount[16];
    lv_snprintf(amount, sizeof(amount), "%s%d", entry ? "+" : "-",
                static_cast<int>(entry ? movement.amount : -movement.amount));
    lv_obj_t *value = create_label(row, amount, vivid);
    lv_obj_set_style_text_font(value, ui_title_font(), 0);
    set_single_line_label(value, 120);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(value, LV_ALIGN_RIGHT_MID, -16, 0);
}

void refresh(AccountState *state)
{
    const uint16_t total = count_matches(state);
    const uint16_t pages = total == 0 ? 1 : (total + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
    if (state->page >= pages) state->page = pages - 1;

    lv_obj_clean(state->list);
    if (total == 0) {
        lv_obj_t *empty = create_label(state->list, "Aún no hay movimientos", COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_center(empty);
    } else {
        uint16_t seen = 0;
        uint8_t slot = 0;
        const uint16_t first = static_cast<uint16_t>(state->page * ROWS_PER_PAGE);
        for (uint16_t i = 0; i < state->info.movement_count && slot < ROWS_PER_PAGE; ++i) {
            const StudentMovement &movement = state->info.movements[i];
            if (!matches(movement, state->filter)) continue;
            if (seen++ < first) continue;
            add_row(state->list, movement, slot++);
        }
    }

    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(state->page + 1),
                static_cast<unsigned>(pages));
    lv_label_set_text(state->page_label, text);
    if (state->page == 0) lv_obj_add_state(state->previous, LV_STATE_DISABLED);
    else lv_obj_clear_state(state->previous, LV_STATE_DISABLED);
    if (state->page + 1 >= pages) lv_obj_add_state(state->next, LV_STATE_DISABLED);
    else lv_obj_clear_state(state->next, LV_STATE_DISABLED);

    for (int i = 0; i < static_cast<int>(Filter::COUNT); ++i) {
        const bool active = i == static_cast<int>(state->filter);
        lv_obj_set_style_bg_color(state->chips[i],
            lv_color_hex(active ? 0x1D4ED8 : COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
        lv_obj_set_style_border_color(state->chips[i],
            lv_color_hex(active ? COLOR_BLUE : COLOR_BORDER), LV_PART_MAIN);
    }
}

void filter_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<AccountState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (state == nullptr) return;
    state->filter = static_cast<Filter>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    state->page = 0;
    refresh(state);
}

void pager_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<AccountState *>(lv_obj_get_user_data(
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
    auto *state = static_cast<AccountState *>(lv_event_get_user_data(event));
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(StudentAccountAction::BACK, state->actions.context);
}

void idle_timeout(void *context)
{
    auto *state = static_cast<AccountState *>(context);
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(StudentAccountAction::TIMEOUT, state->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<AccountState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~AccountState(); lv_mem_free(state); }
}

void add_balance_card(lv_obj_t *screen, const StudentAccountInfo &info)
{
    lv_obj_t *card = create_panel(screen, 752, 84);
    lv_obj_set_pos(card, 24, 52);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 20, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *coin = lv_obj_create(card);
    lv_obj_remove_style_all(coin);
    lv_obj_set_size(coin, 56, 56);
    lv_obj_align(coin, LV_ALIGN_LEFT_MID, 16, 0);
    lv_obj_set_style_radius(coin, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(coin, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(coin, 0, 0);
    lv_obj_clear_flag(coin, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *coin_mark = add_art_image(coin, &art::moneda_aureo_48);
    lv_obj_center(coin_mark);

    lv_obj_t *caption = create_label(card, "Mi saldo", COLOR_MUTED);
    set_single_line_label(caption, 200);
    lv_obj_align(caption, LV_ALIGN_TOP_LEFT, 88, 12);
    char amount[40];
    lv_snprintf(amount, sizeof(amount), "%s Áureos",
                info.balance_text != nullptr ? info.balance_text : "0");
    lv_obj_t *balance = create_label(card, amount, COLOR_GOLD);
    lv_obj_set_style_text_font(balance, ui_title_font(), 0);
    set_single_line_label(balance, 300);
    lv_obj_align(balance, LV_ALIGN_BOTTOM_LEFT, 88, -10);

    lv_obj_t *name = create_label(card, info.name != nullptr ? info.name : "", COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_title_font(), 0);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_RIGHT, 0);
    set_name_label(name, info.name, 340, 40);
    lv_obj_align(name, LV_ALIGN_TOP_RIGHT, -20, 8);
    lv_obj_t *grade = create_label(card, info.grade != nullptr ? info.grade : "", COLOR_MUTED);
    set_single_line_label(grade, 340);
    lv_obj_set_style_text_align(grade, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(grade, LV_ALIGN_BOTTOM_RIGHT, -20, -12);
}

lv_obj_t *add_text_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y,
                          lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    fill_button(button);
    return button;
}

lv_obj_t *add_pager_button(lv_obj_t *parent, const char *symbol, lv_coord_t x, intptr_t delta,
                           AccountState *state)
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

lv_obj_t *create_student_account_screen(lv_obj_t *screen, const StudentAccountInfo &info,
                                        StudentAccountActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    add_balance_card(screen, info);

    void *memory = lv_mem_alloc(sizeof(AccountState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) AccountState();
    state->info = info;
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    static const char *const CHIP_TEXT[] = {"Todos", "Entradas", "Salidas"};
    for (int i = 0; i < static_cast<int>(Filter::COUNT); ++i) {
        lv_obj_t *chip = add_text_button(screen, CHIP_TEXT[i],
                                         static_cast<lv_coord_t>(24 + i * 188), 146, 176, 40);
        lv_obj_set_style_border_width(chip, 1, LV_PART_MAIN);
        lv_obj_set_user_data(chip, state);
        lv_obj_add_event_cb(chip, filter_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(i));
        state->chips[i] = chip;
    }

    state->list = lv_obj_create(screen);
    lv_obj_remove_style_all(state->list);
    lv_obj_set_size(state->list, 752, ROWS_PER_PAGE * ROW_STEP);
    lv_obj_set_pos(state->list, 24, 196);
    lv_obj_clear_flag(state->list, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *back = add_text_button(screen, "Regresar", 24, 400, 160, 44);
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
