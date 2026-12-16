#include "login_screen.h"

#include <new>

#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

struct UserRowContext {
    const LoginUser *user;
    LoginScreenActions actions;
};

struct SearchContext {
    lv_obj_t *list;
    lv_obj_t *message;
};

void user_selected_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *row = static_cast<UserRowContext *>(lv_event_get_user_data(event));
    if (row != nullptr && row->user != nullptr && row->actions.user_selected != nullptr)
        row->actions.user_selected(row->user->user_id, row->actions.context);
}

void free_row_context_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *row = static_cast<UserRowContext *>(lv_event_get_user_data(event));
    if (row != nullptr) { row->~UserRowContext(); lv_mem_free(row); }
}

void free_search_context_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *context = static_cast<SearchContext *>(lv_event_get_user_data(event));
    if (context != nullptr) { context->~SearchContext(); lv_mem_free(context); }
}

void search_changed_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    auto *context = static_cast<SearchContext *>(lv_event_get_user_data(event));
    lv_obj_t *textarea = lv_event_get_target(event);
    if (context == nullptr || context->list == nullptr || textarea == nullptr) return;

    const char *query = lv_textarea_get_text(textarea);
    uint32_t index = 0;
    lv_obj_t *row = nullptr;
    bool any_match = false;
    while ((row = lv_obj_get_child(context->list, index++)) != nullptr) {
        lv_obj_t *name_label = lv_obj_get_child(row, 0);
        const char *name = name_label != nullptr ? lv_label_get_text(name_label) : "";
        bool match = query == nullptr || query[0] == '\0';
        if (!match && name != nullptr) {
            const char *a = name;
            const char *b = query;
            while (*a && *b) {
                const char ca = *a >= 'A' && *a <= 'Z' ? static_cast<char>(*a + ('a' - 'A')) : *a;
                const char cb = *b >= 'A' && *b <= 'Z' ? static_cast<char>(*b + ('a' - 'A')) : *b;
                if (ca != cb) break;
                ++a;
                ++b;
            }
            match = *b == '\0';
        }
        if (match) { lv_obj_clear_flag(row, LV_OBJ_FLAG_HIDDEN); any_match = true; }
        else lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }
    if (context->message != nullptr)
        lv_label_set_text(context->message, any_match ? "" : "Usuario no encontrado");
}

void search_focus_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_FOCUSED) return;
    lv_obj_t *keyboard = static_cast<lv_obj_t *>(lv_event_get_user_data(event));
    if (keyboard != nullptr) lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
}

void search_keyboard_event(lv_event_t *event)
{
    if (event == nullptr) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_READY && code != LV_EVENT_CANCEL) return;
    lv_obj_add_flag(lv_event_get_target(event), LV_OBJ_FLAG_HIDDEN);
}

void style_user_row(lv_obj_t *row)
{
    lv_obj_remove_style_all(row);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(row, lv_color_hex(COLOR_SURFACE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(row, lv_color_hex(COLOR_BLUE_PALE), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(row, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(row, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 8, LV_PART_MAIN);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
}

} // namespace

lv_obj_t *create_login_screen(lv_obj_t *screen, const LoginUser *users,
                              size_t user_count, LoginScreenActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Acceso por usuario",
                        "Busca el nombre y selecciona la cuenta para continuar.");

    lv_obj_t *search = lv_textarea_create(screen);
    lv_obj_set_size(search, 348, 52);
    lv_obj_align(search, LV_ALIGN_TOP_LEFT, 32, 122);
    lv_obj_set_style_radius(search, 14, LV_PART_MAIN);
    lv_obj_set_style_border_color(search, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_color(search, lv_color_hex(COLOR_SURFACE), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(search, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_text_color(search, lv_color_hex(COLOR_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_color(search, lv_color_hex(COLOR_MUTED),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_text_color(search, lv_color_hex(COLOR_TEXT),
                                LV_PART_CURSOR);
    lv_textarea_set_one_line(search, true);
    lv_textarea_set_placeholder_text(search, "Buscar por nombre");

    lv_obj_t *list_panel = create_panel(screen, 348, 238);
    lv_obj_align(list_panel, LV_ALIGN_TOP_LEFT, 32, 188);
    lv_obj_set_style_pad_all(list_panel, 10, 0);
    lv_obj_set_flex_flow(list_panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list_panel, 8, 0);
    lv_obj_add_flag(list_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(list_panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list_panel, LV_SCROLLBAR_MODE_AUTO);

    lv_obj_t *message = create_label(screen, "", COLOR_RED);
    lv_obj_set_width(message, 348);
    lv_obj_align(message, LV_ALIGN_TOP_LEFT, 32, 428);

    lv_obj_t *keyboard = lv_keyboard_create(screen);
    lv_obj_set_size(keyboard, 364, 304);
    lv_obj_align(keyboard, LV_ALIGN_TOP_RIGHT, -32, 122);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(COLOR_SURFACE), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(keyboard, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(keyboard, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_width(keyboard, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(COLOR_BUTTON_SECONDARY), LV_PART_ITEMS);
    lv_obj_set_style_text_color(keyboard, lv_color_hex(COLOR_TEXT), LV_PART_ITEMS);
    lv_obj_set_style_border_color(keyboard, lv_color_hex(COLOR_BORDER), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(COLOR_BUTTON_PRESSED),
                              LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_keyboard_set_textarea(keyboard, search);
    lv_obj_add_event_cb(keyboard, search_keyboard_event, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(keyboard, search_keyboard_event, LV_EVENT_CANCEL, nullptr);

    auto *search_context = static_cast<SearchContext *>(lv_mem_alloc(sizeof(SearchContext)));
    if (search_context != nullptr) {
        new (search_context) SearchContext{list_panel, message};
        lv_obj_add_event_cb(search, search_changed_event, LV_EVENT_VALUE_CHANGED, search_context);
        lv_obj_add_event_cb(search, free_search_context_event, LV_EVENT_DELETE, search_context);
    }
    lv_obj_add_event_cb(search, search_focus_event, LV_EVENT_FOCUSED, keyboard);

    if (users == nullptr || user_count == 0) {
        lv_obj_t *empty = create_label(list_panel,
            "No hay usuarios disponibles para mostrar.", COLOR_MUTED);
        lv_obj_set_width(empty, 300);
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
        return screen;
    }

    for (size_t i = 0; i < user_count; ++i) {
        lv_obj_t *row = lv_btn_create(list_panel);
        lv_obj_set_size(row, 328, 86);
        style_user_row(row);
        lv_obj_t *name = create_label(row, users[i].display_name, COLOR_NAVY);
        set_single_line_label(name, 292);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 10, 9);
        lv_obj_t *role = create_label(row, users[i].role_label, COLOR_MUTED);
        set_single_line_label(role, 292);
        lv_obj_align(role, LV_ALIGN_BOTTOM_LEFT, 10, -8);
        auto *context = static_cast<UserRowContext *>(lv_mem_alloc(sizeof(UserRowContext)));
        if (context == nullptr) continue;
        new (context) UserRowContext{&users[i], actions};
        lv_obj_add_event_cb(row, user_selected_event, LV_EVENT_CLICKED, context);
        lv_obj_add_event_cb(row, free_row_context_event, LV_EVENT_DELETE, context);
    }
    return screen;
}

void set_login_screen_message(lv_obj_t *screen, const char *message)
{
    if (screen == nullptr) return;
    lv_obj_t *label = lv_obj_get_child(screen, 4);
    if (label != nullptr) lv_label_set_text(label, message != nullptr ? message : "");
}

} // namespace banco_ui
