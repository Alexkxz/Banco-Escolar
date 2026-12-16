#include "ota_settings_screen.h"

#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

void create_info_card(lv_obj_t *screen, lv_coord_t x, const char *title,
                     const char *value, uint32_t accent)
{
    lv_obj_t *card = create_panel(screen, 234, 108);
    lv_obj_set_pos(card, x, 122);
    lv_obj_t *heading = create_label(card, title, COLOR_MUTED);
    set_single_line_label(heading, 202);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *detail = create_label(card, value, accent);
    set_single_line_label(detail, 202);
    lv_obj_align(detail, LV_ALIGN_TOP_LEFT, 0, 36);
}

} // namespace

lv_obj_t *create_ota_settings_screen(lv_obj_t *screen)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Actualizaciones OTA",
        "Vista de estado · motor OTA y servicios desconectados.");

    create_info_card(screen, 24, "Versión actual", "No consultada", COLOR_NAVY);
    create_info_card(screen, 283, "Disponibilidad", "No consultada", COLOR_MUTED);
    create_info_card(screen, 542, "Estado", "Sin proceso activo", COLOR_BLUE);

    lv_obj_t *progress = create_panel(screen, 752, 190);
    lv_obj_align(progress, LV_ALIGN_TOP_MID, 0, 246);
    lv_obj_t *progress_title = create_label(progress, "Progreso y resultado", COLOR_NAVY);
    lv_obj_align(progress_title, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *status = create_label(progress,
        "Progreso y errores no disponibles mientras el servicio esté desconectado.",
        COLOR_MUTED);
    lv_obj_set_width(status, 690);
    lv_obj_align(status, LV_ALIGN_TOP_LEFT, 0, 34);

    lv_obj_t *bar = lv_bar_create(progress);
    lv_obj_set_size(bar, 680, 24);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 84);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_BLUE_PALE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_BLUE), LV_PART_INDICATOR);
    lv_obj_add_state(bar, LV_STATE_DISABLED);

    lv_obj_t *check = create_button(progress, "Buscar actualización");
    lv_obj_set_size(check, 220, 46);
    lv_obj_align(check, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_state(check, LV_STATE_DISABLED);
    lv_obj_t *restart = create_button(progress, "Reiniciar");
    lv_obj_set_size(restart, 164, 46);
    lv_obj_align(restart, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_state(restart, LV_STATE_DISABLED);
    return screen;
}

} // namespace banco_ui
