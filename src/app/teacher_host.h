#pragma once

#include <stdint.h>

// Navigation that the firmware (main.cpp) offers to the teacher features in src/app/.
// Every function must be called from the LVGL task (for example from an event callback).
namespace teacher_host {

// ACTIVITIES, STUDENT_FORM and EDIT_DATA keep their own sub-steps inside their module.
enum class View : uint8_t { HOME, STUDENTS, FINANCE, MOVEMENT, MOVEMENT_LOG, CARDS, ACTIVITIES, STUDENT_FORM, EDIT_DATA, SETTINGS, STORAGE, DEV, TIME, WIFI, OTA, EVALUATION, SYNC, STUDENTS_MENU };

void go(View view);          // redraws the screen with `view` (also used to refresh it)
void exit_session();         // ends the teacher session and returns to the welcome screen
void note(const char *text); // short message (UTF-8) over the current screen

}  // namespace teacher_host
