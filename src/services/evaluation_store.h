#pragma once

#include <stdint.h>

#include "../ui/teacher/evaluation_model.h"

// Asignaturas y rubros de Evaluacion guardados en la microSD (carpeta banco_escolar/evaluacion/):
//   indice.json      {"v":1,"sig":N,"asig":[id, id, ...]}      orden de las asignaturas y siguiente id
//   asig_<id>.json   {"v":1,"id","nombre","color","campos":["Lenguajes",...],"trim":[[{"n","p","c"},...],[...],[...]]}  (3 trimestres; v1 traia "rubros" y se lee como trimestre 1)
// El id de una asignatura es estable y NUNCA se reutiliza. Los campos formativos se guardan por NOMBRE.
// Cada archivo se reemplaza completo con SDManager::writeFile (temporal + renombrar). Llamar desde la tarea de LVGL.
namespace evaluation_store {

using banco_ui::EvalRubric;
using banco_ui::EvalSubject;
constexpr uint8_t MAX_SUBJECTS = banco_ui::EVAL_MAX_SUBJECTS;
constexpr uint8_t MAX_RUBRICS = banco_ui::EVAL_MAX_RUBRICS;
constexpr uint8_t TRIMESTERS = banco_ui::EVAL_TRIMESTERS;

enum class LoadResult : uint8_t {
    LOADED,       // se leyo de la microSD
    EMPTY,        // la microSD esta lista pero aun no hay datos: el llamador puede sembrar y guardar
    UNAVAILABLE,  // sin microSD o error de lectura: NO guardar nada encima
};

// Rellena `subjects` (con su id), `rubrics` y `rubric_count`; `count` y `next_id` de salida.
LoadResult load(EvalSubject *subjects, EvalRubric (*rubrics)[TRIMESTERS][MAX_RUBRICS],
                uint8_t (*rubric_count)[TRIMESTERS], uint8_t &count, uint16_t &next_id);
// Guarda una asignatura (archivo asig_<id>.json).
bool save_subject(const EvalSubject &subject, const EvalRubric (*rubrics)[MAX_RUBRICS], const uint8_t *rubric_count);
// Guarda el orden de las asignaturas y el siguiente id.
bool save_index(const EvalSubject *subjects, uint8_t count, uint16_t next_id);
// Borra el archivo de una asignatura (despues de guardar el indice sin ella).
bool erase_subject(uint16_t id);
// true si la microSD esta lista para guardar.
bool available();

}  // namespace evaluation_store
