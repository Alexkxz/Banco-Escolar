#include "student_settings_screen.h"

#include <new>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

struct SettingsState {
    StudentSettingsActions actions{nullptr, nullptr};
};

struct CardContext {
    SettingsState *state;
    StudentSettingsAction action;
};

void fill_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
}

void send(SettingsState *state, StudentSettingsAction action)
{
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(action, state->actions.context);
}

void card_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *context = static_cast<CardContext *>(lv_event_get_user_data(event));
    if (context != nullptr) send(context->state, context->action);
}

void free_card_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *context = static_cast<CardContext *>(lv_event_get_user_data(event));
    if (context != nullptr) { context->~CardContext(); lv_mem_free(context); }
}

void attach_action(lv_obj_t *object, SettingsState *state, StudentSettingsAction action)
{
    void *memory = lv_mem_alloc(sizeof(CardContext));
    if (memory == nullptr) return;
    auto *context = new (memory) CardContext{state, action};
    lv_obj_add_event_cb(object, card_event, LV_EVENT_CLICKED, context);
    lv_obj_add_event_cb(object, free_card_event, LV_EVENT_DELETE, context);
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    send(static_cast<SettingsState *>(lv_event_get_user_data(event)), StudentSettingsAction::BACK);
}

void idle_timeout(void *context)
{
    send(static_cast<SettingsState *>(context), StudentSettingsAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<SettingsState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~SettingsState(); lv_mem_free(state); }
}

void add_card(lv_obj_t *screen, SettingsState *state, const lv_img_dsc_t *icon, const char *title,
              const char *detail, StudentSettingsAction action, ThemeColor pale, ThemeColor vivid,
              lv_coord_t x)
{
    lv_obj_t *card = create_button(screen, "");
    lv_obj_set_size(card, 368, 220);
    lv_obj_set_pos(card, x, 132);
    lv_obj_set_style_radius(card, 20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 0, LV_PART_MAIN);
    fill_button(card);

    lv_obj_t *badge = lv_obj_create(card);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 88, 88);
    lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_set_style_bg_color(badge, lv_color_hex(pale), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 24, 0);
    lv_obj_set_style_border_width(badge, 2, 0);
    lv_obj_set_style_border_color(badge, lv_color_hex(vivid), 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    add_art_image(badge, icon);

    lv_obj_t *heading = create_label(card, title, COLOR_NAVY);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 336);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 124);
    lv_obj_t *info = create_label(card, detail, COLOR_MUTED);
    set_single_line_label(info, 336);
    lv_obj_set_style_text_align(info, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(info, LV_ALIGN_TOP_MID, 0, 164);
    attach_action(card, state, action);
}

} // namespace

lv_obj_t *create_student_settings_screen(lv_obj_t *screen, StudentSettingsActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Configuración", "Elige qué quieres cambiar");

    void *memory = lv_mem_alloc(sizeof(SettingsState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) SettingsState();
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    add_card(screen, state, &art::icono_candado, "Cambiar contraseña", "Tu clave de 8 números",
             StudentSettingsAction::PASSWORD, COLOR_GOLD_PALE, COLOR_GOLD, 24);
    add_card(screen, state, &art::icono_tema, "Apariencia", "Tema y gráficas",
             StudentSettingsAction::APPEARANCE, COLOR_BLUE_PALE, COLOR_BLUE, 408);

    lv_obj_t *back = create_button(screen, "Regresar");
    lv_obj_set_size(back, 160, 44);
    lv_obj_set_pos(back, 24, 400);
    lv_obj_set_style_pad_all(back, 0, LV_PART_MAIN);
    fill_button(back);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, state);

    start_student_idle_guard(screen, 196, 406, 330, idle_timeout, state);
    return screen;
}

} // namespace banco_ui
