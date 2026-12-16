#include "student_registry_screen.h"

#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

lv_obj_t *create_disabled_field(lv_obj_t *parent, const char *placeholder,
                                lv_coord_t width)
{
    lv_obj_t *field = lv_textarea_create(parent);
    lv_obj_set_size(field, width, 40);
    lv_textarea_set_one_line(field, true);
    lv_textarea_set_placeholder_text(field, placeholder);
    lv_obj_add_state(field, LV_STATE_DISABLED);
    lv_obj_set_style_radius(field, 10, LV_PART_MAIN);
    lv_obj_set_style_bg_color(field, lv_color_hex(COLOR_BACKGROUND), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(field, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(field, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_text_color(field, lv_color_hex(COLOR_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_color(field, lv_color_hex(COLOR_MUTED),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_text_color(field, lv_color_hex(COLOR_MUTED),
                                LV_PART_TEXTAREA_PLACEHOLDER | LV_STATE_DISABLED);
    lv_obj_set_style_border_width(field, 1, LV_PART_MAIN);
    return field;
}

} // namespace

lv_obj_t *create_student_registry_screen(lv_obj_t *screen)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Gestión de Cuentas",
        "Consulta y edición listas para conectarse al servicio de alumnos.");

    lv_obj_t *list = create_panel(screen, 420, 300);
    lv_obj_align(list, LV_ALIGN_TOP_LEFT, 24, 122);
    lv_obj_t *list_title = create_label(list, "Alumnos", COLOR_NAVY);
    lv_obj_align(list_title, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *search = lv_textarea_create(list);
    lv_obj_set_size(search, 388, 44);
    lv_obj_align(search, LV_ALIGN_TOP_LEFT, 0, 34);
    lv_textarea_set_one_line(search, true);
    lv_textarea_set_placeholder_text(search, "Buscar por nombre");
    lv_obj_add_state(search, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(search, lv_color_hex(COLOR_BACKGROUND), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(search, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_text_color(search, lv_color_hex(COLOR_MUTED),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_text_color(search, lv_color_hex(COLOR_MUTED),
                                LV_PART_TEXTAREA_PLACEHOLDER | LV_STATE_DISABLED);
    lv_obj_set_style_text_color(search, lv_color_hex(COLOR_MUTED), LV_PART_MAIN);

    lv_obj_t *empty = create_panel(list, 388, 164);
    lv_obj_align(empty, LV_ALIGN_TOP_LEFT, 0, 88);
    lv_obj_set_style_bg_color(empty, lv_color_hex(COLOR_BLUE_PALE), 0);
    lv_obj_set_style_bg_opa(empty, LV_OPA_COVER, 0);
    lv_obj_t *empty_text = create_label(empty,
        "Sin servicio de alumnos conectado. No se muestran registros.", COLOR_MUTED);
    lv_obj_set_width(empty_text, 340);
    lv_obj_set_style_text_align(empty_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(empty_text);

    lv_obj_t *form = create_panel(screen, 316, 300);
    lv_obj_align(form, LV_ALIGN_TOP_RIGHT, -24, 122);
    lv_obj_t *form_title = create_label(form, "Crear o editar", COLOR_NAVY);
    lv_obj_align(form_title, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *name = create_disabled_field(form, "Nombre", 284);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 0, 34);
    lv_obj_t *grade = create_disabled_field(form, "Grado", 134);
    lv_obj_align(grade, LV_ALIGN_TOP_LEFT, 0, 82);
    lv_obj_t *group = create_disabled_field(form, "Grupo", 134);
    lv_obj_align(group, LV_ALIGN_TOP_RIGHT, 0, 82);

    lv_obj_t *avatar = create_button(form, "Elegir avatar");
    lv_obj_set_size(avatar, 284, 42);
    lv_obj_align(avatar, LV_ALIGN_TOP_LEFT, 0, 130);
    lv_obj_add_state(avatar, LV_STATE_DISABLED);

    lv_obj_t *pin_notice = create_label(form,
        "Cambios sensibles requieren confirmación por PIN.", COLOR_RED);
    lv_obj_set_width(pin_notice, 284);
    lv_obj_align(pin_notice, LV_ALIGN_TOP_LEFT, 0, 176);

    lv_obj_t *save = create_button(form, "Guardar", true);
    lv_obj_set_size(save, 136, 44);
    lv_obj_align(save, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_state(save, LV_STATE_DISABLED);
    lv_obj_t *deactivate = create_button(form, "Desactivar");
    lv_obj_set_size(deactivate, 136, 44);
    lv_obj_align(deactivate, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_state(deactivate, LV_STATE_DISABLED);

    return screen;
}

} // namespace banco_ui
