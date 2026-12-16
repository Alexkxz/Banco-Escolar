#include "student_achievements_screen.h"
#include "../art/art_images.h"

#include <new>

#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t MEDALS_PER_PAGE = 4;
constexpr lv_coord_t MEDAL_WIDTH = 170;
constexpr lv_coord_t MEDAL_HEIGHT = 190;
constexpr lv_coord_t MEDAL_STEP = 194; // 4 * 170 + 3 * 24 = 752
constexpr uint32_t COLOR_LOCKED = 0x475569;
constexpr uint32_t COLOR_LOCKED_LIGHT = 0x94A3B8;

struct AchievementsState {
    StudentAchievementsInfo info{};
    StudentAchievementsActions actions{nullptr, nullptr};
    lv_obj_t *list = nullptr;
    lv_obj_t *counter = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *previous = nullptr;
    lv_obj_t *next = nullptr;
    lv_obj_t *overlay = nullptr;
    lv_obj_t *warning = nullptr; // inactivity notice, raised above popups
    uint16_t page = 0;
};

void fill_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
}

lv_obj_t *add_plain(lv_obj_t *parent, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

// Round medal of `size` px: gold with a check mark when earned, grey with a drawn padlock if not.
// With art (the first eight achievements) the medal is the PNG; a locked one is a grey silhouette.
const lv_img_dsc_t *medal_image(uint16_t index)
{
    static const lv_img_dsc_t *const MEDALS[] = {&art::medalla_01, &art::medalla_02, &art::medalla_03,
                                                 &art::medalla_04, &art::medalla_05, &art::medalla_06,
                                                 &art::medalla_07, &art::medalla_08};
    return index < sizeof(MEDALS) / sizeof(MEDALS[0]) ? MEDALS[index] : nullptr;
}

void add_medal_circle(lv_obj_t *parent, lv_coord_t size, bool earned, uint16_t index)
{
    if (const lv_img_dsc_t *image = medal_image(index)) {
        lv_obj_t *img = add_art_image(parent, image);
        lv_obj_align(img, LV_ALIGN_TOP_MID, 0, 12);
        if (!earned) {
            lv_obj_set_style_img_recolor(img, lv_color_hex(COLOR_LOCKED), 0);
            lv_obj_set_style_img_recolor_opa(img, LV_OPA_80, 0);
            lv_obj_set_style_img_opa(img, LV_OPA_70, 0);
        }
        return;
    }
    lv_obj_t *circle = add_plain(parent, size, size);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(circle, lv_color_hex(earned ? COLOR_GOLD : COLOR_LOCKED), 0);
    lv_obj_set_style_border_width(circle, 4, 0);
    lv_obj_set_style_border_color(circle, lv_color_hex(earned ? 0xF0D58A : COLOR_LOCKED_LIGHT), 0);
    lv_obj_align(circle, LV_ALIGN_TOP_MID, 0, 16);
    // The align above is relative to the parent; callers that need another offset re-align.

    if (earned) {
        lv_obj_t *mark = create_label(circle, LV_SYMBOL_OK, COLOR_BACKGROUND);
        lv_obj_set_style_text_font(mark, &lv_font_montserrat_26, 0);
        lv_obj_center(mark);
    } else {
        lv_obj_t *shackle = add_plain(circle, 20, 22);
        lv_obj_set_style_radius(shackle, 10, 0);
        lv_obj_set_style_bg_opa(shackle, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(shackle, 4, 0);
        lv_obj_set_style_border_color(shackle, lv_color_hex(COLOR_LOCKED_LIGHT), 0);
        lv_obj_align(shackle, LV_ALIGN_CENTER, 0, -10);
        lv_obj_t *body = add_plain(circle, 30, 22);
        lv_obj_set_style_radius(body, 5, 0);
        lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(body, lv_color_hex(COLOR_LOCKED_LIGHT), 0);
        lv_obj_align(body, LV_ALIGN_CENTER, 0, 8);
    }
}

void close_overlay(AchievementsState *state)
{
    if (state == nullptr || state->overlay == nullptr) return;
    lv_obj_del(state->overlay);
    state->overlay = nullptr;
}

void close_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    close_overlay(static_cast<AchievementsState *>(lv_event_get_user_data(event)));
}

void show_detail(AchievementsState *state, const StudentAchievement &item, uint16_t index)
{
    if (state->overlay != nullptr) return;
    lv_obj_t *screen = lv_obj_get_parent(state->list);

    lv_obj_t *overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(overlay);
    lv_obj_set_size(overlay, 800, 480);
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE); // swallows touches outside the window
    state->overlay = overlay;
    if (state->warning != nullptr) lv_obj_move_foreground(state->warning);

    const uint32_t vivid = item.earned ? COLOR_GOLD : COLOR_LOCKED_LIGHT;
    lv_obj_t *window = create_panel(overlay, 480, 290);
    lv_obj_center(window);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_radius(window, 24, 0);
    lv_obj_set_style_bg_color(window, lv_color_hex(item.earned ? COLOR_GOLD_PALE : COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(window, lv_color_hex(vivid), 0);
    lv_obj_set_style_border_width(window, 2, 0);

    add_medal_circle(window, 64, item.earned, index);
    lv_obj_t *name = create_label(window, item.name != nullptr ? item.name : "", COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_title_font(), 0);
    lv_obj_set_width(name, 440);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 94);

    lv_obj_t *description = create_label(window,
        item.description != nullptr ? item.description : "", COLOR_TEXT);
    lv_obj_set_width(description, 420);
    lv_obj_set_style_text_align(description, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(description, LV_ALIGN_TOP_MID, 0, 134);

    lv_obj_t *status = create_label(window, item.earned ? "Logro ganado" : "Aún por ganar",
                                    item.earned ? COLOR_GREEN : COLOR_MUTED);
    set_single_line_label(status, 420);
    lv_obj_set_style_text_align(status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(status, LV_ALIGN_TOP_MID, 0, 186);

    lv_obj_t *close = create_button(window, "Cerrar");
    lv_obj_set_size(close, 160, 44);
    lv_obj_align(close, LV_ALIGN_BOTTOM_MID, 0, -16);
    lv_obj_set_style_pad_all(close, 0, LV_PART_MAIN);
    fill_button(close);
    lv_obj_set_style_bg_color(close, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(close, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(close, close_event, LV_EVENT_CLICKED, state);
}

void medal_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<AchievementsState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (state == nullptr || state->info.achievements == nullptr) return;
    const uint16_t index = static_cast<uint16_t>(
        reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    if (index >= state->info.achievement_count) return;
    show_detail(state, state->info.achievements[index], index);
}

void add_medal(AchievementsState *state, uint16_t index, uint8_t slot)
{
    const StudentAchievement &item = state->info.achievements[index];
    const uint32_t vivid = item.earned ? COLOR_GOLD : COLOR_LOCKED;

    lv_obj_t *card = create_panel(state->list, MEDAL_WIDTH, MEDAL_HEIGHT);
    lv_obj_set_pos(card, static_cast<lv_coord_t>(slot) * MEDAL_STEP, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 20, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(item.earned ? COLOR_GOLD_PALE : COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(vivid), 0);
    lv_obj_set_style_border_width(card, item.earned ? 2 : 1, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_BUTTON_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(card, state);
    lv_obj_add_event_cb(card, medal_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(index)));

    add_medal_circle(card, 64, item.earned, index);

    lv_obj_t *name = create_label(card, item.name != nullptr ? item.name : "",
                                  item.earned ? COLOR_TEXT : COLOR_MUTED);
    lv_obj_set_width(name, 150);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 96);

    lv_obj_t *status = create_label(card, item.earned ? "Ganado" : "Pendiente",
                                    item.earned ? COLOR_GREEN : COLOR_MUTED);
    set_single_line_label(status, 150);
    lv_obj_set_style_text_align(status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(status, LV_ALIGN_BOTTOM_MID, 0, -14);
}

void refresh(AchievementsState *state)
{
    const uint16_t total = state->info.achievement_count;
    const uint16_t pages = total == 0 ? 1 : (total + MEDALS_PER_PAGE - 1) / MEDALS_PER_PAGE;
    if (state->page >= pages) state->page = pages - 1;

    lv_obj_clean(state->list);
    if (total == 0 || state->info.achievements == nullptr) {
        lv_obj_t *empty = create_label(state->list, "Aún no hay logros", COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_center(empty);
    } else {
        const uint16_t first = static_cast<uint16_t>(state->page * MEDALS_PER_PAGE);
        for (uint8_t slot = 0; slot < MEDALS_PER_PAGE && first + slot < total; ++slot)
            add_medal(state, static_cast<uint16_t>(first + slot), slot);
    }

    uint16_t earned = 0;
    if (state->info.achievements != nullptr)
        for (uint16_t i = 0; i < total; ++i)
            if (state->info.achievements[i].earned) ++earned;
    char counter[40];
    lv_snprintf(counter, sizeof(counter), "%u de %u logros", static_cast<unsigned>(earned),
                static_cast<unsigned>(total));
    lv_label_set_text(state->counter, counter);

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
    auto *state = static_cast<AchievementsState *>(lv_obj_get_user_data(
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
    auto *state = static_cast<AchievementsState *>(lv_event_get_user_data(event));
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(StudentAchievementsAction::BACK, state->actions.context);
}

void idle_timeout(void *context)
{
    auto *state = static_cast<AchievementsState *>(context);
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(StudentAchievementsAction::TIMEOUT, state->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<AchievementsState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~AchievementsState(); lv_mem_free(state); }
}

lv_obj_t *add_pager_button(lv_obj_t *parent, const char *symbol, lv_coord_t x, intptr_t delta,
                           AchievementsState *state)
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

lv_obj_t *create_student_achievements_screen(lv_obj_t *screen,
                                             const StudentAchievementsInfo &info,
                                             StudentAchievementsActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Logros");

    void *memory = lv_mem_alloc(sizeof(AchievementsState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) AchievementsState();
    state->info = info;
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    state->counter = create_label(screen, "", COLOR_GOLD);
    lv_obj_set_style_text_font(state->counter, ui_title_font(), 0);
    lv_obj_set_width(state->counter, 340);
    lv_obj_set_style_text_align(state->counter, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(state->counter, 436, 52);

    state->list = lv_obj_create(screen);
    lv_obj_remove_style_all(state->list);
    lv_obj_set_size(state->list, 752, MEDAL_HEIGHT);
    lv_obj_set_pos(state->list, 24, 110);
    lv_obj_clear_flag(state->list, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *hint = create_label(screen, "Toca una medalla para ver los detalles", COLOR_MUTED);
    set_single_line_label(hint, 752);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(hint, 24, 316);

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
    state->warning = start_student_idle_guard(screen, 196, 406, 330, idle_timeout, state);
    return screen;
}

} // namespace banco_ui
