#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Actividades" del maestro. SOLO DISENO: todos los datos son de EJEMPLO que pasa el
// coordinador (nombres genericos, sin datos reales). Los punteros de Info deben sobrevivir a la
// pantalla.

enum class TeacherActivityListAction : uint8_t {
    BACK,          // Regresar
    NEW_ACTIVITY,  // boton "Nueva actividad"
    OPEN_ACTIVITY, // tarjeta tocada; `index` es la posicion en Info.items
    TIMEOUT        // inactividad (15 s)
};

struct TeacherActivityListActions {
    void (*action)(TeacherActivityListAction action, uint16_t index, void *context);
    void *context;
};

enum class TeacherActivityStatus : uint8_t { ACTIVE, FINISHED, CANCELLED };

struct TeacherActivityItem {
    const char *name;        // p. ej. "Venta de galletas"
    const char *time_text;   // p. ej. "Hoy 10:30 - 20 min" o "Sin tiempo"
    uint16_t student_count;  // alumnos participantes
    TeacherActivityStatus status;
    bool reward = false;       // true: el alumno gana Aureos (Pagar); false: paga (Cobrar)
    uint16_t done_count = 0;   // alumnos ya pagados o cobrados
};

struct TeacherActivityListInfo {
    const TeacherActivityItem *items;
    uint16_t count;
    TeacherActivityStatus initial_tab = TeacherActivityStatus::ACTIVE;
};

lv_obj_t *create_teacher_activity_list_screen(lv_obj_t *screen,
                                              const TeacherActivityListInfo &info,
                                              TeacherActivityListActions actions);

} // namespace banco_ui
