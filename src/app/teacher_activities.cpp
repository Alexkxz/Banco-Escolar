#include "teacher_activities.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <new>
#include <string.h>
#include <time.h>

#include "../services/activity_fields.h"
#include "../services/student_directory.h"
#include "../storage/storage_manager.h"
#include "../storage/teacher_activity_store.h"
#include "../time/time_manager.h"
#include "../ui/teacher/teacher_activity_charge_screen.h"
#include "../services/rubric_links.h"
#include "../ui/teacher/teacher_activity_list_screen.h"
#include "../ui/teacher/teacher_activity_wizard_screen.h"
#include "../ui/teacher/evaluation_model.h"
#include "teacher_evaluation.h"
#include "teacher_host.h"

// Money rule: a student is paid or charged at most once per activity.
//  1. The participant is saved as PENDING, with the id the movement is going to take.
//  2. The movement is applied (storage_manager journals it and finishes it after a power cut).
//  3. The participant is saved as DONE.
// A participant left in PENDING is settled by looking for that movement (same id, student,
// amount and reason), only while storage is healthy. Until then there is no button for it.
namespace teacher_activities {
namespace {

using activity_store::Activity;
using activity_store::Kind;
using activity_store::Mark;
using activity_store::Participant;
using activity_store::Status;
using banco_ui::TeacherActivityChargeAction;
using banco_ui::TeacherActivityListAction;
using banco_ui::TeacherActivityStatus;
using banco_ui::TeacherActivityWizardAction;

// Sin limite de actividades. Los alumnos se identifican con un numero de 1 byte (1..255): ese es el tope.
constexpr uint16_t MAX_PEOPLE = 255;
constexpr uint16_t DEFAULT_MINUTES = 20;
constexpr size_t REASON_BYTES = MOVEMENT_REASON_MAX_LENGTH + 1;

const char *const SHORT_MONTHS[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                    "jul", "ago", "sep", "oct", "nov", "dic"};

enum class Step : uint8_t { LIST, WIZARD, DETAIL };

// Lives in PSRAM; the screens keep pointers into it.
struct Data {
    // list
    banco_ui::TeacherActivityItem *items;  // PSRAM, tantas como actividades
    uint32_t *item_ids;
    char (*time_text)[40];
    uint16_t item_count;
    uint16_t item_capacity;
    // new activity
    banco_ui::TeacherActivityWizardStudent wizard[MAX_PEOPLE];
    uint16_t wizard_ids[MAX_PEOPLE];
    char wizard_names[MAX_PEOPLE][64];
    char wizard_initials[MAX_PEOPLE][12];
    uint16_t wizard_count;
    banco_ui::TeacherActivityWizardSubject wiz_subjects[banco_ui::EVAL_MAX_SUBJECTS];
    // students of one activity
    banco_ui::TeacherActivityChargeStudent rows[MAX_PEOPLE];
    char row_names[MAX_PEOPLE][64];
    char title[activity_store::NAME_BYTES];
    char detail_text[48];
    uint16_t row_count;
    // balances by student id, valid while no new movement exists
    uint32_t balance[256];
    bool balance_known[256];
    uint64_t balance_stamp;
    Activity work;  // copy being changed before it is saved
};

Data *s_data = nullptr;
Step s_step = Step::LIST;
TeacherActivityStatus s_tab = TeacherActivityStatus::ACTIVE;
uint32_t s_activity = 0;  // id shown in DETAIL
uint16_t s_page = 0;
char s_message[192] = "";  // shown once on the students screen

bool ensure_data()
{
    if (s_data != nullptr) return true;
    void *memory = heap_caps_calloc(1, sizeof(Data), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (memory == nullptr) return false;
    s_data = new (memory) Data();
    return true;
}

void show_note(void *text) { teacher_host::note(static_cast<const char *>(text)); }

// For problems found while a screen is being built: it is not the active one yet.
void note_later(const char *text) { lv_async_call(show_note, const_cast<char *>(text)); }

void set_message(const char *text) { snprintf(s_message, sizeof(s_message), "%s", text); }

bool clock_now(int64_t &now)
{
    struct tm local = {};
    if (!time_manager.isSynchronized() || !time_manager.getLocalTime(local)) return false;
    now = static_cast<int64_t>(time(nullptr));
    return true;
}

int64_t deadline_of(const Activity &activity)
{
    return activity.created_at + static_cast<int64_t>(activity.duration_minutes) * 60;
}

bool expired(const Activity &activity, int64_t now)
{
    return activity.duration_minutes > 0 && now >= deadline_of(activity);
}

uint32_t shown_balance(int64_t balance)
{
    if (balance <= 0) return 0;
    return balance > static_cast<int64_t>(UINT32_MAX) ? UINT32_MAX : static_cast<uint32_t>(balance);
}

// First letter of the first two words.
void make_initials(const char *name, char *out, size_t size)
{
    size_t used = 0;
    uint8_t letters = 0;
    bool start = true;
    for (const char *p = name; *p != '\0' && letters < 2; ++p) {
        if (*p == ' ') { start = true; continue; }
        if (!start) continue;
        start = false;
        size_t length = 1;
        while ((static_cast<uint8_t>(p[length]) & 0xC0) == 0x80) ++length;
        if (used + length + 1 > size) break;
        memcpy(out + used, p, length);
        used += length;
        ++letters;
    }
    out[used] = '\0';
}

void format_date(int64_t timestamp, char *out, size_t size)
{
    const time_t seconds = static_cast<time_t>(timestamp);
    struct tm local = {};
    if (seconds <= 0 || localtime_r(&seconds, &local) == nullptr) {
        snprintf(out, size, "Sin fecha");
        return;
    }
    struct tm now = {};
    const bool today = time_manager.isSynchronized() && time_manager.getLocalTime(now) &&
                       local.tm_year == now.tm_year && local.tm_yday == now.tm_yday;
    if (today)
        snprintf(out, size, "Hoy %02d:%02d", local.tm_hour, local.tm_min);
    else
        snprintf(out, size, "%02d %s %02d:%02d", local.tm_mday, SHORT_MONTHS[local.tm_mon % 12],
                 local.tm_hour, local.tm_min);
}

// ---- Store changes ----
// El texto del movimiento (se ve en Movimientos). Las actividades nuevas (con asignatura) usan solo su nombre,
// p. ej. "Matematicas 3", que ya lleva el numero. Las viejas (sin asignatura) conservan "(act. N)" con el id
// interno, porque sus movimientos ya guardados se reconocen por ese texto.
void reason_for(const Activity &activity, char (&out)[REASON_BYTES])
{
    if (activity.subject_id != 0)
        snprintf(out, sizeof(out), "%s", activity.name);
    else
        snprintf(out, sizeof(out), "%s (act. %lu)", activity.name, static_cast<unsigned long>(activity.id));
}

// Settles a PENDING participant and returns its mark afterwards.
Mark resolve(uint16_t slot, uint32_t person)
{
    const Activity *activity = activity_store::slot(slot);
    if (activity == nullptr || person >= activity->count) return Mark::PENDING;
    const Participant &participant = activity->participants[person];
    if (participant.mark != Mark::PENDING) return participant.mark;
    // Not ready: the journal of a failed write may still be waiting for a restart.
    if (!storage_manager.isReady()) return Mark::PENDING;

    const bool reward = activity->kind == Kind::REWARD;
    const int32_t amount = reward ? static_cast<int32_t>(activity->amount)
                                  : -static_cast<int32_t>(activity->amount);
    const StoredMovementType type = reward ? StoredMovementType::ENTRY : StoredMovementType::EXIT;
    char reason[REASON_BYTES];
    reason_for(*activity, reason);
    const uint64_t first = participant.movement_id;
    const uint64_t next = storage_manager.nextMovementId();
    // Ids are saved before anything is written, so ids from `next` on were never used.
    for (uint64_t id = first; id != 0 && id < next && id < first + 4; ++id) {
        MovementRecord record = {};
        const StorageResult result = storage_manager.getMovementById(id, record);
        if (result == StorageResult::STORAGE_NOT_FOUND) continue;
        if (result != StorageResult::STORAGE_OK) return Mark::PENDING;
        if (record.student_id != participant.student_id || record.amount != amount || record.type != type ||
            strcmp(record.reason, reason) != 0)
            continue;
        return activity_store::set_mark(slot, person, Mark::DONE, id) ? Mark::DONE : Mark::PENDING;
    }
    return activity_store::set_mark(slot, person, Mark::NONE, 0) ? Mark::NONE : Mark::PENDING;
}

// Settles what a power cut left pending. The time limit only warns: the teacher closes.
void maintain()
{
    for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
        const Activity *activity = activity_store::slot(slot);
        if (activity == nullptr) continue;
        for (uint32_t person = 0; person < activity->count; ++person)
            if (activity->participants[person].mark == Mark::PENDING) resolve(slot, person);
    }
}

// ---- Paying and charging ----
// Leaves the problem, if there is one, in s_message. Success is silent: the row shows it.
void move_money(uint32_t person)
{
    const int found = activity_store::find(s_activity);
    const Activity *activity = found < 0 ? nullptr : activity_store::slot(static_cast<uint16_t>(found));
    if (activity == nullptr || person >= activity->count) {
        set_message("No se encontr\xC3\xB3 la actividad. No se movi\xC3\xB3 nada.");
        return;
    }
    const uint16_t slot = static_cast<uint16_t>(found);
    const Participant &participant = activity->participants[person];
    if (participant.mark == Mark::DONE) {
        set_message("Ya estaba registrado. No se repiti\xC3\xB3.");
        return;
    }
    if (!storage_manager.isReady()) {
        set_message("No se movi\xC3\xB3 nada: el almacenamiento no est\xC3\xA1 disponible. Reinicia el equipo.");
        return;
    }
    if (participant.mark == Mark::PENDING) {
        const Mark mark = resolve(slot, person);
        if (mark != Mark::NONE) {
            set_message(mark == Mark::DONE ? "Ya estaba registrado. No se repiti\xC3\xB3."
                                           : "Hay un movimiento sin confirmar. Reinicia el equipo.");
            return;
        }
    }
    if (activity->status != Status::ACTIVE) {
        set_message("La actividad ya est\xC3\xA1 cerrada. No se movi\xC3\xB3 nada.");
        return;
    }
    int64_t now = 0;
    if (!clock_now(now)) {
        set_message("No se movi\xC3\xB3 nada: la hora no est\xC3\xA1 sincronizada.");
        return;
    }
    if (participant.student_id > 255) {
        set_message("El alumno no es v\xC3\xA1lido. No se movi\xC3\xB3 nada.");
        return;
    }
    const uint8_t id = static_cast<uint8_t>(participant.student_id);
    if (student_directory::find(id) == nullptr) {
        set_message("El alumno ya no est\xC3\xA1 en la lista. No se movi\xC3\xB3 nada.");
        return;
    }

    const bool reward = activity->kind == Kind::REWARD;
    const int64_t amount = activity->amount;
    StudentAccount account = {};
    StorageResult read = storage_manager.getStudentAccount(id, account);
    if (read == StorageResult::STORAGE_NOT_FOUND && reward)
        read = storage_manager.createAccountIfMissing(id, 0, account);
    if (read == StorageResult::STORAGE_NOT_FOUND || (read == StorageResult::STORAGE_OK && !reward &&
                                                     account.balance < amount)) {
        set_message("Saldo insuficiente. No se movi\xC3\xB3 nada.");
        return;
    }
    if (read != StorageResult::STORAGE_OK) {
        set_message("No se movi\xC3\xB3 nada: no se pudo leer la cuenta.");
        return;
    }

    char reason[REASON_BYTES];
    reason_for(*activity, reason);
    const uint64_t before = storage_manager.nextMovementId();
    if (!activity_store::set_mark(slot, person, Mark::PENDING, before)) {
        set_message("No se movi\xC3\xB3 nada: no se pudo guardar en la actividad.");
        return;
    }

    const bool cache_current = s_data->balance_stamp == before;
    StudentAccount updated = {};
    uint64_t movement = 0;
    const AccountMovementResult result = storage_manager.applyAccountMovement(
        id, reward ? amount : -amount, reward ? StoredMovementType::ENTRY : StoredMovementType::EXIT, reason,
        StoredRecordOrigin::TERMINAL, updated, &movement);
    if (result == AccountMovementResult::OK) {
        if (cache_current) {
            s_data->balance[id] = shown_balance(updated.balance);
            s_data->balance_known[id] = true;
            s_data->balance_stamp = storage_manager.nextMovementId();
        }
        if (!activity_store::set_mark(slot, person, Mark::DONE, movement))
            set_message("El movimiento S\xC3\x8D se hizo, pero no se pudo marcar aqu\xC3\xAD. No lo repitas.");
        return;
    }

    Serial.printf("[Actividades] Movimiento rechazado: %u\n", static_cast<unsigned>(result));
    s_data->balance_known[id] = false;
    switch (resolve(slot, person)) {
    case Mark::DONE: set_message("El movimiento S\xC3\x8D se registr\xC3\xB3. No lo repitas."); break;
    case Mark::NONE: set_message("No se guard\xC3\xB3 el movimiento. Revisa el saldo e intenta de nuevo."); break;
    case Mark::PENDING:
        set_message("No se pudo confirmar. Reinicia el equipo y revisa el saldo antes de repetirlo.");
        break;
    }
}

void close_activity(Status status)
{
    const int found = activity_store::find(s_activity);
    const Activity *activity = found < 0 ? nullptr : activity_store::slot(static_cast<uint16_t>(found));
    if (activity == nullptr || activity->status != Status::ACTIVE) return;
    int64_t now = 0;
    clock_now(now);  // without a clock the closing date stays empty
    if (!activity_store::set_status(static_cast<uint16_t>(found), status, now)) {
        set_message("No se pudo guardar. La actividad sigue activa.");
        return;
    }
    s_tab = status == Status::FINISHED ? TeacherActivityStatus::FINISHED : TeacherActivityStatus::CANCELLED;
    s_step = Step::LIST;
}

void delete_activity()
{
    const int found = activity_store::find(s_activity);
    if (found < 0) {
        s_step = Step::LIST;
        return;
    }
    const uint16_t slot = static_cast<uint16_t>(found);
    const uint32_t count = activity_store::slot(slot)->count;
    bool pending = false;
    for (uint32_t person = 0; person < count; ++person)
        if (resolve(slot, person) == Mark::PENDING) pending = true;
    if (pending) {
        set_message("No se elimin\xC3\xB3: hay un movimiento sin confirmar. Reinicia el equipo.");
        return;
    }
    if (!activity_store::erase(slot)) {
        set_message("No se pudo eliminar. La actividad sigue guardada.");
        return;
    }
    s_step = Step::LIST;
}

// ---- Screen actions ----
void redraw() { teacher_host::go(teacher_host::View::ACTIVITIES); }

void list_action(TeacherActivityListAction action, uint16_t index, void *)
{
    switch (action) {
    case TeacherActivityListAction::BACK:
        reset();
        teacher_host::go(teacher_host::View::HOME);
        break;
    case TeacherActivityListAction::NEW_ACTIVITY: {
        int64_t now = 0;
        teacher_evaluation::reload();  // las asignaturas salen de la tarjeta que esta puesta ahora
        const evaluation_rules::View view = teacher_evaluation::card_view();
        if (s_data == nullptr || !activity_store::load()) {
            teacher_host::note("Almacenamiento no disponible. Reinicia el equipo");
        } else if (!evaluation_rules::can_create_activity(view)) {
            teacher_host::note(evaluation_rules::view_message(view));
        } else if (!clock_now(now)) {
            teacher_host::note("La hora no est\xC3\xA1 sincronizada: no se puede crear");
        } else if (!student_directory::ready() || student_directory::count() == 0) {
            teacher_host::note("La lista de alumnos a\xC3\xBAn no est\xC3\xA1 lista");
        } else {
            s_step = Step::WIZARD;
            redraw();
        }
        break;
    }
    case TeacherActivityListAction::OPEN_ACTIVITY:
        if (s_data == nullptr || index >= s_data->item_count) break;
        s_activity = s_data->item_ids[index];
        s_tab = s_data->items[index].status;
        s_page = 0;
        s_step = Step::DETAIL;
        redraw();
        break;
    case TeacherActivityListAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

// Numero de la proxima actividad de una asignatura: el mayor que exista + 1 (si se borra la ultima, se reutiliza).
// El nombre guardado es "<Asignatura> <numero>" o "<Asignatura> <numero> · <nombre>".
uint16_t next_number_for(const char *subject)
{
    const size_t length = strlen(subject);
    uint16_t highest = 0;
    for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
        const Activity *activity = activity_store::slot(slot);
        if (activity == nullptr) continue;
        const char *name = activity->name;
        if (strncmp(name, subject, length) != 0 || name[length] != ' ') continue;
        const char *p = name + length + 1;
        if (*p < '0' || *p > '9') continue;
        unsigned number = 0;
        while (*p >= '0' && *p <= '9' && number < 60000) number = number * 10 + static_cast<unsigned>(*p++ - '0');
        if (*p != '\0' && *p != ' ') continue;
        if (number > highest) highest = static_cast<uint16_t>(number);
    }
    return static_cast<uint16_t>(highest + 1);
}

// snprintf puede cortar a la mitad de una letra con acento: quita el pedazo.
void trim_utf8(char *text)
{
    size_t n = strlen(text);
    size_t i = n;
    while (i > 0 && (static_cast<unsigned char>(text[i - 1]) & 0xC0) == 0x80) --i;
    if (i == 0) return;
    const unsigned char lead = static_cast<unsigned char>(text[i - 1]);
    const size_t need = lead < 0x80 ? 1 : ((lead >> 5) == 6 ? 2 : ((lead >> 4) == 14 ? 3 : 4));
    if (n - (i - 1) < need) text[i - 1] = '\0';
}

bool save_activity(const banco_ui::TeacherActivityWizardDraft &draft, void *)
{
    int64_t now = 0;
    if (s_data == nullptr || !activity_store::load() || !storage_manager.isReady()) {
        teacher_host::note("No se guard\xC3\xB3: almacenamiento no disponible");
        return false;
    }
    if (!clock_now(now)) {
        teacher_host::note("No se guard\xC3\xB3: la hora no est\xC3\xA1 sincronizada");
        return false;
    }
    if (!evaluation_rules::can_create_activity(teacher_evaluation::card_view())) {
        teacher_host::note("No se guard\xC3\xB3: no se pueden leer tus asignaturas en la microSD");
        return false;
    }
    Activity activity = {};
    activity.amount = draft.amount;
    activity.created_at = now;
    activity.duration_minutes = draft.minutes;
    activity.kind = draft.reward ? Kind::REWARD : Kind::CHARGE;
    activity.field = draft.field <= activity_fields::count() ? draft.field : 0;
    const char *subject = teacher_evaluation::subject_name(draft.subject);
    if (subject == nullptr) {
        teacher_host::note("No se guard\xC3\xB3: la asignatura ya no existe");
        return false;
    }
    activity.subject_id = teacher_evaluation::subject_id(draft.subject);
    activity.number = next_number_for(subject);
    if (draft.rubric != 0) {  // vinculo con el rubro (0 = sin vincular)
        activity.rubric_id = teacher_evaluation::linkable_rubric_id(draft.subject, draft.trimester, draft.rubric);
        if (activity.rubric_id == 0) {
            teacher_host::note("No se guard\xC3\xB3: el rubro no est\xC3\xA1 en la microSD. Reintenta o elige Sin vincular");
            return false;
        }
        activity.trimester = draft.trimester;
    }
    const uint16_t number = activity.number;
    if (draft.name != nullptr && draft.name[0] != '\0')
        snprintf(activity.name, sizeof(activity.name), "%s %u \xC2\xB7 %s", subject, static_cast<unsigned>(number), draft.name);
    else
        snprintf(activity.name, sizeof(activity.name), "%s %u", subject, static_cast<unsigned>(number));
    trim_utf8(activity.name);
    uint16_t ids[MAX_PEOPLE];
    uint32_t count = 0;
    for (uint16_t i = 0; i < s_data->wizard_count && i < draft.selected_total; ++i)
        if (draft.selected_flags[i] != 0 && count < MAX_PEOPLE) ids[count++] = s_data->wizard_ids[i];
    if (count == 0 || activity_store::create(activity, ids, count) < 0) {
        teacher_host::note("No se pudo guardar la actividad");
        return false;
    }
    s_tab = TeacherActivityStatus::ACTIVE;
    return true;
}

void wizard_action(TeacherActivityWizardAction action, uint16_t, uint32_t, void *)
{
    switch (action) {
    case TeacherActivityWizardAction::BACK:
    case TeacherActivityWizardAction::SAVED:
        s_step = Step::LIST;
        redraw();
        break;
    case TeacherActivityWizardAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

// Asignatura de una actividad: por su id; las viejas (sin id) por el nombre "<Asignatura> <numero>". -1 si no se sabe.
int subject_index_of(const Activity &activity)
{
    const uint8_t total = teacher_evaluation::subject_count();
    if (activity.subject_id != 0) {
        for (uint8_t i = 0; i < total; ++i)
            if (teacher_evaluation::subject_id(i) == activity.subject_id) return i;
        return -1;
    }
    int best = -1;
    size_t best_length = 0;
    for (uint8_t i = 0; i < total; ++i) {
        const char *name = teacher_evaluation::subject_name(i);
        const size_t length = name != nullptr ? strlen(name) : 0;
        if (length > best_length && strncmp(activity.name, name, length) == 0 && activity.name[length] == ' ') {
            best = i;
            best_length = length;
        }
    }
    return best;
}

int s_detail_subject = -1;  // asignatura de la actividad abierta (para el selector de rubro)

uint8_t detail_rubric_count(uint8_t trimester, void *)
{
    return s_detail_subject < 0 ? 0 : teacher_evaluation::rubric_count(static_cast<uint8_t>(s_detail_subject), trimester);
}

const char *detail_rubric_name(uint8_t trimester, uint8_t index, void *)
{
    return s_detail_subject < 0 ? nullptr
                                : teacher_evaluation::rubric_name(static_cast<uint8_t>(s_detail_subject), trimester, index);
}

banco_ui::RubricSource s_detail_source = {detail_rubric_count, detail_rubric_name, nullptr};

// El rubro de una asignatura es el de su actividad mas reciente que tenga uno.
void default_rubric(uint8_t subject, uint8_t *trimester, uint8_t *rubric, void *)
{
    if (!activity_store::load()) return;
    uint32_t newest = 0;
    for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
        const Activity *activity = activity_store::slot(slot);
        if (activity == nullptr || activity->rubric_id == 0 || activity->id <= newest) continue;
        if (subject_index_of(*activity) != subject) continue;
        if (!teacher_evaluation::rubric_position(subject, activity->rubric_id, *trimester, *rubric)) continue;
        newest = activity->id;
    }
}

// Cambio de rubro en espera de que el maestro elija "Solo esta" o "Todas" (cerrar no mueve ninguna).
struct PendingMove {
    uint32_t activity;
    uint8_t trimester, position;
    uint16_t others;  // 0: no hay nada en espera
};
PendingMove s_move = {};

// Otra actividad de la asignatura que "Todas" moveria junto con la elegida.
bool can_move(uint16_t slot, int selected, int subject, uint16_t old_rubric, uint16_t new_rubric)
{
    const Activity *other = activity_store::slot(slot);
    if (other == nullptr || slot == selected || subject_index_of(*other) != subject) return false;
    uint8_t trimester = 0, position = 0;
    const bool exists = teacher_evaluation::rubric_position(static_cast<uint8_t>(subject), other->rubric_id,
                                                            trimester, position);
    return rubric_links::movable(other->rubric_id, exists, old_rubric, new_rubric);
}

void apply_link(uint8_t trimester, uint8_t position, rubric_links::Choice choice)
{
    const int found = activity_store::find(s_activity);
    const Activity *activity = found < 0 ? nullptr : activity_store::slot(static_cast<uint16_t>(found));
    if (activity == nullptr || choice == rubric_links::Choice::CANCEL) return;
    const int subject = subject_index_of(*activity);
    if (subject < 0) {
        teacher_host::note("No se encontr\xC3\xB3 la asignatura de esta actividad");
        return;
    }
    uint16_t rubric_id = 0;
    if (position != 0) {
        rubric_id = teacher_evaluation::linkable_rubric_id(static_cast<uint8_t>(subject), trimester, position);
        if (rubric_id == 0) {
            teacher_host::note("El rubro no est\xC3\xA1 guardado en la microSD: no se vincul\xC3\xB3");
            return;
        }
    }
    const uint16_t subject_id = teacher_evaluation::subject_id(static_cast<uint8_t>(subject));
    const uint16_t old_rubric = activity->rubric_id;
    if (!activity_store::set_link(static_cast<uint16_t>(found), subject_id, trimester, rubric_id)) {
        set_message("No se pudo guardar el v\xC3\xADnculo con el rubro.");
        return;
    }
    for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
        if (!rubric_links::moves(choice, false, can_move(slot, found, subject, old_rubric, rubric_id))) continue;
        if (!activity_store::set_link(slot, subject_id, trimester, rubric_id)) {
            set_message("Algunas actividades no se pudieron vincular.");
            return;
        }
    }
}

// Elegir un rubro en una actividad: si hay otras que podrian acompanarla se pregunta antes de guardar.
void link_rubric(uint8_t trimester, uint8_t position)
{
    s_move = {};
    const int found = activity_store::find(s_activity);
    const Activity *activity = found < 0 ? nullptr : activity_store::slot(static_cast<uint16_t>(found));
    if (activity == nullptr) return;
    const int subject = subject_index_of(*activity);
    uint16_t others = 0;
    if (subject >= 0 && position != 0) {
        const uint16_t rubric_id =
            teacher_evaluation::linkable_rubric_id(static_cast<uint8_t>(subject), trimester, position);
        for (uint16_t slot = 0; rubric_id != 0 && slot < activity_store::slot_count(); ++slot)
            if (can_move(slot, found, subject, activity->rubric_id, rubric_id)) ++others;
    }
    if (others == 0)
        apply_link(trimester, position, rubric_links::Choice::ONLY_THIS);
    else
        s_move = {s_activity, trimester, position, others};
}

void answer_move(rubric_links::Choice choice)
{
    const PendingMove move = s_move;
    s_move = {};
    if (move.others != 0 && move.activity == s_activity) apply_link(move.trimester, move.position, choice);
}

void detail_action(TeacherActivityChargeAction action, uint16_t index, void *)
{
    switch (action) {
    case TeacherActivityChargeAction::BACK:
        s_step = Step::LIST;
        redraw();
        break;
    case TeacherActivityChargeAction::TIMEOUT: teacher_host::exit_session(); break;
    case TeacherActivityChargeAction::CHARGED:
        if (s_data == nullptr || index >= s_data->row_count) break;
        s_page = index / banco_ui::TEACHER_ACTIVITY_ROWS_PER_PAGE;
        move_money(index);
        lv_disp_trig_activity(nullptr);  // the writes take a while: restart the inactivity count
        redraw();
        break;
    case TeacherActivityChargeAction::FINISH:
        close_activity(Status::FINISHED);
        redraw();
        break;
    case TeacherActivityChargeAction::CANCEL:
        close_activity(Status::CANCELLED);
        redraw();
        break;
    case TeacherActivityChargeAction::REMOVE:
        delete_activity();
        redraw();
        break;
    case TeacherActivityChargeAction::LINK_RUBRIC:
        link_rubric(static_cast<uint8_t>(index >> 8), static_cast<uint8_t>(index & 0xFF));
        redraw();
        break;
    case TeacherActivityChargeAction::MOVE_ONLY:
        answer_move(rubric_links::Choice::ONLY_THIS);
        redraw();
        break;
    case TeacherActivityChargeAction::MOVE_ALL:
        answer_move(rubric_links::Choice::ALL);
        redraw();
        break;
    case TeacherActivityChargeAction::MOVE_CANCEL:
        answer_move(rubric_links::Choice::CANCEL);
        redraw();
        break;
    }
}

// ---- Screens ----
TeacherActivityStatus shown_status(Status status)
{
    switch (status) {
    case Status::ACTIVE: return TeacherActivityStatus::ACTIVE;
    case Status::FINISHED: return TeacherActivityStatus::FINISHED;
    default: return TeacherActivityStatus::CANCELLED;
    }
}

void create_list(lv_obj_t *screen)
{
    s_step = Step::LIST;
    s_message[0] = '\0';
    const char *problem = nullptr;
    banco_ui::TeacherActivityListInfo info = {};
    info.initial_tab = s_tab;
    if (s_data == nullptr) {
        problem = "No hay memoria para mostrar Actividades";
    } else {
        s_data->item_count = 0;
        if (!activity_store::load())
            problem = "Las actividades no est\xC3\xA1n disponibles. Revisa el almacenamiento";
        else if (activity_store::damaged_count() > 0)
            problem = "Hay actividades que no se pudieron leer";

        // Memoria para tantas actividades como existan (sin tope).
        uint16_t total = 0;
        for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot)
            if (activity_store::slot(slot) != nullptr) ++total;
        if (total > s_data->item_capacity) {
            heap_caps_free(s_data->items);
            heap_caps_free(s_data->item_ids);
            heap_caps_free(s_data->time_text);
            s_data->item_capacity = 0;
            s_data->items = static_cast<banco_ui::TeacherActivityItem *>(
                heap_caps_calloc(total, sizeof(banco_ui::TeacherActivityItem), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            s_data->item_ids = static_cast<uint32_t *>(
                heap_caps_calloc(total, sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            s_data->time_text = static_cast<char(*)[40]>(heap_caps_calloc(total, 40, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            if (s_data->items != nullptr && s_data->item_ids != nullptr && s_data->time_text != nullptr)
                s_data->item_capacity = total;
        }
        if (total > s_data->item_capacity) problem = "No hay memoria para mostrar todas las actividades";

        // Newest first.
        uint32_t last = UINT32_MAX;
        for (;;) {
            const Activity *next = nullptr;
            for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
                const Activity *activity = activity_store::slot(slot);
                if (activity != nullptr && activity->id < last && (next == nullptr || activity->id > next->id))
                    next = activity;
            }
            if (next == nullptr || s_data->item_count >= s_data->item_capacity) break;
            last = next->id;
            const uint8_t n = s_data->item_count++;
            char date[24];
            format_date(next->created_at, date, sizeof(date));
            int64_t list_now = 0;
            if (next->status == Status::ACTIVE && clock_now(list_now) && expired(*next, list_now))
                snprintf(s_data->time_text[n], sizeof(s_data->time_text[n]), "%s - tiempo terminado", date);
            else if (next->duration_minutes > 0)
                snprintf(s_data->time_text[n], sizeof(s_data->time_text[n]), "%s - %u min", date,
                         static_cast<unsigned>(next->duration_minutes));
            else
                snprintf(s_data->time_text[n], sizeof(s_data->time_text[n]), "%s - sin tiempo", date);
            uint16_t done = 0;
            for (uint32_t p = 0; p < next->count; ++p)
                if (next->participants[p].mark == Mark::DONE) ++done;
            s_data->item_ids[n] = next->id;
            s_data->items[n] = {next->name, s_data->time_text[n], static_cast<uint16_t>(next->count > 65535 ? 65535 : next->count), shown_status(next->status),
                                next->kind == Kind::REWARD, done};
        }
        info.items = s_data->items;
        info.count = s_data->item_count;
    }
    banco_ui::create_teacher_activity_list_screen(screen, info, {list_action, nullptr});
    if (problem != nullptr) note_later(problem);
}

bool create_wizard(lv_obj_t *screen)
{
    if (s_data == nullptr || !student_directory::ready()) return false;
    s_data->wizard_count = 0;
    for (size_t i = 0; i < student_directory::count() && s_data->wizard_count < MAX_PEOPLE; ++i) {
        const student_directory::Student *student = student_directory::at(i);
        if (student == nullptr || student->id == 0) continue;
        const uint16_t n = s_data->wizard_count++;
        s_data->wizard_ids[n] = student->id;
        snprintf(s_data->wizard_names[n], sizeof(s_data->wizard_names[n]), "%s", student->name);
        make_initials(student->name, s_data->wizard_initials[n], sizeof(s_data->wizard_initials[n]));
        s_data->wizard[n] = {s_data->wizard_names[n], s_data->wizard_initials[n], student->grade};
    }
    if (s_data->wizard_count == 0) return false;
    uint8_t subjects = teacher_evaluation::subject_count();
    if (subjects > banco_ui::EVAL_MAX_SUBJECTS) subjects = banco_ui::EVAL_MAX_SUBJECTS;
    for (uint8_t i = 0; i < subjects; ++i) {
        const char *name = teacher_evaluation::subject_name(i);
        s_data->wiz_subjects[i] = {name != nullptr ? name : "", teacher_evaluation::subject_color(i),
                                   next_number_for(name != nullptr ? name : ""), teacher_evaluation::subject_field(i),
                                   teacher_evaluation::subject_icon(i)};
    }
    banco_ui::TeacherActivityWizardInfo info = {s_data->wiz_subjects, subjects, s_data->wizard,
                                                s_data->wizard_count, DEFAULT_MINUTES};
    info.rubric_count = [](uint8_t subject, uint8_t trimester, void *) { return teacher_evaluation::rubric_count(subject, trimester); };
    info.rubric_name = [](uint8_t subject, uint8_t trimester, uint8_t index, void *) {
        return teacher_evaluation::rubric_name(subject, trimester, index);
    };
    info.rubric_default = default_rubric;
    banco_ui::TeacherActivityWizardActions actions = {wizard_action, nullptr, save_activity};
    banco_ui::create_teacher_activity_wizard_screen(screen, info, actions);
    return true;
}

bool create_detail(lv_obj_t *screen)
{
    if (s_data == nullptr || !activity_store::load()) return false;
    const int found = activity_store::find(s_activity);
    const Activity *activity = found < 0 ? nullptr : activity_store::slot(static_cast<uint16_t>(found));
    if (activity == nullptr) return false;

    const uint64_t stamp = storage_manager.nextMovementId();
    if (s_data->balance_stamp != stamp) {
        memset(s_data->balance_known, 0, sizeof(s_data->balance_known));
        s_data->balance_stamp = stamp;
    }
    const uint32_t shown = activity->count > MAX_PEOPLE ? MAX_PEOPLE : activity->count;
    for (uint32_t p = 0; p < shown; ++p) {
        const Participant &participant = activity->participants[p];
        const uint8_t id = participant.student_id > 255 ? 0 : static_cast<uint8_t>(participant.student_id);
        const student_directory::Student *student = student_directory::find(id);
        if (student != nullptr)
            snprintf(s_data->row_names[p], sizeof(s_data->row_names[p]), "%s", student->name);
        else
            snprintf(s_data->row_names[p], sizeof(s_data->row_names[p]), "Alumno %u", static_cast<unsigned>(id));
        if (!s_data->balance_known[id]) {
            StudentAccount account = {};
            const StorageResult result = storage_manager.getStudentAccount(id, account);
            if (result == StorageResult::STORAGE_OK || result == StorageResult::STORAGE_NOT_FOUND) {
                s_data->balance[id] = result == StorageResult::STORAGE_OK ? shown_balance(account.balance) : 0;
                s_data->balance_known[id] = true;
            }
        }
        const char *blocked = participant.mark == Mark::PENDING ? "Por confirmar"
            : student == nullptr ? "No inscrito"
            : !s_data->balance_known[id] ? "Sin lectura" : nullptr;
        s_data->rows[p] = {s_data->row_names[p], s_data->balance_known[id] ? s_data->balance[id] : 0,
                           participant.mark == Mark::DONE, blocked};
    }
    s_data->row_count = static_cast<uint16_t>(shown);

    snprintf(s_data->title, sizeof(s_data->title), "%s", activity->name);
    const bool closed = activity->status != Status::ACTIVE;
    int64_t now = 0;
    if (closed) {
        char date[24];
        format_date(activity->closed_at, date, sizeof(date));
        snprintf(s_data->detail_text, sizeof(s_data->detail_text), "%s - %s",
                 activity->status == Status::FINISHED ? "Finalizada" : "Cancelada", date);
    } else if (activity->duration_minutes == 0) {
        snprintf(s_data->detail_text, sizeof(s_data->detail_text), "Activa - sin tiempo");
    } else if (clock_now(now) && deadline_of(*activity) > now) {
        snprintf(s_data->detail_text, sizeof(s_data->detail_text), "Activa - quedan %lu min",
                 static_cast<unsigned long>((deadline_of(*activity) - now + 59) / 60));
    } else if (clock_now(now)) {
        snprintf(s_data->detail_text, sizeof(s_data->detail_text), "Activa - tiempo terminado");
    } else {
        snprintf(s_data->detail_text, sizeof(s_data->detail_text), "Activa - %u min",
                 static_cast<unsigned>(activity->duration_minutes));
    }

    banco_ui::TeacherActivityChargeInfo info = {};
    info.activity_name = s_data->title;
    info.detail_text = s_data->detail_text;
    info.amount = activity->amount;
    info.students = s_data->rows;
    info.student_count = s_data->row_count;
    info.reward = activity->kind == Kind::REWARD;
    info.closed = closed;
    s_detail_subject = subject_index_of(*activity);
    if (s_detail_subject >= 0) {
        info.rubric_source = &s_detail_source;
        uint8_t trimester = 0, position = 0;
        if (teacher_evaluation::rubric_position(static_cast<uint8_t>(s_detail_subject), activity->rubric_id, trimester, position)) {
            info.trimester = trimester;
            info.rubric = position;
        }
    }
    if (s_move.others != 0 && s_move.activity == s_activity && s_detail_subject >= 0) {
        static char target[64];
        banco_ui::rubric_link_text(&s_detail_source, s_move.trimester, s_move.position, target, sizeof(target));
        info.move_count = s_move.others;
        info.move_target = target;
    }
    info.page = s_page;
    info.message = s_message;
    banco_ui::create_teacher_activity_charge_screen(screen, info, {detail_action, nullptr});
    s_message[0] = '\0';  // the screen already copied it
    return true;
}

}  // namespace

bool take_time_notice()
{
    // Ultimos ids avisados (NVS), para no avisar dos veces tras un reinicio. Son los 16 mas recientes.
    static uint32_t warned[16];
    static bool warned_loaded = false;
    int64_t now = 0;
    if (!clock_now(now) || !storage_manager.isReady() || !activity_store::load()) return false;
    if (!warned_loaded) {
        warned_loaded = true;
        Preferences preferences;
        if (preferences.begin("banco_actwarn", true)) {
            if (preferences.getBytesLength("ids16") == sizeof(warned)) preferences.getBytes("ids16", warned, sizeof(warned));
            preferences.end();
        }
    }
    for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
        const Activity *activity = activity_store::slot(slot);
        if (activity == nullptr || activity->status != Status::ACTIVE || !expired(*activity, now)) continue;
        bool known = false;
        for (uint8_t i = 0; i < 16; ++i)
            if (warned[i] == activity->id) known = true;
        if (known) continue;
        memmove(warned + 1, warned, sizeof(warned) - sizeof(warned[0]));
        warned[0] = activity->id;
        Preferences preferences;
        if (preferences.begin("banco_actwarn", false)) {
            preferences.putBytes("ids16", warned, sizeof(warned));
            preferences.end();
        }
        return true;
    }
    return false;
}

void reset()
{
    s_step = Step::LIST;
    s_tab = TeacherActivityStatus::ACTIVE;
    s_activity = 0;
    s_page = 0;
    s_move = {};
    s_message[0] = '\0';
    if (s_data != nullptr) {
        memset(s_data->balance_known, 0, sizeof(s_data->balance_known));
        s_data->balance_stamp = 0;
    }
}

void create(lv_obj_t *screen)
{
    if (screen == nullptr) return;
    if (ensure_data() && activity_store::load()) maintain();
    if (s_step == Step::WIZARD && create_wizard(screen)) return;
    if (s_step == Step::DETAIL && create_detail(screen)) return;
    create_list(screen);
}

}  // namespace teacher_activities
