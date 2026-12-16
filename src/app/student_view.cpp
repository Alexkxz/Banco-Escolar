#include "student_view.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <new>
#include <string.h>
#include <time.h>

#include "../services/student_directory.h"
#include "../storage/storage_manager.h"

namespace student_view {
namespace {

using banco_ui::StudentComprehensionRecord;
using banco_ui::StudentDictationRecord;
using banco_ui::StudentFluencyRecord;
using banco_ui::StudentGoal;
using banco_ui::StudentMovement;

constexpr size_t MAX_SHOWN_MOVEMENTS = 40;
constexpr size_t READ_CHUNK = 16;

const char *const SHORT_MONTHS[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                    "jul", "ago", "sep", "oct", "nov", "dic"};
const char *const LONG_MONTHS[] = {"Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio",
                                   "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"};
const char *const FLUENCY_LEVELS[] = {"Requiere apoyo", "Se acerca", "Est\xC3\xA1ndar", "Avanzado",
                                      "Sin niveles"};

// School table (first PPM of "Se acerca", "Estándar" and "Avanzado" by grade), used only when
// the card does not carry it.
const roster::FluencyCuts SCHOOL_CUTS[roster::MAX_GRADE + 1] = {
    {0, 0, 0}, {15, 35, 60}, {35, 60, 85}, {60, 85, 100}, {85, 100, 115}, {100, 115, 125}, {115, 125, 135}};

struct MovementText {
    char when[24];
    char reason[MOVEMENT_REASON_MAX_LENGTH + 1];
};

struct View {
    const student_directory::Student *student = nullptr;
    char balance[24] = "--";

    StudentMovement movements[MAX_SHOWN_MOVEMENTS];
    MovementText movement_text[MAX_SHOWN_MOVEMENTS];
    uint16_t movement_count = 0;
    MovementRecord chunk[READ_CHUNK];

    char date_label[roster::MAX_MEASUREMENTS][8];
    StudentFluencyRecord fluency[roster::MAX_MEASUREMENTS];
    StudentFluencyRecord fluency_view[roster::MAX_MEASUREMENTS];
    uint16_t fluency_key[roster::MAX_MEASUREMENTS];   // year*12+month
    uint16_t fluency_months[roster::MAX_MEASUREMENTS];
    uint8_t fluency_count = 0, fluency_view_count = 0, fluency_month_count = 0, fluency_month = 0;
    char fluency_month_name[16] = "";

    char dictation_label[roster::MAX_DICTATIONS][8];
    StudentDictationRecord dictation[roster::MAX_DICTATIONS];
    StudentDictationRecord dictation_view[roster::MAX_DICTATIONS];
    uint16_t dictation_key[roster::MAX_DICTATIONS];
    uint16_t dictation_months[roster::MAX_DICTATIONS];
    uint8_t dictation_count = 0, dictation_view_count = 0, dictation_month_count = 0, dictation_month = 0;
    char dictation_month_name[16] = "";

    char reading_label[roster::MAX_READINGS][12];
    StudentComprehensionRecord reading[roster::MAX_READINGS];
    StudentComprehensionRecord reading_view[roster::MAX_READINGS];
    uint8_t reading_term[roster::MAX_READINGS];
    uint8_t reading_count = 0, reading_view_count = 0;
    uint8_t terms[3];
    uint8_t term_count = 0, term = 0;
    char term_name[16] = "";

    roster::FluencyCuts cuts = {0, 0, 0};
    char level_text[24] = "Sin dato";
    char grade_value[8] = "";
    char fluency_value[8] = "";
    char dictation_value[8] = "";
    char comprehension_value[8] = "";

    StudentGoal goals[2];
    uint16_t goal_count = 0;
    char goal_text[2][4][72];  // level, current, goal, tip
};

View *s_view = nullptr;

bool parse_date(const char *iso, int &year, int &month, int &day)
{
    return iso != nullptr && sscanf(iso, "%d-%d-%d", &year, &month, &day) == 3 &&
           month >= 1 && month <= 12 && day >= 1 && day <= 31;
}

uint8_t fluency_level(uint16_t ppm, const roster::FluencyCuts &cuts)
{
    if (cuts.standard_from == 0 && cuts.near_standard_from == 0) return 4;  // no table
    if (cuts.advanced_from > 0 && ppm >= cuts.advanced_from) return 3;
    if (ppm >= cuts.standard_from) return 2;
    return ppm >= cuts.near_standard_from ? 1 : 0;
}

// Copies the records of the selected month; `step` moves it and `reset` goes to the latest.
template <typename Record>
void apply_month(const uint16_t *keys, const Record *all, uint8_t count, uint16_t *months, uint8_t &month_count,
                 uint8_t &month, Record *view, uint8_t &view_count, char *name, size_t name_size,
                 int step, bool reset)
{
    month_count = 0;
    for (uint8_t i = 0; i < count; ++i)
        if (month_count == 0 || months[month_count - 1] != keys[i]) months[month_count++] = keys[i];
    if (reset) month = month_count > 0 ? static_cast<uint8_t>(month_count - 1) : 0;
    if (step < 0 && month > 0) --month;
    if (step > 0 && month + 1 < month_count) ++month;
    view_count = 0;
    name[0] = '\0';
    if (month_count == 0) return;
    for (uint8_t i = 0; i < count; ++i)
        if (keys[i] == months[month]) view[view_count++] = all[i];
    snprintf(name, name_size, "%s", LONG_MONTHS[months[month] % 12]);
}

void fluency_month(int step, bool reset)
{
    View &v = *s_view;
    apply_month(v.fluency_key, v.fluency, v.fluency_count, v.fluency_months, v.fluency_month_count,
                v.fluency_month, v.fluency_view, v.fluency_view_count, v.fluency_month_name,
                sizeof(v.fluency_month_name), step, reset);
}

void dictation_month(int step, bool reset)
{
    View &v = *s_view;
    apply_month(v.dictation_key, v.dictation, v.dictation_count, v.dictation_months, v.dictation_month_count,
                v.dictation_month, v.dictation_view, v.dictation_view_count, v.dictation_month_name,
                sizeof(v.dictation_month_name), step, reset);
}

void apply_term(int step, bool reset)
{
    View &v = *s_view;
    v.term_count = 0;
    for (uint8_t t = 1; t <= 3; ++t)
        for (uint8_t i = 0; i < v.reading_count; ++i)
            if (v.reading_term[i] == t) { v.terms[v.term_count++] = t; break; }
    if (reset) v.term = v.term_count > 0 ? static_cast<uint8_t>(v.term_count - 1) : 0;
    if (step < 0 && v.term > 0) --v.term;
    if (step > 0 && v.term + 1 < v.term_count) ++v.term;
    v.reading_view_count = 0;
    snprintf(v.term_name, sizeof(v.term_name), "Trimestre");
    if (v.term_count == 0) return;
    const uint8_t term = v.terms[v.term];
    snprintf(v.term_name, sizeof(v.term_name), "Trimestre %u", static_cast<unsigned>(term));
    for (uint8_t i = 0; i < v.reading_count; ++i)
        if (v.reading_term[i] == term) v.reading_view[v.reading_view_count++] = v.reading[i];
}

void load_academic(const roster::Roster &data, const roster::StudentData &student)
{
    View &v = *s_view;
    const uint8_t grade = student.grade <= roster::MAX_GRADE ? student.grade : 0;
    v.cuts = data.cuts[grade].near_standard_from != 0 ? data.cuts[grade] : SCHOOL_CUTS[grade];

    v.fluency_count = 0;
    v.fluency_value[0] = '\0';
    snprintf(v.level_text, sizeof(v.level_text), "Sin dato");
    for (size_t i = 0; i < data.measurement_count && i < roster::MAX_MEASUREMENTS; ++i) {
        int year = 0, month = 0, day = 0;
        if (!parse_date(data.measurements[i].date, year, month, day)) continue;
        const uint8_t n = v.fluency_count++;
        v.fluency_key[n] = static_cast<uint16_t>(year * 12 + month - 1);
        snprintf(v.date_label[n], sizeof(v.date_label[n]), "%02d %s", day, SHORT_MONTHS[month - 1]);
        StudentFluencyRecord &record = v.fluency[n];
        record.date = v.date_label[n];
        record.missing = student.ppm[i] == roster::NO_DATA;
        record.ppm = record.missing ? 0 : static_cast<uint16_t>(student.ppm[i]);
        record.level = fluency_level(record.ppm, v.cuts);
        if (record.missing) continue;
        snprintf(v.fluency_value, sizeof(v.fluency_value), "%u", static_cast<unsigned>(record.ppm));
        snprintf(v.level_text, sizeof(v.level_text), "%s", FLUENCY_LEVELS[record.level]);
    }

    v.dictation_count = 0;
    v.dictation_value[0] = '\0';
    for (size_t i = 0; i < data.dictation_count && i < roster::MAX_DICTATIONS; ++i) {
        const roster::Dictation &source = data.dictations[i];
        const uint8_t n = v.dictation_count++;
        int year = 0, month = 0, day = 0;
        if (parse_date(source.date, year, month, day)) {
            snprintf(v.dictation_label[n], sizeof(v.dictation_label[n]), "%02d %s", day, SHORT_MONTHS[month - 1]);
            v.dictation_key[n] = static_cast<uint16_t>(year * 12 + month - 1);
        } else {
            snprintf(v.dictation_label[n], sizeof(v.dictation_label[n]), "%s", source.label);
            v.dictation_key[n] = n > 0 ? v.dictation_key[n - 1] : 0;  // undated: with the previous one
        }
        StudentDictationRecord &record = v.dictation[n];
        record.date = v.dictation_label[n];
        record.applied = student.errors[i] != roster::NO_DATA;
        record.errors = record.applied ? static_cast<uint8_t>(student.errors[i] > 255 ? 255 : student.errors[i]) : 0;
        record.words = static_cast<uint8_t>(source.words > 255 ? 255 : source.words);
        if (record.applied)
            snprintf(v.dictation_value, sizeof(v.dictation_value), "%u", static_cast<unsigned>(record.errors));
    }
    v.grade_value[0] = '\0';
    if (student.dictation_grade_x100 != roster::NO_DATA) {
        const int tenths = (student.dictation_grade_x100 + 5) / 10;
        snprintf(v.grade_value, sizeof(v.grade_value), "%d.%d", tenths / 10, tenths % 10);
    }

    v.reading_count = 0;
    v.comprehension_value[0] = '\0';
    for (uint8_t i = 0; i < student.reading_count && i < roster::MAX_READINGS; ++i) {
        const roster::Reading &source = student.readings[i];
        const uint8_t n = v.reading_count++;
        snprintf(v.reading_label[n], sizeof(v.reading_label[n]), "Lectura %u", static_cast<unsigned>(source.number));
        v.reading[n] = {v.reading_label[n], source.score_x10[0], source.score_x10[1], source.score_x10[2]};
        v.reading_term[n] = source.term;
        int total = 0;
        bool any = false;
        for (int k = 0; k < 3; ++k)
            if (source.score_x10[k] != roster::NO_DATA) { any = true; total += source.score_x10[k]; }
        if (any) snprintf(v.comprehension_value, sizeof(v.comprehension_value), "%d.%d", total / 10, total % 10);
    }

    fluency_month(0, true);
    dictation_month(0, true);
    apply_term(0, true);
}

void format_when(int64_t timestamp, char *out, size_t size)
{
    const time_t seconds = static_cast<time_t>(timestamp);
    struct tm local = {};
    if (seconds <= 0 || localtime_r(&seconds, &local) == nullptr) {
        snprintf(out, size, "Sin fecha");
        return;
    }
    snprintf(out, size, "%02d %s \xC2\xB7 %02d:%02d", local.tm_mday, SHORT_MONTHS[local.tm_mon % 12],
             local.tm_hour, local.tm_min);
}

void load_account(uint8_t id)
{
    View &v = *s_view;
    v.movement_count = 0;
    snprintf(v.balance, sizeof(v.balance), "--");
    StudentAccount account = {};
    const StorageResult result = storage_manager.getStudentAccount(id, account);
    if (result != StorageResult::STORAGE_OK && result != StorageResult::STORAGE_NOT_FOUND) return;
    snprintf(v.balance, sizeof(v.balance), "%lld",
             static_cast<long long>(result == StorageResult::STORAGE_OK ? account.balance : 0));

    // The file is oldest first: keep the newest ones in a ring, then list them newest first.
    size_t found = 0;
    for (size_t offset = 0;;) {
        size_t read = 0;
        if (storage_manager.readMovements(offset, v.chunk, READ_CHUNK, read) != StorageResult::STORAGE_OK || read == 0)
            break;
        offset += read;
        for (size_t i = 0; i < read; ++i) {
            const MovementRecord &source = v.chunk[i];
            if (source.student_id != id) continue;
            const size_t slot = found++ % MAX_SHOWN_MOVEMENTS;
            MovementText &text = v.movement_text[slot];
            format_when(source.timestamp, text.when, sizeof(text.when));
            snprintf(text.reason, sizeof(text.reason), "%s", source.reason[0] ? source.reason : "Movimiento");
            const int32_t amount = source.amount < 0 ? -source.amount : source.amount;
            v.movements[slot] = {nullptr, nullptr, source.type == StoredMovementType::EXIT ? -amount : amount};
        }
    }
    const size_t kept = found < MAX_SHOWN_MOVEMENTS ? found : MAX_SHOWN_MOVEMENTS;
    // Reorder newest first in place, keeping each row attached to its text.
    static StudentMovement ordered[MAX_SHOWN_MOVEMENTS];
    for (size_t i = 0; i < kept; ++i) {
        const size_t slot = (found - 1 - i) % MAX_SHOWN_MOVEMENTS;
        ordered[i] = {v.movement_text[slot].when, v.movement_text[slot].reason, v.movements[slot].amount};
    }
    memcpy(v.movements, ordered, kept * sizeof(StudentMovement));
    v.movement_count = static_cast<uint16_t>(kept);
}

void add_goal(const char *title, uint8_t percent)
{
    View &v = *s_view;
    const uint16_t n = v.goal_count++;
    v.goals[n] = {title, v.goal_text[n][0], v.goal_text[n][1], v.goal_text[n][2], percent, v.goal_text[n][3]};
}

// Fluency: the next level of the school table. Uses the latest measurement.
void add_fluency_goal()
{
    View &v = *s_view;
    if (v.fluency_value[0] == '\0' || (v.cuts.near_standard_from == 0 && v.cuts.standard_from == 0)) return;
    const uint16_t ppm = static_cast<uint16_t>(atoi(v.fluency_value));
    const uint8_t level = fluency_level(ppm, v.cuts);
    const uint16_t targets[] = {v.cuts.near_standard_from, v.cuts.standard_from, v.cuts.advanced_from};
    char (*text)[72] = v.goal_text[v.goal_count];
    if (level >= 3 || targets[level] == 0) {
        snprintf(text[0], 72, "Nivel actual: %s", FLUENCY_LEVELS[level]);
        snprintf(text[1], 72, "%u PPM", static_cast<unsigned>(ppm));
        snprintf(text[2], 72, "Meta cumplida");
        snprintf(text[3], 72, "\xC2\xA1Llegaste al nivel m\xC3\xA1s alto!");
        add_goal("Fluidez lectora", 100);
        return;
    }
    const uint16_t target = targets[level];
    snprintf(text[0], 72, "Nivel actual: %s \xC2\xB7 Sigue: %s", FLUENCY_LEVELS[level], FLUENCY_LEVELS[level + 1]);
    snprintf(text[1], 72, "%u / %u PPM", static_cast<unsigned>(ppm), static_cast<unsigned>(target));
    snprintf(text[2], 72, "Meta: %u PPM", static_cast<unsigned>(target));
    snprintf(text[3], 72, "\xC2\xA1Te faltan %u palabras por minuto!", static_cast<unsigned>(target - ppm));
    add_goal("Fluidez lectora", static_cast<uint8_t>(ppm * 100U / target));
}

// Dictation: bring the errors of the latest dictation down to the green band of the grade.
void add_dictation_goal(uint8_t grade)
{
    View &v = *s_view;
    if (grade < 1 || grade > 6) return;
    const StudentDictationRecord *latest = nullptr;
    for (uint8_t i = 0; i < v.dictation_count; ++i)
        if (v.dictation[i].applied && v.dictation[i].words > 0) latest = &v.dictation[i];
    if (latest == nullptr) return;
    const unsigned words = latest->words, errors = latest->errors;
    const unsigned allowed = words * banco_ui::DICTATION_CE_PERCENT[grade] / 100U;
    const bool met = errors <= allowed;
    char (*text)[72] = v.goal_text[v.goal_count];
    snprintf(text[0], 72, "\xC3\x9Altimo dictado: %u errores de %u palabras", errors, words);
    snprintf(text[1], 72, "%u error%s", errors, errors == 1 ? "" : "es");
    snprintf(text[2], 72, "Meta: m\xC3\xA1ximo %u", allowed);
    if (met) snprintf(text[3], 72, "\xC2\xA1Ya est\xC3\xA1s en el est\xC3\xA1ndar de tu grado!");
    else snprintf(text[3], 72, "\xC2\xA1Te falta evitar %u error%s!", errors - allowed, errors - allowed == 1 ? "" : "es");
    const unsigned span = words > allowed ? words - allowed : 1;
    const unsigned done = words > errors ? words - errors : 0;
    add_goal("Dictado", met ? 100 : static_cast<uint8_t>(done * 100U / span));
}

}  // namespace

bool open(uint8_t id)
{
    const student_directory::Student *student = student_directory::find(id);
    const roster::Roster *data = student_directory::records();
    if (student == nullptr || data == nullptr) return false;
    if (s_view == nullptr) {
        void *memory = heap_caps_calloc(1, sizeof(View), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (memory == nullptr) return false;
        s_view = new (memory) View();
    }
    const roster::StudentData *source = nullptr;
    for (size_t i = 0; i < data->student_count; ++i)
        if (data->students[i].id == id) source = &data->students[i];
    if (source == nullptr) return false;
    s_view->student = student;
    load_academic(*data, *source);
    load_account(id);
    s_view->goal_count = 0;
    add_fluency_goal();
    add_dictation_goal(student->grade);
    return true;
}

const char *balance_text() { return s_view != nullptr ? s_view->balance : "--"; }

banco_ui::StudentAccountInfo account()
{
    const View &v = *s_view;
    return {v.student->name, v.student->grade_text, v.balance, v.movements, v.movement_count};
}

banco_ui::StudentProgressInfo progress()
{
    const View &v = *s_view;
    return {v.fluency_value[0] ? v.fluency_value : nullptr, "PPM", v.level_text,
            v.dictation_value[0] ? v.dictation_value : nullptr, "errores", "",
            v.comprehension_value[0] ? v.comprehension_value : nullptr, "de 9 puntos", ""};
}

banco_ui::StudentFluencyInfo fluency(uint8_t sample)
{
    const View &v = *s_view;
    return {v.fluency_view, v.fluency_view_count, v.level_text, v.fluency_month_name,
            v.cuts.near_standard_from, v.cuts.standard_from, sample, v.cuts.advanced_from};
}

banco_ui::StudentDictationInfo dictation(uint8_t sample)
{
    const View &v = *s_view;
    return {v.dictation_view, v.dictation_view_count, v.dictation_month_name,
            v.grade_value[0] ? v.grade_value : nullptr, v.student->grade, sample};
}

banco_ui::StudentComprehensionInfo comprehension(uint8_t sample)
{
    const View &v = *s_view;
    return {v.reading_view, v.reading_view_count, v.term_name, sample};
}

banco_ui::StudentGoalsInfo goals()
{
    return {s_view->goals, s_view->goal_count};
}

void step_fluency_month(int step) { fluency_month(step, false); }
void step_dictation_month(int step) { dictation_month(step, false); }
void step_term(int step) { apply_term(step, false); }

}  // namespace student_view
