#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentAccountAction : uint8_t { BACK, TIMEOUT };

struct StudentAccountActions {
    void (*action)(StudentAccountAction action, void *context);
    void *context;
};

// One movement row. `amount` is positive for entries and negative for exits.
struct StudentMovement {
    const char *when; // already formatted, for example "10 dic · 09:15"
    const char *reason;
    int32_t amount;
};

struct StudentAccountInfo {
    const char *name;
    const char *grade;
    const char *balance_text;
    const StudentMovement *movements; // newest first; must outlive the screen
    uint16_t movement_count;
};

// Mi cuenta and Historial in a single screen: balance card, filters and a paged list.
lv_obj_t *create_student_account_screen(lv_obj_t *screen, const StudentAccountInfo &info,
                                        StudentAccountActions actions);

} // namespace banco_ui
