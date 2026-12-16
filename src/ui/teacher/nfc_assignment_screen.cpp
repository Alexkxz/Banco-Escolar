#include "nfc_assignment_screen.h"

#include "../shared/ui_theme.h"

namespace banco_ui {

lv_obj_t *create_nfc_assignment_screen(lv_obj_t *screen)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Tarjetas NFC",
        "Asociación entre identificador de tarjeta y cuenta · lector desconectado.");

    lv_obj_t *account = create_panel(screen, 330, 300);
    lv_obj_align(account, LV_ALIGN_TOP_LEFT, 24, 122);
    lv_obj_t *account_title = create_label(account, "Cuenta seleccionada", COLOR_NAVY);
    lv_obj_align(account_title, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *role = create_label(account, "Tipo: no consultado", COLOR_MUTED);
    lv_obj_align(role, LV_ALIGN_TOP_LEFT, 0, 38);
    lv_obj_t *name = create_label(account, "Nombre: no disponible", COLOR_MUTED);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 0, 72);
    lv_obj_t *card_state = create_label(account,
        "Tarjeta asociada: no consultado", COLOR_MUTED);
    lv_obj_set_width(card_state, 286);
    lv_obj_align(card_state, LV_ALIGN_TOP_LEFT, 0, 106);
    lv_obj_t *select = create_button(account, "Seleccionar cuenta");
    lv_obj_set_size(select, 284, 48);
    lv_obj_align(select, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_state(select, LV_STATE_DISABLED);

    lv_obj_t *flow = create_panel(screen, 402, 300);
    lv_obj_align(flow, LV_ALIGN_TOP_RIGHT, -24, 122);
    lv_obj_t *flow_title = create_label(flow, "Estados del proceso", COLOR_NAVY);
    lv_obj_align(flow_title, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *badge = create_panel(flow, 86, 38);
    lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, 0, -4);
    lv_obj_set_style_bg_color(badge, lv_color_hex(COLOR_BLUE_PALE), 0);
    lv_obj_t *badge_text = create_label(badge, "NFC", COLOR_GOLD);
    lv_obj_center(badge_text);

    const char *states[] = {
        "Esperando tarjeta · lector no disponible",
        "Tarjeta detectada · DEMO VISUAL",
        "Tarjeta no registrada · consulta pendiente",
        "Error de lectura · estado no consultado"
    };
    const uint32_t state_colors[] = {COLOR_MUTED, COLOR_BLUE, COLOR_RED, COLOR_RED};
    for (uint8_t i = 0; i < 4; ++i) {
        lv_obj_t *state = create_label(flow, states[i], state_colors[i]);
        set_single_line_label(state, 354);
        lv_obj_align(state, LV_ALIGN_TOP_LEFT, 0, 38 + i * 30);
    }

    lv_obj_t *assign = create_button(flow, "Asignar tarjeta", true);
    lv_obj_set_size(assign, 170, 44);
    lv_obj_align(assign, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_state(assign, LV_STATE_DISABLED);
    lv_obj_t *unlink = create_button(flow, "Desvincular", false);
    lv_obj_set_size(unlink, 170, 44);
    lv_obj_align(unlink, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_state(unlink, LV_STATE_DISABLED);
    lv_obj_t *confirmation = create_label(flow,
        "Asignar o desvincular requiere confirmación por PIN.", COLOR_RED);
    lv_obj_set_width(confirmation, 360);
    lv_obj_set_style_text_color(confirmation, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_align(confirmation, LV_ALIGN_BOTTOM_LEFT, 0, -48);
    return screen;
}

} // namespace banco_ui
