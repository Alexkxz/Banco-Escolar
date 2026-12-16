#pragma once

#include <stdint.h>
#include "lvgl.h"

namespace banco_ui {

enum class TeacherHomeAction : uint8_t {
    ACCOUNTS,
    FINANCES,
    ACTIVITIES,
    NFC,
    OTA,
    STORAGE,
    SETTINGS,
    NOTIFICATIONS,
    DEV_TOOLS,
    EDIT_DATA,
    LOGOUT
};

using TeacherHomeActionHandler = void (*)(TeacherHomeAction action, void *context);

struct TeacherHomeActions {
    TeacherHomeActionHandler action = nullptr;
    void *context = nullptr;
};

// The menu remembers its page while a tool is open; call this when the session ends.
void reset_teacher_home_page();

// Visual component only. It does not authenticate or open financial services.
lv_obj_t *create_teacher_home_screen(lv_obj_t *screen, TeacherHomeActions actions = {});

} // namespace banco_ui
