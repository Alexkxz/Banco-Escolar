#include "teacher_activity_list_screen.h"

#include <new>
#include <stdio.h>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t CARDS_PER_PAGE = 3;
constexpr lv_coord_t CARD_HEIGHT = 82;
constexpr lv_coord_t CARD_STEP = 86;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t GREEN_SOLID = 0x15803D;

constexpr uint8_t TAB_COUNT = 3;

struct ListState {
    TeacherActivityListInfo info{};
    TeacherActivityListActions actions{nullptr, nullptr};
    lv_obj_t *list = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *chips[TAB_COUNT] = {nullptr, nullptr, nullptr};
    lv_obj_t *previous = nullptr;
    lv_obj_t *next = nullptr;
    TeacherActivityStatus tab = TeacherActivityStatus::ACTIVE;
    uint16_t page = 0;
};

uint32_t status_color(TeacherActivityStatus status)
{
    switch (status) {
    case TeacherActivityStatus::ACTIVE: return COLOR_GREEN;
    case TeacherActivityStatus::FINISHED: return COLOR_BLUE;
    default: return COLOR_RED;
    }
}

uint32_t status_pale(TeacherActivityStatus status)
{
    switch (status) {
    case TeacherActivityStatus::ACTIVE: return COLOR_GREEN_PALE;
    case TeacherActivityStatus::FINISHED: return COLOR_BLUE_PALE;
    default: return COLOR_RED_PALE;
    }
}

const char *status_text(TeacherActivityStatus status)
{
    switch (status) {
    case TeacherActivityStatus::ACTIVE: return "Activa";
    case TeacherActivityStatus::FINISHED: return "Finalizada";
    default: return "Cancelada";
    }
}

void fill_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
}

uint16_t count_matches(const ListState *s)
{
    uint16_t count = 0;
    for (uint16_t i = 0; i < s->info.count; ++i)
        if (s->info.items[i].status == s->tab) ++count;
    return count;
}

void card_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ListState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->actions.action == nullptr) return;
    const uint16_t index = static_cast<uint16_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    s->actions.action(TeacherActivityListAction::OPEN_ACTIVITY, index, s->actions.context);
}

void add_card(ListState *s, uint16_t index, uint8_t slot)
{
    const TeacherActivityItem &item = s->info.items[index];
    const uint32_t vivid = status_color(item.status);

    lv_obj_t *card = create_panel(s->list, 752, CARD_HEIGHT);
    lv_obj_set_pos(card, 0, static_cast<lv_coord_t>(slot) * CARD_STEP);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(vivid), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_BUTTON_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_user_data(card, s);
    lv_obj_add_event_cb(card, card_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(index)));

    lv_obj_t *stripe = lv_obj_create(card);
    lv_obj_remove_style_all(stripe);
    lv_obj_set_size(stripe, 8, CARD_HEIGHT - 24);
    lv_obj_align(stripe, LV_ALIGN_LEFT_MID, 12, 0);
    lv_obj_set_style_radius(stripe, 4, 0);
    lv_obj_set_style_bg_color(stripe, lv_color_hex(vivid), 0);
    lv_obj_set_style_bg_opa(stripe, LV_OPA_COVER, 0);
    lv_obj_clear_flag(stripe, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *name = create_label(card, item.name != nullptr ? item.name : "", COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_title_font(), 0);
    set_single_line_label(name, 440);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 34, 10);

    char text[128];
    lv_snprintf(text, sizeof(text), "%s  \xC2\xB7  %s  \xC2\xB7  %u de %u %s",
                item.reward ? "Pagar" : "Cobrar", item.time_text != nullptr ? item.time_text : "",
                static_cast<unsigned>(item.done_count), static_cast<unsigned>(item.student_count),
                item.reward ? "pagados" : "cobrados");
    lv_obj_t *detail = create_label(card, text, COLOR_MUTED);
    set_single_line_label(detail, 510);
    lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 34, -12);

    lv_obj_t *pill = lv_obj_create(card);
    lv_obj_remove_style_all(pill);
    lv_obj_set_size(pill, 132, 34);
    lv_obj_align(pill, LV_ALIGN_RIGHT_MID, -60, 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(pill, lv_color_hex(status_pale(item.status)), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(pill, 1, 0);
    lv_obj_set_style_border_color(pill, lv_color_hex(vivid), 0);
    lv_obj_clear_flag(pill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *pill_text = create_label(pill, status_text(item.status), vivid);
    lv_obj_center(pill_text);

    lv_obj_t *chevron = create_label(card, LV_SYMBOL_RIGHT, COLOR_MUTED);
    lv_obj_set_style_text_font(chevron, &lv_font_montserrat_26, 0);
    lv_obj_align(chevron, LV_ALIGN_RIGHT_MID, -18, 0);
}

void refresh(ListState *s)
{
    const uint16_t total = count_matches(s);
    const uint16_t pages = total == 0 ? 1 : (total + CARDS_PER_PAGE - 1) / CARDS_PER_PAGE;
    if (s->page >= pages) s->page = pages - 1;

    lv_obj_clean(s->list);
    if (total == 0) {
        lv_obj_t *empty = create_label(s->list, "No hay actividades en esta lista", COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_center(empty);
    } else {
        uint16_t seen = 0;
        uint8_t slot = 0;
        const uint16_t first = static_cast<uint16_t>(s->page * CARDS_PER_PAGE);
        for (uint16_t i = 0; i < s->info.count && slot < CARDS_PER_PAGE; ++i) {
            if (s->info.items[i].status != s->tab) continue;
            if (seen++ < first) continue;
            add_card(s, i, slot++);
        }
    }

    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->page + 1),
                static_cast<unsigned>(pages));
    lv_label_set_text(s->page_label, text);
    if (s->page == 0) lv_obj_add_state(s->previous, LV_STATE_DISABLED);
    else lv_obj_clear_state(s->previous, LV_STATE_DISABLED);
    if (s->page + 1 >= pages) lv_obj_add_state(s->next, LV_STATE_DISABLED);
    else lv_obj_clear_state(s->next, LV_STATE_DISABLED);
    lv_obj_t *const pager[] = {s->previous, s->page_label, s->next};
    for (lv_obj_t *item : pager) {
        if (pages > 1) lv_obj_clear_flag(item, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(item, LV_OBJ_FLAG_HIDDEN);
    }

    for (uint8_t i = 0; i < TAB_COUNT; ++i) {
        const bool active = i == static_cast<uint8_t>(s->tab);
        lv_obj_set_style_bg_color(s->chips[i],
            lv_color_hex(active ? BLUE_SOLID : COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
        lv_obj_set_style_border_color(s->chips[i],
            lv_color_hex(active ? COLOR_BLUE : COLOR_BORDER), LV_PART_MAIN);
    }
}

void tab_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ListState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    s->tab = static_cast<TeacherActivityStatus>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    s->page = 0;
    refresh(s);
}

void pager_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ListState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (delta < 0 && s->page > 0) --s->page;
    else if (delta > 0) ++s->page; // refresh() limita a la ultima pagina
    refresh(s);
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ListState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherActivityListAction::BACK, 0, s->actions.context);
}

void new_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ListState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherActivityListAction::NEW_ACTIVITY, 0, s->actions.context);
}

void idle_timeout(void *context)
{
    auto *s = static_cast<ListState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherActivityListAction::TIMEOUT, 0, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<ListState *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~ListState(); lv_mem_free(s); }
}

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h, uint32_t color, uint32_t pressed)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    fill_button(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    return button;
}

lv_obj_t *add_pager_button(lv_obj_t *parent, const char *symbol, lv_coord_t x, intptr_t delta,
                           ListState *s)
{
    lv_obj_t *button = create_button(parent, "");
    lv_obj_set_size(button, 72, 42);
    lv_obj_set_pos(button, x, 352);
    fill_button(button);
    lv_obj_t *label = create_label(button, symbol, COLOR_TEXT);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0);
    lv_obj_center(label);
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, pager_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(delta));
    return button;
}

} // namespace

lv_obj_t *create_teacher_activity_list_screen(lv_obj_t *screen, const TeacherActivityListInfo &info,
                                              TeacherActivityListActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(ListState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) ListState();
    s->info = info;
    s->actions = actions;
    s->tab = info.initial_tab;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    lv_obj_t *title = create_label(screen, "Actividades", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 240);
    lv_obj_set_pos(title, 24, 58);

    static const char *const TAB_TEXT[TAB_COUNT] = {"Activas", "Finalizadas", "Canceladas"};
    for (uint8_t i = 0; i < TAB_COUNT; ++i) {
        lv_obj_t *chip = add_button(screen, TAB_TEXT[i], static_cast<lv_coord_t>(316 + i * 156), 52,
                                    148, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        lv_obj_set_style_border_width(chip, 2, LV_PART_MAIN);
        lv_obj_set_user_data(chip, s);
        lv_obj_add_event_cb(chip, tab_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(i)));
        s->chips[i] = chip;
    }

    s->list = lv_obj_create(screen);
    lv_obj_remove_style_all(s->list);
    lv_obj_set_size(s->list, 752, 3 * CARD_STEP);
    lv_obj_set_pos(s->list, 24, 98);
    lv_obj_clear_flag(s->list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    s->previous = add_pager_button(screen, LV_SYMBOL_LEFT, 228, -1, s);
    style_pager_button(s->previous);
    s->page_label = create_label(screen, "1 / 1", COLOR_MUTED);
    lv_obj_set_style_text_font(s->page_label, ui_title_font(), 0);
    set_single_line_label(s->page_label, 100);
    lv_obj_set_style_text_align(s->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->page_label, 308, 360);
    s->next = add_pager_button(screen, LV_SYMBOL_RIGHT, 428, 1, s);
    style_pager_button(s->next);

    lv_obj_t *back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, 0x1E3A8A);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, s);
    lv_obj_t *create = add_button(screen, "Nueva actividad", 536, 396, 240, 52, GREEN_SOLID, 0x166534);
    lv_obj_set_style_text_font(lv_obj_get_child(create, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(create, new_event, LV_EVENT_CLICKED, s);

    refresh(s);
    start_student_idle_guard(screen, 196, 404, 330, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
