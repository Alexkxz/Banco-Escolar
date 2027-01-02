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
    uint8_t icon = 0;      // icono de asignatura (0 = ninguno, 1..EVAL_ICON_COUNT)
    // Campos formativos disponibles (nombres; el numero es la posicion + 1) y los ya elegidos (numeros 1-based).
    const char *const *fields = nullptr;
    uint8_t field_count = 0;
    const uint8_t *selected = nullptr;
    uint8_t selected_count = 0;
    int32_t activities = -1;  // actividades de la asignatura (al editar); -1: sin comprobar
    uint16_t rubrics = 0;     // rubros de los tres trimestres
    void (*delete_report)(bool confirmed, int32_t activities, uint16_t rubrics, void *context) = nullptr;
};

struct EvalBasicFormActions {
    // `name`, `color` y `fields` (numeros 1-based de campos formativos) solo valen en SAVE.
    void (*action)(EvalBasicFormAction action, const char *name, uint8_t color, uint8_t icon, const uint8_t *fields,
                   uint8_t field_count, void *context);
    void *context;
    // Opcional: se llama despues de renombrar o borrar un campo formativo (para actualizar y guardar las asignaturas).
    void (*fields_changed)(void *context) = nullptr;
};

lv_obj_t *create_teacher_eval_basic_form_screen(lv_obj_t *screen, const EvalBasicFormInfo &info,
                                                EvalBasicFormActions actions);

// ---- 3) Pantalla principal: fichas de asignatura arriba y sus rubros debajo (se guardan al aceptar) ----
enum class EvalBasicRubricsAction : uint8_t { BACK, TIMEOUT, CHANGED, EDIT_SUBJECT, ADD_SUBJECT, SELECT_SUBJECT, CHANGE_VIEW, SELECT_TRIMESTER };

struct EvalBasicItem {
    const char *name;
    uint8_t color;         // 0..EVAL_COLOR_COUNT-1
    uint8_t icon = 0;      // 0 = ninguno
};

struct EvalBasicRubricsInfo {
    const EvalBasicItem *subjects;   // fichas (maximo EVAL_MAX_SUBJECTS); el nombre se lee al crear
    uint8_t subject_count;
    uint8_t selected;                // ficha resaltada
    const EvalRubric *rubrics;       // rubros de la elegida: solo nombre y porcentaje; se COPIA (maximo EVAL_MAX_RUBRICS)
    uint8_t count;
    uint8_t trimester = 0;           // trimestre mostrado (0..2); los rubros son los de ese trimestre
    int32_t (*usage)(uint16_t rubric_id, void *context) = nullptr;  // actividades ligadas; -1: sin comprobar
    void (*delete_report)(uint16_t rubric_id, int32_t used, bool confirmed, void *context) = nullptr;
};

struct EvalBasicRubricsActions {
    // CHANGED: `rubrics` y `count` = lista completa tras el cambio. SELECT_SUBJECT: `count` = indice de la ficha. SELECT_TRIMESTER: `count` = trimestre (0..2).
    void (*action)(EvalBasicRubricsAction action, EvalRubric *rubrics, uint8_t count, void *context);  // puede escribir los ids
    void *context;
};

lv_obj_t *create_teacher_eval_basic_rubrics_screen(lv_obj_t *screen, const EvalBasicRubricsInfo &info,
                                                   EvalBasicRubricsActions actions);

// ---- 4) Inicio de Evaluacion: dos opciones, campos formativos (izquierda) y asignaturas (derecha) ----
enum class EvalHubAction : uint8_t { BACK, TIMEOUT, OPEN_FIELDS, OPEN_SUBJECTS };

struct EvalHubInfo {
    uint8_t field_count;    // campos formativos existentes
    uint8_t subject_count;  // asignaturas existentes
};

struct EvalHubActions {
    void (*action)(EvalHubAction action, void *context);
    void *context;
};

lv_obj_t *create_teacher_eval_hub_screen(lv_obj_t *screen, const EvalHubInfo &info, EvalHubActions actions);
// Evaluacion sin microSD o ilegible: solo `message` y "Regresar" (acciones BACK y TIMEOUT).
lv_obj_t *create_teacher_eval_blocked_screen(lv_obj_t *screen, const char *message, EvalHubActions actions);

// ---- 5) Campos formativos: lista con "+ Nuevo campo" y "Editar" (cambiar nombre o eliminar) en cada uno ----
enum class EvalFieldsAction : uint8_t { BACK, TIMEOUT };

struct EvalFieldsActions {
    void (*action)(EvalFieldsAction action, void *context);
    void *context;
    // Se llama despues de renombrar o borrar un campo (las asignaturas deben actualizarse y guardarse).
    void (*fields_changed)(void *context) = nullptr;
};

lv_obj_t *create_teacher_eval_fields_screen(lv_obj_t *screen, EvalFieldsActions actions);

} // namespace banco_ui
