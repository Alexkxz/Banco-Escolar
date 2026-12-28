#pragma once

#include <stdint.h>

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

struct EvalRubric {
    char name[EVAL_NAME_BYTES];
    uint8_t percent;       // 0..100; los de un trimestre deben sumar 100
    EvalScale scale;
    int16_t range_min;     // solo RANGE
    int16_t range_max;     // solo RANGE
    bool decimals;         // permite decimales (p. ej. examen 8.5)
    uint8_t color;         // color del tramo en la barra del total (0..EVAL_COLOR_COUNT-1)
};

struct EvalSubject {
    char name[EVAL_NAME_BYTES];
    uint8_t color;                              // 0..EVAL_COLOR_COUNT-1
    uint8_t field_count;                        // campos formativos (0..EVAL_MAX_SUBJECT_FIELDS)
    uint8_t fields[EVAL_MAX_SUBJECT_FIELDS];    // numeros 1-based de activity_fields
    uint8_t rubric_count[EVAL_TRIMESTERS];      // rubros por trimestre
    uint8_t percent_sum[EVAL_TRIMESTERS];       // suma de porcentajes por trimestre (100 = correcto)
};

}  // namespace banco_ui
