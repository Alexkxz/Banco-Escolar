#include "configuration_preview_screen.h"

#include "../shared/ui_theme.h"

namespace banco_ui {

lv_obj_t *create_configuration_preview_screen(lv_obj_t *screen)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Configuración",
        "Opciones administrativas · cambios desactivados en la vista previa.");

    lv_obj_t *panel = create_panel(screen, 752, 300);
    lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 122);
    lv_obj_t *title = create_label(panel, "Preferencias y permisos", COLOR_NAVY);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    const char *left_rows[] = {
        "Autenticación: servicio no conectado",
        "Red: no consultada desde esta pantalla",
        "Pantalla: configuración sin cambios"
    };
    const char *right_rows[] = {
        "Sesión: no iniciada en esta vista",
        "Permisos: no consultados",
        "Mantenimiento: no disponible"
    };
    for (uint8_t i = 0; i < 3; ++i) {
        lv_obj_t *left = create_label(panel, left_rows[i], COLOR_MUTED);
        set_single_line_label(left, 342);
        lv_obj_align(left, LV_ALIGN_TOP_LEFT, 0, 38 + i * 34);
        lv_obj_t *right = create_label(panel, right_rows[i], COLOR_MUTED);
        set_single_line_label(right, 342);
        lv_obj_align(right, LV_ALIGN_TOP_RIGHT, 0, 38 + i * 34);
    }

    create_confirmation_notice(panel, 0, 146, 720, 76);
    lv_obj_t *apply = create_button(panel, "Aplicar cambios");
    lv_obj_set_size(apply, 220, 44);
    lv_obj_align(apply, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_state(apply, LV_STATE_DISABLED);
    return screen;
}

} // namespace banco_ui
