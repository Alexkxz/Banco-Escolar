#pragma once

#include <stdint.h>

#include "lvgl.h"
#include "teacher_finance_screen.h"

namespace banco_ui {

// All students' movements (visual design only), with entry / exit filters.

enum class TeacherMovementsAction : uint8_t {
    BACK,
    EXPORT,
    TIMEOUT,
};

struct TeacherMovementsInfo {
    const TeacherFinanceStudent *students; // must outlive the screen
    uint8_t student_count;
    const TeacherFinanceMovement *movements; // newest first; must outlive the screen
    uint16_t movement_count;
};

struct TeacherMovementsActions {
    void (*action)(TeacherMovementsAction action, void *context);
    void *context;
};

lv_obj_t *create_teacher_movements_screen(lv_obj_t *screen, const TeacherMovementsInfo &info,
                                          TeacherMovementsActions actions);

} // namespace banco_ui
