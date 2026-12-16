#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Nueva actividad": asistente de 3 pasos en una sola pantalla. SOLO DISENO: todos los
// datos son de EJEMPLO que pasa el coordinador (nombres genericos, sin datos reales). Los
// punteros de Info deben sobrevivir a la pantalla. No hay teclado de texto real: el nombre se
// muestra y el boton "Cambiar" no hace nada.

enum class TeacherActivityWizardAction : uint8_t {
    BACK,    // "Regresar" del paso 1 (nada guardado)
    SAVED,   // el maestro toco "Ver actividades" tras guardar; el coordinador navega
    TIMEOUT  // inactividad (15 s)
};

struct TeacherActivityWizardActions {
    // `selected_count` y `amount_each` solo son significativos en SAVED (0 en las demas).
    void (*action)(TeacherActivityWizardAction action, uint16_t selected_count,
                   uint32_t amount_each, void *context);
    void *context;
};

struct TeacherActivityWizardStudent {
    const char *name;      // p. ej. "Alumno A"
    const char *initials;  // p. ej. "AA" (1-2 caracteres)
};

struct TeacherActivityWizardInfo {
    const char *default_name;                        // nombre de ejemplo, p. ej. "Venta de galletas"
    const TeacherActivityWizardStudent *students;    // se usan como maximo 64
    uint16_t student_count;
    uint16_t default_minutes;                        // minutos iniciales (5..120), p. ej. 20
};

lv_obj_t *create_teacher_activity_wizard_screen(lv_obj_t *screen,
                                                const TeacherActivityWizardInfo &info,
                                                TeacherActivityWizardActions actions);

} // namespace banco_ui
