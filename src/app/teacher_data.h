#pragma once

#include <lvgl.h>
#include <stdint.h>

// Teacher "Alta / Editar alumno" and "Modificar datos" with the real school files. Changes are
// written to the microSD with roster_store and the list is reloaded at once (no restart).
// Call everything from the LVGL task.
namespace teacher_data {

void select_student(uint8_t id);           // before going to View::STUDENT_FORM; 0 = new student
void create_form(lv_obj_t *screen);        // View::STUDENT_FORM
void create_edit_data(lv_obj_t *screen);   // View::EDIT_DATA
void reset();                              // new teacher session

}  // namespace teacher_data
