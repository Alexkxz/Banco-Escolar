#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentFluencyAction : uint8_t { BACK, PREVIOUS_MONTH, NEXT_MONTH, TIMEOUT };

struct StudentFluencyActions {
    void (*action)(StudentFluencyAction action, void *context);
    void *context;
};

// One fluency reading. `level`: 0 Requiere apoyo (rojo), 1 Cerca del estándar (ámbar),
// 2 Estándar (verde), 3 Avanzado (azul), 4 sin tabla de niveles (gris). The caller decides the level (targets depend on grade and period).
struct StudentFluencyRecord {
    const char *date; // short, for example "12 nov"
    uint16_t ppm;     // palabras por minuto
    uint8_t level;
    bool missing;     // true when there is no measurement (not the same as zero)
};

// EXAMPLE DATA ONLY in the preview: nothing here is real student data.
struct StudentFluencyInfo {
    const StudentFluencyRecord *records; // oldest first; must outlive the screen
    uint8_t record_count;                // only the last 6 are drawn
    const char *level_text;              // current level, for example "Estándar"
    const char *month_text;              // for example "Noviembre"
    uint16_t cut_near = 0;               // PPM where "Cerca del estándar" starts (0 = unknown)
    uint16_t cut_standard = 0;           // PPM where "Estándar" starts (0 = unknown)
    uint8_t sample = 0;                  // 1..5: look of the chart (design samples); 0 = classic bars
    uint16_t cut_advanced = 0;           // PPM where "Avanzado" starts (0 = unknown)
};

// "Fluidez lectora": month selector (PREVIOUS_MONTH / NEXT_MONTH only notify; the caller may
// rebuild the screen), ÚLTIMA / MEJOR (real maximum) / NIVEL, bars per record and legend.
lv_obj_t *create_student_fluency_screen(lv_obj_t *screen, const StudentFluencyInfo &info,
                                        StudentFluencyActions actions);

} // namespace banco_ui
