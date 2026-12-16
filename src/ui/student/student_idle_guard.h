#pragma once

#include "lvgl.h"

namespace banco_ui {

constexpr uint32_t STUDENT_IDLE_LIMIT_MS = 15000;   // no touches for 15 s closes the session
constexpr uint32_t STUDENT_IDLE_WARNING_MS = 10000; // "Cerrando sesión en N..." in the last 5 s

// Starts the inactivity guard for a student screen. A warning label is placed at (x, y) with
// the given width; when the limit is reached `on_timeout` is called once. The timer and the
// label live as long as `screen`. Returns the warning label (so a popup can raise it).
lv_obj_t *start_student_idle_guard(lv_obj_t *screen, lv_coord_t x, lv_coord_t y, lv_coord_t width,
                              void (*on_timeout)(void *context), void *context);

} // namespace banco_ui
