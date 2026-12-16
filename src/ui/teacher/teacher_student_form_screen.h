#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Alta de alumno" / "Editar alumno" del maestro.
// SOLO DISENO VISUAL: los datos son DE EJEMPLO (por ejemplo "Alumno A", "alumno_a_128.jpg");
// no se valida, no se guarda nada y la clave no se verifica (ni la del alumno ni la del maestro).

enum class TeacherStudentFormAction : uint8_t { BACK, SAVED, DELETE_CONFIRMED, TIMEOUT };

struct TeacherStudentFormActions {
    void (*action)(TeacherStudentFormAction action, void *context);
    void *context;
};

struct TeacherStudentFormInfo {
    bool editing;              // false: "Alta de alumno"; true: "Editar alumno" (+ "Eliminar alumno")
    const char *display_name;  // nombre inicial; nullptr o "" en el alta (el de ejemplo es "Alumno A")
    uint8_t grade;             // 1..6
    char group;                // 'A'..'F'
    uint8_t list_number;       // 1..max_list_number
    const char *avatar_file;   // solo texto de ejemplo, por ejemplo "alumno_a_128.jpg"
    bool has_pin;              // true: ya tiene clave (nunca se muestra); false: "Sin definir"
    uint8_t max_list_number;   // por ejemplo 30
};

lv_obj_t *create_teacher_student_form_screen(lv_obj_t *screen, const TeacherStudentFormInfo &info,
                                             TeacherStudentFormActions actions);

} // namespace banco_ui
