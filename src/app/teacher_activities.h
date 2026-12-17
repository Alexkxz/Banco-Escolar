#pragma once

#include <lvgl.h>

// Teacher "Actividades" with real data: list, new activity (reward or charge) and the
// students of an activity. Call from the LVGL task only.
namespace teacher_activities {

void reset();                   // new teacher session: back to the list
void create(lv_obj_t *screen);  // draws the current step on `screen` (View::ACTIVITIES)
bool take_time_notice();        // true once for each open activity whose time ran out

}  // namespace teacher_activities
