#pragma once

#include <lvgl.h>

#include "teacher_host.h"

// Real data for the teacher "Finanzas" screens: balances and movements from storage_manager,
// students from student_directory. Call everything from the LVGL task.
namespace teacher_finance {

void reset();  // call when a teacher session starts
void create(lv_obj_t *screen, teacher_host::View view);  // FINANCE, MOVEMENT or MOVEMENT_LOG

}  // namespace teacher_finance
