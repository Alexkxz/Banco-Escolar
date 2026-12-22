#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentHomeAction : uint8_t {
    ACCOUNT, PROGRESS, GOALS, TRANSFER, ACHIEVEMENTS, SETTINGS, LOGOUT
};

struct StudentHomeActions {
    void (*action)(StudentHomeAction action, void *context);
    void *context;
};

// Data shown on the card. In the preview these are demo values; the real firmware fills them
// from the logged-in student. `balance_text` is already formatted (for example "130").
struct StudentHomeInfo {
    const char *name;
    const char *grade;
    const char *balance_text;
    const lv_img_dsc_t *photo = nullptr; // square photo; the art avatar is used without it
};

lv_obj_t *create_student_home_screen(lv_obj_t *screen, const StudentHomeInfo &info,
                                     StudentHomeActions actions);

} // namespace banco_ui
