#pragma once

#include <stdint.h>

#include "lvgl.h"
#include "evaluation_model.h"

namespace banco_ui {

// Evaluacion, version BASE y sencilla (solo asignaturas y rubros con nombre y porcentaje; sin escalas,
// trimestres ni calificaciones). Tres pantallas con el mismo estilo que Alumnos y Configuracion:
//   pantalla principal (fichas de asignatura + rubros) y formulario de asignatura (nombre y color).
// Los punteros de Info solo deben vivir durante la llamada de creacion. Inactividad: 2 minutos.

// ---- 2) Asignatura nueva o editada (nombre y color) ----
enum class EvalBasicFormAction : uint8_t { BACK, TIMEOUT, SAVE, DELETE_SUBJECT };

struct EvalBasicFormInfo {
    bool editing;
    const char *name;      // solo al editar
    uint8_t color;
    // Campos formativos disponibles (nombres; el numero es la posicion + 1) y los ya elegidos (numeros 1-based).
    const char *const *fields = nullptr;
    uint8_t field_count = 0;
    const uint8_t *selected = nullptr;
    uint8_t selected_count = 0;
};

struct EvalBasicFormActions {
    // `name`, `color` y `fields` (numeros 1-based de campos formativos) solo valen en SAVE.
    void (*action)(EvalBasicFormAction action, const char *name, uint8_t color, const uint8_t *fields,
                   uint8_t field_count, void *context);
    void *context;
};

lv_obj_t *create_teacher_eval_basic_form_screen(lv_obj_t *screen, const EvalBasicFormInfo &info,
                                                EvalBasicFormActions actions);

// ---- 3) Pantalla principal: fichas de asignatura arriba y sus rubros debajo (se guardan al aceptar) ----
enum class EvalBasicRubricsAction : uint8_t { BACK, TIMEOUT, CHANGED, EDIT_SUBJECT, ADD_SUBJECT, SELECT_SUBJECT, CHANGE_VIEW };

struct EvalBasicItem {
    const char *name;
    uint8_t color;         // 0..EVAL_COLOR_COUNT-1
};

struct EvalBasicRubricsInfo {
    const EvalBasicItem *subjects;   // fichas (maximo EVAL_MAX_SUBJECTS); el nombre se lee al crear
    uint8_t subject_count;
    uint8_t selected;                // ficha resaltada
    const EvalRubric *rubrics;       // rubros de la elegida: solo nombre y porcentaje; se COPIA (maximo EVAL_MAX_RUBRICS)
    uint8_t count;
};

struct EvalBasicRubricsActions {
    // CHANGED: `rubrics` y `count` = lista completa tras el cambio. SELECT_SUBJECT: `count` = indice de la ficha.
    void (*action)(EvalBasicRubricsAction action, const EvalRubric *rubrics, uint8_t count, void *context);
    void *context;
};

lv_obj_t *create_teacher_eval_basic_rubrics_screen(lv_obj_t *screen, const EvalBasicRubricsInfo &info,
                                                   EvalBasicRubricsActions actions);

} // namespace banco_ui
