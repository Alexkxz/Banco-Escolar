#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentGoalsAction : uint8_t { BACK, TIMEOUT };

struct StudentGoalsActions {
    void (*action)(StudentGoalsAction action, void *context);
    void *context;
};

// One goal card. ALL VALUES ARE SAMPLE DATA for the visual design (no real students or rules).
// Example 1: {"Fluidez lectora", "Nivel actual: Básico · Siguiente: Estándar", "85 / 100 PPM",
//             "Meta: 100 PPM", 85, "¡Te faltan 15 PPM para Estándar!"}
// Example 2: {"Dictado", "Nivel actual: Estándar · Siguiente: Avanzado", "80 % de aciertos",
//             "Meta: 90 %", 89, "¡Casi lo logras! Te falta un 10 % de aciertos."}
// A goal with percent >= 100 is drawn as a green "Meta lograda" card.
struct StudentGoal {
    const char *title;        // 26 px, for example "Fluidez lectora"
    const char *level_text;   // current level and next level, one line
    const char *current_text; // current value against the goal, for example "85 / 100 PPM"
    const char *goal_text;    // small caption under the value, for example "Meta: 100 PPM"
    uint8_t percent;          // 0..100 progress of the bar
    const char *tip;          // motivating sentence
};

struct StudentGoalsInfo {
    const StudentGoal *goals; // must outlive the screen
    uint16_t goal_count;      // 2 goals per page, paginator when there are more
};

// "Mis metas": thick progress cards, 2 per page. Includes the 15 s idle guard (TIMEOUT).
lv_obj_t *create_student_goals_screen(lv_obj_t *screen, const StudentGoalsInfo &info,
                                      StudentGoalsActions actions);

} // namespace banco_ui
