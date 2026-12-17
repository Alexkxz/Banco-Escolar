#pragma once

#include <lvgl.h>

// Teacher "Alumnos" view: the students loaded from the microSD. Adding and editing open
// teacher_data's form.
// Must be called from the LVGL task.
namespace teacher_students {

void create(lv_obj_t *screen);

}  // namespace teacher_students
