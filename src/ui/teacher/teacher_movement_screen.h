#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class TeacherMovementAction : uint8_t {
    BACK,       // Regresar (nothing was confirmed)
    CONFIRMED,  // the teacher confirmed `amount` and `reason`; the caller records it
    DONE,       // result window finished; go back to Finanzas
    TIMEOUT     // inactivity: the session closes, nothing is recorded
};

// What happened when the caller recorded a confirmed movement.
struct TeacherMovementOutcome {
    bool ok;           // false: the result window reports the failure and waits for the teacher
    char message[384]; // UTF-8; replaces the default detail line (required when not ok)
};

struct TeacherMovementActions {
    // `reason` is only set for CONFIRMED (static text), nullptr otherwise.
    void (*action)(TeacherMovementAction action, uint32_t amount, const char *reason, void *context);
    void *context;
    // Optional: records the movement before the result window, instead of CONFIRMED. `outcome`
    // starts as a failure. It must not replace the screen.
    void (*record)(uint32_t amount, const char *reason, TeacherMovementOutcome &outcome,
                   void *context) = nullptr;
};

struct TeacherMovementInfo {
    bool is_entry;        // true: add Aureos, false: take Aureos out
    uint32_t balance;     // current balance
    uint32_t max_entry;   // largest single entry accepted (exits are limited by the balance)
    const char *student_name; // must outlive the screen
    uint8_t group_count;      // 0: one student; N: the same entry for N students
};

// Teacher only. One screen for both "Registrar entrada" and "Registrar salida": quick amounts,
// other amount keypad, confirmation window (with the reason) and result window.
lv_obj_t *create_teacher_movement_screen(lv_obj_t *screen, const TeacherMovementInfo &info,
                                         TeacherMovementActions actions);

} // namespace banco_ui
