#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentPasswordAction : uint8_t { BACK, DONE, TIMEOUT };

struct StudentPasswordActions {
    // `digits` son 8 caracteres '0'-'9' terminados en '\0'; solo valen durante la llamada.
    bool (*verify_current)(const char *digits, void *context);
    bool (*save_new)(const char *digits, void *context);
    void (*action)(StudentPasswordAction action, void *context);
    void *context;
};

// Cambiar contraseña del alumno en 3 pasos: actual, nueva y repetir la nueva.
lv_obj_t *create_student_password_screen(lv_obj_t *screen, StudentPasswordActions actions);

} // namespace banco_ui
