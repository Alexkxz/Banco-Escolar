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
    EVALUATION,
    EDIT_DATA,
    LOGOUT
};

using TeacherHomeActionHandler = void (*)(TeacherHomeAction action, void *context);

struct TeacherNotice {
    const char *title;
    const char *detail;
    const char *when;
};

// Real notices for the bell. Everything must outlive the screen. Newest first; the first
// `unread` rows are highlighted and `read` runs when the popup is closed.
struct TeacherHomeNotices {
    const TeacherNotice *items;
    uint8_t count;
    uint8_t unread;
    void (*read)(void *context);
    void *context;
};

struct TeacherHomeActions {
    TeacherHomeActionHandler action = nullptr;
    void *context = nullptr;
    const TeacherHomeNotices *notices = nullptr;  // nullptr: example notices (preview only)
};

// The menu remembers its page while a tool is open; call this when the session ends.
void reset_teacher_home_page();

// Visual component only. It does not authenticate or open financial services.
lv_obj_t *create_teacher_home_screen(lv_obj_t *screen, TeacherHomeActions actions = {});

} // namespace banco_ui
