#include "teacher_home_screen.h"

#include <new>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

constexpr uint8_t MENU_PAGES = 2;
constexpr uint8_t BUTTONS_PER_PAGE = 4;
constexpr lv_coord_t BUTTON_WIDTH = 368;
constexpr lv_coord_t BUTTON_HEIGHT = 116;

struct ActionContext {
    TeacherHomeAction action;
    TeacherHomeActions actions;
};

struct MenuState {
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
    TeacherHomeAction action;
    ThemeColor accent;
};

// Page 1: daily work. Page 2: system. The order is a starting point to adjust on the board.
const MenuItem PAGE_ONE[BUTTONS_PER_PAGE] = {
    {"ACT", "Actividades", "Iniciar y revisar cobros", TeacherHomeAction::ACTIVITIES, COLOR_BLUE_PALE},
    {"ALU", "Alumnos", "Altas, claves y avatares", TeacherHomeAction::ACCOUNTS, COLOR_GREEN_PALE},
    {"A$", "Finanzas", "Saldos y movimientos", TeacherHomeAction::FINANCES, COLOR_GOLD_PALE},
    {"NFC", "Tarjetas NFC", "Vincular tarjetas", TeacherHomeAction::NFC, COLOR_BLUE_PALE},
};
const MenuItem PAGE_TWO[BUTTONS_PER_PAGE] = {
    {"CFG", "Configuración", "Wi-Fi, hora, almacenamiento", TeacherHomeAction::SETTINGS, COLOR_RED_PALE},
    {"OTA", "Actualizaciones", "Versión del firmware", TeacherHomeAction::OTA, COLOR_GOLD_PALE},
    {"DEV", "Desarrollo", "Capturar pantalla por USB", TeacherHomeAction::DEV_TOOLS, COLOR_GREEN_PALE},
    {"MOD", "Modificar datos", "Corregir fluidez, dictado y lectura", TeacherHomeAction::EDIT_DATA, COLOR_BLUE_PALE},
};

// create_button() leaves the fill transparent except when disabled; give these buttons a solid fill.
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

void attach_action(lv_obj_t *button, TeacherHomeAction action, TeacherHomeActions actions)
{
    void *memory = lv_mem_alloc(sizeof(ActionContext));
    if (memory == nullptr) return;
    auto *context = new (memory) ActionContext{action, actions};
    lv_obj_add_event_cb(button, action_event, LV_EVENT_CLICKED, context);
    lv_obj_add_event_cb(button, free_action_context_event, LV_EVENT_DELETE, context);
}

lv_obj_t *transparent_container(lv_obj_t *parent, lv_coord_t width, lv_coord_t height)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, width, height);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    return box;
}

void add_menu_button(lv_obj_t *parent, const MenuItem &item, TeacherHomeActions actions,
                     lv_coord_t x, lv_coord_t y)
{
    if (item.title == nullptr) { // free slot
        lv_obj_t *slot = create_panel(parent, BUTTON_WIDTH, BUTTON_HEIGHT);
        lv_obj_set_pos(slot, x, y);
        lv_obj_set_style_bg_opa(slot, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(slot, 2, 0);
        lv_obj_set_style_border_opa(slot, LV_OPA_50, 0);
        lv_obj_set_style_pad_all(slot, 0, 0);
        lv_obj_t *label = create_label(slot, "Espacio para crecer", COLOR_MUTED);
        lv_obj_center(label);
        return;
    }
    lv_obj_t *button = create_button(parent, "");
    lv_obj_set_size(button, BUTTON_WIDTH, BUTTON_HEIGHT);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_radius(button, 20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    fill_button(button);
    lv_obj_t *badge = lv_obj_create(button);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 72, 72);
    lv_obj_align(badge, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(item.accent), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 20, 0);
    lv_obj_set_style_border_width(badge, 2, 0);
    lv_obj_set_style_border_color(badge, lv_color_hex(vivid_accent(item.accent)), 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    add_badge_mark(badge, item.icon, vivid_accent(item.accent));

    lv_obj_t *heading = create_label(button, item.title, COLOR_NAVY);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 252);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 96, 20);
    lv_obj_t *detail = create_label(button, item.detail, COLOR_MUTED);
    set_single_line_label(detail, 252);
    lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 96, -20);
    attach_action(button, item.action, actions);
}

uint8_t g_remembered_page = 0; // survives opening a tool and coming back

void show_page(MenuState *state, uint8_t page)
{
    if (state == nullptr || page >= MENU_PAGES) return;
    state->page = page;
    g_remembered_page = page;
    for (uint8_t i = 0; i < MENU_PAGES; ++i) {
        if (state->pages[i] == nullptr) continue;
        if (i == page) lv_obj_clear_flag(state->pages[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(state->pages[i], LV_OBJ_FLAG_HIDDEN);
        if (state->dots[i] != nullptr)
            lv_obj_set_style_bg_color(state->dots[i],
                lv_color_hex(i == page ? COLOR_GOLD : COLOR_BORDER), 0);
    }
    if (state->previous != nullptr) {
        if (page == 0) lv_obj_add_state(state->previous, LV_STATE_DISABLED);
        else lv_obj_clear_state(state->previous, LV_STATE_DISABLED);
    }
    if (state->next != nullptr) {
        if (page + 1 >= MENU_PAGES) lv_obj_add_state(state->next, LV_STATE_DISABLED);
        else lv_obj_clear_state(state->next, LV_STATE_DISABLED);
    }
}

void pager_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<MenuState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    const intptr_t target = static_cast<intptr_t>(state->page) + delta;
    if (target >= 0 && target < MENU_PAGES) show_page(state, static_cast<uint8_t>(target));
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<MenuState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~MenuState(); lv_mem_free(state); }
}

lv_obj_t *create_pager_button(lv_obj_t *parent, const char *symbol, lv_coord_t x,
                              intptr_t delta, MenuState *state)
{
    lv_obj_t *button = create_button(parent, "");
    lv_obj_set_size(button, 64, 52);
    lv_obj_set_pos(button, x, 0);
    fill_button(button);
    lv_obj_t *label = create_label(button, symbol, COLOR_TEXT);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0);
    lv_obj_center(label);
    lv_obj_set_user_data(button, state);
    lv_obj_add_event_cb(button, pager_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(delta));
    return button;
}

void add_logout(lv_obj_t *screen, TeacherHomeActions actions)
{
    lv_obj_t *button = create_button(screen, "");
    lv_obj_set_size(button, 176, 52);
    lv_obj_set_pos(button, 24, 388);
    fill_button(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xD32F2F), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xA32020), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(button, 0, LV_PART_MAIN);
    lv_obj_t *icon = add_art_image(button, &art::icono_salir);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 18, 0);
    lv_obj_t *label = create_label(button, "Salir", COLOR_TEXT);
    lv_obj_set_style_text_font(label, ui_title_font(), 0);
    lv_obj_align(label, LV_ALIGN_CENTER, 14, 0);
    attach_action(button, TeacherHomeAction::LOGOUT, actions);
}


// ---- Notifications popup (demo data only; no notification source is connected) ----
const TeacherNotice DEMO_NOTICES[] = {
    {"Alumno de ejemplo · 3 intentos fallidos", "Bloqueado 30 s (aviso de ejemplo)", "hace 2 min"},
    {"Tarjeta no registrada", "Sin vincular (aviso de ejemplo)", "hace 9 min"},
    {"Wi-Fi reconectado", "Aviso de ejemplo", "hace 1 h"},
};
constexpr uint8_t DEMO_NOTICE_COUNT = sizeof(DEMO_NOTICES) / sizeof(DEMO_NOTICES[0]);

uint8_t g_unread = 2;            // new notices; cleared when the popup is closed
const TeacherHomeNotices *g_real = nullptr; // nullptr in the preview
lv_obj_t *g_overlay = nullptr;   // popup layer (child of the screen)
lv_obj_t *g_counter = nullptr;   // red badge on the bell

void refresh_counter()
{
    if (g_counter == nullptr) return;
    if (g_unread == 0) { lv_obj_add_flag(g_counter, LV_OBJ_FLAG_HIDDEN); return; }
    lv_obj_clear_flag(g_counter, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *label = lv_obj_get_child(g_counter, 0);
    if (label != nullptr) {
        char text[8];
        lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(g_unread));
        lv_label_set_text(label, text);
    }
}

void overlay_deleted_event(lv_event_t *event)
{
    if (event != nullptr && lv_event_get_code(event) == LV_EVENT_DELETE) g_overlay = nullptr;
}

void close_notifications_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    g_unread = 0; // closing marks everything as read
    if (g_real != nullptr && g_real->read != nullptr) g_real->read(g_real->context);
    refresh_counter();
    if (g_overlay != nullptr) lv_obj_del(g_overlay);
}

void open_notifications(lv_obj_t *screen)
{
    if (screen == nullptr || g_overlay != nullptr) return;
    g_overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(g_overlay);
    lv_obj_set_size(g_overlay, 800, 480);
    lv_obj_set_pos(g_overlay, 0, 0);
    lv_obj_set_style_bg_color(g_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(g_overlay, LV_OPA_60, 0); // dim instead of blur: cheap on RAM
    lv_obj_clear_flag(g_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_overlay, close_notifications_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(g_overlay, overlay_deleted_event, LV_EVENT_DELETE, nullptr);

    lv_obj_t *window = create_panel(g_overlay, 640, 340);
    lv_obj_align(window, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_set_style_pad_all(window, 0, 0);

    lv_obj_t *bell_icon = add_art_image(window, &art::icono_campana);
    lv_obj_align(bell_icon, LV_ALIGN_TOP_LEFT, 16, 10);
    char title[40];
    lv_snprintf(title, sizeof(title), "Notificaciones (%u nuevas)",
                static_cast<unsigned>(g_unread));
    lv_obj_t *heading = create_label(window, title, COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 480);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 62, 14);

    lv_obj_t *close = create_button(window, "X");
    lv_obj_set_size(close, 52, 40);
    fill_button(close);
    lv_obj_align(close, LV_ALIGN_TOP_RIGHT, -14, 10);
    lv_obj_add_event_cb(close, close_notifications_event, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *list = lv_obj_create(window);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 608, 206);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 62);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    const TeacherNotice *items = g_real != nullptr ? g_real->items : DEMO_NOTICES;
    const uint8_t item_count = g_real != nullptr ? g_real->count : DEMO_NOTICE_COUNT;
    if (item_count == 0) {
        lv_obj_t *none = create_label(list, "No hay avisos", COLOR_MUTED);
        lv_obj_align(none, LV_ALIGN_CENTER, 0, 0);
    }
    for (uint8_t i = 0; i < item_count; ++i) {
        const bool fresh = i < g_unread;
        lv_obj_t *row = create_panel(list, 600, 62);
        lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(i) * 68);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_radius(row, 14, 0);
        lv_obj_set_style_bg_color(row,
            lv_color_hex(fresh ? COLOR_GOLD_PALE : COLOR_BUTTON_SECONDARY), 0);
        lv_obj_t *dot = lv_obj_create(row);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 12, 12);
        lv_obj_align(dot, LV_ALIGN_LEFT_MID, 14, 0);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(fresh ? COLOR_GOLD : COLOR_BORDER), 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t *name = create_label(row, items[i].title, COLOR_TEXT);
        set_single_line_label(name, 400);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 40, 8);
        lv_obj_t *detail = create_label(row, items[i].detail, COLOR_MUTED);
        set_single_line_label(detail, 400);
        lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 40, -8);
        lv_obj_t *when = create_label(row, items[i].when, COLOR_MUTED);
        set_single_line_label(when, 130);
        lv_obj_set_style_text_align(when, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(when, LV_ALIGN_RIGHT_MID, -14, 0);
    }

    lv_obj_t *done = create_button(window, "Cerrar", true);
    lv_obj_set_size(done, 176, 44);
    fill_button(done);
    lv_obj_set_style_bg_color(done, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(done, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_align(done, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_add_event_cb(done, close_notifications_event, LV_EVENT_CLICKED, nullptr);
}

void bell_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    open_notifications(static_cast<lv_obj_t *>(lv_event_get_user_data(event)));
}

void add_bell(lv_obj_t *screen)
{
    lv_obj_t *bell = create_button(screen, "");
    lv_obj_set_size(bell, 52, 48);
    fill_button(bell);
    lv_obj_set_pos(bell, 716, 56);
    lv_obj_set_style_bg_color(bell, lv_color_hex(COLOR_GOLD_PALE), LV_PART_MAIN);
    lv_obj_set_style_border_color(bell, lv_color_hex(COLOR_GOLD), LV_PART_MAIN);
    lv_obj_set_style_border_width(bell, 1, LV_PART_MAIN);
    lv_obj_t *icon = add_art_image(bell, &art::icono_campana);
    lv_obj_center(icon);
    lv_obj_add_event_cb(bell, bell_event, LV_EVENT_CLICKED, screen);
    g_counter = lv_obj_create(screen);
    lv_obj_remove_style_all(g_counter);
    lv_obj_set_size(g_counter, 24, 24);
    lv_obj_set_pos(g_counter, 752, 48);
    lv_obj_set_style_radius(g_counter, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(g_counter, lv_color_hex(COLOR_RED), 0);
    lv_obj_set_style_bg_opa(g_counter, LV_OPA_COVER, 0);
    lv_obj_clear_flag(g_counter, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *number = create_label(g_counter, "0", COLOR_TEXT);
    lv_obj_center(number);
    refresh_counter();
}

} // namespace

lv_obj_t *create_teacher_home_screen(lv_obj_t *screen, TeacherHomeActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Menú Maestro", "Elige una herramienta");
    g_real = actions.notices;
    if (g_real != nullptr) g_unread = g_real->unread;
    add_bell(screen);

    void *memory = lv_mem_alloc(sizeof(MenuState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) MenuState();
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    const MenuItem *pages[MENU_PAGES] = {PAGE_ONE, PAGE_TWO};
    for (uint8_t p = 0; p < MENU_PAGES; ++p) {
        lv_obj_t *page = transparent_container(screen, 800, 260);
        lv_obj_set_pos(page, 0, 112);
        state->pages[p] = page;
        for (uint8_t i = 0; i < BUTTONS_PER_PAGE; ++i) {
            const lv_coord_t x = (i % 2 == 0) ? 24 : 408;
            const lv_coord_t y = static_cast<lv_coord_t>(i / 2) * (BUTTON_HEIGHT + 12) + 4;
            add_menu_button(page, pages[p][i], actions, x, y);
        }
    }

    add_logout(screen, actions);

    lv_obj_t *pager = transparent_container(screen, 220, 52);
    lv_obj_set_pos(pager, 556, 388);
    state->previous = create_pager_button(pager, LV_SYMBOL_LEFT, 0, -1, state);
    style_pager_button(state->previous);
    state->next = create_pager_button(pager, LV_SYMBOL_RIGHT, 156, 1, state);
    style_pager_button(state->next);
    for (uint8_t i = 0; i < MENU_PAGES; ++i) {
        lv_obj_t *dot = lv_obj_create(pager);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 12, 12);
        lv_obj_set_pos(dot, 88 + i * 28, 20);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        state->dots[i] = dot;
    }
    show_page(state, g_remembered_page);
    return screen;
}

void reset_teacher_home_page() { g_remembered_page = 0; }

} // namespace banco_ui
