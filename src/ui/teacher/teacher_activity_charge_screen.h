#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Cobro de actividad" (acceso de desarrollo). SOLO DISENO: todos los datos son de
// EJEMPLO que pasa el coordinador (alumnos genericos, sin datos reales). Los punteros de Info
// deben sobrevivir a la pantalla; la pantalla copia internamente los estados Pendiente/Cobrado
// y los saldos (maximo 64 alumnos), sin modificar los datos originales.

enum class TeacherActivityChargeAction : uint8_t {
    BACK,     // Regresar
    TIMEOUT,  // inactividad (15 s)
    CHARGED   // el maestro confirmo el cobro del alumno `index` (posicion en Info.students)
};

struct TeacherActivityChargeActions {
    void (*action)(TeacherActivityChargeAction action, uint16_t index, void *context);
    void *context;
};

struct TeacherActivityChargeStudent {
    const char *name;   // p. ej. "Alumno A"
    uint32_t balance;   // saldo actual de ejemplo, en Aureos
    bool charged;       // true: ya aparece como Cobrado
};

struct TeacherActivityChargeInfo {
    const char *activity_name;    // p. ej. "Venta de galletas"
    const char *detail_text;      // p. ej. "Activa - 20 min"
    uint32_t amount;              // monto por alumno, en Aureos
    const TeacherActivityChargeStudent *students;
    uint16_t student_count;
};

lv_obj_t *create_teacher_activity_charge_screen(lv_obj_t *screen,
                                                const TeacherActivityChargeInfo &info,
                                                TeacherActivityChargeActions actions);

} // namespace banco_ui
