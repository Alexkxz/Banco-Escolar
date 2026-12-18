#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Alumnos" del maestro (lista paginada, 4 por pagina).
// SOLO DISENO VISUAL: todos los datos que se le pasan son DE EJEMPLO ("Alumno A", "Alumno B"...);
// no se lee ni se guarda nada real.

enum class TeacherStudentsAction : uint8_t { BACK, ADD_STUDENT, EDIT_STUDENT, TIMEOUT };

struct TeacherStudentsActions {
    // `index` solo se usa con EDIT_STUDENT: es la posicion del alumno en `Info::students`
    // (el orden original del arreglo, no el orden alfabetico mostrado). Con las demas
    // acciones vale 0.
    void (*action)(TeacherStudentsAction action, size_t index, void *context);
    void *context;
};

struct TeacherStudentRow {
    const char *display_name; // nombre para mostrar, por ejemplo "Alumno A"
    const char *grade_group;  // ya formateado, por ejemplo "3.º A"
    uint8_t list_number;      // numero de lista
    bool card_linked;         // true: "Vinculada"; false: "Sin vincular"
    const lv_img_dsc_t *photo = nullptr; // foto cuadrada del alumno; sin ella se usa el monito generico
};

struct TeacherStudentsInfo {
    const TeacherStudentRow *students; // debe sobrevivir a la pantalla; se ordena alfabeticamente al dibujar
    uint16_t count;                    // maximo 64 filas leidas
    uint16_t max_students;             // tope, por ejemplo 30 ("N de 30")
};

lv_obj_t *create_teacher_students_screen(lv_obj_t *screen, const TeacherStudentsInfo &info,
                                         TeacherStudentsActions actions);

} // namespace banco_ui
