#include "teacher_activity_store.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <stdlib.h>
#include <string.h>

#include "bank_littlefs.h"
#include "storage_manager.h"

namespace activity_store {
namespace {

constexpr uint32_t MAGIC = 0x54434154;  // "TACT"
constexpr uint16_t VERSION_1 = 1;       // 728 bytes, 40 alumnos fijos
constexpr uint16_t VERSION_2 = 2;       // encabezado + alumnos + suma
constexpr uint16_t VERSION_3 = 3;       // como v2, con id de rubro
constexpr uint32_t MAX_PARTICIPANTS_FILE = 60000;  // cordura al leer un archivo

// ---- Formato v2 en el archivo (little-endian) ----
// [FileHeader 88 bytes][count x Participant 16 bytes][checksum u32 de todo lo anterior]
struct FileHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t header_bytes;
    uint32_t id;
    uint32_t amount;
    int64_t created_at;
    int64_t closed_at;
    uint32_t count;
    uint16_t duration_minutes;
    uint16_t subject_id;
    uint16_t number;
    uint8_t kind;
    uint8_t status;
    uint8_t field;
    uint8_t trimester;
    uint16_t rubric_id;  // v2: posicion del rubro (1 byte) + 1 reservado
    char name[NAME_BYTES];
};
static_assert(sizeof(FileHeader) == 88, "activity file header layout");
static_assert(offsetof(FileHeader, rubric_id) == 46, "rubric id keeps the v2 position");

// ---- Formato v1 (solo lectura) ----
struct V1Participant {
    uint64_t movement_id;
    uint8_t student_id;
    uint8_t mark;
    uint8_t reserved[6];
};
struct V1File {
    uint32_t magic;
    uint16_t version;
    uint16_t bytes;
    uint32_t id;
    uint32_t amount;
    int64_t created_at;
    int64_t closed_at;
    uint16_t duration_minutes;
    uint8_t kind;
    uint8_t status;
    uint8_t count;
    uint8_t field;
    uint8_t reserved[2];
    char name[NAME_BYTES];
    V1Participant participants[40];
    uint32_t checksum;
    uint32_t padding;
};
static_assert(sizeof(V1File) == 728, "activity v1 file layout");

enum SlotState : uint8_t { EMPTY = 0, USED = 1, DAMAGED = 2 };
struct Slot {
    uint8_t state;
    Activity *activity;  // bloque unico: Activity + participantes
};

Slot *s_slots = nullptr;  // PSRAM, crece de 64 en 64
uint16_t s_capacity = 0;
uint16_t s_damaged = 0;
bool s_loaded = false;

void file_path(uint16_t index, const char *extension, char *out, size_t size)
{
    snprintf(out, size, "/data/tact_%02u.%s", static_cast<unsigned>(index), extension);
}

void *big_alloc(size_t bytes)
{
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

// FNV-1a
uint32_t fnv(const uint8_t *bytes, size_t length)
{
    uint32_t hash = 2166136261UL;
    for (size_t i = 0; i < length; ++i) {
        hash ^= bytes[i];
        hash *= 16777619UL;
    }
    return hash;
}

bool mark_ok(uint8_t mark) { return mark <= static_cast<uint8_t>(Mark::DONE); }

Activity *make_activity(uint32_t count)
{
    const size_t bytes = sizeof(Activity) + static_cast<size_t>(count) * sizeof(Participant);
    Activity *activity = static_cast<Activity *>(big_alloc(bytes));
    if (activity == nullptr) return nullptr;
    memset(activity, 0, bytes);
    activity->count = count;
    activity->participants = reinterpret_cast<Participant *>(activity + 1);
    return activity;
}

bool common_ok(uint32_t id, uint32_t amount, uint32_t count, uint8_t kind, uint8_t status, const char *name)
{
    return id != 0 && amount != 0 && count != 0 && count <= MAX_PARTICIPANTS_FILE &&
           kind <= static_cast<uint8_t>(Kind::CHARGE) && status <= static_cast<uint8_t>(Status::CANCELLED) &&
           memchr(name, '\0', NAME_BYTES) != nullptr;
}

// Convierte los bytes de un archivo (v1 o v2) en una actividad de la cache. nullptr: no valido.
Activity *parse(const uint8_t *data, size_t size)
{
    if (size < 8) return nullptr;
    uint32_t magic;
    uint16_t version;
    memcpy(&magic, data, 4);
    memcpy(&version, data + 4, 2);
    if (magic != MAGIC) return nullptr;

    if (version == VERSION_1) {
        if (size != sizeof(V1File)) return nullptr;
        V1File file;
        memcpy(&file, data, sizeof(file));
        if (file.bytes != sizeof(V1File) || file.checksum != fnv(data, offsetof(V1File, checksum))) return nullptr;
        if (!common_ok(file.id, file.amount, file.count, file.kind, file.status, file.name) || file.count > 40)
            return nullptr;
        for (uint8_t i = 0; i < file.count; ++i)
            if (file.participants[i].student_id == 0 || !mark_ok(file.participants[i].mark)) return nullptr;
        Activity *activity = make_activity(file.count);
        if (activity == nullptr) return nullptr;
        activity->id = file.id;
        activity->amount = file.amount;
        activity->created_at = file.created_at;
        activity->closed_at = file.closed_at;
        activity->duration_minutes = file.duration_minutes;
        activity->kind = static_cast<Kind>(file.kind);
        activity->status = static_cast<Status>(file.status);
        activity->field = file.field;
        memcpy(activity->name, file.name, NAME_BYTES);
        for (uint8_t i = 0; i < file.count; ++i) {
            activity->participants[i].movement_id = file.participants[i].movement_id;
            activity->participants[i].student_id = file.participants[i].student_id;
            activity->participants[i].mark = static_cast<Mark>(file.participants[i].mark);
        }
        return activity;
    }

    if ((version != VERSION_2 && version != VERSION_3) || size < sizeof(FileHeader) + 4) return nullptr;
    FileHeader header;
    memcpy(&header, data, sizeof(header));
    if (header.header_bytes != sizeof(FileHeader) || header.count == 0 || header.count > MAX_PARTICIPANTS_FILE)
        return nullptr;
    if (size != sizeof(FileHeader) + static_cast<size_t>(header.count) * sizeof(Participant) + 4) return nullptr;
    uint32_t stored;
    memcpy(&stored, data + size - 4, 4);
    if (stored != fnv(data, size - 4)) return nullptr;
    if (!common_ok(header.id, header.amount, header.count, header.kind, header.status, header.name) ||
        header.trimester > 3)
        return nullptr;
    Activity *activity = make_activity(header.count);
    if (activity == nullptr) return nullptr;
    activity->id = header.id;
    activity->amount = header.amount;
    activity->created_at = header.created_at;
    activity->closed_at = header.closed_at;
    activity->duration_minutes = header.duration_minutes;
    activity->subject_id = header.subject_id;
    activity->number = header.number;
    activity->kind = static_cast<Kind>(header.kind);
    activity->status = static_cast<Status>(header.status);
    activity->field = header.field;
    activity->trimester = header.trimester;
    activity->rubric_id = version == VERSION_3 ? header.rubric_id : 0;  // v2 traia la posicion: no se convierte
    memcpy(activity->name, header.name, NAME_BYTES);
    const uint8_t *people = data + sizeof(FileHeader);
    for (uint32_t i = 0; i < header.count; ++i) {
        Participant &person = activity->participants[i];
        memcpy(&person, people + static_cast<size_t>(i) * sizeof(Participant), sizeof(Participant));
        if (person.student_id == 0 || !mark_ok(static_cast<uint8_t>(person.mark))) {
            heap_caps_free(activity);
            return nullptr;
        }
    }
    return activity;
}

// Bytes del archivo v2 de una actividad. Con `person` valido, ese alumno va con `replacement`.
size_t file_size_of(uint32_t count) { return sizeof(FileHeader) + static_cast<size_t>(count) * sizeof(Participant) + 4; }

void serialize(const Activity &activity, uint32_t person, const Participant *replacement, uint8_t *out)
{
    FileHeader header;
    memset(&header, 0, sizeof(header));
    header.magic = MAGIC;
    header.version = VERSION_3;
    header.header_bytes = sizeof(FileHeader);
    header.id = activity.id;
    header.amount = activity.amount;
    header.created_at = activity.created_at;
    header.closed_at = activity.closed_at;
    header.count = activity.count;
    header.duration_minutes = activity.duration_minutes;
    header.subject_id = activity.subject_id;
    header.number = activity.number;
    header.kind = static_cast<uint8_t>(activity.kind);
    header.status = static_cast<uint8_t>(activity.status);
    header.field = activity.field;
    header.trimester = activity.trimester;
    header.rubric_id = activity.rubric_id;
    memcpy(header.name, activity.name, NAME_BYTES);
    header.name[NAME_BYTES - 1] = '\0';
    memcpy(out, &header, sizeof(header));
    for (uint32_t i = 0; i < activity.count; ++i) {
        Participant value = activity.participants[i];
        if (i == person && replacement != nullptr) value = *replacement;
        memset(value.reserved, 0, sizeof(value.reserved));
        memcpy(out + sizeof(FileHeader) + static_cast<size_t>(i) * sizeof(Participant), &value, sizeof(value));
    }
    const size_t total = file_size_of(activity.count);
    const uint32_t checksum = fnv(out, total - 4);
    memcpy(out + total - 4, &checksum, 4);
}

// Lee un archivo completo a la PSRAM. nullptr si no se puede.
uint8_t *read_all(const char *path, size_t &size)
{
    size = 0;
    File file = bank_littlefs.open(path, FILE_READ);
    if (!file) return nullptr;
    const size_t length = file.size();
    uint8_t *data = (length > 0 && length <= file_size_of(MAX_PARTICIPANTS_FILE)) ? static_cast<uint8_t *>(big_alloc(length)) : nullptr;
    const bool ok = data != nullptr && file.read(data, length) == length;
    file.close();
    if (!ok) {
        if (data != nullptr) heap_caps_free(data);
        return nullptr;
    }
    size = length;
    return data;
}

// Escribe el archivo (temporal + lectura de vuelta + renombrar). La cache no se toca.
bool write_file(uint16_t index, const Activity &activity, uint32_t person, const Participant *replacement)
{
    const size_t total = file_size_of(activity.count);
    uint8_t *buffer = static_cast<uint8_t *>(big_alloc(total));
    if (buffer == nullptr) return false;
    serialize(activity, person, replacement, buffer);

    char path[32];
    char temporary[32];
    file_path(index, "bin", path, sizeof(path));
    file_path(index, "tmp", temporary, sizeof(temporary));
    bool ok = false;
    File file = bank_littlefs.open(temporary, FILE_WRITE);
    if (file) {
        const size_t written = file.write(buffer, total);
        file.flush();
        file.close();
        // Closing does not report errors: read the bytes back before replacing the good file.
        size_t back_size = 0;
        uint8_t *back = written == total ? read_all(temporary, back_size) : nullptr;
        ok = back != nullptr && back_size == total && memcmp(back, buffer, total) == 0 &&
             bank_littlefs.rename(temporary, path);
        if (back != nullptr) heap_caps_free(back);
    }
    heap_caps_free(buffer);
    if (!ok) Serial.printf("[Actividades] No se pudo guardar %s\n", path);
    return ok;
}

bool grow(uint16_t needed)  // needed = indice + 1
{
    if (needed <= s_capacity) return true;
    uint32_t capacity = ((static_cast<uint32_t>(needed) + 63U) / 64U) * 64U;
    if (capacity > 65535U) capacity = 65535U;
    if (needed > capacity) return false;
    Slot *slots = static_cast<Slot *>(heap_caps_realloc(s_slots, capacity * sizeof(Slot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (slots == nullptr) return false;
    memset(slots + s_capacity, 0, (capacity - s_capacity) * sizeof(Slot));
    s_slots = slots;
    s_capacity = static_cast<uint16_t>(capacity);
    return true;
}

// "tact_<digitos>.bin" -> indice; false si el nombre no es de una actividad.
bool parse_name(const char *base, uint16_t &index)
{
    if (strncmp(base, "tact_", 5) != 0) return false;
    const char *p = base + 5;
    uint32_t value = 0;
    uint8_t digits = 0;
    while (*p >= '0' && *p <= '9' && digits < 6) {
        value = value * 10 + static_cast<uint32_t>(*p++ - '0');
        ++digits;
    }
    if (digits == 0 || strcmp(p, ".bin") != 0 || value >= MAX_SLOTS) return false;
    index = static_cast<uint16_t>(value);
    return true;
}

// Highest id ever erased (NVS), so a later activity never takes it again.
uint32_t last_erased_id()
{
    Preferences preferences;
    uint32_t id = 0;
    if (preferences.begin("banco_act", true)) {
        id = preferences.getULong("erased", 0);
        preferences.end();
    }
    return id;
}

bool remember_erased_id(uint32_t id)
{
    if (id <= last_erased_id()) return true;
    Preferences preferences;
    if (!preferences.begin("banco_act", false)) return false;
    const bool ok = preferences.putULong("erased", id) == sizeof(uint32_t);
    preferences.end();
    return ok;
}

bool has_pending(const Activity &activity)
{
    for (uint32_t p = 0; p < activity.count; ++p)
        if (activity.participants[p].mark == Mark::PENDING) return true;
    return false;
}

}  // namespace

bool load()
{
    if (s_loaded) return true;
    if (!storage_manager.isReady()) return false;

    // Se recarga desde cero (solo ocurre la primera vez).
    for (uint16_t i = 0; i < s_capacity; ++i)
        if (s_slots[i].activity != nullptr) heap_caps_free(s_slots[i].activity);
    if (s_slots != nullptr) memset(s_slots, 0, s_capacity * sizeof(Slot));
    s_damaged = 0;

    File dir = bank_littlefs.open("/data");
    if (!dir || !dir.isDirectory()) return false;
    for (File entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
        const char *full = entry.name();
        const char *base = strrchr(full, '/') != nullptr ? strrchr(full, '/') + 1 : full;
        uint16_t index = 0;
        if (entry.isDirectory() || !parse_name(base, index)) continue;
        if (!grow(static_cast<uint16_t>(index + 1))) return false;
        char path[32];
        file_path(index, "bin", path, sizeof(path));
        size_t size = 0;
        uint8_t *data = read_all(path, size);
        Activity *activity = data != nullptr ? parse(data, size) : nullptr;
        if (data != nullptr) heap_caps_free(data);
        if (activity != nullptr) {
            s_slots[index].state = USED;
            s_slots[index].activity = activity;
        } else {
            s_slots[index].state = DAMAGED;
            ++s_damaged;
            Serial.printf("[Actividades] Archivo no valido: %s\n", path);
        }
    }
    s_loaded = true;
    return true;
}

uint16_t damaged_count() { return s_loaded ? s_damaged : 0; }

uint16_t slot_count() { return s_loaded ? s_capacity : 0; }

const Activity *slot(uint16_t index)
{
    if (!s_loaded || index >= s_capacity || s_slots[index].state != USED) return nullptr;
    return s_slots[index].activity;
}

int find(uint32_t id)
{
    for (uint16_t i = 0; i < slot_count(); ++i) {
        const Activity *activity = slot(i);
        if (activity != nullptr && activity->id == id) return i;
    }
    return -1;
}

int create(const Activity &head, const uint16_t *student_ids, uint32_t count)
{
    if (!s_loaded || !storage_manager.isReady() || student_ids == nullptr || count == 0 ||
        count > MAX_PARTICIPANTS_FILE)
        return -1;
    // Primer numero de archivo libre (los dañados no se tocan).
    uint32_t index = 0;
    while (index < s_capacity && s_slots[index].state != EMPTY) ++index;
    if (index >= MAX_SLOTS || !grow(static_cast<uint16_t>(index + 1))) return -1;

    Activity *activity = make_activity(count);
    if (activity == nullptr) return -1;
    activity->id = next_id();
    activity->amount = head.amount;
    activity->created_at = head.created_at;
    activity->closed_at = 0;
    activity->duration_minutes = head.duration_minutes;
    activity->subject_id = head.subject_id;
    activity->number = head.number;
    activity->kind = head.kind;
    activity->status = Status::ACTIVE;
    activity->field = head.field;
    activity->trimester = head.trimester;
    activity->rubric_id = head.rubric_id;
    memcpy(activity->name, head.name, NAME_BYTES);
    activity->name[NAME_BYTES - 1] = '\0';
    for (uint32_t i = 0; i < count; ++i) {
        if (student_ids[i] == 0) {
            heap_caps_free(activity);
            return -1;
        }
        activity->participants[i].student_id = student_ids[i];
        activity->participants[i].mark = Mark::NONE;
    }
    if (!common_ok(activity->id, activity->amount, count, static_cast<uint8_t>(activity->kind),
                   static_cast<uint8_t>(activity->status), activity->name) ||
        activity->trimester > 3 || !write_file(static_cast<uint16_t>(index), *activity, count, nullptr)) {
        heap_caps_free(activity);
        return -1;
    }
    s_slots[index].state = USED;
    s_slots[index].activity = activity;
    return static_cast<int>(index);
}

bool set_mark(uint16_t index, uint32_t person, Mark mark, uint64_t movement_id)
{
    const Activity *stored = slot(index);
    if (stored == nullptr || person >= stored->count || !storage_manager.isReady()) return false;
    Participant changed = stored->participants[person];
    changed.mark = mark;
    changed.movement_id = movement_id;
    if (!write_file(index, *stored, person, &changed)) return false;
    s_slots[index].activity->participants[person] = changed;
    return true;
}

bool set_status(uint16_t index, Status status, int64_t closed_at)
{
    const Activity *stored = slot(index);
    if (stored == nullptr || !storage_manager.isReady()) return false;
    Activity changed = *stored;
    changed.status = status;
    changed.closed_at = closed_at;
    if (!write_file(index, changed, changed.count, nullptr)) return false;
    s_slots[index].activity->status = status;
    s_slots[index].activity->closed_at = closed_at;
    return true;
}

bool set_link(uint16_t index, uint16_t subject_id, uint8_t trimester, uint16_t rubric_id)
{
    const Activity *stored = slot(index);
    if (stored == nullptr || trimester > 3 || !storage_manager.isReady()) return false;
    Activity changed = *stored;
    changed.subject_id = subject_id;
    changed.trimester = trimester;
    changed.rubric_id = trimester == 0 ? 0 : rubric_id;
    if (!write_file(index, changed, changed.count, nullptr)) return false;
    s_slots[index].activity->subject_id = changed.subject_id;
    s_slots[index].activity->trimester = changed.trimester;
    s_slots[index].activity->rubric_id = changed.rubric_id;
    return true;
}

bool erase(uint16_t index)
{
    const Activity *activity = slot(index);
    if (activity == nullptr || activity->status == Status::ACTIVE || !storage_manager.isReady() ||
        has_pending(*activity))
        return false;
    if (!remember_erased_id(activity->id)) return false;
    char path[32];
    file_path(index, "bin", path, sizeof(path));
    if (!bank_littlefs.remove(path)) return false;
    heap_caps_free(s_slots[index].activity);
    s_slots[index].activity = nullptr;
    s_slots[index].state = EMPTY;
    return true;
}

uint32_t next_id()
{
    uint32_t highest = last_erased_id();
    for (uint16_t i = 0; i < slot_count(); ++i) {
        const Activity *activity = slot(i);
        if (activity != nullptr && activity->id > highest) highest = activity->id;
    }
    return highest + 1;
}

}  // namespace activity_store
