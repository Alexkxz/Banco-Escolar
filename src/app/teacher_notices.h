#pragma once

#include "../services/notice_log.h"
#include "../ui/teacher/teacher_home_screen.h"

// Glue between the notice log and the teacher menu bell. LVGL task only.
namespace teacher_notices {

void add(notice_log::Type type);                     // stamped with the current time if it is set
const banco_ui::TeacherHomeNotices *list();          // valid until the next call

}  // namespace teacher_notices
