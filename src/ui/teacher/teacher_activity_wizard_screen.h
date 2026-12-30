#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Nueva actividad": asistente de 4 pasos en una sola pantalla:
//   1 Asignatura (3 por pagina, se desliza o se usan las flechas), 2 Detalles (numero automatico, nombre
//   opcional, con o sin tiempo), 3 Alumnos (por grado o personalizado), 4 Monto (premio o cobro).
// Los punteros de Info deben sobrevivir a la pantalla. "Cambiar" abre el teclado de texto compartido.

enum class TeacherActivityWizardAction : uint8_t {
    BACK,    // "Regresar" del paso 1 (nada guardado)
    SAVED,   // el maestro toco "Ver actividades" tras guardar; el coordinador navega
    TIMEOUT  // inactividad (15 s)
};

// Lo que el maestro eligio al tocar "Guardar".
struct TeacherActivityWizardDraft {
    const char *name;   // nombre opcional escrito por el maestro; "" si no escribio ninguno
    uint8_t subject;    // posicion en Info.subjects
    uint16_t number;    // numero de actividad de esa asignatura (Info.subjects[subject].next_number)
    bool reward;        // true: el alumno gana Aureos; false: el alumno paga
    uint16_t minutes;   // 0: sin tiempo
    uint32_t amount;    // por alumno
    uint64_t selected;  // bit i: Info.students[i] participa
    uint8_t field = 0;  // campo formativo de la asignatura (1-based, 0 = ninguno)
};

struct TeacherActivityWizardActions {
    // `selected_count` y `amount_each` solo son significativos en SAVED (0 en las demas).
    void (*action)(TeacherActivityWizardAction action, uint16_t selected_count,
                   uint32_t amount_each, void *context);
    void *context;
    // Opcional: guarda la actividad. Si devuelve false no se muestra "Actividad guardada"
    // (el coordinador explica el motivo). No debe cambiar de pantalla.
    bool (*save)(const TeacherActivityWizardDraft &draft, void *context) = nullptr;
};

struct TeacherActivityWizardSubject {
    const char *name;         // p. ej. "Espanol"
    uint8_t color;            // 0..7, como en Evaluacion
    uint16_t next_number;     // numero que tendra la proxima actividad de esta asignatura (1 si es la primera)
    uint8_t field = 0;        // campo formativo (1-based, 0 = ninguno); lo devuelve el borrador
    uint8_t icon = 0;         // icono de la asignatura (0 = ninguno, 1..16 de evaluation_model.h)
};

struct TeacherActivityWizardStudent {
    const char *name;      // p. ej. "Alumno A"
    const char *initials;  // p. ej. "AA" (1-2 caracteres)
    uint8_t grade = 0;     // 1..6, 0 = sin grado
};

struct TeacherActivityWizardInfo {
    const TeacherActivityWizardSubject *subjects;    // maximo 40
    uint8_t subject_count;
    const TeacherActivityWizardStudent *students;    // se usan como maximo 64
    uint16_t student_count;
    uint16_t default_minutes;                        // minutos iniciales (5..120), p. ej. 20
};

lv_obj_t *create_teacher_activity_wizard_screen(lv_obj_t *screen,
                                                const TeacherActivityWizardInfo &info,
                                                TeacherActivityWizardActions actions);

} // namespace banco_ui
