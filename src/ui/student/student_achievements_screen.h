#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentAchievementsAction : uint8_t { BACK, TIMEOUT };

struct StudentAchievementsActions {
    void (*action)(StudentAchievementsAction action, void *context);
    void *context;
};

// One medal. ALL VALUES ARE SAMPLE DATA for the visual design (no real rules or students).
// Suggested sample set (8, the first 5 earned):
//   {"Primer ahorro",     "Guardaste tus primeros Áureos.",              true}
//   {"Lector constante",  "Leíste con ritmo varios días seguidos.",      true}
//   {"Cero errores",      "Un dictado sin ninguna falta.",               true}
//   {"Buen compañero",    "Ayudaste a un compañero de tu grupo.",        true}
//   {"Puntual",           "Llegaste a tiempo toda una semana.",          true}
//   {"Gran meta",         "Cumpliste una de tus metas del mes.",         false}
//   {"Ahorrador estrella","Mantén tu ahorro durante un mes.",            false}
//   {"Súper lector",      "Alcanza el nivel Avanzado en lectura.",       false}
struct StudentAchievement {
    const char *name;        // short, wraps to 2 lines at most
    const char *description; // shown in the popup when the medal is touched
    bool earned;
};

struct StudentAchievementsInfo {
    const StudentAchievement *achievements; // must outlive the screen
    uint16_t achievement_count;             // 4 medals per page (one row)
};

// "Logros": row of 4 medals per page, counter "N de M logros", paginator and a detail popup.
// Includes the 15 s idle guard (TIMEOUT).
lv_obj_t *create_student_achievements_screen(lv_obj_t *screen,
                                             const StudentAchievementsInfo &info,
                                             StudentAchievementsActions actions);

} // namespace banco_ui
