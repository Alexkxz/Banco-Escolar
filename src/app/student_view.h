#pragma once

#include <stdint.h>

#include "../ui/student/student_account_screen.h"
#include "../ui/student/student_comprehension_screen.h"
#include "../ui/student/student_dictation_screen.h"
#include "../ui/student/student_fluency_screen.h"
#include "../ui/student/student_goals_screen.h"
#include "../ui/student/student_progress_screen.h"

// Turns the real records of the logged-in student (microSD copy and local accounts) into the
// data the student screens draw. Read only: nothing is written. Call from the LVGL task.
// Every returned string stays valid until the next open().
namespace student_view {

bool open(uint8_t id);              // false when the student or the memory is missing
const char *balance_text();         // "--" when the local storage is not available

banco_ui::StudentAccountInfo account();
banco_ui::StudentProgressInfo progress();
banco_ui::StudentFluencyInfo fluency(uint8_t sample);
banco_ui::StudentDictationInfo dictation(uint8_t sample);
banco_ui::StudentComprehensionInfo comprehension(uint8_t sample);
banco_ui::StudentGoalsInfo goals();

void step_fluency_month(int step);      // -1 / +1
void step_dictation_month(int step);
void step_term(int step);

}  // namespace student_view
