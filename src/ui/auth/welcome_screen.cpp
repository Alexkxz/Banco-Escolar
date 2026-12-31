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

struct ChoiceLook {
    lv_coord_t x, y, w, h;
    bool horizontal;      // icon on the left, text on the right
    uint32_t fill;        // 0 = panel colour
    uint32_t border;
    uint32_t title_color;
    uint32_t detail_color;
    uint32_t accent;      // coloured strip at the top (vertical cards), 0 = none
    bool white_disc;      // icon on a white disc
};

void add_choice(lv_obj_t *screen, const ChoiceLook &look, const lv_img_dsc_t *icon, const char *title,
                const char *description, WelcomeAction action, WelcomeScreenActions actions)
{
    lv_obj_t *choice = create_panel(screen, look.w, look.h);
    lv_obj_set_pos(choice, look.x, look.y);
    lv_obj_set_style_pad_all(choice, 0, 0);
    lv_obj_set_style_radius(choice, 24, 0);
    lv_obj_set_style_clip_corner(choice, true, 0);
    lv_obj_set_style_border_color(choice, lv_color_hex(look.border), 0);
    lv_obj_set_style_border_width(choice, 2, 0);
    if (look.fill != 0) lv_obj_set_style_bg_color(choice, lv_color_hex(look.fill), 0);
    lv_obj_set_style_bg_color(choice, lv_color_hex(look.fill != 0 ? look.fill : COLOR_BLUE_PALE),
                              LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_translate_y(choice, 2, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_flag(choice, LV_OBJ_FLAG_CLICKABLE);

    if (look.accent != 0 && !look.horizontal) {
        lv_obj_t *bar = lv_obj_create(choice);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, look.w, 10);
        lv_obj_set_pos(bar, 0, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(look.accent), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    }
    lv_obj_t *anchor = choice;
    if (look.white_disc) {
        lv_obj_t *disc = lv_obj_create(choice);
        lv_obj_remove_style_all(disc);
        lv_obj_set_size(disc, 112, 112);
        lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(disc, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
        if (look.horizontal) lv_obj_align(disc, LV_ALIGN_LEFT_MID, 16, 0);
        else lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 22);
        anchor = disc;
    }
    lv_obj_t *art_icon = add_art_image(anchor, icon);
    if (!look.white_disc) {
        if (look.horizontal) lv_obj_align(art_icon, LV_ALIGN_LEFT_MID, 24, 0);
        else lv_obj_align(art_icon, LV_ALIGN_TOP_MID, 0, 22);
    }

    lv_obj_t *heading = create_label(choice, title, look.title_color);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    lv_obj_t *detail = create_label(choice, description, look.detail_color);
    if (look.horizontal) {
        const lv_coord_t text_w = static_cast<lv_coord_t>(look.w - 148);
        set_single_line_label(heading, text_w);
        lv_obj_set_pos(heading, 136, static_cast<lv_coord_t>(look.h / 2 - 46));
        lv_obj_set_width(detail, text_w);
        lv_obj_set_pos(detail, 136, static_cast<lv_coord_t>(look.h / 2 - 8));
    } else {
        const lv_coord_t top = look.white_disc ? 144 : 126;
        set_single_line_label(heading, static_cast<lv_coord_t>(look.w - 16));
        lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, top);
        lv_obj_set_width(detail, static_cast<lv_coord_t>(look.w - 32));
        lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(detail, LV_ALIGN_TOP_MID, 0, static_cast<lv_coord_t>(top + 42));
    }
    make_children_passive(choice);

    void *memory = lv_mem_alloc(sizeof(ChoiceContext));
    if (memory == nullptr) return;
    auto *context = new (memory) ChoiceContext{action, actions};
    lv_obj_add_event_cb(choice, choice_event, LV_EVENT_CLICKED, context);
    lv_obj_add_event_cb(choice, free_choice_context, LV_EVENT_DELETE, context);
}

struct Chip { lv_obj_t *icon; lv_obj_t *label; };
struct LiveStatus { lv_obj_t *screen; Chip nfc; Chip wifi; Chip sd; };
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

Chip add_status_chip(lv_obj_t *screen, lv_coord_t x, lv_coord_t y, lv_coord_t width, const char *text,
                     const lv_img_dsc_t *icon_image, bool bare)
{
    lv_obj_t *chip = bare ? lv_obj_create(screen) : create_panel(screen, width, 36);
    if (bare) {
        lv_obj_remove_style_all(chip);
        lv_obj_set_size(chip, width, 36);
    }
    lv_obj_set_pos(chip, x, y);
    lv_obj_clear_flag(chip, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_style_pad_all(chip, 0, 0);
    if (!bare) lv_obj_set_style_radius(chip, 18, 0);
    lv_obj_t *icon = lv_img_create(chip);
    lv_img_set_src(icon, icon_image);
    lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_t *label = create_label(chip, text, COLOR_TEXT);
    set_single_line_label(label, width - 56);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 46, 0);
    return {icon, label};
}

} // namespace

lv_obj_t *create_welcome_screen(lv_obj_t *screen, WelcomeScreenActions actions, bool live)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    lv_coord_t chips_y = 392;
    const bool bare = false;

    // Solo el logo de eduKdata, centrado (la franja superior de esta pantalla no lleva marca).
    lv_obj_t *logo = lv_img_create(screen);
    lv_img_set_src(logo, light_theme() ? &art::logo_edukdata_fondo_claro : &art::logo_edukdata_fondo_oscuro);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 52);
    // Tres opciones con los colores del logo de eduKdata.
    constexpr uint32_t CYAN = 0x00A7E1, ORANGE = 0xFF7A00;
    add_choice(screen, {24, 124, 240, 236, false, 0, CYAN, COLOR_NAVY, COLOR_MUTED, CYAN, false},
               &art::icono_tarjeta_nfc, "Con tarjeta", "Entra a tu cuenta", WelcomeAction::OPEN_CARD_LOGIN, actions);
    add_choice(screen, {280, 124, 240, 236, false, 0, CYAN, COLOR_NAVY, COLOR_MUTED, CYAN, false},
               &art::icono_usuario_clave, "Con mi clave", "Si no traes tu tarjeta",
               WelcomeAction::OPEN_USER_LOGIN, actions);
    add_choice(screen, {536, 124, 240, 236, false, 0, ORANGE, COLOR_NAVY, COLOR_MUTED, ORANGE, false},
               &art::icono_transferir, "Transferir", "Env\xC3\xAD" "a a un compa\xC3\xB1" "ero",
               WelcomeAction::OPEN_TRANSFER, actions);
    chips_y = 384;

    const lv_coord_t chip_w = 240;
    const lv_coord_t step = bare ? 250 : 256;
    const lv_coord_t first = bare ? 36 : 24;
    const Chip nfc = add_status_chip(screen, first, chips_y, chip_w, "NFC pendiente", &art::estado_nfc_sin_conexion, bare);
    const Chip wifi = add_status_chip(screen, static_cast<lv_coord_t>(first + step), chips_y, chip_w,
                                      "Wi-Fi sin conexi\xC3\xB3n", &art::estado_wifi_sin_conexion, bare);
    const Chip sd = add_status_chip(screen, static_cast<lv_coord_t>(first + 2 * step), chips_y, chip_w,
                                    "microSD sin revisar", &art::estado_microsd_sin_conexion, bare);
    if (live) {
        s_live = {screen, nfc, wifi, sd};
        lv_obj_add_event_cb(screen, forget_live_status, LV_EVENT_DELETE, nullptr);
    }
    return screen;
}

void update_welcome_status(const WelcomeStatus &status)
{
    if (s_live.screen == nullptr) return;
    set_text_if_changed(s_live.nfc.label, status.nfc);
    set_text_if_changed(s_live.wifi.label, status.wifi);
    set_text_if_changed(s_live.sd.label, status.sd);
    const lv_img_dsc_t *nfc_icon = status.nfc_ok ? &art::estado_nfc_activo : &art::estado_nfc_sin_conexion;
    const lv_img_dsc_t *wifi_icon = status.wifi_ok ? &art::estado_wifi_activo : &art::estado_wifi_sin_conexion;
    const lv_img_dsc_t *sd_icon = status.sd_ok ? &art::estado_microsd_activa : &art::estado_microsd_sin_conexion;
    if (lv_img_get_src(s_live.nfc.icon) != nfc_icon) lv_img_set_src(s_live.nfc.icon, nfc_icon);
    if (lv_img_get_src(s_live.wifi.icon) != wifi_icon) lv_img_set_src(s_live.wifi.icon, wifi_icon);
    if (lv_img_get_src(s_live.sd.icon) != sd_icon) lv_img_set_src(s_live.sd.icon, sd_icon);
}

} // namespace banco_ui
