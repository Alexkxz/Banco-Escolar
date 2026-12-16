#include "finance_preview_screen.h"

#include "../shared/ui_theme.h"

namespace banco_ui {

lv_obj_t *create_finance_preview_screen(lv_obj_t *screen)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Finanzas",
        "Datos de cuenta y movimientos · servicio financiero desconectado.");

    lv_obj_t *student = create_panel(screen, 752, 66);
    lv_obj_align(student, LV_ALIGN_TOP_MID, 0, 122);
    lv_obj_t *student_label = create_label(student,
        "Alumno seleccionado · datos no disponibles", COLOR_NAVY);
    set_single_line_label(student_label, 490);
    lv_obj_align(student_label, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *select = create_button(student, "Seleccionar alumno");
    lv_obj_set_size(select, 190, 44);
    lv_obj_align(select, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_state(select, LV_STATE_DISABLED);

    lv_obj_t *movements = create_panel(screen, 480, 230);
    lv_obj_align(movements, LV_ALIGN_TOP_LEFT, 24, 202);
    lv_obj_t *heading = create_label(movements, "Movimientos", COLOR_NAVY);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 0, 0);

    const char *columns[] = {"Fecha", "Tipo", "Descripción", "Importe", "Saldo"};
    const lv_coord_t column_x[] = {0, 74, 132, 254, 344};
    const lv_coord_t column_w[] = {68, 54, 116, 84, 82};
    for (uint8_t i = 0; i < 5; ++i) {
        lv_obj_t *column = create_label(movements, columns[i], COLOR_BLUE);
        lv_obj_set_width(column, column_w[i]);
        lv_obj_align(column, LV_ALIGN_TOP_LEFT, column_x[i], 44);
    }
    lv_obj_t *line = lv_obj_create(movements);
    lv_obj_remove_style_all(line);
    lv_obj_set_size(line, 444, 1);
    lv_obj_align(line, LV_ALIGN_TOP_LEFT, 0, 72);
    lv_obj_set_style_bg_color(line, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_t *empty = create_label(movements,
        "Sin movimientos disponibles para mostrar.", COLOR_MUTED);
    lv_obj_set_width(empty, 430);
    lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(empty, LV_ALIGN_CENTER, 0, 10);

    lv_obj_t *balance = create_panel(screen, 256, 230);
    lv_obj_align(balance, LV_ALIGN_TOP_RIGHT, -24, 202);
    heading = create_label(balance, "Saldo", COLOR_NAVY);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *unknown = create_label(balance, "No consultado", COLOR_MUTED);
    lv_obj_set_style_text_font(unknown, ui_title_font(), 0);
    lv_obj_set_style_text_color(unknown, lv_color_hex(COLOR_GOLD), 0);
    set_single_line_label(unknown, 222);
    lv_obj_align(unknown, LV_ALIGN_TOP_LEFT, 0, 36);
    lv_obj_t *confirmation = create_label(balance,
        "Confirmación por PIN requerida", COLOR_RED);
    lv_obj_set_style_text_color(confirmation, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_width(confirmation, 222);
    lv_obj_align(confirmation, LV_ALIGN_TOP_LEFT, 0, 66);

    lv_obj_t *add = create_button(balance, "Agregar Áureos", true);
    lv_obj_set_size(add, 222, 42);
    lv_obj_align(add, LV_ALIGN_BOTTOM_LEFT, 0, -48);
    lv_obj_add_state(add, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(add, lv_color_hex(COLOR_GREEN), LV_PART_MAIN | LV_STATE_DISABLED);
    lv_obj_t *remove = create_button(balance, "Retirar Áureos", false);
    lv_obj_set_size(remove, 222, 42);
    lv_obj_align(remove, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_state(remove, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(remove, lv_color_hex(COLOR_RED_PALE), LV_PART_MAIN | LV_STATE_DISABLED);
    return screen;
}

} // namespace banco_ui
