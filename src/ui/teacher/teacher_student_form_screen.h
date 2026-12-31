#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Alta de alumno" / "Editar alumno" del maestro.
// La pantalla no guarda nada: entrega lo escrito por `save` y pide verificar la clave del maestro
// por `verify_code`. Con `real` en false es la demostracion (datos de ejemplo, clave sin verificar).

enum class TeacherStudentFormAction : uint8_t { BACK, SAVED, DELETE_CONFIRMED, TIMEOUT, RESET_CODE_CONFIRMED };

struct TeacherStudentFormActions {
    void (*action)(TeacherStudentFormAction action, void *context);
    void *context;
    // Clave del maestro antes de DELETE_CONFIRMED o RESET_CODE_CONFIRMED. nullptr: no se verifica (demostracion).
    bool (*verify_code)(const char *digits, void *context);
    // Si existe, "Guardar" la llama con lo escrito en lugar de avisar SAVED.
    void (*save)(const char *name, uint8_t grade, uint8_t list_number, void *context);
};

struct TeacherStudentFormInfo {
    bool editing;              // false: "Alta de alumno"; true: "Editar alumno" (+ "Eliminar alumno")
    const char *display_name;  // nombre inicial; nullptr o "" en el alta (el de ejemplo es "Alumno A")
    uint8_t grade;             // 1..6
    char group;                // 'A'..'F'
    uint8_t list_number;       // 1..max_list_number
    const char *avatar_file;   // ya no se muestra (la foto se busca por número de lista); se conserva por compatibilidad
    bool has_pin;              // true: ya tiene clave (nunca se muestra); false: "Sin definir"
    uint8_t max_list_number;   // por ejemplo 30
    bool real;                 // datos reales: sin clave ni archivo; al editar no cambia el numero
    const lv_img_dsc_t *photo; // foto del alumno o nullptr
    bool card_linked;          // solo al editar: estado que muestra la vista previa
};

lv_obj_t *create_teacher_student_form_screen(lv_obj_t *screen, const TeacherStudentFormInfo &info,
                                             TeacherStudentFormActions actions);

} // namespace banco_ui
