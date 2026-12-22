#pragma once

#include "lvgl.h"

namespace banco_ui {

// `dark`: tema activo. `look[i]`: visualización 1..5 de Fluidez, Dictado y Comprensión.
struct StudentAppearanceInfo {
    bool dark;
    uint8_t look[3];
};

enum class StudentAppearanceAction : uint8_t {
    BACK, TIMEOUT, SET_LIGHT, SET_DARK,
    NEXT_LOOK_FLUENCY, NEXT_LOOK_DICTATION, NEXT_LOOK_COMPREHENSION
};

struct StudentAppearanceActions {
    void (*action)(StudentAppearanceAction action, void *context);
    void *context;
};

// Apariencia del alumno: tema claro/oscuro y visualización de cada gráfica. La pantalla no
// cambia los valores: quien recibe la acción debe crearla de nuevo con la información nueva.
lv_obj_t *create_student_appearance_screen(lv_obj_t *screen, const StudentAppearanceInfo &info,
                                           StudentAppearanceActions actions);

} // namespace banco_ui
