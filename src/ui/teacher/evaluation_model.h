#pragma once

#include <stdint.h>

#include "lvgl.h"

// Modelo de EVALUACION (etapa 1: solo tipos y colores para las pantallas, con datos de ejemplo).
// No define archivos ni almacenamiento. Ciclo > 3 trimestres > asignaturas > rubros > calificaciones.
// La asignatura (nombre, color, campos formativos) vale todo el ciclo; los rubros cambian por trimestre.
namespace banco_ui {

constexpr uint8_t EVAL_TRIMESTERS = 3;
constexpr uint8_t EVAL_COLOR_COUNT = 8;
constexpr uint8_t EVAL_MAX_SUBJECT_FIELDS = 8;
constexpr uint8_t EVAL_MAX_SUBJECTS = 40;               // asignaturas por ciclo
constexpr uint8_t EVAL_MAX_RUBRICS = 12;                // rubros por asignatura y trimestre (cada trimestre tiene los suyos)
constexpr uint16_t EVAL_MAX_ACTIVITIES_PER_RUBRIC = 80; // actividades (columnas) por rubro: se piden 60 o mas
constexpr uint8_t EVAL_MAX_STUDENTS = 64;               // alumnos por grupo: se piden mas de 50
static_assert(EVAL_MAX_ACTIVITIES_PER_RUBRIC >= 60, "se necesitan 60 o mas actividades por rubro");
static_assert(EVAL_MAX_STUDENTS > 50, "se necesitan mas de 50 alumnos por grupo");
// OJO: hoy el resto del sistema limita a 40 alumnos (roster::MAX_STUDENTS en src/data/roster_sd.h, area de datos).
constexpr uint8_t EVAL_NAME_BYTES = 32;  // 30 caracteres UTF-8 aproximadamente

// 8 colores fijos de asignatura. Sin naranja: el naranja es solo para avisos.
struct EvalColor {
    const char *name;   // "Rojo", "Azul", ...
    uint32_t vivid;     // fondo de la tarjeta
    uint32_t on_vivid;  // color del texto sobre `vivid`
};
const EvalColor &eval_color(uint8_t index);  // index >= EVAL_COLOR_COUNT usa el primero

enum class EvalScale : uint8_t {
    COUNT,  // conteo: entregadas / total de actividades
    RANGE,  // rango entero configurable, p. ej. 0-3 (hasta 6 valores: botones; mas: teclado)
    TABLE,  // tabla (p. ej. palabras por minuto segun el grado -> calificacion)
};

// Tipo de rubro: lo que el rubro MIDE, sin importar como se llame en cada trimestre (p. ej. "Fluidez lectora" en el
// trimestre 1 y "Velocidad" en el 3 son el mismo rubro: FLUENCY). Los primeros tres ya existen en "Modificar datos";
// los otros dos se capturaran despues. Cada tipo se usa una sola vez por asignatura y trimestre.
enum class EvalRubricKind : uint8_t { NONE, FLUENCY, DICTATION, COMPREHENSION, BASIC_OPS, TIMES_TABLES };
constexpr uint8_t EVAL_KIND_COUNT = 6;                  // incluye NONE (rubro libre, sin vinculo)
const char *eval_kind_name(uint8_t kind);               // "Fluidez lectora", ... ; NONE: "Sin v\xC3\xADnculo"
const char *eval_kind_key(uint8_t kind);                // clave estable para la microSD ("fluidez", ...); NONE: ""
uint8_t eval_kind_from_key(const char *key);            // 0 (NONE) si no se reconoce

struct EvalRubric {
    char name[EVAL_NAME_BYTES];
    uint8_t percent;       // 0..100; los de un trimestre deben sumar 100
    EvalScale scale;
    int16_t range_min;     // solo RANGE
    int16_t range_max;     // solo RANGE
    bool decimals;         // permite decimales (p. ej. examen 8.5)
    uint8_t color;         // color del tramo en la barra del total (0..EVAL_COLOR_COUNT-1)
    uint8_t kind;          // EvalRubricKind: a que dato esta vinculado el rubro (0 = ninguno)
    uint16_t id;           // fijo en su asignatura; no cambia al renombrar (0 = aun sin asignar)
};

// Iconos elegibles de asignatura (Lote 8 de Arte, blancos de 64x64). 0 = sin icono; 1..16 como en la lista.
constexpr uint8_t EVAL_ICON_COUNT = 16;
const lv_img_dsc_t *eval_icon_image(uint8_t icon);  // nullptr si icon es 0 o no existe
const char *eval_icon_key(uint8_t icon);            // clave estable para la microSD ("libro", ...); "" si no hay
uint8_t eval_icon_from_key(const char *key);        // 0 si no se reconoce

struct EvalSubject {
    uint16_t id;  // estable, nunca se reutiliza (lo asigna evaluation_store); las actividades se ligaran a este numero
    char name[EVAL_NAME_BYTES];
    uint8_t color;                              // 0..EVAL_COLOR_COUNT-1
    uint8_t icon;                               // 0 = sin icono; 1..EVAL_ICON_COUNT
    uint8_t field_count;                        // campos formativos (0..EVAL_MAX_SUBJECT_FIELDS)
    uint8_t fields[EVAL_MAX_SUBJECT_FIELDS];    // numeros 1-based de activity_fields
    uint8_t rubric_count[EVAL_TRIMESTERS];      // rubros por trimestre
    uint8_t percent_sum[EVAL_TRIMESTERS];       // suma de porcentajes por trimestre (100 = correcto)
    uint32_t rubric_next;                       // siguiente id de rubro ("sig_r"); 0 = el archivo no lo traia
    uint32_t rubric_saved;                      // siguiente id del ultimo guardado correcto (solo en RAM)
};

}  // namespace banco_ui
