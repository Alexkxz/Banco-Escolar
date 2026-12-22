#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentSettingsAction : uint8_t { BACK, PASSWORD, APPEARANCE, TIMEOUT };

struct StudentSettingsActions {
    void (*action)(StudentSettingsAction action, void *context);
    void *context;
};

// Menú «Configuración» del alumno: Cambiar contraseña y Apariencia.
lv_obj_t *create_student_settings_screen(lv_obj_t *screen, StudentSettingsActions actions);

} // namespace banco_ui
