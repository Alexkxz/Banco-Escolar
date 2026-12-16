#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentDictationAction : uint8_t { BACK, PREVIOUS_MONTH, NEXT_MONTH, TIMEOUT };

struct StudentDictationActions {
    void (*action)(StudentDictationAction action, void *context);
    void *context;
};

// One dictation. When `applied` is false the record is shown as "Sin dato" (grey stub).
struct StudentDictationRecord {
    const char *date; // short, for example "12 nov"
    uint8_t errors;
    uint8_t words;    // number of words in the dictation
    bool applied;
};

// Teacher's sheet: a dictation is "Estándar" up to this % of errors over its words, by grade 1..6.
constexpr uint8_t DICTATION_CE_PERCENT[7] = {0, 40, 30, 20, 10, 5, 0};

// EXAMPLE DATA ONLY in the preview: nothing here is real student data.
struct StudentDictationInfo {
    const StudentDictationRecord *records; // oldest first; must outlive the screen
    uint8_t record_count;                  // only the last 6 are drawn
    const char *month_text;                // for example "Noviembre"
    const char *grade_text;                // calificación, for example "8.5"; nullptr = sin dato
    uint8_t grade = 0;                     // 1..6: colors the bars by error % (as the teacher's sheet); 0 = orange
    uint8_t sample = 0;                    // 1..5: look of the chart (design samples); 0 = 1
};

// "Dictado de oraciones": month selector (PREVIOUS_MONTH / NEXT_MONTH only notify),
// ÚLTIMO / CALIFICACIÓN / MEJOR (fewest errors among applied), orange error bars.
lv_obj_t *create_student_dictation_screen(lv_obj_t *screen, const StudentDictationInfo &info,
                                          StudentDictationActions actions);

} // namespace banco_ui
