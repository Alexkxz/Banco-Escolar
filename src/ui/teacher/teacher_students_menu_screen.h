#pragma once

#include <stdint.h>
#include "lvgl.h"

namespace banco_ui {

enum class TeacherStudentsMenuAction : uint8_t {
    BACK,     // Regresar al menu del maestro
    MANAGE,   // Gestion de alumnos
    CARDS,    // Vincular tarjetas NFC
    TIMEOUT   // inactividad (15 s)
};

struct TeacherStudentsMenuActions {
    void (*action)(TeacherStudentsMenuAction action, void *context) = nullptr;
    void *context = nullptr;
};

// Menu "Alumnos" del maestro: solo elige a que pantalla entrar.
lv_obj_t *create_teacher_students_menu_screen(lv_obj_t *screen, TeacherStudentsMenuActions actions = {});

} // namespace banco_ui
