#pragma once

#include <lvgl.h>

#include "../services/evaluation_rules.h"

// Teacher "Evaluacion" (View::EVALUATION), version BASE: asignaturas y sus rubros (nombre y porcentaje).
// Los datos viven en la microSD (services/evaluation_store.*): sin tarjeta, o si no se puede leer, no se
// muestran ni se editan. Llamar desde la tarea de LVGL.
namespace teacher_evaluation {

void reset();                   // sesion nueva del maestro: vuelve a la lista de asignaturas
void create(lv_obj_t *screen);  // dibuja el paso actual en `screen`
void reload();                  // la siguiente consulta vuelve a leer la microSD
evaluation_rules::View card_view();  // sin tarjeta / ilegible / sin asignaturas / con asignaturas

// Lectura para otras pantallas (p. ej. "Nueva actividad"). Los punteros duran mientras viva la memoria de Evaluacion.
uint8_t subject_count();
const char *subject_name(uint8_t index);   // nullptr si no existe
uint8_t subject_color(uint8_t index);      // 0..7
uint16_t subject_id(uint8_t index);        // id estable de la asignatura (0 si no existe)
uint8_t subject_icon(uint8_t index);       // 0 = sin icono; 1..16 (ver evaluation_model.h)
// Rubros de una asignatura en un trimestre (1..3); `rubric` es 0-based.
uint8_t rubric_count(uint8_t subject, uint8_t trimester);
const char *rubric_name(uint8_t subject, uint8_t trimester, uint8_t rubric);
uint8_t subject_field(uint8_t index);      // primer campo formativo (1-based) o 0
// Las actividades guardan el id del rubro; las pantallas trabajan con trimestre y posicion (1-based).
bool rubric_position(uint8_t subject, uint16_t id, uint8_t &trimester, uint8_t &position);  // false: "Sin rubro"
// Id para vincular una actividad; 0 si no existe o si no se ha podido guardar en la microSD.
uint16_t linkable_rubric_id(uint8_t subject, uint8_t trimester, uint8_t position);

}  // namespace teacher_evaluation
