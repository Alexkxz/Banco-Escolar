#include "student_home_screen.h"

#include <new>
#include <string.h>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t BUTTON_COUNT = 6;
constexpr uint8_t BUTTONS_PER_PAGE = 4;
constexpr uint8_t MENU_PAGES = 2;
constexpr lv_coord_t BUTTON_WIDTH = 368;
constexpr lv_coord_t BUTTON_HEIGHT = 104;

struct ActionContext {
    StudentHomeAction action;
    StudentHomeActions actions;
};

struct MenuState {
    StudentHomeActions actions{nullptr, nullptr};
    lv_obj_t *pages[MENU_PAGES] = {nullptr, nullptr};
    lv_obj_t *dots[MENU_PAGES] = {nullptr, nullptr};
    lv_obj_t *previous = nullptr;
    lv_obj_t *next = nullptr;
    uint8_t page = 0;
};

struct MenuItem {
    const char *icon;
    const char *title;
    const char *detail;
    StudentHomeAction action;
    ThemeColor accent;
};

const MenuItem MENU[BUTTON_COUNT] = {
    {"CTA", "Mi cuenta", "Saldo e historial", StudentHomeAction::ACCOUNT, COLOR_BLUE_PALE},
    {"PRG", "Mi progreso", "Cómo voy", StudentHomeAction::PROGRESS, COLOR_GOLD_PALE},
    {"MET", "Mis metas", "Lo que quiero lograr", StudentHomeAction::GOALS, COLOR_GREEN_PALE},
    {"TRF", "Transferir", "Enviar Áureos", StudentHomeAction::TRANSFER, COLOR_GOLD_PALE},
    {"LOG", "Logros", "Mis premios", StudentHomeAction::ACHIEVEMENTS, COLOR_RED_PALE},
    {"CFG", "Configuración", "Clave y apariencia", StudentHomeAction::SETTINGS, COLOR_BLUE_PALE},
};

void fill_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
}

uint32_t vivid_accent(uint32_t pale)
{
    if (pale == COLOR_GREEN_PALE) return COLOR_GREEN;
    if (pale == COLOR_GOLD_PALE) return COLOR_GOLD;
    if (pale == COLOR_RED_PALE) return COLOR_RED;
    return COLOR_BLUE;
}

void action_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *context = static_cast<ActionContext *>(lv_event_get_user_data(event));
    if (context != nullptr && context->actions.action != nullptr)
        context->actions.action(context->action, context->actions.context);
}

void free_action_context_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *context = static_cast<ActionContext *>(lv_event_get_user_data(event));
    if (context != nullptr) { context->~ActionContext(); lv_mem_free(context); }
}

void attach_action(lv_obj_t *object, StudentHomeAction action, StudentHomeActions actions)
{
    void *memory = lv_mem_alloc(sizeof(ActionContext));
    if (memory == nullptr) return;
    auto *context = new (memory) ActionContext{action, actions};
    lv_obj_add_event_cb(object, action_event, LV_EVENT_CLICKED, context);
    lv_obj_add_event_cb(object, free_action_context_event, LV_EVENT_DELETE, context);
}

lv_obj_t *transparent_container(lv_obj_t *parent, lv_coord_t width, lv_coord_t height)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, width, height);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    return box;
}

// Initials of the first letters of the first two words (UTF-8 aware for one accented letter).
void make_initials(const char *name, char *out, size_t size)
{
    out[0] = '\0';
    if (name == nullptr || size < 9) return;
    size_t used = 0;
    bool word_start = true;
    int taken = 0;
    for (const char *p = name; *p != '\0' && taken < 2;) {
        const unsigned char c = static_cast<unsigned char>(*p);
        const size_t len = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : (c >= 0xC0) ? 2 : 1;
        if (c == ' ') { word_start = true; ++p; continue; }
        if (word_start && used + len < size) {
            memcpy(out + used, p, len);
            used += len;
            out[used] = '\0';
            ++taken;
        }
        word_start = false;
        p += len;
    }
}

void add_menu_button(lv_obj_t *parent, const MenuItem &item, StudentHomeActions actions,
                     lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *button = create_button(parent, "");
    lv_obj_set_size(button, BUTTON_WIDTH, BUTTON_HEIGHT);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_radius(button, 20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    fill_button(button);
    lv_obj_t *badge = lv_obj_create(button);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 68, 68);
    lv_obj_align(badge, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(item.accent), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 20, 0);
    lv_obj_set_style_border_width(badge, 2, 0);
    lv_obj_set_style_border_color(badge, lv_color_hex(vivid_accent(item.accent)), 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    add_badge_mark(badge, item.icon, vivid_accent(item.accent));

    lv_obj_t *heading = create_label(button, item.title, COLOR_NAVY);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 266);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 92, 16);
    lv_obj_t *detail = create_label(button, item.detail, COLOR_MUTED);
    set_single_line_label(detail, 266);
    lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 92, -16);
    attach_action(button, item.action, actions);
}

void show_page(MenuState *state, uint8_t page)
{
    if (state == nullptr || page >= MENU_PAGES) return;
    state->page = page;
    for (uint8_t i = 0; i < MENU_PAGES; ++i) {
        if (state->pages[i] == nullptr) continue;
        if (i == page) lv_obj_clear_flag(state->pages[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(state->pages[i], LV_OBJ_FLAG_HIDDEN);
        if (state->dots[i] != nullptr)
            lv_obj_set_style_bg_color(state->dots[i], lv_color_hex(i == page ? COLOR_GOLD : COLOR_BORDER), 0);
    }
    if (page == 0) lv_obj_add_state(state->previous, LV_STATE_DISABLED);
    else lv_obj_clear_state(state->previous, LV_STATE_DISABLED);
    if (page + 1 >= MENU_PAGES) lv_obj_add_state(state->next, LV_STATE_DISABLED);
    else lv_obj_clear_state(state->next, LV_STATE_DISABLED);
}

void pager_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<MenuState *>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(event))));
    const intptr_t target = (state != nullptr ? static_cast<intptr_t>(state->page) : 0) +
                            reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (state != nullptr && target >= 0 && target < MENU_PAGES) show_page(state, static_cast<uint8_t>(target));
}

lv_obj_t *add_pager_button(lv_obj_t *parent, const char *symbol, lv_coord_t x, intptr_t delta, MenuState *state)
{
    lv_obj_t *button = create_button(parent, "");
    lv_obj_set_size(button, 64, 52);
    lv_obj_set_pos(button, x, 0);
    fill_button(button);
    lv_obj_t *label = create_label(button, symbol, COLOR_TEXT);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0);
    lv_obj_center(label);
    lv_obj_set_user_data(button, state);
    lv_obj_add_event_cb(button, pager_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(delta));
    style_pager_button(button);
    return button;
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<MenuState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    state->~MenuState();
    lv_mem_free(state);
}

void idle_timeout(void *context)
{
    auto *state = static_cast<MenuState *>(context);
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(StudentHomeAction::LOGOUT, state->actions.context);
}

void add_logout(lv_obj_t *screen, StudentHomeActions actions)
{
    lv_obj_t *button = create_button(screen, "");
    lv_obj_set_size(button, 176, 52);
    lv_obj_set_pos(button, 24, 392);
    fill_button(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xD32F2F), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xA32020), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(button, 0, LV_PART_MAIN);
    lv_obj_t *icon = add_art_image(button, &art::icono_salir);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 18, 0);
    lv_obj_t *label = create_label(button, "Salir", COLOR_TEXT);
    lv_obj_set_style_text_font(label, ui_title_font(), 0);
    lv_obj_align(label, LV_ALIGN_CENTER, 14, 0);
    attach_action(button, StudentHomeAction::LOGOUT, actions);
}

// Top card: avatar and name on the left, balance on the right. Tapping it opens Mi cuenta.
void add_balance_card(lv_obj_t *screen, const StudentHomeInfo &info, StudentHomeActions actions)
{
    lv_obj_t *card = create_panel(screen, 752, 100);
    lv_obj_set_pos(card, 24, 52);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 20, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_BUTTON_PRESSED), LV_STATE_PRESSED);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);

    // Avatar: 80x80 circle. The preview shows initials; the firmware will draw the SD photo here.
    lv_obj_t *avatar = lv_obj_create(card);
    lv_obj_remove_style_all(avatar);
    lv_obj_set_size(avatar, 80, 80);
    lv_obj_align(avatar, LV_ALIGN_LEFT_MID, 12, 0);
    lv_obj_set_style_radius(avatar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(avatar, lv_color_hex(COLOR_BLUE_PALE), 0);
    lv_obj_set_style_bg_opa(avatar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(avatar, 3, 0);
    lv_obj_set_style_border_color(avatar, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_clear_flag(avatar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *picture = lv_img_create(avatar); // the SD photo, or the art avatar without one
    const lv_img_dsc_t *source = info.photo != nullptr && info.photo->header.w > 0
                                     ? info.photo : &art::avatar_alumno_128;
    lv_img_set_src(picture, source);
    // A photo fills the whole 80 px circle (mask trims it, ring on top); the art keeps its margin.
    const bool is_photo = source == info.photo;
    lv_img_set_zoom(picture, static_cast<uint16_t>(256 * (is_photo ? 82 : 74) / source->header.w));
    if (is_photo) {
        lv_obj_set_style_clip_corner(avatar, true, 0);
        lv_obj_set_style_border_post(avatar, true, 0);
    }
    lv_obj_center(picture);
    lv_obj_clear_flag(picture, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *name = create_label(card, info.name != nullptr ? info.name : "", COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_title_font(), 0);
    set_name_label(name, info.name, 376, 44);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 108, 12);
    // Grade as a small pill under the name.
    char grade_text[24];
    lv_snprintf(grade_text, sizeof(grade_text), "%s grado", info.grade != nullptr ? info.grade : "");
    lv_obj_t *pill = lv_obj_create(card);
    lv_obj_remove_style_all(pill);
    lv_obj_set_size(pill, 118, 28);
    lv_obj_align(pill, LV_ALIGN_BOTTOM_LEFT, 108, -12);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(pill, lv_color_hex(COLOR_BLUE_PALE), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(pill, 2, 0);
    lv_obj_set_style_border_color(pill, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_clear_flag(pill, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_t *grade = create_label(pill, grade_text, COLOR_TEXT);
    set_single_line_label(grade, 108);
    lv_obj_set_style_text_align(grade, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(grade);

    // Gold coin + balance, right aligned.
    lv_obj_t *coin = lv_obj_create(card);
    lv_obj_remove_style_all(coin);
    lv_obj_set_size(coin, 56, 56);
    lv_obj_align(coin, LV_ALIGN_RIGHT_MID, -204, 0);
    lv_obj_set_style_radius(coin, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(coin, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(coin, 0, 0);
    lv_obj_clear_flag(coin, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *coin_mark = add_art_image(coin, &art::moneda_aureo_48);
    lv_obj_center(coin_mark);

    lv_obj_t *caption = create_label(card, "Mi saldo", COLOR_MUTED);
    set_single_line_label(caption, 150);
    lv_obj_align(caption, LV_ALIGN_TOP_RIGHT, -24, 18);
    char amount[40];
    lv_snprintf(amount, sizeof(amount), "%s Áureos",
                info.balance_text != nullptr ? info.balance_text : "0");
    lv_obj_t *balance = create_label(card, amount, COLOR_GOLD);
    lv_obj_set_style_text_font(balance, ui_title_font(), 0);
    set_single_line_label(balance, 176);
    lv_obj_set_style_text_align(balance, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(balance, LV_ALIGN_BOTTOM_RIGHT, -24, -18);

    attach_action(card, StudentHomeAction::ACCOUNT, actions);
}

} // namespace

lv_obj_t *create_student_home_screen(lv_obj_t *screen, const StudentHomeInfo &info,
                                     StudentHomeActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    add_balance_card(screen, info, actions);

    void *memory = lv_mem_alloc(sizeof(MenuState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) MenuState();
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    for (uint8_t p = 0; p < MENU_PAGES; ++p) {
        lv_obj_t *page = transparent_container(screen, 800, 232);
        lv_obj_set_pos(page, 0, 164);
        state->pages[p] = page;
        for (uint8_t i = 0; i < BUTTONS_PER_PAGE && p * BUTTONS_PER_PAGE + i < BUTTON_COUNT; ++i) {
            const lv_coord_t x = (i % 2 == 0) ? 24 : 408;
            const lv_coord_t y = static_cast<lv_coord_t>((i / 2) * (BUTTON_HEIGHT + 12));
            add_menu_button(page, MENU[p * BUTTONS_PER_PAGE + i], actions, x, y);
        }
    }

    add_logout(screen, actions);

    lv_obj_t *pager = transparent_container(screen, 220, 52);
    lv_obj_set_pos(pager, 556, 392);
    state->previous = add_pager_button(pager, LV_SYMBOL_LEFT, 0, -1, state);
    state->next = add_pager_button(pager, LV_SYMBOL_RIGHT, 156, 1, state);
    for (uint8_t i = 0; i < MENU_PAGES; ++i) {
        lv_obj_t *dot = lv_obj_create(pager);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 12, 12);
        lv_obj_set_pos(dot, static_cast<lv_coord_t>(88 + i * 28), 20);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        state->dots[i] = dot;
    }
    show_page(state, 0);

    start_student_idle_guard(screen, 214, 400, 330, idle_timeout, state);
    return screen;
}

} // namespace banco_ui
