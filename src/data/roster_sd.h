#pragma once

#include <stddef.h>
#include <stdint.h>

// Datos reales de alumnos leídos de la microSD (carpeta banco_escolar/, generada
// por tools/data/excel_a_sd.py). Independiente de LVGL. Aún no lo usa la UI.
namespace roster {

constexpr size_t MAX_STUDENTS = 40;
constexpr size_t MAX_MEASUREMENTS = 64;
constexpr size_t MAX_DICTATIONS = 64;
constexpr size_t MAX_READINGS = 26;   // 8 + 9 + 9 lecturas en el ciclo
constexpr size_t MAX_GRADE = 6;
constexpr size_t NAME_BYTES = 64;     // UTF-8, incluye el terminador
constexpr int16_t NO_DATA = -1;

struct Reading {
    uint8_t term;
    uint8_t number;
    int8_t score_x10[3];  // literal, inferencial, crítica; 0..30 o NO_DATA
};

struct Measurement {
    char date[11];        // AAAA-MM-DD
    uint8_t term;
};

struct Dictation {
    char label[8];
    char date[11];        // vacío si no hay fecha
    uint8_t term;
    uint16_t words;
};

// Primer valor (palabras por minuto) de cada nivel; menor que near_standard_from es
// "requiere apoyo" y desde advanced_from es "avanzado". Todo en 0 si el grado no tiene niveles.
struct FluencyCuts {
    uint16_t near_standard_from;
    uint16_t standard_from;
    uint16_t advanced_from;
};

struct StudentData {
    uint8_t id;           // número de lista; es el student_id
    uint8_t grade;
    char name[NAME_BYTES];
    int16_t ppm[MAX_MEASUREMENTS];       // alineado con Roster::measurements
    int16_t errors[MAX_DICTATIONS];      // alineado con Roster::dictations
    int16_t dictation_grade_x100;        // 0..1000 o NO_DATA
    Reading readings[MAX_READINGS];
    uint8_t reading_count;
};

struct Roster {
    size_t student_count;
    size_t measurement_count;
    size_t dictation_count;
    StudentData students[MAX_STUDENTS];
    Measurement measurements[MAX_MEASUREMENTS];
    Dictation dictations[MAX_DICTATIONS];
    FluencyCuts cuts[MAX_GRADE + 1];     // índice = grado
};

// Carga o recarga todo. Si algo falla devuelve false, deja en error() el motivo
// (sin datos personales) y conserva la carga anterior. Llamar solo desde loop().
bool load();
const Roster *data();                    // nullptr si nunca se cargó
const StudentData *find(uint8_t id);
const char *error();

}  // namespace roster
