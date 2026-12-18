#include "teacher_finance.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <new>
#include <string.h>
#include <time.h>

#include "../services/student_directory.h"
#include "../storage/storage_manager.h"
#include "../time/time_manager.h"
#include "../ui/teacher/teacher_finance_screen.h"
#include "../ui/teacher/teacher_movement_screen.h"
#include "../ui/teacher/teacher_movements_screen.h"

namespace teacher_finance {
namespace {

using banco_ui::TeacherFinanceAction;
using banco_ui::TeacherMovementAction;
using banco_ui::TeacherMovementOutcome;
using banco_ui::TeacherMovementsAction;

constexpr size_t MAX_STUDENTS = roster::MAX_STUDENTS;
constexpr size_t MAX_MOVEMENTS = 400;  // newest ones shown
constexpr uint8_t MAX_LISTED_NAMES = 3;

const char *const SHORT_MONTHS[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                    "jul", "ago", "sep", "oct", "nov", "dic"};

// Lives in PSRAM; the screens keep pointers into it.
struct Data {
    banco_ui::TeacherFinanceStudent students[MAX_STUDENTS];
    char initials[MAX_STUDENTS][12];
    uint8_t ids[MAX_STUDENTS];
    uint8_t student_count;
    banco_ui::TeacherFinanceMovement movements[MAX_MOVEMENTS];
    MovementRecord records[MAX_MOVEMENTS];
    char dates[MAX_MOVEMENTS][24];
    uint16_t movement_count;
};

// The movement chosen in Finanzas. `armed` is cleared before the first write, so one choice
// can never be recorded twice.
struct Target {
    bool armed;
    bool entry;
    bool from_picking;  // chosen with "Dar a varios"
    uint8_t count;
    uint8_t index[MAX_STUDENTS];
};

Data *s_data = nullptr;
Target s_target = {};
char s_group_name[24];
// Reading every balance walks the account file once per student: do it only when something
// may have changed.
bool s_balances_valid = false;
uint64_t s_balances_stamp = 0;

void show_note(void *text) { teacher_host::note(static_cast<const char *>(text)); }

// For problems found while a screen is being built: it is not the active one yet.
void note_later(const char *text)
{
    lv_async_call(show_note, const_cast<char *>(text));
}

bool clock_ready()
{
    struct tm now = {};
    return time_manager.isSynchronized() && time_manager.getLocalTime(now);
}

uint32_t shown_balance(int64_t balance)
{
    if (balance <= 0) return 0;
    return balance > static_cast<int64_t>(UINT32_MAX) ? UINT32_MAX : static_cast<uint32_t>(balance);
}

bool ensure_data()
{
    if (s_data != nullptr) return true;
    void *memory = heap_caps_calloc(1, sizeof(Data), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (memory == nullptr) return false;
    s_data = new (memory) Data();
    return true;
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

// Returns nullptr when the list and balances are good; otherwise the list is left empty, so
// that no wrong balance is ever shown.
const char *load_students()
{
    if (!ensure_data()) return "No hay memoria para mostrar Finanzas";
    s_data->student_count = 0;
    if (!student_directory::ready()) return "La lista de alumnos a\xC3\xBAn no est\xC3\xA1 lista";
    if (!storage_manager.isReady()) return "Almacenamiento no disponible. Reinicia el equipo";

    const size_t count = student_directory::count() < MAX_STUDENTS ? student_directory::count() : MAX_STUDENTS;
    const uint64_t stamp = storage_manager.nextMovementId();
    const bool read_balances = !s_balances_valid || s_balances_stamp != stamp;
    s_balances_valid = false;
    for (size_t i = 0; i < count; ++i) {
        const student_directory::Student *source = student_directory::at(i);
        if (source == nullptr) return "No se pudo leer la lista de alumnos";
        s_data->ids[i] = source->id;
        make_initials(source->name, s_data->initials[i], sizeof(s_data->initials[i]));
        banco_ui::TeacherFinanceStudent &student = s_data->students[i];
        student.initials = s_data->initials[i];
        student.name = source->name;
        student.grade = source->grade_text;
        student.photo = source->photo;
        if (!read_balances) continue;
        StudentAccount account = {};
        const StorageResult result = storage_manager.getStudentAccount(source->id, account);
        if (result != StorageResult::STORAGE_OK && result != StorageResult::STORAGE_NOT_FOUND)
            return "No se pudieron leer los saldos";
        student.balance = result == StorageResult::STORAGE_OK ? shown_balance(account.balance) : 0;
    }
    s_data->student_count = static_cast<uint8_t>(count);
    s_balances_valid = true;
    s_balances_stamp = stamp;
    return nullptr;
}

void format_date(int64_t timestamp, const struct tm *now, char *out, size_t size, bool &today)
{
    today = false;
    const time_t seconds = static_cast<time_t>(timestamp);
    struct tm local = {};
    if (seconds <= 0 || localtime_r(&seconds, &local) == nullptr) {
        snprintf(out, size, "Sin fecha");
        return;
    }
    today = now != nullptr && local.tm_year == now->tm_year && local.tm_yday == now->tm_yday;
    if (today)
        snprintf(out, size, "Hoy %02d:%02d", local.tm_hour, local.tm_min);
    else
        snprintf(out, size, "%02d %s %02d:%02d", local.tm_mday, SHORT_MONTHS[local.tm_mon % 12],
                 local.tm_hour, local.tm_min);
}

// Call after load_students(). Newest first.
const char *load_movements()
{
    if (s_data == nullptr) return nullptr;
    s_data->movement_count = 0;
    if (s_data->student_count == 0) return nullptr;
    const size_t total = storage_manager.getMovementCount();
    const size_t offset = total > MAX_MOVEMENTS ? total - MAX_MOVEMENTS : 0;
    size_t read = 0;
    if (storage_manager.readMovements(offset, s_data->records, MAX_MOVEMENTS, read) != StorageResult::STORAGE_OK)
        return "No se pudieron leer los movimientos";

    struct tm now = {};
    const bool have_now = time_manager.isSynchronized() && time_manager.getLocalTime(now);
    uint16_t kept = 0;
    for (size_t i = read; i-- > 0;) {
        const MovementRecord &source = s_data->records[i];
        uint8_t student = 0;
        while (student < s_data->student_count && s_data->ids[student] != source.student_id) ++student;
        if (student >= s_data->student_count) continue;  // no longer in the list
        const int32_t amount = source.amount < 0 ? -source.amount : source.amount;
        banco_ui::TeacherFinanceMovement &move = s_data->movements[kept];
        move.student = student;
        move.amount = source.type == StoredMovementType::EXIT ? -amount : amount;
        move.reason = source.reason[0] != '\0' ? source.reason : "Movimiento";
        format_date(source.timestamp, have_now ? &now : nullptr, s_data->dates[kept],
                    sizeof(s_data->dates[kept]), move.today);
        move.date = s_data->dates[kept];
        ++kept;
    }
    s_data->movement_count = kept;
    return nullptr;
}

// ---- Recording ----
enum class Saved : uint8_t {
    RECORDED,
    NOT_RECORDED,  // certainly nothing was written
    UNCERTAIN      // a write failed half way: it may be completed when the terminal restarts
};

Saved record_one(uint16_t id, uint32_t amount, bool entry, const char *reason, int64_t &balance)
{
    const int64_t value = entry ? static_cast<int64_t>(amount) : -static_cast<int64_t>(amount);
    const StoredMovementType type = entry ? StoredMovementType::ENTRY : StoredMovementType::EXIT;
    StudentAccount updated = {};
    AccountMovementResult result = storage_manager.applyAccountMovement(
        id, value, type, reason, StoredRecordOrigin::TERMINAL, updated);
    if (result == AccountMovementResult::ACCOUNT_NOT_FOUND && entry) {
        // First entry of this student: open the account with nothing in it.
        StudentAccount account = {};
        const StorageResult created = storage_manager.createAccountIfMissing(id, 0, account);
        if (created != StorageResult::STORAGE_OK) {
            Serial.printf("[Maestro] No se creo la cuenta: %u\n", static_cast<unsigned>(created));
            return Saved::NOT_RECORDED;
        }
        result = storage_manager.applyAccountMovement(id, value, type, reason, StoredRecordOrigin::TERMINAL,
                                                      updated);
    }
    if (result == AccountMovementResult::OK) {
        balance = updated.balance;
        return Saved::RECORDED;
    }
    Serial.printf("[Maestro] Movimiento rechazado: %u\n", static_cast<unsigned>(result));
    switch (result) {
    case AccountMovementResult::ACCOUNT_NOT_FOUND:
    case AccountMovementResult::INSUFFICIENT_FUNDS:
    case AccountMovementResult::INVALID_AMOUNT:
    case AccountMovementResult::INVALID_TIME: return Saved::NOT_RECORDED;
    default: return Saved::UNCERTAIN;
    }
}

void append_text(char *out, size_t size, const char *text)
{
    const size_t used = strlen(out);
    if (used + 1 < size) snprintf(out + used, size - used, "%s", text);
}

void record_movement(uint32_t amount, const char *reason, TeacherMovementOutcome &outcome, void *)
{
    outcome.ok = false;
    char *message = outcome.message;
    const size_t size = sizeof(outcome.message);
    if (!s_target.armed || s_data == nullptr) {
        snprintf(message, size, "Este movimiento ya se proces\xC3\xB3. Revisa Movimientos.");
        return;
    }
    s_target.armed = false;
    if (!clock_ready()) {
        snprintf(message, size, "No se guard\xC3\xB3 nada: la hora no est\xC3\xA1 sincronizada.");
        return;
    }
    if (!storage_manager.isReady()) {
        snprintf(message, size, "No se guard\xC3\xB3 nada: el almacenamiento no est\xC3\xA1 disponible. "
                                "Reinicia el equipo.");
        return;
    }

    const bool cache_current = s_balances_valid && s_balances_stamp == storage_manager.nextMovementId();
    uint8_t saved = 0;
    int unknown = -1;                   // position in the target that could not be confirmed
    bool missing[MAX_STUDENTS] = {false};  // certainly not recorded
    uint8_t missing_count = 0;
    int64_t balance = 0;
    bool stopped = false;
    for (uint8_t i = 0; i < s_target.count; ++i) {
        const uint8_t student = s_target.index[i];
        const Saved result = stopped ? Saved::NOT_RECORDED
                                     : record_one(s_data->ids[student], amount, s_target.entry, reason, balance);
        if (result == Saved::RECORDED) {
            ++saved;
            s_data->students[student].balance = shown_balance(balance);
        } else if (result == Saved::UNCERTAIN) {
            unknown = i;
            stopped = true;  // storage is blocked until a restart
        } else {
            missing[i] = true;
            ++missing_count;
        }
    }

    s_balances_valid = cache_current && saved == s_target.count;
    s_balances_stamp = storage_manager.nextMovementId();
    // Do not let the same selection be given again.
    if (s_target.from_picking && (saved > 0 || unknown >= 0)) banco_ui::reset_teacher_finance_view();
    lv_disp_trig_activity(nullptr);  // many writes take a while: restart the inactivity count

    if (saved == s_target.count) {
        outcome.ok = true;
        if (s_target.count == 1 && !s_target.from_picking)
            snprintf(message, size, "Saldo nuevo: %u \xC3\x81ureos",
                     static_cast<unsigned>(shown_balance(balance)));
        else if (s_target.count == 1)
            snprintf(message, size, "Se agregaron a 1 alumno");
        return;  // empty: the screen says how many received it
    }

    if (s_target.count == 1) {
        if (unknown >= 0)
            snprintf(message, size, "No se pudo confirmar el guardado. Reinicia el equipo y revisa "
                                    "el saldo antes de repetirlo.");
        else
            snprintf(message, size, "No se guard\xC3\xB3 el movimiento. Revisa el saldo e intenta de nuevo.");
        return;
    }

    snprintf(message, size, "Registrado a %u de %u alumnos.", static_cast<unsigned>(saved),
             static_cast<unsigned>(s_target.count));
    if (unknown >= 0) {
        append_text(message, size, "\nSin confirmar: ");
        append_text(message, size, s_data->students[s_target.index[unknown]].name);
        append_text(message, size, "\nReinicia y revisa su saldo antes de repetir.");
    }
    if (missing_count == 0) return;
    append_text(message, size, "\nSin registrar:");
    uint8_t listed = 0;
    for (uint8_t i = 0; i < s_target.count && listed < MAX_LISTED_NAMES; ++i) {
        if (!missing[i]) continue;
        append_text(message, size, "\n");
        append_text(message, size, s_data->students[s_target.index[i]].name);
        ++listed;
    }
    if (missing_count > listed) {
        char more[24];
        snprintf(more, sizeof(more), "\ny %u m\xC3\xA1s", static_cast<unsigned>(missing_count - listed));
        append_text(message, size, more);
    }
}

// ---- Screen actions ----
void movement_action(TeacherMovementAction action, uint32_t, const char *, void *)
{
    switch (action) {
    case TeacherMovementAction::BACK:
    case TeacherMovementAction::DONE:
        s_target.armed = false;
        teacher_host::go(teacher_host::View::FINANCE);
        break;
    case TeacherMovementAction::TIMEOUT:
        s_target.armed = false;
        teacher_host::exit_session();
        break;
    case TeacherMovementAction::CONFIRMED: break;  // record_movement is used instead
    }
}

void open_movement()
{
    if (!clock_ready()) {
        teacher_host::note("La hora no est\xC3\xA1 sincronizada: no se puede registrar");
        return;
    }
    if (!storage_manager.isReady()) {
        teacher_host::note("Almacenamiento no disponible. Reinicia el equipo");
        return;
    }
    s_target.armed = true;
    teacher_host::go(teacher_host::View::MOVEMENT);
}

void finance_action(TeacherFinanceAction action, uint8_t value, void *)
{
    switch (action) {
    case TeacherFinanceAction::BACK:
        banco_ui::reset_teacher_finance_view();
        teacher_host::go(teacher_host::View::HOME);
        break;
    case TeacherFinanceAction::OPEN_MOVEMENTS: teacher_host::go(teacher_host::View::MOVEMENT_LOG); break;
    case TeacherFinanceAction::TIMEOUT: teacher_host::exit_session(); break;
    case TeacherFinanceAction::ENTRY:
    case TeacherFinanceAction::EXIT:
        if (s_data == nullptr || value >= s_data->student_count) break;
        s_target = {};
        s_target.entry = action == TeacherFinanceAction::ENTRY;
        s_target.count = 1;
        s_target.index[0] = value;
        open_movement();
        break;
    case TeacherFinanceAction::GIVE_MANY: {
        if (s_data == nullptr) break;
        const uint64_t selection = banco_ui::teacher_finance_selection();
        s_target = {};
        s_target.entry = true;
        s_target.from_picking = true;
        for (uint8_t i = 0; i < s_data->student_count; ++i)
            if ((selection >> i) & 1) s_target.index[s_target.count++] = i;
        if (s_target.count > 0) open_movement();
        break;
    }
    }
}

void movements_action(TeacherMovementsAction action, void *)
{
    switch (action) {
    case TeacherMovementsAction::BACK: teacher_host::go(teacher_host::View::FINANCE); break;
    case TeacherMovementsAction::EXPORT:
        teacher_host::note("Exportar todav\xC3\xAD" "a no est\xC3\xA1 disponible");
        break;
    case TeacherMovementsAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

// ---- Screens ----
void create_finance(lv_obj_t *screen)
{
    s_target.armed = false;
    const char *problem = load_students();
    if (problem == nullptr) problem = load_movements();
    else if (s_data != nullptr) s_data->movement_count = 0;
    banco_ui::TeacherFinanceInfo info = {};
    if (s_data != nullptr) {
        info.students = s_data->students;
        info.student_count = s_data->student_count;
        info.movements = s_data->movements;
        info.movement_count = s_data->movement_count;
    }
    if (storage_manager.isReady())
        info.pending_sync = static_cast<uint32_t>(storage_manager.getPendingMovementCount());
    banco_ui::create_teacher_finance_screen(screen, info, {finance_action, nullptr});
    if (problem != nullptr) note_later(problem);
}

void create_movement(lv_obj_t *screen)
{
    // Without a pending choice (already recorded, or the list could not be read) show Finanzas.
    if (!s_target.armed || s_target.count == 0 || load_students() != nullptr) {
        create_finance(screen);
        return;
    }
    for (uint8_t i = 0; i < s_target.count; ++i)
        if (s_target.index[i] >= s_data->student_count) {
            create_finance(screen);
            return;
        }
    const banco_ui::TeacherFinanceStudent &first = s_data->students[s_target.index[0]];
    const bool group = s_target.count > 1;
    snprintf(s_group_name, sizeof(s_group_name), "%u alumnos", static_cast<unsigned>(s_target.count));
    const banco_ui::TeacherMovementInfo info = {
        s_target.entry, group ? 0U : first.balance, static_cast<uint32_t>(MAX_SINGLE_CREDIT),
        group ? s_group_name : first.name, static_cast<uint8_t>(group ? s_target.count : 0)};
    banco_ui::create_teacher_movement_screen(screen, info, {movement_action, nullptr, record_movement});
}

void create_log(lv_obj_t *screen)
{
    s_target.armed = false;
    const char *problem = load_students();
    if (problem == nullptr) problem = load_movements();
    else if (s_data != nullptr) s_data->movement_count = 0;
    banco_ui::TeacherMovementsInfo info = {};
    if (s_data != nullptr) {
        info.students = s_data->students;
        info.student_count = s_data->student_count;
        info.movements = s_data->movements;
        info.movement_count = s_data->movement_count;
    }
    banco_ui::create_teacher_movements_screen(screen, info, {movements_action, nullptr});
    if (problem != nullptr) note_later(problem);
}

}  // namespace

void reset()
{
    s_target = {};
    s_balances_valid = false;
    banco_ui::reset_teacher_finance_view();
}

void create(lv_obj_t *screen, teacher_host::View view)
{
    if (screen == nullptr) return;
    switch (view) {
    case teacher_host::View::FINANCE: create_finance(screen); break;
    case teacher_host::View::MOVEMENT: create_movement(screen); break;
    case teacher_host::View::MOVEMENT_LOG: create_log(screen); break;
    default: break;  // other views are not built here
    }
}

}  // namespace teacher_finance
