#pragma once

#include <lvgl.h>

// Teacher "Evaluacion" (View::EVALUATION), version BASE: asignaturas y sus rubros (nombre y porcentaje).
// Los datos se guardan en la microSD (services/evaluation_store.*); sin tarjeta viven solo en RAM y se pierden al reiniciar.
// Empieza con una asignatura de ejemplo (Espanol: fluidez, dictado y comprension lectora). Llamar desde la tarea de LVGL.
namespace teacher_evaluation {

void reset();                   // sesion nueva del maestro: vuelve a la lista de asignaturas
void create(lv_obj_t *screen);  // dibuja el paso actual en `screen`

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

}  // namespace teacher_evaluation
