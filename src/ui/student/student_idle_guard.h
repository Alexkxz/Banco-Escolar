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

// Same guard with its own limit, for screens where typing takes longer (capture of grades: 2 min,
// warning in the last 15 s). The existing screens keep the 15 s of the function above.
constexpr uint32_t CAPTURE_IDLE_LIMIT_MS = 120000;
constexpr uint32_t CAPTURE_IDLE_WARNING_MS = 105000;
lv_obj_t *start_idle_guard_with_limit(lv_obj_t *screen, lv_coord_t x, lv_coord_t y, lv_coord_t width,
                                      void (*on_timeout)(void *context), void *context,
                                      uint32_t limit_ms, uint32_t warning_ms);

} // namespace banco_ui
