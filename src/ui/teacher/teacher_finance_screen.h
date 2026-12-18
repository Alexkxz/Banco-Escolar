#pragma once

#include <stdint.h>

#include "lvgl.h"

namespace banco_ui {

// Teacher "Finanzas" screen (visual design only). All data comes from the caller.
// The screen never reads storage, network or hardware.

enum class TeacherFinanceAction : uint8_t {
    BACK,
    OPEN_MOVEMENTS,
    TIMEOUT,
    ENTRY,     // add money to `value` (student index in info.students)
    EXIT,      // take money from `value`
    GIVE_MANY, // add the same amount to several students; `value` = how many are selected
};

struct TeacherFinanceStudent {
    const char *initials; // e.g. "AA"
    const char *name;     // UTF-8
    const char *grade;    // e.g. "3.\xC2\xBA"
    uint32_t balance;     // Aureos
    const lv_img_dsc_t *photo = nullptr; // foto cuadrada del alumno; sin ella se usa el monito generico
};

// Newest first. Shared with the "Movimientos" screen.
struct TeacherFinanceMovement {
    uint8_t student;    // index in the student list
    int32_t amount;     // positive: entry, negative: exit
    const char *reason; // e.g. "Premio"
    const char *date;   // short text, e.g. "Hoy 10:15"
    bool today;
};

struct TeacherFinanceInfo {
    uint32_t pending_sync;
    const TeacherFinanceStudent *students; // must outlive the screen
    uint8_t student_count;                 // clamped to 64
    const TeacherFinanceMovement *movements; // must outlive the screen
    uint16_t movement_count;
};

struct TeacherFinanceActions {
    void (*action)(TeacherFinanceAction action, uint8_t value, void *context);
    void *context;
};

// The list keeps page, order, grade and selection while a movement is registered.
void reset_teacher_finance_view();
// Students chosen with "Dar a varios" (bit = index in info.students).
uint64_t teacher_finance_selection();

lv_obj_t *create_teacher_finance_screen(lv_obj_t *screen, const TeacherFinanceInfo &info,
                                        TeacherFinanceActions actions);

} // namespace banco_ui
