#pragma once

#include <stdint.h>

#include "lvgl.h"
#include "teacher_students_screen.h"

namespace banco_ui {

// Pantalla "Modificar datos" del maestro: corregir fluidez, dictado o comprension de un alumno.
// Flujo en una sola pantalla: 1 alumno -> 2 dato -> 3 registro (o agregar uno nuevo) -> 4 editar.
// SOLO DISENO: la pantalla recibe los valores por `load` y devuelve el valor corregido por `save`;
// el guardado real y el formato de intercambio son del area de datos (ver INTERCAMBIO_DATOS_ACADEMICOS.md).

constexpr int16_t EDIT_NO_DATA = -1;
constexpr uint8_t EDIT_MAX_RECORDS = 32;

enum class EditDataKind : uint8_t { FLUENCY, DICTATION, COMPREHENSION };

enum class EditDataAction : uint8_t { BACK, TIMEOUT };

// FLUENCY: a = palabras por minuto. DICTATION: a = errores, b = palabras del dictado.
// COMPREHENSION: a, b, c = literal, inferencial, critica en decimas (0..30); not_done = no realizada.
// EDIT_NO_DATA significa "sin dato" (distinto de cero).
struct EditDataRecord {
    char label[16];     // fecha o nombre de la lectura, por ejemplo "12 nov" o "Lectura 4 (T2)"
    int16_t a, b, c;
    bool not_done;
};

struct EditDataSource {
    const TeacherStudentRow *students; // debe sobrevivir a la pantalla
    uint16_t student_count;
    // Llena `out` (del mas antiguo al mas nuevo, maximo `max`) y devuelve cuantos registros hay.
    uint8_t (*load)(void *context, uint16_t student, EditDataKind kind, EditDataRecord *out, uint8_t max);
    void (*save)(void *context, uint16_t student, EditDataKind kind, const EditDataRecord *record, bool is_new);
    void (*action)(EditDataAction action, void *context);
    void *context;
};

lv_obj_t *create_teacher_edit_data_screen(lv_obj_t *screen, const EditDataSource &source);

} // namespace banco_ui
