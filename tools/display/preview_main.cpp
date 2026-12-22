#include <memory>
#include <new>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>

#include <Arduino.h>
#include "esp_display_panel.hpp"
#include "esp_lv_adapter_arduino.h"
#include "lvgl.h"

#include "../../src/diagnostics/diag_capture_protocol.h"
#include "../../src/diagnostics/terminal_capture.h"
#include "../../src/ui/auth/welcome_screen.h"
#include "../../src/ui/auth/card_wait_screen.h"
#include "../../src/ui/auth/user_login_screen.h"
#include "../../src/ui/teacher/teacher_home_screen.h"
#include "../../src/ui/teacher/teacher_students_screen.h"
#include "../../src/ui/teacher/teacher_student_form_screen.h"
#include "../../src/ui/teacher/teacher_activity_list_screen.h"
#include "../../src/ui/teacher/teacher_activity_wizard_screen.h"
#include "../../src/ui/teacher/teacher_activity_charge_screen.h"
#include "../../src/ui/teacher/teacher_finance_screen.h"
#include "../../src/ui/teacher/teacher_nfc_screen.h"
#include "../../src/ui/student/student_home_screen.h"
#include "../../src/ui/student/student_account_screen.h"
#include "../../src/ui/teacher/teacher_movement_screen.h"
#include "../../src/ui/teacher/teacher_movements_screen.h"
#include "../../src/ui/student/student_progress_screen.h"
#include "../../src/ui/student/student_fluency_screen.h"
#include "../../src/ui/student/student_dictation_screen.h"
#include "../../src/ui/student/student_comprehension_screen.h"
#include "../../src/ui/student/student_goals_screen.h"
#include "../../src/ui/student/student_transfer_screen.h"
#include "../../src/ui/student/student_achievements_screen.h"
#include "../../src/ui/student/student_settings_screen.h"
#include "../../src/ui/student/student_password_screen.h"
#include "../../src/ui/student/student_appearance_screen.h"
#include "../../src/ui/system/system_settings_screen.h"
#include "../../src/ui/system/system_wifi_screen.h"
#include "../../src/ui/system/system_ota_screen.h"
#include "../../src/ui/system/system_storage_screen.h"
#include "../../src/ui/system/system_dev_screen.h"
#include "../../src/ui/system/system_time_screen.h"
#include "../../src/ui/teacher/teacher_edit_data_screen.h"
#include "../../src/ui/shared/ui_theme.h"
#include "../../src/data/roster_sd.h"
#include "../../src/storage/sd_manager.h"

using namespace esp_panel::board;
using namespace banco_ui;

namespace {

// Order = order of the Anterior / Siguiente buttons in the preview bar.
enum class PreviewPage : uint8_t {
    WELCOME, CARD_WAIT, LOGIN,
    STUDENT, MY_ACCOUNT, ENTRY, EXIT, PROGRESS, FLUENCY, DICTATION, COMPREHENSION, GOALS, ACHIEVEMENTS,
    TEACHER, ACT_LIST, ACT_WIZARD, ACT_CHARGE, T_STUDENTS, T_STUDENT_EDIT, T_STUDENT_ADD,
    FINANCE, NFC, SETTINGS, WIFI, OTA, STORAGE, TIME, EDIT_DATA, DEV, MOVEMENTS, TRANSFER,
    STU_SETTINGS, STU_PASSWORD, STU_APPEARANCE, COUNT
};

// ---- Demo data only: nothing here is real (no real names, passwords or UIDs) ----
const LoginUser PREVIEW_USERS[] = {
    {0, "Maestro", "Maestro", nullptr},
    {1, "Alumno A Ejemplo N\xC3\xBA\xC3\xB1" "ez Ib\xC3\xA1\xC3\xB1" "ez", "Alumno", nullptr}, {2, "Alumna B Demostraci\xC3\xB3n Guti\xC3\xA9rrez Pe\xC3\xB1" "a", "Alumno", nullptr},
    {3, "Alumno C Prueba Hern\xC3\xA1ndez", "Alumno", nullptr}, {4, "Alumno D", "Alumno", nullptr},
    {5, "Alumno E", "Alumno", nullptr}, {6, "Alumno F", "Alumno", nullptr},
    {7, "Alumno G", "Alumno", nullptr}, {8, "Alumno H", "Alumno", nullptr},
    {9, "Alumno I", "Alumno", nullptr}, {10, "Alumno J", "Alumno", nullptr},
    {11, "Alumno K", "Alumno", nullptr}, {12, "Alumno L", "Alumno", nullptr},
    {13, "Alumno M", "Alumno", nullptr}
};

const StudentMovement DEMO_MOVEMENTS[] = {
    {"10 dic \xC2\xB7 09:15", "Tarea completada", 20},
    {"10 dic \xC2\xB7 08:40", "Compra en la tienda", -35},
    {"09 dic \xC2\xB7 12:05", "Participaci\xC3\xB3n en clase", 10},
    {"09 dic \xC2\xB7 10:30", "Premio de ejemplo", 50},
    {"08 dic \xC2\xB7 11:20", "Retiro de \xC3\x81ureos", -15},
    {"07 dic \xC2\xB7 09:00", "Trabajo en equipo", 25},
    {"05 dic \xC2\xB7 13:10", "Compra en la tienda", -20},
    {"04 dic \xC2\xB7 08:55", "Tarea completada", 20},
    {"03 dic \xC2\xB7 10:05", "Asistencia perfecta", 30},
    {"02 dic \xC2\xB7 12:45", "Retiro de \xC3\x81ureos", -10},
};

const StudentFluencyRecord DEMO_FLUENCY[] = {
    {"05 nov", 58, 0}, {"12 nov", 99, 2}, {"19 nov", 0, 0, true}, {"26 nov", 78, 1}, {"30 nov", 105, 3},
};
const StudentComprehensionRecord DEMO_COMPREHENSION[] = { // tenths: 25 = 2.5
    {"05 nov", 10, 0, 0}, {"12 nov", 20, 15, COMPREHENSION_NO_DATA}, {"19 nov", 30, 25, 10},
    {"26 nov", COMPREHENSION_NO_DATA, COMPREHENSION_NO_DATA, COMPREHENSION_NO_DATA},
    {"30 nov", 30, 20, 25},
};
const StudentDictationRecord DEMO_DICTATION[] = {
    {"05 nov", 5, 12, true}, {"12 nov", 4, 12, true}, {"19 nov", 0, 0, false},
    {"26 nov", 2, 14, true}, {"30 nov", 3, 14, true},
};
const StudentGoal DEMO_GOALS[] = {
    {"Fluidez lectora", "Nivel actual: Cerca del est\xC3\xA1ndar \xC2\xB7 Siguiente: Est\xC3\xA1ndar",
     "85 / 99 PPM", "Meta: 99 PPM", 85, "\xC2\xA1" "Te faltan 14 PPM para Est\xC3\xA1ndar!"},
    {"Dictado", "Meta de ejemplo",
     "80 % de aciertos", "Meta: 90 %", 89, "\xC2\xA1" "Casi lo logras! Te falta un 10 % de aciertos."},
    {"Ahorro", "Meta de ejemplo", "130 / 130 \xC3\x81ureos", "Meta: 130", 100, ""},
};
const StudentAchievement DEMO_ACHIEVEMENTS[] = {
    {"Primer ahorro", "Guardaste tus primeros \xC3\x81ureos.", true},
    {"Lector constante", "Le\xC3\xADste con ritmo varios d\xC3\xAD" "as seguidos.", true},
    {"Cero errores", "Un dictado sin ninguna falta.", true},
    {"Buen compa\xC3\xB1" "ero", "Ayudaste a un compa\xC3\xB1" "ero de tu grupo.", true},
    {"Puntual", "Llegaste a tiempo toda una semana.", true},
    {"Gran meta", "Cumpliste una de tus metas del mes.", false},
    {"Ahorrador estrella", "Mant\xC3\xA9n tu ahorro durante un mes.", false},
    {"S\xC3\xBApe" "r lector", "Alcanza el nivel Est\xC3\xA1ndar en lectura.", false},
};

const TeacherStudentRow DEMO_STUDENT_ROWS[] = {
    {"Alumno C Prueba Hern\xC3\xA1ndez", "3.\xC2\xBA", 3, true},  {"Alumno A Ejemplo N\xC3\xBA\xC3\xB1" "ez Ib\xC3\xA1\xC3\xB1" "ez", "3.\xC2\xBA", 1, false},
    {"Alumno E", "3.\xC2\xBA", 5, true},  {"Alumna B Demostraci\xC3\xB3n Guti\xC3\xA9rrez Pe\xC3\xB1" "a", "3.\xC2\xBA", 2, true},
    {"Alumno D", "4.\xC2\xBA", 4, false}, {"Alumno G", "4.\xC2\xBA", 7, false},
    {"Alumno F", "4.\xC2\xBA", 6, true},
};
const TeacherActivityItem DEMO_ACTIVITIES[] = {
    {"Venta de galletas", "Hoy 10:30 - 20 min", 12, TeacherActivityStatus::ACTIVE},
    {"Cuenta de ahorro", "Sin tiempo", 8, TeacherActivityStatus::ACTIVE},
    {"Feria de lectura", "Hoy 12:00 - 30 min", 1, TeacherActivityStatus::ACTIVE},
    {"Rifa de ejemplo", "Ayer 11:00 - 15 min", 10, TeacherActivityStatus::FINISHED},
    {"Tienda escolar", "Ayer 09:30 - 40 min", 13, TeacherActivityStatus::FINISHED},
    {"Colecta de ejemplo", "Lun 10:00 - 20 min", 6, TeacherActivityStatus::CANCELLED},
};
const TeacherActivityWizardStudent DEMO_WIZARD_STUDENTS[] = {
    {"Alumno A Ejemplo N\xC3\xBA\xC3\xB1" "ez Ib\xC3\xA1\xC3\xB1" "ez", "AA"}, {"Alumna B Demostraci\xC3\xB3n Guti\xC3\xA9rrez Pe\xC3\xB1" "a", "AB"}, {"Alumno C Prueba Hern\xC3\xA1ndez", "AC"}, {"Alumno D", "AD"},
    {"Alumno E", "AE"}, {"Alumno F", "AF"}, {"Alumno G", "AG"}, {"Alumno H", "AH"},
    {"Alumno I", "AI"}, {"Alumno J", "AJ"},
};
const TeacherActivityChargeStudent DEMO_CHARGE_STUDENTS[] = {
    {"Alumno A Ejemplo N\xC3\xBA\xC3\xB1" "ez Ib\xC3\xA1\xC3\xB1" "ez", 50, false}, {"Alumna B Demostraci\xC3\xB3n Guti\xC3\xA9rrez Pe\xC3\xB1" "a", 30, false}, {"Alumno C Prueba Hern\xC3\xA1ndez", 8, false},
    {"Alumno D", 120, true}, {"Alumno E", 85, false}, {"Alumno F", 40, false},
};
const TeacherFinanceStudent DEMO_FINANCE_STUDENTS[] = {
    {"AA", "Alumno A Ejemplo N\xC3\xBA\xC3\xB1" "ez Ib\xC3\xA1\xC3\xB1" "ez", "3.\xC2\xBA", 85},
    {"AB", "Alumna B Demostraci\xC3\xB3n Guti\xC3\xA9rrez Pe\xC3\xB1" "a", "3.\xC2\xBA", 120},
    {"AC", "Alumno C Prueba Hern\xC3\xA1ndez", "3.\xC2\xBA", 0},
    {"AD", "Alumno D", "4.\xC2\xBA", 55},
    {"AE", "Alumno E", "4.\xC2\xBA", 80},
    {"AF", "Alumno F", "4.\xC2\xBA", 0},
};
// Example movements (not real ones: the card holds none yet), newest first.
const TeacherFinanceMovement DEMO_FINANCE_MOVEMENTS[] = {
    {0, 20, "Extra", "Hoy 10:15", true},      {1, -10, "Compra", "Hoy 09:40", true},
    {3, 5, "Extra", "Ayer 12:05", false},  {4, 30, "Dep\xC3\xB3sito", "Ayer 10:30", false},
    {0, -15, "Compra", "Lun 11:00", false},    {1, 50, "Extra", "Lun 09:20", false},
    {0, 10, "Extra", "Vie 13:10", false},
};
const TeacherNfcStudent DEMO_NFC_STUDENTS[] = {
    {"AA", "Alumno A Ejemplo N\xC3\xBA\xC3\xB1" "ez Ib\xC3\xA1\xC3\xB1" "ez", true, "04 XX XX XX"}, {"AB", "Alumna B Demostraci\xC3\xB3n Guti\xC3\xA9rrez Pe\xC3\xB1" "a", false, nullptr},
    {"AC", "Alumno C Prueba Hern\xC3\xA1ndez", true, "04 XX XX XX"}, {"AD", "Alumno D", false, nullptr},
    {"AE", "Alumno E", false, nullptr},
};
const SystemWifiNetwork DEMO_NETWORKS[] = {
    {"Red de ejemplo 1", 4, true, true},  {"Red de ejemplo 2", 3, true, false},
    {"Red de ejemplo 3", 2, false, false}, {"Red de ejemplo 4", 1, true, false},
    {"Red de ejemplo 5", 4, true, false}, {"Red de ejemplo 6", 2, false, false},
};


// ---- Real data from the microSD (read at run time; nothing real is stored in the code) ----
// Only names, grades and academic results come from the card. Balances, movements, goals,
// achievements and NFC links stay as demo values: the card does not hold them.
constexpr size_t REAL_MAX = roster::MAX_STUDENTS;
struct RealView {
    bool active = false;
    const roster::StudentData *selected = nullptr;
    LoginUser users[REAL_MAX + 1];
    char grade_text[REAL_MAX][8];
    char initials[REAL_MAX][4];
    TeacherStudentRow rows[REAL_MAX];
    TeacherActivityWizardStudent wizard[REAL_MAX];
    TeacherActivityChargeStudent charge[REAL_MAX];
    TeacherFinanceStudent finance[REAL_MAX];
    TeacherNfcStudent nfc[REAL_MAX];
    uint8_t count = 0;
    // Selected student's academic data.
    char date_label[roster::MAX_MEASUREMENTS][8];
    StudentFluencyRecord fluency[roster::MAX_MEASUREMENTS];
    uint8_t fluency_count = 0;
    uint16_t fluency_key[roster::MAX_MEASUREMENTS];   // year*12+month of each measurement
    StudentFluencyRecord fluency_view[roster::MAX_MEASUREMENTS]; // only the selected month
    uint8_t fluency_view_count = 0;
    uint16_t fluency_months[roster::MAX_MEASUREMENTS];
    uint8_t fluency_month_count = 0, fluency_month_idx = 0;
    char fluency_month_name[16] = "";
    char dictation_label[roster::MAX_DICTATIONS][8];
    StudentDictationRecord dictation[roster::MAX_DICTATIONS];
    uint8_t dictation_count = 0;
    uint16_t dictation_key[roster::MAX_DICTATIONS];
    StudentDictationRecord dictation_view[roster::MAX_DICTATIONS];
    uint8_t dictation_view_count = 0;
    uint16_t dictation_months[roster::MAX_DICTATIONS];
    uint8_t dictation_month_count = 0, dictation_month_idx = 0;
    char dictation_month_name[16] = "";
    char reading_label[roster::MAX_READINGS][12];
    StudentComprehensionRecord reading[roster::MAX_READINGS];
    uint8_t reading_count = 0;
    uint8_t reading_term[roster::MAX_READINGS];
    StudentComprehensionRecord reading_view[roster::MAX_READINGS]; // only the selected term
    uint8_t reading_view_count = 0;
    uint8_t terms[4];                 // terms (1..3) that have readings
    uint8_t term_count = 0, term_idx = 0;
    char term_name[16] = "";
    char level_text[24] = "Sin dato";
    uint16_t cut_near = 0, cut_standard = 0, cut_advanced = 0;
    char month_text[16] = "";
    char grade_value[8] = "";
    char fluency_value[8] = "";
    char dictation_value[8] = "";
    char comprehension_value[8] = "";
};
RealView *real = nullptr; // allocated in PSRAM only if the card has data

const char *const SHORT_MONTHS[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                    "jul", "ago", "sep", "oct", "nov", "dic"};
const char *const LONG_MONTHS[] = {"Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio",
                                   "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"};

bool parse_date(const char *iso, int &month, int &day)
{
    if (iso == nullptr || strlen(iso) < 10) return false;
    month = (iso[5] - '0') * 10 + (iso[6] - '0');
    day = (iso[8] - '0') * 10 + (iso[9] - '0');
    return month >= 1 && month <= 12 && day >= 1 && day <= 31;
}

void make_initials(const char *name, char *out)
{
    size_t used = 0;
    const char *word = name;
    for (uint8_t n = 0; n < 2 && *word != '\0' && used < 3; ++n) {
        const uint8_t lead = static_cast<uint8_t>(*word);
        const size_t len = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        for (size_t i = 0; i < len && word[i] != '\0' && used + 1 < 4; ++i) out[used++] = word[i];
        while (*word != '\0' && *word != ' ') ++word;
        while (*word == ' ') ++word;
    }
    out[used] = '\0';
}

void real_months(int fluency_step, int dictation_step, bool reset);
void real_terms(int step, bool reset);

void real_select(const roster::StudentData *student)
{
    const roster::Roster *data = roster::data();
    if (real == nullptr || data == nullptr || student == nullptr) return;
    real->selected = student;
    // School table (first PPM of "Se acerca", "Estándar" and "Avanzado" by grade). Used only when the
    // card does not carry the table (an older copy of the data); the card's table wins when present.
    static const roster::FluencyCuts SCHOOL_CUTS[roster::MAX_GRADE + 1] = {
        {0, 0, 0}, {15, 35, 60}, {35, 60, 85}, {60, 85, 100}, {85, 100, 115}, {100, 115, 125}, {115, 125, 135}};
    const uint8_t grade_index = student->grade < roster::MAX_GRADE + 1 ? student->grade : 0;
    const roster::FluencyCuts &card_cuts = data->cuts[grade_index];
    const roster::FluencyCuts &cuts = card_cuts.near_standard_from != 0 ? card_cuts : SCHOOL_CUTS[grade_index];
    real->cut_near = cuts.near_standard_from;
    real->cut_standard = cuts.standard_from;
    real->cut_advanced = cuts.advanced_from;
    // Fluency: one point per measurement; NO_DATA is "Sin dato", not zero.
    real->fluency_count = 0;
    real->month_text[0] = '\0';
    snprintf(real->level_text, sizeof(real->level_text), "Sin dato");
    real->fluency_value[0] = '\0';
    for (size_t i = 0; i < data->measurement_count && i < roster::MAX_MEASUREMENTS; ++i) {
        int month = 0, day = 0;
        if (!parse_date(data->measurements[i].date, month, day)) continue;
        const uint8_t n = real->fluency_count++;
        real->fluency_key[n] = static_cast<uint16_t>(((data->measurements[i].date[0] - '0') * 1000 + (data->measurements[i].date[1] - '0') * 100 +
                                (data->measurements[i].date[2] - '0') * 10 + (data->measurements[i].date[3] - '0')) * 12 + month - 1);
        snprintf(real->date_label[n], sizeof(real->date_label[n]), "%02d %s", day, SHORT_MONTHS[month - 1]);
        StudentFluencyRecord &record = real->fluency[n];
        record.date = real->date_label[n];
        record.missing = student->ppm[i] == roster::NO_DATA;
        record.ppm = record.missing ? 0 : static_cast<uint16_t>(student->ppm[i]);
        record.level = (cuts.advanced_from > 0 && record.ppm >= cuts.advanced_from) ? 3 : record.ppm >= cuts.standard_from ? 2 : record.ppm >= cuts.near_standard_from ? 1 : 0;
        if (cuts.standard_from == 0 && cuts.near_standard_from == 0) record.level = 4; // no table: neutral, not a level
        if (!record.missing) {
            snprintf(real->fluency_value, sizeof(real->fluency_value), "%u", static_cast<unsigned>(record.ppm));
            snprintf(real->level_text, sizeof(real->level_text), "%s",
                     record.level == 3 ? "Avanzado" : record.level == 2 ? "Est\xC3\xA1ndar"
                     : record.level == 1 ? "Se acerca al est\xC3\xA1ndar" : record.level == 4 ? "Sin niveles" : "Requiere apoyo");
            snprintf(real->month_text, sizeof(real->month_text), "%s", LONG_MONTHS[month - 1]);
        }
    }
    // Dictation: errors per dictation and one grade per student.
    real->dictation_count = 0;
    real->dictation_value[0] = '\0';
    for (size_t i = 0; i < data->dictation_count && i < roster::MAX_DICTATIONS; ++i) {
        const roster::Dictation &source = data->dictations[i];
        const uint8_t n = real->dictation_count++;
        int month = 0, day = 0;
        if (parse_date(source.date, month, day)) {
            snprintf(real->dictation_label[n], sizeof(real->dictation_label[n]), "%02d %s", day, SHORT_MONTHS[month - 1]);
            real->dictation_key[n] = static_cast<uint16_t>(((source.date[0] - '0') * 1000 + (source.date[1] - '0') * 100 +
                                     (source.date[2] - '0') * 10 + (source.date[3] - '0')) * 12 + month - 1);
        } else {
            snprintf(real->dictation_label[n], sizeof(real->dictation_label[n]), "%s", source.label);
            real->dictation_key[n] = n > 0 ? real->dictation_key[n - 1] : 0; // undated: with the previous one
        }
        StudentDictationRecord &record = real->dictation[n];
        record.date = real->dictation_label[n];
        record.applied = student->errors[i] != roster::NO_DATA;
        record.errors = record.applied ? static_cast<uint8_t>(student->errors[i] > 255 ? 255 : student->errors[i]) : 0;
        record.words = static_cast<uint8_t>(source.words > 255 ? 255 : source.words);
        if (record.applied) snprintf(real->dictation_value, sizeof(real->dictation_value), "%u", static_cast<unsigned>(record.errors));
    }
    if (student->dictation_grade_x100 == roster::NO_DATA) real->grade_value[0] = '\0';
    else {
        const int tenths = (student->dictation_grade_x100 + 5) / 10;
        snprintf(real->grade_value, sizeof(real->grade_value), "%d.%d", tenths / 10, tenths % 10);
    }
    // Comprehension: three criteria per reading (tenths); all NO_DATA = not done.
    real->reading_count = 0;
    real->comprehension_value[0] = '\0';
    for (uint8_t i = 0; i < student->reading_count && i < roster::MAX_READINGS; ++i) {
        const uint8_t n = real->reading_count++;
        snprintf(real->reading_label[n], sizeof(real->reading_label[n]), "Lectura %u",
                 static_cast<unsigned>(student->readings[i].number));
        StudentComprehensionRecord &record = real->reading[n];
        record.label = real->reading_label[n];
        record.literal_x10 = student->readings[i].score_x10[0];
        record.inferential_x10 = student->readings[i].score_x10[1];
        record.critical_x10 = student->readings[i].score_x10[2];
        real->reading_term[n] = student->readings[i].term;
        int total = 0;
        bool any = false;
        for (int k = 0; k < 3; ++k)
            if (student->readings[i].score_x10[k] != roster::NO_DATA) { any = true; total += student->readings[i].score_x10[k]; }
        if (any) snprintf(real->comprehension_value, sizeof(real->comprehension_value), "%d.%d", total / 10, total % 10);
    }
    real_months(0, 0, true);
    real_terms(0, true);
}

// Groups the records by month and copies the selected month into the views the screens use.
// `step` moves the month (-1 / +1); 0 keeps it. Starts on the latest month.
void month_name_of(uint16_t key, char *out, size_t size)
{
    snprintf(out, size, "%s", LONG_MONTHS[key % 12]);
}

template <typename Record>
void month_apply(const uint16_t *keys, const Record *all, uint8_t count, uint16_t *months, uint8_t &month_count,
                 uint8_t &month_idx, Record *view, uint8_t &view_count, char *name, size_t name_size,
                 int step, bool reset)
{
    month_count = 0;
    for (uint8_t i = 0; i < count; ++i)
        if (month_count == 0 || months[month_count - 1] != keys[i]) months[month_count++] = keys[i];
    if (reset) month_idx = month_count > 0 ? static_cast<uint8_t>(month_count - 1) : 0;
    if (step < 0 && month_idx > 0) --month_idx;
    if (step > 0 && month_idx + 1 < month_count) ++month_idx;
    view_count = 0;
    name[0] = '\0';
    if (month_count == 0) return;
    for (uint8_t i = 0; i < count; ++i)
        if (keys[i] == months[month_idx]) view[view_count++] = all[i];
    month_name_of(months[month_idx], name, name_size);
}

void real_months(int fluency_step, int dictation_step, bool reset)
{
    if (real == nullptr || real->selected == nullptr) return;
    month_apply(real->fluency_key, real->fluency, real->fluency_count, real->fluency_months, real->fluency_month_count,
                real->fluency_month_idx, real->fluency_view, real->fluency_view_count, real->fluency_month_name,
                sizeof(real->fluency_month_name), fluency_step, reset);
    month_apply(real->dictation_key, real->dictation, real->dictation_count, real->dictation_months, real->dictation_month_count,
                real->dictation_month_idx, real->dictation_view, real->dictation_view_count, real->dictation_month_name,
                sizeof(real->dictation_month_name), dictation_step, reset);
}

// Readings of the selected trimester (starts on the latest one that has readings).
void real_terms(int step, bool reset)
{
    if (real == nullptr || real->selected == nullptr) return;
    real->term_count = 0;
    for (uint8_t t = 1; t <= 3; ++t)
        for (uint8_t i = 0; i < real->reading_count; ++i)
            if (real->reading_term[i] == t) { real->terms[real->term_count++] = t; break; }
    if (reset) real->term_idx = real->term_count > 0 ? static_cast<uint8_t>(real->term_count - 1) : 0;
    if (step < 0 && real->term_idx > 0) --real->term_idx;
    if (step > 0 && real->term_idx + 1 < real->term_count) ++real->term_idx;
    real->reading_view_count = 0;
    snprintf(real->term_name, sizeof(real->term_name), "Trimestre");
    if (real->term_count == 0) return;
    const uint8_t term = real->terms[real->term_idx];
    snprintf(real->term_name, sizeof(real->term_name), "Trimestre %u", static_cast<unsigned>(term));
    for (uint8_t i = 0; i < real->reading_count; ++i)
        if (real->reading_term[i] == term) real->reading_view[real->reading_view_count++] = real->reading[i];
}

// Builds the lists the screens receive. Returns true if the card had data.
bool real_build()
{
    const roster::Roster *data = roster::data();
    if (data == nullptr || data->student_count == 0) return false;
    if (real == nullptr) {
        void *memory = heap_caps_calloc(1, sizeof(RealView), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (memory == nullptr) return false;
        real = new (memory) RealView();
    }
    real->count = static_cast<uint8_t>(data->student_count < REAL_MAX ? data->student_count : REAL_MAX);
    real->users[0] = {0, "Maestro", "Maestro", nullptr};
    for (uint8_t i = 0; i < real->count; ++i) {
        const roster::StudentData &student = data->students[i];
        snprintf(real->grade_text[i], sizeof(real->grade_text[i]), "%u.\xC2\xBA", static_cast<unsigned>(student.grade));
        make_initials(student.name, real->initials[i]);
        real->users[i + 1] = {student.id, student.name, "Alumno", nullptr};
        real->rows[i] = {student.name, real->grade_text[i], student.id, false};
        real->wizard[i] = {student.name, real->initials[i]};
        real->charge[i] = {student.name, 50, false};
        real->finance[i] = {real->initials[i], student.name, real->grade_text[i], 50};
        real->nfc[i] = {real->initials[i], student.name, false, nullptr};
    }
    real->active = true;
    real_select(&data->students[0]);
    return true;
}

bool use_real() { return real != nullptr && real->active && real->selected != nullptr; }
const char *selected_name() { return use_real() ? real->selected->name : "Alumno A Ejemplo N\xC3\xBA\xC3\xB1" "ez Ib\xC3\xA1\xC3\xB1" "ez"; }
const char *selected_grade() { return use_real() ? real->grade_text[real->selected - roster::data()->students] : "3.\xC2\xBA \xC2\xB7 Demo"; }

std::shared_ptr<Board> board;
PreviewPage current_page = PreviewPage::WELCOME;
lv_obj_t *active_screen = nullptr;
lv_obj_t *preview_status = nullptr;
// While photographing every page, screen timers and buttons must not navigate.
bool page_locked = false;

void show_page(PreviewPage page);

void set_preview_status(const char *text)
{
    if (preview_status != nullptr)
        lv_label_set_text(preview_status, text != nullptr ? text : "");
}

// ---- Access ----
void welcome_action(WelcomeAction action, void *)
{
    if (action == WelcomeAction::OPEN_CARD_LOGIN) show_page(PreviewPage::CARD_WAIT);
    else if (action == WelcomeAction::OPEN_USER_LOGIN) show_page(PreviewPage::LOGIN);
}

void card_wait_action(CardWaitAction action, void *)
{
    show_page(PreviewPage::WELCOME);
    if (action == CardWaitAction::CARD_READ)
        set_preview_status("Tarjeta leída (demo): no se inicia sesión");
}

// Demo rule so both outcomes can be seen: a password ending in an even digit counts as correct.
bool preview_verify(uint32_t, const char *password, void *)
{
    if (password == nullptr) return false;
    const size_t length = strlen(password);
    return length > 0 && ((password[length - 1] - '0') % 2) == 0;
}

// Demo flow: the teacher (id 0) goes to the teacher menu, any student to the student Inicio.
void preview_login_accepted(uint32_t user_id, void *)
{
    if (use_real() && user_id != 0) {
        const roster::StudentData *student = roster::find(static_cast<uint8_t>(user_id));
        if (student != nullptr) real_select(student);
    }
    show_page(user_id == 0 ? PreviewPage::TEACHER : PreviewPage::STUDENT);
    set_preview_status("Clave correcta (demo): sesión de ejemplo, sin autenticación real");
}

void preview_login_locked(uint32_t, void *)
{
    set_preview_status("Aviso al maestro (demo): 3 intentos fallidos, bloqueo de 30 s");
}

void preview_login_back(void *) { show_page(PreviewPage::WELCOME); }

// ---- Student ----
void student_action(StudentHomeAction action, void *)
{
    switch (action) {
    case StudentHomeAction::LOGOUT: show_page(PreviewPage::WELCOME); break;
    case StudentHomeAction::ACCOUNT: show_page(PreviewPage::MY_ACCOUNT); break;
    case StudentHomeAction::PROGRESS: show_page(PreviewPage::PROGRESS); break;
    case StudentHomeAction::GOALS: show_page(PreviewPage::GOALS); break;
    case StudentHomeAction::TRANSFER: show_page(PreviewPage::TRANSFER); break;
    case StudentHomeAction::ACHIEVEMENTS: show_page(PreviewPage::ACHIEVEMENTS); break;
    case StudentHomeAction::SETTINGS: show_page(PreviewPage::STU_SETTINGS); break;
    }
}

void account_action(StudentAccountAction action, void *)
{
    show_page(action == StudentAccountAction::BACK ? PreviewPage::STUDENT : PreviewPage::WELCOME);
}

// Student chosen in Finanzas for the entry/exit screen.
uint8_t movement_student = 0;
uint8_t movement_group = 0; // "Dar a varios": number of students, 0 = one student
char movement_group_name[24];

void movement_action(TeacherMovementAction action, uint32_t, const char *, void *)
{
    switch (action) {
    case TeacherMovementAction::DONE:
        reset_teacher_finance_view(); // the selection was used
        show_page(PreviewPage::FINANCE);
        break;
    case TeacherMovementAction::BACK: show_page(PreviewPage::FINANCE); break;
    case TeacherMovementAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    case TeacherMovementAction::CONFIRMED:
        set_preview_status("Movimiento de ejemplo: no se guarda nada");
        break;
    }
}

void progress_action(StudentProgressAction action, void *)
{
    switch (action) {
    case StudentProgressAction::BACK: show_page(PreviewPage::STUDENT); break;
    case StudentProgressAction::OPEN_FLUENCY: show_page(PreviewPage::FLUENCY); break;
    case StudentProgressAction::OPEN_DICTATION: show_page(PreviewPage::DICTATION); break;
    case StudentProgressAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    case StudentProgressAction::OPEN_COMPREHENSION: show_page(PreviewPage::COMPREHENSION); break;
    }
}

void comprehension_action(StudentComprehensionAction action, void *)
{
    if (action == StudentComprehensionAction::PREVIOUS_TERM || action == StudentComprehensionAction::NEXT_TERM) {
        if (!use_real()) { set_preview_status("Cambio de trimestre: datos de ejemplo, no hay otros trimestres"); return; }
        real_terms(action == StudentComprehensionAction::PREVIOUS_TERM ? -1 : 1, false);
        show_page(PreviewPage::COMPREHENSION);
        return;
    }
    show_page(action == StudentComprehensionAction::BACK ? PreviewPage::PROGRESS : PreviewPage::WELCOME);
}

void fluency_action(StudentFluencyAction action, void *)
{
    if (action == StudentFluencyAction::BACK) show_page(PreviewPage::PROGRESS);
    else if (action == StudentFluencyAction::TIMEOUT) show_page(PreviewPage::WELCOME);
    else if (!use_real()) set_preview_status("Cambio de mes: datos de ejemplo, no hay otros meses");
    else {
        real_months(action == StudentFluencyAction::PREVIOUS_MONTH ? -1 : 1, 0, false);
        show_page(PreviewPage::FLUENCY);
    }
}

void dictation_action(StudentDictationAction action, void *)
{
    if (action == StudentDictationAction::BACK) show_page(PreviewPage::PROGRESS);
    else if (action == StudentDictationAction::TIMEOUT) show_page(PreviewPage::WELCOME);
    else if (!use_real()) set_preview_status("Cambio de mes: datos de ejemplo, no hay otros meses");
    else {
        real_months(0, action == StudentDictationAction::PREVIOUS_MONTH ? -1 : 1, false);
        show_page(PreviewPage::DICTATION);
    }
}

void goals_action(StudentGoalsAction action, void *)
{
    show_page(action == StudentGoalsAction::BACK ? PreviewPage::STUDENT : PreviewPage::WELCOME);
}

const StudentTransferPerson DEMO_TRANSFER_PEOPLE[] = {
    {"Alumno A Ejemplo Núñez Ibáñez", "3.º"}, {"Alumna B Demostración Gutiérrez Peña", "3.º"},
    {"Alumno C Prueba Hernández", "4.º"}, {"Alumno D", "4.º"}, {"Alumno E", "3.º"}, {"Alumno F", "3.º"},
    {"Alumno G", "4.º"}, {"Alumno H", "4.º"}, {"Alumno I", "3.º"}, {"Alumno J", "3.º"}};

void transfer_action(StudentTransferAction action, uint16_t index, uint32_t, void *)
{
    switch (action) {
    case StudentTransferAction::BACK: show_page(PreviewPage::STUDENT); break;
    case StudentTransferAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    case StudentTransferAction::SEND: student_transfer_show_result(true, "Enviaste 20 Áureos a Alumno A"); break;
    case StudentTransferAction::FINISHED: show_page(index != 0 ? PreviewPage::STUDENT : PreviewPage::TRANSFER); break;
    }
}

void achievements_action(StudentAchievementsAction action, void *)
{
    show_page(action == StudentAchievementsAction::BACK ? PreviewPage::STUDENT
                                                        : PreviewPage::WELCOME);
}

// ---- Teacher ----
void teacher_action(TeacherHomeAction action, void *)
{
    switch (action) {
    case TeacherHomeAction::ACTIVITIES: show_page(PreviewPage::ACT_LIST); break;
    case TeacherHomeAction::ACCOUNTS: show_page(PreviewPage::T_STUDENTS); break;
    case TeacherHomeAction::FINANCES: show_page(PreviewPage::FINANCE); break;
    case TeacherHomeAction::NFC: show_page(PreviewPage::NFC); break;
    case TeacherHomeAction::OTA: show_page(PreviewPage::OTA); break;
    case TeacherHomeAction::STORAGE: show_page(PreviewPage::STORAGE); break;
    case TeacherHomeAction::SETTINGS: show_page(PreviewPage::SETTINGS); break;
    case TeacherHomeAction::DEV_TOOLS: show_page(PreviewPage::DEV); break;
    case TeacherHomeAction::EDIT_DATA: show_page(PreviewPage::EDIT_DATA); break;
    case TeacherHomeAction::NOTIFICATIONS:
        set_preview_status("Notificaciones: aviso de ejemplo");
        break;
    case TeacherHomeAction::LOGOUT: show_page(PreviewPage::WELCOME); break;
    }
}

void students_action(TeacherStudentsAction action, size_t, void *)
{
    switch (action) {
    case TeacherStudentsAction::BACK: show_page(PreviewPage::TEACHER); break;
    case TeacherStudentsAction::ADD_STUDENT: show_page(PreviewPage::T_STUDENT_ADD); break;
    case TeacherStudentsAction::EDIT_STUDENT: show_page(PreviewPage::T_STUDENT_EDIT); break;
    case TeacherStudentsAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    }
}

void student_form_action(TeacherStudentFormAction action, void *)
{
    if (action == TeacherStudentFormAction::TIMEOUT) { show_page(PreviewPage::WELCOME); return; }
    if (action != TeacherStudentFormAction::BACK)
        set_preview_status("Alumno de ejemplo: no se guarda ni se borra nada");
    show_page(PreviewPage::T_STUDENTS);
}

void activity_list_action(TeacherActivityListAction action, uint16_t, void *)
{
    switch (action) {
    case TeacherActivityListAction::BACK: show_page(PreviewPage::TEACHER); break;
    case TeacherActivityListAction::NEW_ACTIVITY: show_page(PreviewPage::ACT_WIZARD); break;
    case TeacherActivityListAction::OPEN_ACTIVITY: show_page(PreviewPage::ACT_CHARGE); break;
    case TeacherActivityListAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    }
}

void activity_wizard_action(TeacherActivityWizardAction action, uint16_t, uint32_t, void *)
{
    switch (action) {
    case TeacherActivityWizardAction::BACK: show_page(PreviewPage::ACT_LIST); break;
    case TeacherActivityWizardAction::SAVED:
        show_page(PreviewPage::ACT_LIST);
        set_preview_status("Actividad de ejemplo: no se guarda nada");
        break;
    case TeacherActivityWizardAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    }
}

void activity_charge_action(TeacherActivityChargeAction action, uint16_t, void *)
{
    switch (action) {
    case TeacherActivityChargeAction::BACK: show_page(PreviewPage::ACT_LIST); break;
    case TeacherActivityChargeAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    case TeacherActivityChargeAction::CHARGED:
        set_preview_status("Cobro de ejemplo: no se modifica ningún saldo");
        break;
    case TeacherActivityChargeAction::FINISH:
    case TeacherActivityChargeAction::CANCEL:
    case TeacherActivityChargeAction::REMOVE:
        set_preview_status("Actividad de ejemplo: no se guarda nada");
        break;
    }
}

void finance_action(TeacherFinanceAction action, uint8_t student, void *)
{
    switch (action) {
    case TeacherFinanceAction::ENTRY:
        movement_student = student;
        movement_group = 0;
        show_page(PreviewPage::ENTRY);
        break;
    case TeacherFinanceAction::EXIT:
        movement_student = student;
        movement_group = 0;
        show_page(PreviewPage::EXIT);
        break;
    case TeacherFinanceAction::GIVE_MANY:
        movement_group = student;
        show_page(PreviewPage::ENTRY);
        break;
    case TeacherFinanceAction::BACK: show_page(PreviewPage::TEACHER); break;
    case TeacherFinanceAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    case TeacherFinanceAction::OPEN_MOVEMENTS: show_page(PreviewPage::MOVEMENTS); break;
    }
}

void movements_action(TeacherMovementsAction action, void *)
{
    switch (action) {
    case TeacherMovementsAction::BACK: show_page(PreviewPage::FINANCE); break;
    case TeacherMovementsAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    case TeacherMovementsAction::EXPORT:
        set_preview_status("Exportar: no disponible en la vista previa");
        break;
    }
}

void nfc_action(TeacherNfcAction action, uint8_t, void *)
{
    switch (action) {
    case TeacherNfcAction::BACK: show_page(PreviewPage::TEACHER); break;
    case TeacherNfcAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    default: set_preview_status("Tarjeta NFC de ejemplo: no se lee ni se guarda nada"); break;
    }
}

// ---- System ----
void settings_action(SystemSettingsAction action, void *)
{
    switch (action) {
    case SystemSettingsAction::BACK: show_page(PreviewPage::TEACHER); break;
    case SystemSettingsAction::OPEN_WIFI: show_page(PreviewPage::WIFI); break;
    case SystemSettingsAction::OPEN_STORAGE: show_page(PreviewPage::STORAGE); break;
    case SystemSettingsAction::OPEN_TIME: show_page(PreviewPage::TIME); break;
    case SystemSettingsAction::TOGGLE_THEME:
        set_light_theme(!light_theme());
        show_page(PreviewPage::SETTINGS);
        break;
    case SystemSettingsAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    }
}

void wifi_action(SystemWifiAction action, int32_t, void *)
{
    switch (action) {
    case SystemWifiAction::BACK:
    case SystemWifiAction::DONE: show_page(PreviewPage::SETTINGS); break;
    case SystemWifiAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    default: set_preview_status("Wi-Fi de ejemplo: no se conecta a ninguna red"); break;
    }
}

// Demo verifier: accepts any 8-digit code. The real firmware must verify the teacher password.
bool preview_verify_code(const char *code, void *)
{
    return code != nullptr && strlen(code) == 8;
}

void ota_action(SystemOtaAction action, void *)
{
    switch (action) {
    case SystemOtaAction::BACK: show_page(PreviewPage::TEACHER); break;
    case SystemOtaAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    default: set_preview_status("Actualización de ejemplo: no se descarga nada"); break;
    }
}

void storage_action(SystemStorageAction action, void *)
{
    switch (action) {
    case SystemStorageAction::BACK: show_page(PreviewPage::SETTINGS); break;
    case SystemStorageAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    default: set_preview_status("Almacenamiento de ejemplo: no se revisa nada"); break;
    }
}

void time_action(SystemTimeAction action, const SystemTimeValues *, void *)
{
    switch (action) {
    case SystemTimeAction::BACK: show_page(PreviewPage::SETTINGS); break;
    case SystemTimeAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    default: set_preview_status("Hora de ejemplo: no cambia el reloj real"); break;
    }
}

// ---- Modificar datos: records come from the card when it has data, else from demo values ----
uint8_t edit_load(void *, uint16_t student, EditDataKind kind, EditDataRecord *out, uint8_t max)
{
    uint8_t n = 0;
    const roster::Roster *data = roster::data();
    if (use_real() && data != nullptr && student < data->student_count) {
        const roster::StudentData &st = data->students[student];
        if (kind == EditDataKind::FLUENCY) {
            for (size_t i = 0; i < data->measurement_count && i < roster::MAX_MEASUREMENTS && n < max; ++i) {
                int month = 0, day = 0;
                EditDataRecord &r = out[n++];
                r = {};
                if (parse_date(data->measurements[i].date, month, day))
                    snprintf(r.label, sizeof(r.label), "%02d %s", day, SHORT_MONTHS[month - 1]);
                else snprintf(r.label, sizeof(r.label), "Medici\xC3\xB3n %u", static_cast<unsigned>(i + 1));
                r.a = st.ppm[i];
            }
        } else if (kind == EditDataKind::DICTATION) {
            for (size_t i = 0; i < data->dictation_count && i < roster::MAX_DICTATIONS && n < max; ++i) {
                int month = 0, day = 0;
                EditDataRecord &r = out[n++];
                r = {};
                if (parse_date(data->dictations[i].date, month, day))
                    snprintf(r.label, sizeof(r.label), "%02d %s", day, SHORT_MONTHS[month - 1]);
                else snprintf(r.label, sizeof(r.label), "%s", data->dictations[i].label);
                r.a = st.errors[i];
                r.b = static_cast<int16_t>(data->dictations[i].words);
            }
        } else {
            for (uint8_t i = 0; i < st.reading_count && n < max; ++i) {
                EditDataRecord &r = out[n++];
                r = {};
                snprintf(r.label, sizeof(r.label), "Lectura %u (T%u)", static_cast<unsigned>(st.readings[i].number),
                         static_cast<unsigned>(st.readings[i].term));
                r.a = st.readings[i].score_x10[0];
                r.b = st.readings[i].score_x10[1];
                r.c = st.readings[i].score_x10[2];
                r.not_done = (r.a < 0 && r.b < 0 && r.c < 0) || (r.a == 0 && r.b == 0 && r.c == 0); // 0,0,0 = no realizada
                if (r.not_done) r.a = r.b = r.c = EDIT_NO_DATA;
            }
        }
        return n;
    }
    // Demo values (fictitious).
    static const struct { const char *label; int16_t a, b; } FLU[] = {{"02 oct", 58, 0}, {"09 oct", 72, 0}, {"16 oct", -1, 0}, {"23 oct", 90, 0}, {"30 oct", 104, 0}};
    static const struct { const char *label; int16_t a, b; } DIC[] = {{"03 nov", 5, 57}, {"12 nov", 10, 63}, {"17 nov", 9, 55}, {"23 nov", 23, 61}};
    static const struct { const char *label; int16_t a, b, c; } COM[] = {{"Lectura 1 (T1)", 30, 30, 30}, {"Lectura 2 (T1)", 25, 20, 15}, {"Lectura 3 (T1)", -1, -1, -1}, {"Lectura 4 (T2)", 30, 20, 30}};
    if (kind == EditDataKind::FLUENCY) {
        for (const auto &d : FLU) { if (n >= max) break; EditDataRecord &r = out[n++]; r = {}; snprintf(r.label, sizeof(r.label), "%s", d.label); r.a = d.a; }
    } else if (kind == EditDataKind::DICTATION) {
        for (const auto &d : DIC) { if (n >= max) break; EditDataRecord &r = out[n++]; r = {}; snprintf(r.label, sizeof(r.label), "%s", d.label); r.a = d.a; r.b = d.b; }
    } else {
        for (const auto &d : COM) {
            if (n >= max) break;
            EditDataRecord &r = out[n++];
            r = {};
            snprintf(r.label, sizeof(r.label), "%s", d.label);
            r.a = d.a; r.b = d.b; r.c = d.c;
            r.not_done = d.a < 0 && d.b < 0 && d.c < 0;
        }
    }
    return n;
}

bool edit_save(void *, uint16_t, EditDataKind, const EditDataRecord *, bool)
{
    set_preview_status("Correcci\xC3\xB3n de ejemplo: no se guarda en la tarjeta");
    return true;
}

void edit_action(EditDataAction action, void *)
{
    show_page(action == EditDataAction::BACK ? PreviewPage::TEACHER : PreviewPage::WELCOME);
}

void dev_action(SystemDevAction action, const SystemBackupSettings *, void *)
{
    switch (action) {
    case SystemDevAction::BACK: show_page(PreviewPage::TEACHER); break;
    case SystemDevAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    default: break; // maqueta: los respaldos y los ajustes no hacen nada ni se guardan
    }
}

// ---- Preview bar ----
void preview_page_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    const int count = static_cast<int>(PreviewPage::COUNT);
    int index = static_cast<int>(current_page) + static_cast<int>(delta);
    if (index < 0) index = count - 1;
    if (index >= count) index = 0;
    show_page(static_cast<PreviewPage>(index));
}

void preview_theme_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    set_light_theme(!light_theme());
    show_page(current_page);
}

lv_obj_t *create_nav_button(lv_obj_t *parent, const char *text, lv_coord_t x, intptr_t direction)
{
    lv_obj_t *button = create_button(parent, text, false);
    lv_obj_set_size(button, 112, 36);
    lv_obj_set_pos(button, x, 4);
    lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_GOLD_PALE), LV_PART_MAIN);
    lv_obj_set_style_border_color(button, lv_color_hex(COLOR_GOLD), LV_PART_MAIN);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != nullptr) {
        lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
        lv_obj_set_style_text_font(label, ui_body_font(), 0);
    }
    lv_obj_add_event_cb(button, preview_page_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(direction));
    return button;
}

void add_preview_controls(lv_obj_t *screen)
{
    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 800, 44);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *warning = create_label(bar, "PREVISUALIZACIÓN - SIN AUTENTICACIÓN REAL", COLOR_TEXT);
    lv_obj_set_width(warning, 410);
    lv_obj_set_style_text_font(warning, ui_body_font(), 0);
    lv_obj_align(warning, LV_ALIGN_LEFT_MID, 14, 0);

    lv_obj_t *theme = create_button(bar, light_theme() ? "Oscuro" : "Claro", false);
    lv_obj_set_size(theme, 112, 36);
    lv_obj_set_pos(theme, 428, 4);
    lv_obj_add_event_cb(theme, preview_theme_event, LV_EVENT_CLICKED, nullptr);

    create_nav_button(bar, "Anterior", 544, -1);
    create_nav_button(bar, "Siguiente", 672, 1);

    lv_obj_t *footer = lv_obj_create(screen);
    lv_obj_remove_style_all(footer);
    lv_obj_set_size(footer, 800, 28);
    lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(footer, lv_color_hex(COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(footer, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(footer, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_set_style_border_width(footer, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);
    preview_status = create_label(footer,
        "Solo datos visuales · sin autenticación ni servicios", COLOR_MUTED);
    lv_obj_set_style_text_font(preview_status, ui_body_font(), 0);
    lv_obj_align(preview_status, LV_ALIGN_LEFT_MID, 20, 0);
}

template <typename T, size_t N>
constexpr uint16_t count_of(const T (&)[N]) { return static_cast<uint16_t>(N); }

// Design samples: every chart screen has five looks, chosen with the "Muestra" button.
uint8_t fluency_sample = 1, dictation_sample = 1, comprehension_sample = 1;

struct SampleSwitch { PreviewPage page; uint8_t *value; };
SampleSwitch SAMPLE_SWITCHES[] = {{PreviewPage::FLUENCY, &fluency_sample},
                                  {PreviewPage::DICTATION, &dictation_sample},
                                  {PreviewPage::COMPREHENSION, &comprehension_sample}};

// Each student keeps the look they chose. The preview keeps it in RAM (lost on restart); the
// firmware will have to store it with the student.
uint8_t student_looks[256][3];

uint8_t look_key() { return use_real() ? real->selected->id : 0; }

void load_looks()
{
    for (uint8_t i = 0; i < 3; ++i) {
        const uint8_t saved = student_looks[look_key()][i];
        *SAMPLE_SWITCHES[i].value = saved != 0 ? saved : 1;
    }
}

void sample_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *item = static_cast<SampleSwitch *>(lv_event_get_user_data(event));
    if (item == nullptr) return;
    *item->value = static_cast<uint8_t>(*item->value % 5 + 1);
    student_looks[look_key()][item - SAMPLE_SWITCHES] = *item->value;
    show_page(item->page);
}

void add_sample_button(lv_obj_t *screen, PreviewPage page, lv_coord_t x)
{
    for (SampleSwitch &item : SAMPLE_SWITCHES) {
        if (item.page != page) continue;
        char text[24];
        // The five looks of every chart screen are a real option: "Visualizaci\xC3\xB3n N / 5".
        snprintf(text, sizeof(text), "Visualizaci\xC3\xB3n %u / 5", static_cast<unsigned>(*item.value));
        lv_obj_t *button = create_button(screen, text, true);
        lv_obj_set_size(button, 230, 44);
        lv_obj_set_pos(button, static_cast<lv_coord_t>(x - 50), 400);
        make_button_solid(button);
        lv_obj_add_event_cb(button, sample_event, LV_EVENT_CLICKED, &item);
    }
}

// ---- Configuración del alumno (demo: nada se guarda) ----
void student_settings_action(StudentSettingsAction action, void *)
{
    switch (action) {
    case StudentSettingsAction::BACK: show_page(PreviewPage::STUDENT); break;
    case StudentSettingsAction::PASSWORD: show_page(PreviewPage::STU_PASSWORD); break;
    case StudentSettingsAction::APPEARANCE: show_page(PreviewPage::STU_APPEARANCE); break;
    case StudentSettingsAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    }
}

// Solo en la demo: la contraseña actual de ejemplo es 11111111.
bool demo_verify_current(const char *digits, void *)
{
    return digits != nullptr && strcmp(digits, "11111111") == 0;
}

bool demo_save_new(const char *, void *) { return true; }

void student_password_action(StudentPasswordAction action, void *)
{
    show_page(action == StudentPasswordAction::TIMEOUT ? PreviewPage::WELCOME
                                                       : PreviewPage::STU_SETTINGS);
}

void student_appearance_action(StudentAppearanceAction action, void *)
{
    auto next_look = [](uint8_t index) {
        *SAMPLE_SWITCHES[index].value = static_cast<uint8_t>(*SAMPLE_SWITCHES[index].value % 5 + 1);
        student_looks[look_key()][index] = *SAMPLE_SWITCHES[index].value;
        show_page(PreviewPage::STU_APPEARANCE);
    };
    switch (action) {
    case StudentAppearanceAction::BACK: show_page(PreviewPage::STU_SETTINGS); break;
    case StudentAppearanceAction::TIMEOUT: show_page(PreviewPage::WELCOME); break;
    case StudentAppearanceAction::SET_LIGHT: set_light_theme(true); show_page(PreviewPage::STU_APPEARANCE); break;
    case StudentAppearanceAction::SET_DARK: set_light_theme(false); show_page(PreviewPage::STU_APPEARANCE); break;
    case StudentAppearanceAction::NEXT_LOOK_FLUENCY: next_look(0); break;
    case StudentAppearanceAction::NEXT_LOOK_DICTATION: next_look(1); break;
    case StudentAppearanceAction::NEXT_LOOK_COMPREHENSION: next_look(2); break;
    }
}

void build_page(PreviewPage page, lv_obj_t *screen)
{
    load_looks();
    switch (page) {
    case PreviewPage::WELCOME: create_welcome_screen(screen, {welcome_action, nullptr}); break;
    case PreviewPage::CARD_WAIT: create_card_wait_screen(screen, {card_wait_action, nullptr}); break;
    case PreviewPage::LOGIN:
        create_user_login_screen(screen, use_real() ? real->users : PREVIEW_USERS,
            use_real() ? static_cast<size_t>(real->count + 1) : count_of(PREVIEW_USERS),
            {preview_verify, preview_login_accepted, preview_login_locked, preview_login_back,
             nullptr});
        break;
    case PreviewPage::STUDENT: {
        const StudentHomeInfo info = {selected_name(), selected_grade(), "130"};
        create_student_home_screen(screen, info, {student_action, nullptr});
        break;
    }
    case PreviewPage::MY_ACCOUNT: {
        const StudentAccountInfo info = {selected_name(), selected_grade(), "130",
                                         DEMO_MOVEMENTS, count_of(DEMO_MOVEMENTS)};
        create_student_account_screen(screen, info, {account_action, nullptr});
        break;
    }
    case PreviewPage::ENTRY:
    case PreviewPage::EXIT: {
        const TeacherFinanceStudent *list = use_real() ? real->finance : DEMO_FINANCE_STUDENTS;
        const size_t total = use_real() ? real->count : count_of(DEMO_FINANCE_STUDENTS);
        const TeacherFinanceStudent &student = list[movement_student < total ? movement_student : 0];
        const bool group = movement_group > 0 && page == PreviewPage::ENTRY;
        snprintf(movement_group_name, sizeof(movement_group_name), "%u alumnos", static_cast<unsigned>(movement_group));
        const TeacherMovementInfo info = {page == PreviewPage::ENTRY, student.balance, 10000,
                                          group ? movement_group_name : student.name,
                                          static_cast<uint8_t>(group ? movement_group : 0)};
        create_teacher_movement_screen(screen, info, {movement_action, nullptr});
        break;
    }
    case PreviewPage::PROGRESS: {
        StudentProgressInfo info = {"85", "PPM", "Vas mejorando",
                                    "3", "errores", "\xC2\xA1Muy bien!",
                                    "7", "de 9 puntos", "\xC2\xA1Vas bien!"};
        if (use_real()) { // real values; no invented encouragement phrases
            info = {real->fluency_value[0] ? real->fluency_value : nullptr, "PPM", real->level_text,
                    real->dictation_value[0] ? real->dictation_value : nullptr, "errores", "",
                    real->comprehension_value[0] ? real->comprehension_value : nullptr, "de 9 puntos", ""};
        }
        create_student_progress_screen(screen, info, {progress_action, nullptr});
        break;
    }
    case PreviewPage::FLUENCY: {
        const StudentFluencyInfo info = use_real()
            ? StudentFluencyInfo{real->fluency_view, real->fluency_view_count, real->level_text, real->fluency_month_name,
                                 real->cut_near, real->cut_standard, fluency_sample, real->cut_advanced}
            : StudentFluencyInfo{DEMO_FLUENCY, 5, "Avanzado", "Noviembre", 60, 85, fluency_sample, 100};
        create_student_fluency_screen(screen, info, {fluency_action, nullptr});
        add_sample_button(screen, PreviewPage::FLUENCY, 596);
        break;
    }
    case PreviewPage::DICTATION: {
        const StudentDictationInfo info = use_real()
            ? StudentDictationInfo{real->dictation_view, real->dictation_view_count, real->dictation_month_name,
                                   real->grade_value[0] ? real->grade_value : nullptr, real->selected->grade, dictation_sample}
            : StudentDictationInfo{DEMO_DICTATION, 5, "Noviembre", "8.0", 3, dictation_sample};
        create_student_dictation_screen(screen, info, {dictation_action, nullptr});
        add_sample_button(screen, PreviewPage::DICTATION, 596);
        break;
    }
    case PreviewPage::COMPREHENSION: {
        const StudentComprehensionInfo info = use_real()
            ? StudentComprehensionInfo{real->reading_view, real->reading_view_count, real->term_name, comprehension_sample}
            : StudentComprehensionInfo{DEMO_COMPREHENSION, count_of(DEMO_COMPREHENSION), nullptr, comprehension_sample};
        create_student_comprehension_screen(screen, info, {comprehension_action, nullptr});
        add_sample_button(screen, PreviewPage::COMPREHENSION, 596);
        break;
    }
    case PreviewPage::GOALS: {
        const StudentGoalsInfo info = {DEMO_GOALS, count_of(DEMO_GOALS)};
        create_student_goals_screen(screen, info, {goals_action, nullptr});
        break;
    }
    case PreviewPage::ACHIEVEMENTS: {
        const StudentAchievementsInfo info = {DEMO_ACHIEVEMENTS, count_of(DEMO_ACHIEVEMENTS)};
        create_student_achievements_screen(screen, info, {achievements_action, nullptr});
        break;
    }
    case PreviewPage::TEACHER: create_teacher_home_screen(screen, {teacher_action, nullptr}); break;
    case PreviewPage::ACT_LIST: {
        const TeacherActivityListInfo info = {DEMO_ACTIVITIES, count_of(DEMO_ACTIVITIES)};
        create_teacher_activity_list_screen(screen, info, {activity_list_action, nullptr});
        break;
    }
    case PreviewPage::ACT_WIZARD: {
        const TeacherActivityWizardInfo info = {"Venta de galletas",
            use_real() ? real->wizard : DEMO_WIZARD_STUDENTS,
            use_real() ? static_cast<uint16_t>(real->count) : count_of(DEMO_WIZARD_STUDENTS), 20};
        create_teacher_activity_wizard_screen(screen, info, {activity_wizard_action, nullptr});
        break;
    }
    case PreviewPage::ACT_CHARGE: {
        const TeacherActivityChargeInfo info = {"Venta de galletas", "Activa - 20 min", 10,
                                                use_real() ? real->charge : DEMO_CHARGE_STUDENTS,
                                                use_real() ? static_cast<uint16_t>(real->count < 6 ? real->count : 6)
                                                           : count_of(DEMO_CHARGE_STUDENTS)};
        create_teacher_activity_charge_screen(screen, info, {activity_charge_action, nullptr});
        break;
    }
    case PreviewPage::T_STUDENTS: {
        const TeacherStudentsInfo info = {use_real() ? real->rows : DEMO_STUDENT_ROWS,
            use_real() ? static_cast<uint16_t>(real->count) : count_of(DEMO_STUDENT_ROWS), 30};
        create_teacher_students_screen(screen, info, {students_action, nullptr});
        break;
    }
    case PreviewPage::T_STUDENT_EDIT: {
        const TeacherStudentFormInfo info = {true, selected_name(),
                                             use_real() ? real->selected->grade : uint8_t(3), '\0',
                                             use_real() ? real->selected->id : uint8_t(1), "alumno_a_128.jpg",
                                             true, 30};
        create_teacher_student_form_screen(screen, info, {student_form_action, nullptr});
        break;
    }
    case PreviewPage::T_STUDENT_ADD: {
        const TeacherStudentFormInfo info = {false, "", 1, '\0', 1, "", false, 30};
        create_teacher_student_form_screen(screen, info, {student_form_action, nullptr});
        break;
    }
    case PreviewPage::FINANCE: {
        const TeacherFinanceInfo info = {0, use_real() ? real->finance : DEMO_FINANCE_STUDENTS,
            static_cast<uint8_t>(use_real() ? real->count : count_of(DEMO_FINANCE_STUDENTS)),
            DEMO_FINANCE_MOVEMENTS, count_of(DEMO_FINANCE_MOVEMENTS)};
        create_teacher_finance_screen(screen, info, {finance_action, nullptr});
        break;
    }
    case PreviewPage::TRANSFER: {
        StudentTransferInfo info;
        info.name = "Alumno A Ejemplo";
        info.grade = "4.º";
        info.balance = 155;
        info.people = DEMO_TRANSFER_PEOPLE;
        info.people_count = count_of(DEMO_TRANSFER_PEOPLE);
        create_student_transfer_screen(screen, info, {transfer_action, nullptr});
        break;
    }
    case PreviewPage::MOVEMENTS: {
        const TeacherMovementsInfo info = {use_real() ? real->finance : DEMO_FINANCE_STUDENTS,
            static_cast<uint8_t>(use_real() ? real->count : count_of(DEMO_FINANCE_STUDENTS)),
            DEMO_FINANCE_MOVEMENTS, count_of(DEMO_FINANCE_MOVEMENTS)};
        create_teacher_movements_screen(screen, info, {movements_action, nullptr});
        break;
    }
    case PreviewPage::NFC: {
        // The reader state is unknown here: the preview does not talk to the PN532.
        const TeacherNfcInfo info = {TeacherNfcReaderState::UNKNOWN, use_real() ? real->nfc : DEMO_NFC_STUDENTS,
            static_cast<uint8_t>(use_real() ? real->count : count_of(DEMO_NFC_STUDENTS))};
        create_teacher_nfc_screen(screen, info, {nfc_action, nullptr});
        break;
    }
    case PreviewPage::SETTINGS: {
        const SystemSettingsInfo info = {"Conectado a Red de ejemplo 1",
                                         "10 dic 2026 \xC2\xB7 09:15", !light_theme(),
                                         "1,2 GB usados de 8 GB"};
        create_system_settings_screen(screen, info, {settings_action, nullptr});
        break;
    }
    case PreviewPage::WIFI: {
        const SystemWifiInfo info = {DEMO_NETWORKS, count_of(DEMO_NETWORKS)};
        create_system_wifi_screen(screen, info, {wifi_action, nullptr});
        break;
    }
    case PreviewPage::OTA: {
        const SystemOtaInfo info = {"1.4.2", "1.5.0", SystemOtaStatus::UPDATE_AVAILABLE, false, 0,
                                    nullptr, "\xC3\x9Altima b\xC3\xBAsqueda: 10 dic 09:15"};
        create_system_ota_screen(screen, info, {ota_action, nullptr, preview_verify_code});
        break;
    }
    case PreviewPage::STORAGE: {
        const SystemStorageInfo info = {{true, 3072, 1229}, {true, 15500000, 11160000}, 48, 1236};
        create_system_storage_screen(screen, info, {storage_action, nullptr});
        break;
    }
    case PreviewPage::TIME: {
        SystemTimeInfo info = {};
        info.values = {2026, 12, 10, 9, 15, 2, true, SystemTimeSource::INTERNET};
        info.last_sync_text = "Hoy, 09:12";
        create_system_time_screen(screen, info, {time_action, nullptr});
        break;
    }
    case PreviewPage::EDIT_DATA: {
        EditDataSource source = {use_real() ? real->rows : DEMO_STUDENT_ROWS,
                                 use_real() ? static_cast<uint16_t>(real->count) : count_of(DEMO_STUDENT_ROWS),
                                 edit_load, edit_save, edit_action, nullptr};
        create_teacher_edit_data_screen(screen, source);
        break;
    }
    case PreviewPage::DEV: {
        // Datos de EJEMPLO ficticios; cada vez que se abre la pantalla alterna la variante.
        static bool defined_variant = false;
        defined_variant = !defined_variant;
        SystemDevInfo info = {};
        info.build_version = "1.4.2";
        info.build_date = "10 dic 2026 13:20";
        info.backup_count = defined_variant ? 9 : 0;
        if (defined_variant) {
            info.last_daily = "18 dic 2026 \xC2\xB7 20:00";
            info.last_result = "OK";
            info.last_result_ok = true;
            info.last_weekly = "13 dic 2026";
            info.settings = {true, 20, 0, true, 6, 20, 0};
        } else {
            info.last_daily = "Nunca";
            info.last_result = "Fall\xC3\xB3: microSD no disponible";
            info.last_result_ok = false;
            info.last_weekly = "Nunca";
            info.pending_text = "Pendiente: sin hora sincronizada";
            info.settings = {false, -1, -1, false, -1, -1, -1};
        }
        create_system_dev_screen(screen, info, {dev_action, nullptr});
        break;
    }
    case PreviewPage::STU_SETTINGS:
        create_student_settings_screen(screen, {student_settings_action, nullptr});
        break;
    case PreviewPage::STU_PASSWORD:
        create_student_password_screen(screen, {demo_verify_current, demo_save_new,
                                                student_password_action, nullptr});
        break;
    case PreviewPage::STU_APPEARANCE: {
        const StudentAppearanceInfo info = {!light_theme(),
            {SAMPLE_SWITCHES[0].value[0], SAMPLE_SWITCHES[1].value[0], SAMPLE_SWITCHES[2].value[0]}};
        create_student_appearance_screen(screen, info, {student_appearance_action, nullptr});
        break;
    }
    case PreviewPage::COUNT: break;
    }
}

// Memory diagnostics on UART0 (the CH343 port). Only numbers, never user data.
void report_memory(const char *stage, PreviewPage page)
{
    lv_mem_monitor_t monitor;
    lv_mem_monitor(&monitor);
    Serial0.printf("%s page=%u free=%u biggest=%u max_used=%u total=%u\n", stage,
                   static_cast<unsigned>(page), static_cast<unsigned>(monitor.free_size),
                   static_cast<unsigned>(monitor.free_biggest_size),
                   static_cast<unsigned>(monitor.max_used),
                   static_cast<unsigned>(monitor.total_size));
    Serial0.flush();
}

void show_page(PreviewPage page)
{
    if (page == PreviewPage::COUNT || page_locked) return;
    if (page == PreviewPage::WELCOME) { // session ended: menus start on their first page again
        reset_teacher_home_page();
        reset_teacher_finance_view();
        movement_student = 0;
        movement_group = 0;
    }
    if (page == PreviewPage::TEACHER) reset_teacher_finance_view();
    report_memory("open", page);
    current_page = page;
    lv_obj_t *screen = lv_obj_create(nullptr);
    build_page(page, screen);
    add_preview_controls(screen);
    refresh_button_contrast(screen);
    lv_scr_load(screen);
    if (active_screen != nullptr && active_screen != screen) lv_obj_del_async(active_screen);
    active_screen = screen;
    report_memory("done", page);
}

// ---- Screen capture progress ----
// Drawn on the top layer and created only after the screen has been copied, so it
// never appears in the captured image and stays visible while changing pages.
lv_obj_t *capture_box = nullptr;
lv_obj_t *capture_label = nullptr;
lv_obj_t *capture_bar = nullptr;
uint32_t capture_done_ms = 0;
lv_obj_t *photo_button = nullptr;
lv_obj_t *all_button = nullptr;

// File-name friendly names, in PreviewPage order.
const char *const PAGE_NAMES[] = {
    "bienvenida", "con_tarjeta", "login",
    "inicio_alumno", "mi_cuenta", "entrada", "salida", "progreso", "fluidez", "dictado", "comprension", "metas",
    "logros",
    "menu_maestro", "actividades", "nueva_actividad", "cobro_actividad", "alumnos",
    "editar_alumno", "agregar_alumno", "finanzas", "nfc", "configuracion", "wifi", "ota",
    "almacenamiento", "hora_fecha", "modificar_datos", "desarrollo", "movimientos", "transferir",
    "configuracion_alumno", "cambiar_contrasena", "apariencia"
};
constexpr int PAGE_COUNT = static_cast<int>(PreviewPage::COUNT);
static_assert(sizeof(PAGE_NAMES) / sizeof(PAGE_NAMES[0]) == PAGE_COUNT, "One name per page");

constexpr uint32_t BATCH_SETTLE_MS = 400; // Let the new page finish drawing.
constexpr uint8_t BATCH_ATTEMPTS = 2;
enum class BatchPhase : uint8_t { OFF, SHOW, SETTLE, WAIT };
BatchPhase batch_phase = BatchPhase::OFF;
int batch_index = 0;
uint8_t batch_attempt = 0;
bool batch_received = false;
bool batch_cancel = false;
uint32_t batch_phase_ms = 0;
PreviewPage batch_return_page = PreviewPage::WELCOME;
PreviewPage copied_page = PreviewPage::WELCOME;

void remove_capture_box()
{
    if (capture_box != nullptr) lv_obj_del(capture_box);
    capture_box = nullptr;
    capture_done_ms = 0;
}

void finish_batch(const char *message)
{
    batch_phase = BatchPhase::OFF;
    page_locked = false;
    show_page(batch_return_page);
    set_preview_status(message);
}

void batch_step()
{
    if (batch_phase == BatchPhase::OFF) return;
    lv_disp_trig_activity(nullptr); // No page may time out in the middle of the batch.
    switch (batch_phase) {
    case BatchPhase::SHOW:
        if (terminal_capture_busy() || capture_box != nullptr) return;
        if (batch_cancel) { finish_batch("Fotos detenidas"); return; }
        if (batch_index >= PAGE_COUNT) { finish_batch("Fotos de todas las pantallas listas"); return; }
        page_locked = false;
        show_page(static_cast<PreviewPage>(batch_index));
        page_locked = true;
        batch_phase_ms = millis();
        batch_phase = BatchPhase::SETTLE;
        break;
    case BatchPhase::SETTLE:
        if (millis() - batch_phase_ms < BATCH_SETTLE_MS) return;
        batch_received = false;
        if (terminal_capture_request(true)) batch_phase = BatchPhase::WAIT;
        break;
    case BatchPhase::WAIT: {
        if (terminal_capture_busy()) return;
        // The capture can finish between two timer ticks: read the result here.
        terminal_capture_ui::Snapshot result;
        terminal_capture_get_ui_snapshot(&result);
        if (result.state == terminal_capture_ui::State::RECEIVED) batch_received = true;
        remove_capture_box();
        terminal_capture_ui_dismiss();
        if (batch_received) {
            ++batch_index;
            batch_attempt = 0;
        } else if (++batch_attempt >= BATCH_ATTEMPTS) {
            finish_batch("No se pudo enviar: abre ESCUCHAR_CAPTURAS en la computadora");
            return;
        }
        batch_phase = BatchPhase::SHOW;
        break;
    }
    case BatchPhase::OFF: break;
    }
}

void all_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || batch_phase != BatchPhase::OFF ||
        terminal_capture_busy()) return;
    batch_return_page = current_page;
    batch_index = 0;
    batch_attempt = 0;
    batch_cancel = false;
    page_locked = true;
    batch_phase = BatchPhase::SHOW;
}

// Touching the progress bar stops a batch.
void capture_box_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if (batch_phase != BatchPhase::OFF) batch_cancel = true;
    else if (capture_done_ms != 0) capture_done_ms = millis() - 5000; // done: the timer closes it now
}

void photo_event(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) terminal_capture_request(true);
}

// Lives on the top layer, so it is available on every page.
void create_photo_button()
{
    photo_button = create_button(lv_layer_top(), "Foto", false);
    lv_obj_set_size(photo_button, 110, 34);
    lv_obj_align(photo_button, LV_ALIGN_BOTTOM_RIGHT, -6, -2);
    lv_obj_add_event_cb(photo_button, photo_event, LV_EVENT_CLICKED, nullptr);
    all_button = create_button(lv_layer_top(), "Todas", false);
    lv_obj_set_size(all_button, 110, 34);
    lv_obj_align(all_button, LV_ALIGN_BOTTOM_RIGHT, -122, -2);
    lv_obj_add_event_cb(all_button, all_event, LV_EVENT_CLICKED, nullptr);
}

void capture_progress_timer(lv_timer_t *)
{
    batch_step();
    if (capture_box == nullptr && !terminal_capture_busy() && batch_phase == BatchPhase::OFF) {
        lv_obj_clear_flag(photo_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(all_button, LV_OBJ_FLAG_HIDDEN);
    }
    terminal_capture_ui::Snapshot snapshot;
    if (!terminal_capture_get_ui_snapshot(&snapshot)) return;

    if (capture_box == nullptr) {
        capture_box = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(capture_box);
        lv_obj_set_size(capture_box, 800, 44);
        lv_obj_align(capture_box, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_bg_color(capture_box, lv_color_hex(COLOR_SURFACE), 0);
        lv_obj_set_style_bg_opa(capture_box, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(capture_box, lv_color_hex(COLOR_GOLD), 0);
        lv_obj_set_style_border_width(capture_box, 2, 0);
        lv_obj_clear_flag(capture_box, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(capture_box, capture_box_event, LV_EVENT_CLICKED, nullptr);
        capture_label = create_label(capture_box, "", COLOR_TEXT);
        lv_obj_set_style_text_font(capture_label, ui_body_font(), 0);
        lv_obj_align(capture_label, LV_ALIGN_LEFT_MID, 20, 0);
        capture_bar = lv_bar_create(capture_box);
        lv_obj_set_size(capture_bar, 380, 18);
        lv_obj_align(capture_bar, LV_ALIGN_RIGHT_MID, -20, 0);
        lv_bar_set_range(capture_bar, 0, 100);
        lv_obj_set_style_bg_color(capture_bar, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(capture_bar, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(capture_bar, lv_color_hex(COLOR_GOLD), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(capture_bar, LV_OPA_COVER, LV_PART_INDICATOR);
        terminal_capture_ui_view_ready(); // The transfer starts now.
    }

    const bool received = snapshot.state == terminal_capture_ui::State::RECEIVED;
    const bool failed = snapshot.state == terminal_capture_ui::State::ERROR;
    const uint8_t percent = terminal_capture_ui::percent(snapshot.confirmed_blocks);
    char text[64];
    if (received) snprintf(text, sizeof(text), "Captura lista");
    else if (failed) snprintf(text, sizeof(text), "No se pudo enviar la captura");
    else if (batch_phase != BatchPhase::OFF)
        snprintf(text, sizeof(text), "Foto %d de %d (toca para parar)", batch_index + 1, PAGE_COUNT);
    else snprintf(text, sizeof(text), "Enviando captura... %u %%", static_cast<unsigned>(percent));
    if (strcmp(lv_label_get_text(capture_label), text) != 0) lv_label_set_text(capture_label, text);
    lv_bar_set_value(capture_bar, received ? 100 : percent, LV_ANIM_OFF);

    if (!received && !failed) return;
    if (batch_phase != BatchPhase::OFF) { // No pause between pages.
        batch_received = received;
        remove_capture_box();
        terminal_capture_ui_dismiss();
        return;
    }
    if (capture_done_ms == 0) capture_done_ms = millis();
    if (millis() - capture_done_ms < 1200) return; // short notice; a tap closes it at once
    remove_capture_box();
    terminal_capture_ui_dismiss();
}

} // namespace

// Called by the capture just before copying the screen.
void preview_capture_about_to_copy()
{
    copied_page = current_page;
    if (photo_button != nullptr) lv_obj_add_flag(photo_button, LV_OBJ_FLAG_HIDDEN);
    if (all_button != nullptr) lv_obj_add_flag(all_button, LV_OBJ_FLAG_HIDDEN);
    remove_capture_box();
}

// Sent after the image, so the computer can name the file.
const char *preview_capture_page_name()
{
    static char name[40];
    const int index = static_cast<int>(copied_page);
    snprintf(name, sizeof(name), "PAGINA %02d_%s", index + 1, PAGE_NAMES[index]);
    return name;
}

void setup()
{
    Serial0.begin(115200);
    Serial.begin(diag_capture::SERIAL_BAUD_RATE); // Native USB: screen captures.
    board = std::make_shared<Board>();
    if (board == nullptr || !board->init() || !board->begin()) return;
    // EXIO5 (USB_SEL) LOW selects the native USB path, as in main.cpp.
    auto io_expander = board->getIO_ExpanderShared();
    auto io_expander_base = io_expander != nullptr ? io_expander->getBase() : nullptr;
    if (io_expander_base == nullptr || !io_expander_base->digitalWrite(5, LOW)) return;

    const esp_lv_adapter_config_t lvgl_config = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    if (esp_lv_adapter_init(&lvgl_config) != ESP_OK) return;
    const esp_lv_adapter_display_config_t display_config =
        ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(board->getLCD(), 800, 480, ESP_LV_ADAPTER_ROTATE_0);
    lv_display_t *display = esp_lv_adapter_register_display(&display_config);
    if (display == nullptr) return;
    const esp_lv_adapter_touch_config_t touch_config =
        ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(display, board->getTouch());
    if (esp_lv_adapter_register_touch(&touch_config) == nullptr) return;
    if (esp_lv_adapter_lock(-1) != ESP_OK) return;
    show_page(PreviewPage::WELCOME);
    create_photo_button();
    terminal_capture_init();
    lv_timer_create(capture_progress_timer, 100, nullptr);
    esp_lv_adapter_unlock();
    if (esp_lv_adapter_start() != ESP_OK) return;
    sd_manager.begin(io_expander); // Real students are read from the card in loop().
}

// Remote page control for tests: 'n' next, 'p' previous, 't' theme.
void loop()
{
    const int command = Serial0.read();
    if (command == 'n' || command == 'p' || command == 't') {
        if (esp_lv_adapter_lock(-1) == ESP_OK) {
            const int count = static_cast<int>(PreviewPage::COUNT);
            int index = static_cast<int>(current_page);
            if (command == 'n') index = (index + 1) % count;
            else if (command == 'p') index = (index + count - 1) % count;
            else set_light_theme(!light_theme());
            show_page(static_cast<PreviewPage>(index));
            esp_lv_adapter_unlock();
        }
    }
    // Once the card is ready, try to load the real roster (once; retried every 5 s on failure).
    static uint32_t next_roster_try_ms = 3000;
    static bool roster_done = false;
    if (!roster_done && !terminal_capture_busy() && millis() >= next_roster_try_ms) {
        if (sd_manager.isReady()) {
            if (roster::load() && real_build()) {
                roster_done = true;
                if (esp_lv_adapter_lock(-1) == ESP_OK) {
                    show_page(current_page);
                    set_preview_status("Datos reales de la microSD (nombres y notas); saldos y metas son de ejemplo");
                    esp_lv_adapter_unlock();
                }
            } else {
                Serial0.printf("roster: %s\n", roster::error()); // reason only, no personal data
            }
        }
        next_roster_try_ms = millis() + 5000;
    }
    terminal_capture_poll();
    delay(terminal_capture_busy() ? 1 : 20);
}
