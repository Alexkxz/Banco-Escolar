#include "welcome_screen.h"
#include "../art/art_images.h"

#include <new>
#include <string.h>

#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

constexpr lv_coord_t CARD_WIDTH = 368;
constexpr lv_coord_t CARD_HEIGHT = 230;

struct ChoiceContext {
    WelcomeAction action;
    WelcomeScreenActions actions;
};

void choice_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *context = static_cast<ChoiceContext *>(lv_event_get_user_data(event));
    if (context != nullptr && context->actions.action != nullptr)
        context->actions.action(context->action, context->actions.context);
}

void free_choice_context(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *context = static_cast<ChoiceContext *>(lv_event_get_user_data(event));
    if (context != nullptr) { context->~ChoiceContext(); lv_mem_free(context); }
}

// Children must not swallow the tap meant for the whole card.
void make_children_passive(lv_obj_t *parent)
{
    const uint32_t count = lv_obj_get_child_cnt(parent);
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *child = lv_obj_get_child(parent, i);
        lv_obj_clear_flag(child, LV_OBJ_FLAG_CLICKABLE);
        make_children_passive(child);
    }
}

void add_choice(lv_obj_t *screen, lv_coord_t x, bool card_icon, const char *title,
                const char *description, WelcomeAction action, WelcomeScreenActions actions)
{
    lv_obj_t *choice = create_panel(screen, CARD_WIDTH, CARD_HEIGHT);
    lv_obj_set_pos(choice, x, 124);
    lv_obj_set_style_pad_all(choice, 0, 0);
    lv_obj_set_style_radius(choice, 24, 0);
    lv_obj_set_style_border_color(choice, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(choice, 2, 0);
    lv_obj_set_style_bg_color(choice, lv_color_hex(COLOR_BLUE_PALE),
                              LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_flag(choice, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *art_icon = add_art_image(choice, card_icon ? &art::icono_tarjeta_nfc : &art::icono_usuario_clave);
    lv_obj_align(art_icon, LV_ALIGN_TOP_MID, 0, 10);

    lv_obj_t *heading = create_label(choice, title, COLOR_NAVY);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 340);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 112);
    lv_obj_t *detail = create_label(choice, description, COLOR_MUTED);
    lv_obj_set_width(detail, 320);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(detail, LV_ALIGN_TOP_MID, 0, 156);
    make_children_passive(choice);

    void *memory = lv_mem_alloc(sizeof(ChoiceContext));
    if (memory == nullptr) return;
    auto *context = new (memory) ChoiceContext{action, actions};
    lv_obj_add_event_cb(choice, choice_event, LV_EVENT_CLICKED, context);
    lv_obj_add_event_cb(choice, free_choice_context, LV_EVENT_DELETE, context);
}

struct Chip { lv_obj_t *dot; lv_obj_t *label; };
struct LiveStatus { lv_obj_t *screen; Chip system; Chip nfc; Chip wifi; lv_obj_t *clock; };
LiveStatus s_live = {};

void forget_live_status(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_DELETE && s_live.screen == lv_event_get_target(event))
        s_live = {};
}

void set_text_if_changed(lv_obj_t *label, const char *text)
{
    if (label != nullptr && text != nullptr && strcmp(lv_label_get_text(label), text) != 0)
        lv_label_set_text(label, text);
}

Chip add_status_chip(lv_obj_t *screen, lv_coord_t x, lv_coord_t width, const char *text,
                     uint32_t dot_color)
{
    lv_obj_t *chip = create_panel(screen, width, 36);
    lv_obj_set_pos(chip, x, 392);
    lv_obj_set_style_pad_all(chip, 0, 0);
    lv_obj_set_style_radius(chip, 18, 0);
    lv_obj_t *dot = lv_obj_create(chip);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, 10, 10);
    lv_obj_align(dot, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(dot_color), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_t *label = create_label(chip, text, COLOR_TEXT);
    set_single_line_label(label, width - 40);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 32, 0);
    return {dot, label};
}

} // namespace

lv_obj_t *create_welcome_screen(lv_obj_t *screen, WelcomeScreenActions actions, bool live)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "\xC2\xA1" "Bienvenido!",
                        "Escuela Ignacio Allende \xC2\xB7 \xC2\xBF" "C\xC3\xB3mo quieres entrar?");

    add_choice(screen, 24, true, "Con tarjeta",
               "Acerca tu tarjeta al lector. Tienes 5 segundos.",
               WelcomeAction::OPEN_CARD_LOGIN, actions);
    add_choice(screen, 408, false, "Con usuario y clave",
               "Elige tu nombre y escribe tu clave de 8 n\xC3\xBAmeros.",
               WelcomeAction::OPEN_USER_LOGIN, actions);

    const Chip system = add_status_chip(screen, 24, 170, "Sistema listo", COLOR_GREEN);
    const Chip nfc = add_status_chip(screen, 206, 180, "NFC pendiente", COLOR_GOLD);
    const Chip wifi = add_status_chip(screen, 398, 214, "Wi-Fi sin conexi\xC3\xB3n", COLOR_BLUE);
    lv_obj_t *caption = create_label(screen, live ? "" : "Estado de ejemplo", COLOR_MUTED);
    set_single_line_label(caption, 150);
    lv_obj_set_pos(caption, 628, 400);
    if (live) {
        lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_RIGHT, 0);
        s_live = {screen, system, nfc, wifi, caption};
        lv_obj_add_event_cb(screen, forget_live_status, LV_EVENT_DELETE, nullptr);
    }
    return screen;
}

void update_welcome_status(const WelcomeStatus &status)
{
    if (s_live.screen == nullptr) return;
    set_text_if_changed(s_live.system.label, status.system);
    set_text_if_changed(s_live.nfc.label, status.nfc);
    set_text_if_changed(s_live.wifi.label, status.wifi);
    set_text_if_changed(s_live.clock, status.clock);
    lv_obj_set_style_bg_color(s_live.nfc.dot,
        lv_color_hex(status.nfc_ok ? COLOR_GREEN : COLOR_GOLD), 0);
    lv_obj_set_style_bg_color(s_live.wifi.dot,
        lv_color_hex(status.wifi_ok ? COLOR_GREEN : COLOR_BLUE), 0);
}

} // namespace banco_ui
