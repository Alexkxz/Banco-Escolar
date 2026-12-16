#include "storage_settings_screen.h"

#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

void add_storage_line(lv_obj_t *parent, const char *text, lv_coord_t y)
{
    lv_obj_t *line = create_label(parent, text, COLOR_MUTED);
    set_single_line_label(line, 330);
    lv_obj_align(line, LV_ALIGN_TOP_LEFT, 0, y);
}

} // namespace

lv_obj_t *create_storage_settings_screen(lv_obj_t *screen)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Gestión de Almacenamiento",
        "Estados no consultados · ningún gestor se conecta desde esta vista.");

    lv_obj_t *sd = create_panel(screen, 366, 300);
    lv_obj_align(sd, LV_ALIGN_TOP_LEFT, 24, 122);
    lv_obj_t *sd_title = create_label(sd, "microSD", COLOR_NAVY);
    set_single_line_label(sd_title, 330);
    lv_obj_align(sd_title, LV_ALIGN_TOP_LEFT, 0, 0);
    add_storage_line(sd, "Estado: no consultado", 48);
    add_storage_line(sd, "Capacidad total: no disponible", 84);
    add_storage_line(sd, "Espacio libre: no disponible", 120);
    add_storage_line(sd, "Lectura y escritura: no ejecutadas", 156);
    lv_obj_t *maintenance = create_button(sd, "Mantenimiento futuro");
    lv_obj_set_size(maintenance, 334, 46);
    lv_obj_align(maintenance, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_state(maintenance, LV_STATE_DISABLED);

    lv_obj_t *internal = create_panel(screen, 366, 300);
    lv_obj_align(internal, LV_ALIGN_TOP_RIGHT, -24, 122);
    lv_obj_t *internal_title = create_label(internal, "Almacenamiento interno", COLOR_NAVY);
    set_single_line_label(internal_title, 330);
    lv_obj_align(internal_title, LV_ALIGN_TOP_LEFT, 0, 0);
    add_storage_line(internal, "Estado: no consultado", 48);
    add_storage_line(internal, "Capacidad total: no disponible", 84);
    add_storage_line(internal, "Espacio libre: no disponible", 120);
    add_storage_line(internal, "Errores: no consultados", 156);
    add_storage_line(internal, "Acciones: no disponibles", 192);
    return screen;
}

} // namespace banco_ui
