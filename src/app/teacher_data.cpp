#include "teacher_data.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../services/access_control.h"
#include "../services/card_registry.h"
#include "../services/roster_store.h"
#include "../services/student_directory.h"
#include "../storage/storage_manager.h"
#include "../storage/teacher_activity_store.h"
#include "../time/time_manager.h"
#include "../ui/shared/ui_theme.h"
#include "../ui/teacher/teacher_edit_data_screen.h"
#include "../ui/teacher/teacher_student_form_screen.h"
#include "teacher_activities.h"
#include "teacher_finance.h"
#include "teacher_host.h"
#include "teacher_notices.h"
#include "teacher_students.h"

namespace teacher_data {
namespace {

using banco_ui::EditDataKind;
using banco_ui::EditDataRecord;

constexpr size_t NUMBERS = roster_store::MAX_ID + 1;
constexpr uint8_t MAX_CODE_FAILURES = 5;
constexpr uint32_t CODE_LOCK_MS = 60000;
constexpr size_t MOVEMENT_CHUNK = 32;
const char *const SHORT_MONTHS[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                    "jul", "ago", "sep", "oct", "nov", "dic"};

enum class JobKind : uint8_t { ADD, UPDATE, REMOVE };
struct Job {
    JobKind kind;
    uint8_t id;
    uint8_t grade;
    char name[roster::NAME_BYTES];
};

uint8_t s_selected = 0;  // student of the form, 0 = new
Job s_job = {};
lv_timer_t *s_job_timer = nullptr;
lv_obj_t *s_busy = nullptr;
lv_obj_t *s_job_screen = nullptr;
char s_text[128] = "";  // message shown after a screen change
uint8_t s_code_failures = 0;
uint32_t s_locked_at = 0;
bool s_locked = false;

banco_ui::TeacherStudentRow *s_rows = nullptr;  // PSRAM; the edit screen keeps pointers into it
uint16_t s_row_count = 0;

void show_note(void *) { teacher_host::note(s_text); }

// ---- list numbers ----
// Numbers that belong to someone or left something behind: listed or removed students,
// movements and activity marks. false when that cannot be told.
bool numbers_with_history(bool (&used)[NUMBERS])
{
    if (!roster_store::read_retired(used)) return false;
    for (size_t i = 0; i < student_directory::count(); ++i) {
        const student_directory::Student *student = student_directory::at(i);
        if (student != nullptr && student->id < NUMBERS) used[student->id] = true;
    }
    if (!storage_manager.isReady() || !activity_store::load()) return false;

    auto *chunk = static_cast<MovementRecord *>(
        heap_caps_malloc(MOVEMENT_CHUNK * sizeof(MovementRecord), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (chunk == nullptr) return false;
    const size_t total = storage_manager.getMovementCount();
    bool ok = true;
    for (size_t offset = 0; ok && offset < total;) {
        size_t read = 0;
        ok = storage_manager.readMovements(offset, chunk, MOVEMENT_CHUNK, read) == StorageResult::STORAGE_OK && read > 0;
        for (size_t i = 0; ok && i < read; ++i)
            if (chunk[i].student_id < NUMBERS) used[chunk[i].student_id] = true;
        offset += read;
    }
    heap_caps_free(chunk);

    for (uint16_t i = 0; ok && i < activity_store::slot_count(); ++i) {
        const activity_store::Activity *activity = activity_store::slot(i);
        if (activity == nullptr) continue;
        for (uint32_t p = 0; p < activity->count; ++p)
            if (activity->participants[p].student_id < NUMBERS) used[activity->participants[p].student_id] = true;
    }
    return ok;
}

// The checks that are done per number: card, balance and record file.
bool number_is_clean(uint8_t id, bool &clean)
{
    clean = false;
    if (card_registry::is_linked(id)) return true;
    StudentAccount account = {};
    const StorageResult result = storage_manager.getStudentAccount(id, account);
    if (result == StorageResult::STORAGE_OK) return true;
    if (result != StorageResult::STORAGE_NOT_FOUND) return false;
    bool has_file = false;
    if (!roster_store::student_file_exists(id, has_file)) return false;
    clean = !has_file;
    return true;
}

// Lowest number that never was anybody's; 0 when there is none or it cannot be told.
uint8_t first_free_number(const bool (&used)[NUMBERS])
{
    for (uint8_t id = 1; id <= roster_store::MAX_ID; ++id) {
        if (used[id]) continue;
        bool clean = false;
        if (!number_is_clean(id, clean)) return 0;
        if (clean) return id;
    }
    return 0;
}

// ---- saving a student ----
// Every list built by position is now out of date.
bool refresh_lists()
{
    const bool ok = student_directory::reload();
    teacher_finance::reset();
    teacher_activities::reset();
    return ok;
}

// Returns the message to show; `done` is true when the list must be shown again.
const char *perform(const Job &job, bool &done)
{
    done = false;
    if (job.kind == JobKind::ADD) {
        bool used[NUMBERS];
        bool clean = false;
        if (!numbers_with_history(used) || (!used[job.id] && !number_is_clean(job.id, clean)))
            return "No se pudo revisar el historial del n\xC3\xBAmero. No se agreg\xC3\xB3";
        if (!clean) {
            const uint8_t other = first_free_number(used);
            if (other == 0) return "Ese n\xC3\xBAmero ya tiene historial. No se agreg\xC3\xB3";
            snprintf(s_text, sizeof(s_text), "El n\xC3\xBAmero %u ya tiene historial. Usa el %u",
                     static_cast<unsigned>(job.id), static_cast<unsigned>(other));
            return s_text;
        }
        if (!roster_store::add_student(job.id, job.name, job.grade)) return roster_store::error();
    } else if (job.kind == JobKind::UPDATE) {
        if (!roster_store::update_student(job.id, job.name, job.grade)) return roster_store::error();
    } else {
        if (!roster_store::remove_student(job.id)) return roster_store::error();
        access_control::clear_student_code(job.id);
    }
    done = true;
    // The number is never given again, so a link that stays behind can only be a dead card.
    const bool card_removed = job.kind != JobKind::REMOVE || card_registry::remove(job.id);
    if (!refresh_lists()) return "Guardado. Reinicia el equipo para ver el cambio";
    if (!card_removed) return "Alumno eliminado, pero su tarjeta no se pudo desvincular";
    return job.kind == JobKind::ADD ? "Alumno agregado"
           : job.kind == JobKind::UPDATE ? "Cambios guardados"
                                         : "Alumno eliminado. Su historial se conserva";
}

void run_job(lv_timer_t *timer)
{
    lv_timer_del(timer);
    s_job_timer = nullptr;
    bool done = false;
    const char *message = perform(s_job, done);
    if (s_busy != nullptr) lv_obj_del(s_busy);
    s_busy = nullptr;
    lv_disp_trig_activity(nullptr);  // the wait does not count as inactivity
    if (message != s_text) snprintf(s_text, sizeof(s_text), "%s", message);
    if (lv_scr_act() != s_job_screen) return;  // the session ended meanwhile
    if (done) teacher_host::go(teacher_host::View::STUDENTS);
    lv_async_call(show_note, nullptr);  // over the new screen; on failure the form keeps the data
}

// Shows "Guardando..." and does the work once it has been drawn.
void start_job()
{
    if (s_job_timer != nullptr) return;
    s_job_screen = lv_scr_act();
    s_busy = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_busy);
    lv_obj_set_size(s_busy, 800, 480);
    lv_obj_set_style_bg_color(s_busy, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_busy, LV_OPA_60, 0);
    lv_obj_add_flag(s_busy, LV_OBJ_FLAG_CLICKABLE);  // swallows taps
    lv_obj_t *label = banco_ui::create_label(s_busy, "Guardando...", 0xFFFFFF);
    lv_obj_set_style_text_font(label, banco_ui::ui_title_font(), 0);
    lv_obj_center(label);
    s_job_timer = lv_timer_create(run_job, 80, nullptr);
}

// ---- student form ----
void on_form_save(const char *name, uint8_t grade, uint8_t list_number, void *)
{
    if (s_job_timer != nullptr || name == nullptr) return;
    size_t length = strlen(name);
    while (length > 0 && name[length - 1] == ' ') --length;
    if (length == 0 || length >= sizeof(s_job.name)) {
        teacher_host::note("Escribe un nombre m\xC3\xA1s corto");
        return;
    }
    memcpy(s_job.name, name, length);
    s_job.name[length] = '\0';
    s_job.kind = s_selected == 0 ? JobKind::ADD : JobKind::UPDATE;
    s_job.id = s_selected == 0 ? list_number : s_selected;
    s_job.grade = grade;
    if (s_job.id < 1 || s_job.id > roster_store::MAX_ID) return;
    for (size_t i = 0; i < student_directory::count(); ++i) {
        const student_directory::Student *other = student_directory::at(i);
        if (other != nullptr && other->id != s_job.id && strcmp(other->name, s_job.name) == 0) {
            teacher_host::note("Ya hay un alumno con ese nombre");
            return;
        }
    }
    start_job();
}

bool on_verify_code(const char *digits, void *)
{
    if (!access_control::has_teacher_code()) {
        teacher_host::note("Primero guarda la clave del maestro");
        return false;
    }
    if (s_locked && millis() - s_locked_at < CODE_LOCK_MS) {
        teacher_host::note("Demasiados intentos. Espera un minuto");
        return false;
    }
    s_locked = false;
    if (access_control::verify_teacher_code(digits)) {
        s_code_failures = 0;
        return true;
    }
    if (++s_code_failures >= MAX_CODE_FAILURES) {
        s_code_failures = 0;
        s_locked = true;
        s_locked_at = millis();
        teacher_notices::add(notice_log::Type::TEACHER_LOCKOUT);
    }
    return false;
}

void on_form_action(banco_ui::TeacherStudentFormAction action, void *)
{
    switch (action) {
    case banco_ui::TeacherStudentFormAction::BACK: teacher_host::go(teacher_host::View::STUDENTS); break;
    case banco_ui::TeacherStudentFormAction::TIMEOUT: teacher_host::exit_session(); break;
    case banco_ui::TeacherStudentFormAction::DELETE_CONFIRMED:
        if (s_selected == 0 || s_job_timer != nullptr) break;
        {   // Sus Áureos quedarían sin dueño: primero se retiran.
            StudentAccount account = {};
            const StorageResult read = storage_manager.getStudentAccount(s_selected, account);
            if (read == StorageResult::STORAGE_OK && account.balance > 0) {
                teacher_host::note("Tiene saldo: retíralo en Finanzas antes de eliminarlo");
                break;
            }
            if (read != StorageResult::STORAGE_OK && read != StorageResult::STORAGE_NOT_FOUND) {
                teacher_host::note("No se pudo revisar su saldo. No se eliminó");
                break;
            }
        }
        s_job = {JobKind::REMOVE, s_selected, 0, ""};
        start_job();
        break;
    case banco_ui::TeacherStudentFormAction::RESET_CODE_CONFIRMED:
        if (s_selected == 0) break;
        if (access_control::clear_student_code(s_selected))
            teacher_host::note("Clave restablecida: la crear\xC3\xA1 al entrar");
        else
            teacher_host::note("No se pudo restablecer la clave");
        teacher_host::go(teacher_host::View::STUDENTS);
        break;
    case banco_ui::TeacherStudentFormAction::SAVED: break;  // on_form_save is used instead
    }
}

// ---- edit data ----
void format_date(const char *iso, char *out, size_t size)
{
    int year = 0, month = 0, day = 0;
    if (sscanf(iso, "%d-%d-%d", &year, &month, &day) == 3 && month >= 1 && month <= 12 && day >= 1 && day <= 31)
        snprintf(out, size, "%02d %s", day, SHORT_MONTHS[month - 1]);
    else
        snprintf(out, size, "%s", iso);
}

// Year in which the current school year started (it begins in August). Without a valid clock the
// 2026-2027 cycle is assumed.
int school_cycle_start_year()
{
    const time_t now = time(nullptr);
    struct tm local = {};
    if (now > 1700000000 && localtime_r(&now, &local) != nullptr)
        return local.tm_mon + 1 >= 8 ? local.tm_year + 1900 : local.tm_year + 1899;
    return 2026;
}

// "05 nov" -> AAAA-MM-DD. The year is the one of the current school year (Aug-Dec: the year it
// started; Jan-Jul: the next one).
bool iso_date(const char *label, char (&out)[11])
{
    const int day = atoi(label);
    const char *space = strchr(label, ' ');
    if (day < 1 || day > 31 || space == nullptr) return false;
    const int start_year = school_cycle_start_year();
    for (int month = 1; month <= 12; ++month) {
        if (strcmp(space + 1, SHORT_MONTHS[month - 1]) != 0) continue;
        snprintf(out, sizeof(out), "%04d-%02d-%02d", month >= 8 ? start_year : start_year + 1, month, day);
        return true;
    }
    return false;
}

const roster::StudentData *record_for_row(uint16_t row)
{
    const roster::Roster *records = student_directory::records();
    if (records == nullptr || s_rows == nullptr || row >= s_row_count) return nullptr;
    for (size_t i = 0; i < records->student_count; ++i)
        if (records->students[i].id == s_rows[row].list_number) return &records->students[i];
    return nullptr;
}

uint8_t on_load(void *, uint16_t row, EditDataKind kind, EditDataRecord *out, uint8_t max)
{
    const roster::StudentData *student = record_for_row(row);
    const roster::Roster *records = student_directory::records();
    if (student == nullptr || out == nullptr || max == 0) return 0;
    const size_t total = kind == EditDataKind::FLUENCY     ? records->measurement_count
                         : kind == EditDataKind::DICTATION ? records->dictation_count
                                                           : student->reading_count;
    uint8_t count = 0;
    for (size_t i = total > max ? total - max : 0; i < total && count < max; ++i) {
        EditDataRecord &record = out[count++];
        record = {};
        record.tag = static_cast<uint8_t>(i);
        if (kind == EditDataKind::FLUENCY) {
            format_date(records->measurements[i].date, record.label, sizeof(record.label));
            record.a = student->ppm[i];
        } else if (kind == EditDataKind::DICTATION) {
            const roster::Dictation &dictation = records->dictations[i];
            if (dictation.date[0] != '\0') format_date(dictation.date, record.label, sizeof(record.label));
            else snprintf(record.label, sizeof(record.label), "%s", dictation.label);
            record.a = student->errors[i];
            record.b = static_cast<int16_t>(dictation.words);
        } else {
            const roster::Reading &reading = student->readings[i];
            snprintf(record.label, sizeof(record.label), "Lectura %u (T%u)",
                     static_cast<unsigned>(reading.number), static_cast<unsigned>(reading.term));
            record.a = reading.score_x10[0];
            record.b = reading.score_x10[1];
            record.c = reading.score_x10[2];
        }
    }
    return count;
}

bool on_save(void *, uint16_t row, EditDataKind kind, const EditDataRecord *record, bool is_new)
{
    if (record == nullptr || record_for_row(row) == nullptr) return false;
    const uint8_t id = s_rows[row].list_number;
    const int index = is_new ? -1 : record->tag;
    bool ok = false;
    bool zeros = false;
    if (kind == EditDataKind::COMPREHENSION) {
        unsigned number = 0, term = 0;
        if (sscanf(record->label, "Lectura %u (T%u)", &number, &term) != 2) return false;
        const int16_t scores[3] = {record->a, record->b, record->c};
        // 0, 0, 0 means "not done" in the school files, the same as no score at all.
        zeros = !record->not_done && record->a == 0 && record->b == 0 && record->c == 0;
        const bool remove = record->not_done || zeros || (record->a < 0 && record->b < 0 && record->c < 0);
        if (remove && is_new) {
            teacher_host::note("Una lectura no realizada no se guarda");
            return false;
        }
        ok = roster_store::set_reading(id, static_cast<uint8_t>(term), static_cast<uint8_t>(number), scores, remove);
    } else {
        char date[11] = "";
        if (is_new && !iso_date(record->label, date)) return false;
        const char *new_date = is_new ? date : nullptr;
        if (kind == EditDataKind::FLUENCY)
            ok = roster_store::set_fluency(id, index, new_date, record->a);
        else
            ok = roster_store::set_dictation(id, index, new_date, static_cast<uint16_t>(record->b), record->a);
    }
    if (!ok) {
        teacher_host::note(roster_store::error());
        return false;
    }
    if (!student_directory::reload()) {
        teacher_host::note("Guardado. Reinicia el equipo para ver el cambio");
        return false;
    }
    if (zeros) teacher_host::note("0, 0, 0 cuenta como lectura no realizada");
    return true;
}

void on_edit_action(banco_ui::EditDataAction action, void *)
{
    if (action == banco_ui::EditDataAction::BACK) teacher_host::go(teacher_host::View::HOME);
    else teacher_host::exit_session();
}

}  // namespace

void select_student(uint8_t id) { s_selected = id; }

void create_form(lv_obj_t *screen)
{
    if (screen == nullptr) return;
    const student_directory::Student *student = s_selected != 0 ? student_directory::find(s_selected) : nullptr;
    if (!student_directory::ready() || (s_selected != 0 && student == nullptr)) {
        teacher_students::create(screen);
        return;
    }
    uint8_t number = s_selected;
    if (number == 0) {
        bool used[NUMBERS];
        if (numbers_with_history(used)) number = first_free_number(used);
    }
    banco_ui::TeacherStudentFormInfo info = {};
    info.editing = student != nullptr;
    info.display_name = student != nullptr ? student->name : "";
    info.grade = student != nullptr ? student->grade : 1;
    info.group = '\0';  // the school files have no groups
    info.list_number = number != 0 ? number : 1;
    info.max_list_number = roster_store::MAX_ID;
    info.real = true;
    info.photo = student != nullptr ? student->photo : nullptr;
    info.has_pin = student != nullptr && access_control::has_student_code(student->id);
    const banco_ui::TeacherStudentFormActions actions = {on_form_action, nullptr, on_verify_code, on_form_save};
    info.card_linked = s_selected != 0 && card_registry::is_linked(s_selected);
    banco_ui::create_teacher_student_form_screen(screen, info, actions);
    banco_ui::refresh_button_contrast(screen);
}

void create_edit_data(lv_obj_t *screen)
{
    if (screen == nullptr) return;
    if (s_rows == nullptr)
        s_rows = static_cast<banco_ui::TeacherStudentRow *>(heap_caps_calloc(
            roster::MAX_STUDENTS, sizeof(banco_ui::TeacherStudentRow), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    s_row_count = 0;
    for (size_t i = 0; s_rows != nullptr && i < student_directory::count() && s_row_count < roster::MAX_STUDENTS; ++i) {
        const student_directory::Student *student = student_directory::at(i);
        if (student == nullptr) continue;
        s_rows[s_row_count++] = {student->name, student->grade_text, student->id, false};
    }

    banco_ui::EditDataSource source = {};
    source.students = s_rows;
    source.student_count = s_row_count;
    source.load = on_load;
    source.save = on_save;
    source.action = on_edit_action;
    // The calendar opens at today, or at the last measurement while the clock is not set.
    const roster::Roster *records = student_directory::records();
    struct tm now = {};
    if (time_manager.isSynchronized() && time_manager.getLocalTime(now)) {
        source.start_month = static_cast<uint8_t>(now.tm_mon + 1);
    } else if (records != nullptr && records->measurement_count > 0) {
        const char *last = records->measurements[records->measurement_count - 1].date;
        if (strlen(last) == 10) source.start_month = static_cast<uint8_t>(atoi(last + 5));
    }
    if (records != nullptr && records->measurement_count > 0)
        source.start_term = records->measurements[records->measurement_count - 1].term;
    banco_ui::create_teacher_edit_data_screen(screen, source);

    if (s_row_count == 0) teacher_host::note("La lista de alumnos a\xC3\xBAn no est\xC3\xA1 lista");
}

void reset()
{
    s_selected = 0;
    if (s_job_timer != nullptr) lv_timer_del(s_job_timer);
    s_job_timer = nullptr;
    if (s_busy != nullptr) lv_obj_del(s_busy);
    s_busy = nullptr;
}

}  // namespace teacher_data
