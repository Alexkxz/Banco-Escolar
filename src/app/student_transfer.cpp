#include "student_transfer.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <new>
#include <string.h>

#include "../services/card_registry.h"
#include "../services/student_directory.h"
#include "../storage/bank_littlefs.h"
#include "../storage/storage_manager.h"
#include "../time/time_manager.h"
#include "../ui/student/student_transfer_screen.h"

namespace student_transfer {
namespace {

constexpr uint8_t MAX_PEOPLE = 64;
constexpr size_t REASON_BYTES = MOVEMENT_REASON_MAX_LENGTH + 1;
constexpr uint32_t MAGIC = 0x52465458;  // "XTFR"
constexpr uint16_t VERSION = 1;
constexpr char FILE_PATH[] = "/data/xfer.bin";
constexpr char TEMP_PATH[] = "/data/xfer.tmp";

// Lo que se guarda ANTES de mover el dinero.
struct Record {
    uint32_t magic;
    uint16_t version;
    uint16_t bytes;
    uint32_t id;           // número de la transferencia (aparece en el motivo de los dos movimientos)
    uint32_t amount;
    uint8_t from;
    uint8_t to;
    uint8_t reserved[2];
    uint32_t reserved2;
    uint64_t debit_first;  // el movimiento de salida tendrá un id desde este número
    uint32_t checksum;
    uint32_t padding;
};
static_assert(sizeof(Record) == 40, "transfer record layout");

enum class Pending : uint8_t { NONE, PENDING, DAMAGED };

struct Data {
    banco_ui::StudentTransferPerson people[MAX_PEOPLE];
    uint8_t ids[MAX_PEOPLE];
    uint16_t count;
};

Data *s_data = nullptr;
Hooks s_hooks = {nullptr, nullptr, nullptr};
uint8_t s_from = 0;

uint32_t checksum_of(const Record &record)
{
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&record);
    uint32_t hash = 2166136261UL;
    for (size_t i = 0; i < offsetof(Record, checksum); ++i) {
        hash ^= bytes[i];
        hash *= 16777619UL;
    }
    return hash;
}

bool valid(const Record &record)
{
    return record.magic == MAGIC && record.version == VERSION && record.bytes == sizeof(Record) &&
           record.checksum == checksum_of(record) && record.id != 0 && record.amount > 0 &&
           record.from != 0 && record.to != 0 && record.from != record.to && record.debit_first != 0;
}

bool read_file(const char *path, Record &out)
{
    File file = bank_littlefs.open(path, FILE_READ);
    if (!file) return false;
    const bool ok = file.size() == sizeof(Record) &&
                    file.read(reinterpret_cast<uint8_t *>(&out), sizeof(Record)) == sizeof(Record);
    file.close();
    return ok;
}

Pending read_record(Record &out)
{
    const BankLittleFsPathStatus status = bank_littlefs.pathStatus(FILE_PATH);
    if (status == BankLittleFsPathStatus::MISSING) return Pending::NONE;
    if (status == BankLittleFsPathStatus::PRESENT && read_file(FILE_PATH, out) && valid(out))
        return Pending::PENDING;
    return Pending::DAMAGED;
}

// Archivo temporal + rename: un corte de luz deja el registro anterior o el nuevo, nunca uno a medias.
bool write_record(Record record)
{
    record.magic = MAGIC;
    record.version = VERSION;
    record.bytes = sizeof(Record);
    record.padding = 0;
    record.checksum = checksum_of(record);
    File file = bank_littlefs.open(TEMP_PATH, FILE_WRITE);
    if (!file) return false;
    const size_t written = file.write(reinterpret_cast<const uint8_t *>(&record), sizeof(Record));
    file.flush();
    file.close();
    Record check = {};
    return written == sizeof(Record) && read_file(TEMP_PATH, check) &&
           memcmp(&check, &record, sizeof(Record)) == 0 && bank_littlefs.rename(TEMP_PATH, FILE_PATH);
}

bool clear_record() { return bank_littlefs.remove(FILE_PATH); }

uint32_t next_id()
{
    Preferences preferences;
    uint32_t id = 0;
    if (!preferences.begin("banco_xfer", false)) return 0;
    id = preferences.getULong("last", 0) + 1;
    if (preferences.putULong("last", id) != sizeof(uint32_t)) id = 0;
    preferences.end();
    return id;
}

void reason_out(uint32_t id, char (&out)[REASON_BYTES])
{
    snprintf(out, sizeof(out), "Transferencia enviada (t%lu)", static_cast<unsigned long>(id));
}

void reason_in(uint32_t id, char (&out)[REASON_BYTES])
{
    snprintf(out, sizeof(out), "Transferencia recibida (t%lu)", static_cast<unsigned long>(id));
}

// Busca entre los movimientos con id desde `first` (como mucho `span`) el que coincide.
// `unknown` queda en true si no se pudo leer alguno: no se puede asegurar que no exista.
bool find_movement(uint64_t first, uint8_t span, uint8_t student, int32_t amount, StoredMovementType type,
                   const char *reason, uint64_t &found, bool &unknown)
{
    const uint64_t next = storage_manager.nextMovementId();
    for (uint64_t id = first; id != 0 && id < next && id < first + span; ++id) {
        MovementRecord record = {};
        const StorageResult result = storage_manager.getMovementById(id, record);
        if (result == StorageResult::STORAGE_NOT_FOUND) continue;
        if (result != StorageResult::STORAGE_OK) { unknown = true; return false; }
        if (record.student_id != student || record.amount != amount || record.type != type ||
            strcmp(record.reason, reason) != 0)
            continue;
        found = id;
        return true;
    }
    return false;
}

bool ensure_account(uint8_t student, StudentAccount &account)
{
    StorageResult result = storage_manager.getStudentAccount(student, account);
    if (result == StorageResult::STORAGE_NOT_FOUND) result = storage_manager.createAccountIfMissing(student, 0, account);
    return result == StorageResult::STORAGE_OK;
}

// Mira qué pasó con una transferencia registrada y la termina. true: ya no queda nada pendiente.
bool settle(const Record &record)
{
    char out_text[REASON_BYTES];
    char in_text[REASON_BYTES];
    reason_out(record.id, out_text);
    reason_in(record.id, in_text);
    const int32_t amount = static_cast<int32_t>(record.amount);

    uint64_t debit_id = 0;
    bool unknown = false;
    if (!find_movement(record.debit_first, 4, record.from, -amount, StoredMovementType::EXIT, out_text, debit_id, unknown))
        return !unknown && clear_record();  // la salida nunca ocurrió: no hay nada que terminar

    uint64_t credit_id = 0;
    if (find_movement(debit_id + 1, 12, record.to, amount, StoredMovementType::ENTRY, in_text, credit_id, unknown))
        return clear_record();
    if (unknown) return false;

    StudentAccount account = {};
    if (!ensure_account(record.to, account)) return false;
    uint64_t created = 0;
    const AccountMovementResult result = storage_manager.applyAccountMovement(
        record.to, amount, StoredMovementType::ENTRY, in_text, StoredRecordOrigin::TERMINAL, account, &created);
    if (result == AccountMovementResult::OK) return clear_record();
    // Pudo haberse escrito aunque se reportó un fallo: se comprueba antes de dejarlo para después.
    unknown = false;
    if (find_movement(debit_id + 1, 12, record.to, amount, StoredMovementType::ENTRY, in_text, credit_id, unknown))
        return clear_record();
    return false;
}

struct Outcome {
    bool ok;
    char text[112];
};

Outcome transfer(uint8_t from, uint8_t to, uint32_t amount)
{
    Outcome out = {false, ""};
    auto fail = [&](const char *text) { snprintf(out.text, sizeof(out.text), "%s", text); return out; };

    if (!storage_manager.isReady()) return fail("El almacenamiento no está disponible. No se movió nada.");
    if (!time_manager.isSynchronized()) return fail("El equipo aún no tiene la hora. No se movió nada.");
    if (from == to) return fail("No puedes enviarte Áureos a ti mismo.");
    const student_directory::Student *receiver = student_directory::find(to);
    if (receiver == nullptr || amount == 0) return fail("No se pudo enviar. No se movió nada.");

    Record pending = {};
    if (read_record(pending) != Pending::NONE) {
        recover();
        if (read_record(pending) != Pending::NONE)
            return fail("Hay una transferencia sin terminar. Avisa al maestro. No se movió nada.");
    }

    StudentAccount sender = {};
    StorageResult read = storage_manager.getStudentAccount(from, sender);
    if (read != StorageResult::STORAGE_OK && read != StorageResult::STORAGE_NOT_FOUND)
        return fail("No se pudo leer tu cuenta. No se movió nada.");
    const int64_t balance = read == StorageResult::STORAGE_OK ? sender.balance : 0;
    if (balance < static_cast<int64_t>(amount)) return fail("No te alcanzan los Áureos.");
    StudentAccount target = {};
    if (!ensure_account(to, target)) return fail("No se pudo abrir la cuenta de tu compañero. No se movió nada.");

    Record record = {};
    record.id = next_id();
    record.amount = amount;
    record.from = from;
    record.to = to;
    record.debit_first = storage_manager.nextMovementId();
    if (record.id == 0 || !write_record(record)) return fail("No se pudo preparar la transferencia. No se movió nada.");

    char out_text[REASON_BYTES];
    reason_out(record.id, out_text);
    StudentAccount updated = {};
    uint64_t created = 0;
    const AccountMovementResult debit = storage_manager.applyAccountMovement(
        from, -static_cast<int64_t>(amount), StoredMovementType::EXIT, out_text, StoredRecordOrigin::TERMINAL,
        updated, &created);
    if (debit != AccountMovementResult::OK) {
        uint64_t found = 0;
        bool unknown = false;
        const bool happened = find_movement(record.debit_first, 4, from, -static_cast<int32_t>(amount),
                                            StoredMovementType::EXIT, out_text, found, unknown);
        if (!happened) {
            if (unknown) return fail("No se pudo confirmar. Avisa al maestro antes de repetirlo.");
            clear_record();
            return fail(debit == AccountMovementResult::INSUFFICIENT_FUNDS
                            ? "No te alcanzan los Áureos." : "No se pudo guardar. No se movió nada.");
        }
    }

    char in_text[REASON_BYTES];
    reason_in(record.id, in_text);
    const AccountMovementResult credit = storage_manager.applyAccountMovement(
        to, static_cast<int64_t>(amount), StoredMovementType::ENTRY, in_text, StoredRecordOrigin::TERMINAL,
        target, &created);
    if (credit != AccountMovementResult::OK && !settle(record))
        return fail("Tus Áureos ya salieron y llegarán a tu compañero en un momento. Avisa al maestro si no llegan.");
    if (credit == AccountMovementResult::OK) clear_record();
    out.ok = true;
    snprintf(out.text, sizeof(out.text), "Enviaste %u Áureos a %s", static_cast<unsigned>(amount), receiver->name);
    return out;
}

// ---- Pantalla ----
void on_action(banco_ui::StudentTransferAction action, uint16_t index, uint32_t amount, void *)
{
    using banco_ui::StudentTransferAction;
    switch (action) {
    case StudentTransferAction::BACK:
        if (s_hooks.home != nullptr) s_hooks.home();
        break;
    case StudentTransferAction::TIMEOUT:
        if (s_hooks.logout != nullptr) s_hooks.logout();
        break;
    case StudentTransferAction::SEND: {
        if (s_data == nullptr || index >= s_data->count) {
            banco_ui::student_transfer_show_result(false, "No se pudo enviar. No se movió nada.");
            break;
        }
        const Outcome outcome = transfer(s_from, s_data->ids[index], amount);
        banco_ui::student_transfer_show_result(outcome.ok, outcome.text);
        break;
    }
    case StudentTransferAction::FINISHED:
        if (index != 0 && s_hooks.home != nullptr) s_hooks.home();       // salió bien: al menú, con el saldo nuevo
        else if (s_hooks.redraw != nullptr) s_hooks.redraw();
        break;
    }
}

}  // namespace

void recover()
{
    if (!storage_manager.isReady()) return;
    Record record = {};
    const Pending state = read_record(record);
    if (state == Pending::PENDING) {
        const bool done = settle(record);
        Serial.printf("[Transferencias] Pendiente: %s\n", done ? "terminada" : "sigue sin terminar");
    } else if (state == Pending::DAMAGED) {
        Serial.println("[Transferencias] El registro pendiente no es válido");
    }
}

bool create(lv_obj_t *screen, uint8_t student_id, const Hooks &hooks)
{
    if (s_data == nullptr) {
        void *memory = heap_caps_calloc(1, sizeof(Data), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (memory == nullptr) return false;
        s_data = new (memory) Data();
    }
    s_hooks = hooks;
    s_from = student_id;
    const student_directory::Student *me = student_directory::find(student_id);
    if (me == nullptr || !storage_manager.isReady()) return false;
    recover();

    StudentAccount account = {};
    const StorageResult read = storage_manager.getStudentAccount(student_id, account);
    if (read != StorageResult::STORAGE_OK && read != StorageResult::STORAGE_NOT_FOUND) return false;
    const int64_t balance = read == StorageResult::STORAGE_OK && account.balance > 0 ? account.balance : 0;

    s_data->count = 0;
    for (size_t i = 0; i < student_directory::count() && s_data->count < MAX_PEOPLE; ++i) {
        const student_directory::Student *other = student_directory::at(i);
        if (other == nullptr || other->id == 0 || other->id == student_id) continue;
        s_data->people[s_data->count] = {other->name, other->grade_text};
        s_data->ids[s_data->count] = other->id;
        ++s_data->count;
    }

    banco_ui::StudentTransferInfo info;
    info.name = me->name;
    info.grade = me->grade_text;
    info.balance = balance > 99999 ? 99999 : static_cast<uint32_t>(balance);
    info.photo = me->photo;
    info.people = s_data->people;
    info.people_count = s_data->count;
    banco_ui::create_student_transfer_screen(screen, info, {on_action, nullptr});
    return true;
}

bool waiting_for_card() { return banco_ui::student_transfer_waiting_card(); }

void show_verifying() { banco_ui::student_transfer_card_verifying(); }

void on_card(const uint8_t *uid, uint8_t length)
{
    if (uid == nullptr || s_data == nullptr) return;
    const uint8_t id = card_registry::find_student(uid, length);
    if (id == 0) {
        banco_ui::student_transfer_card_rejected("Tarjeta no registrada");
        return;
    }
    if (id == s_from) {
        banco_ui::student_transfer_card_rejected("Esa es tu propia tarjeta");
        return;
    }
    for (uint16_t i = 0; i < s_data->count; ++i) {
        if (s_data->ids[i] == id) {
            banco_ui::student_transfer_card_found(i);
            return;
        }
    }
    banco_ui::student_transfer_card_rejected("Ese alumno no está disponible");
}

}  // namespace student_transfer
