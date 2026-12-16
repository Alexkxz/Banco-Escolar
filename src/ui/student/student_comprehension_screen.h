#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentComprehensionAction : uint8_t { BACK, TIMEOUT, PREVIOUS_TERM, NEXT_TERM };

struct StudentComprehensionActions {
    void (*action)(StudentComprehensionAction action, void *context);
    void *context;
};

constexpr int8_t COMPREHENSION_NO_DATA = -1; // the Excel "-": not the same as zero

// A reading that was not done (the Excel "0, 0, 0") must arrive with the three scores as
// COMPREHENSION_NO_DATA; it is shown as "No realizada". A single 0 is a real zero.
// One reading. Scores are in tenths (25 = 2.5), from 0 to 30, or COMPREHENSION_NO_DATA.
struct StudentComprehensionRecord {
    const char *label; // short, for example "12 nov" or "Lectura 3"
    int8_t literal_x10;
    int8_t inferential_x10;
    int8_t critical_x10;
};

struct StudentComprehensionInfo {
    const StudentComprehensionRecord *records; // oldest first; must outlive the screen
    uint8_t record_count;
    const char *term_text = nullptr;           // e.g. "Trimestre 2"; nullptr = no term selector
    uint8_t sample = 0;                        // 1..5: look of the list (design samples); 0 = 1
};

// "Comprensión lectora": one row per reading (newest first) with a bar and a number per question type,
// 4 readings per page, a term selector (PREVIOUS_TERM / NEXT_TERM only notify: the caller passes the
// readings of the chosen term and rebuilds), Regresar and the idle guard.
lv_obj_t *create_student_comprehension_screen(lv_obj_t *screen, const StudentComprehensionInfo &info,
                                              StudentComprehensionActions actions);

} // namespace banco_ui
