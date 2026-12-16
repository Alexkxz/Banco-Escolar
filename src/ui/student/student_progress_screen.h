#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentProgressAction : uint8_t { BACK, OPEN_FLUENCY, OPEN_DICTATION, TIMEOUT, OPEN_COMPREHENSION };

struct StudentProgressActions {
    void (*action)(StudentProgressAction action, void *context);
    void *context;
};

// EXAMPLE DATA ONLY in the preview: nothing here is real student data.
// Strings must outlive the screen. A nullptr value is shown as "Sin dato".
struct StudentProgressInfo {
    const char *fluency_value;    // big number, for example "85"
    const char *fluency_unit;     // for example "PPM"
    const char *fluency_phrase;   // for example "Vas mejorando"
    const char *dictation_value;  // for example "3"
    const char *dictation_unit;   // for example "errores"
    const char *dictation_phrase; // for example "¡Muy bien!"
    const char *comprehension_value;  // for example "7"
    const char *comprehension_unit;   // for example "de 9 puntos"
    const char *comprehension_phrase; // for example "¡Vas bien!"
};

// "Mi progreso": three tappable cards (Fluidez / Comprensión / Dictado) and Regresar.
lv_obj_t *create_student_progress_screen(lv_obj_t *screen, const StudentProgressInfo &info,
                                         StudentProgressActions actions);

} // namespace banco_ui
