#include "teacher_activity_store.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <string.h>

#include "bank_littlefs.h"
#include "storage_manager.h"

namespace activity_store {
namespace {

constexpr uint32_t MAGIC = 0x54434154;  // "TACT"
constexpr uint16_t VERSION = 1;

struct Cache {
    Activity slots[MAX_ACTIVITIES];
    Activity outgoing;  // being written
    Activity check;     // read back
    bool used[MAX_ACTIVITIES];
    bool damaged[MAX_ACTIVITIES];
    bool loaded;
};

Cache *s_cache = nullptr;  // PSRAM

void file_path(uint8_t index, const char *extension, char *out, size_t size)
{
    snprintf(out, size, "/data/tact_%02u.%s", static_cast<unsigned>(index), extension);
}

// FNV-1a of everything before the checksum.
uint32_t checksum_of(const Activity &value)
{
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&value);
    uint32_t hash = 2166136261UL;
    for (size_t i = 0; i < offsetof(Activity, checksum); ++i) {
        hash ^= bytes[i];
        hash *= 16777619UL;
    }
    return hash;
}

bool valid(const Activity &value)
{
    if (value.magic != MAGIC || value.version != VERSION || value.bytes != sizeof(Activity) ||
        value.checksum != checksum_of(value))
        return false;
    if (value.id == 0 || value.amount == 0 || value.count == 0 || value.count > MAX_PARTICIPANTS ||
        static_cast<uint8_t>(value.kind) > static_cast<uint8_t>(Kind::CHARGE) ||
        static_cast<uint8_t>(value.status) > static_cast<uint8_t>(Status::CANCELLED) ||
        memchr(value.name, '\0', NAME_BYTES) == nullptr)
        return false;
    for (uint8_t i = 0; i < value.count; ++i)
        if (value.participants[i].student_id == 0 ||
            static_cast<uint8_t>(value.participants[i].mark) > static_cast<uint8_t>(Mark::DONE))
            return false;
    return true;
}

bool read_file(const char *path, Activity &out)
{
    File file = bank_littlefs.open(path, FILE_READ);
    if (!file) return false;
    const bool ok = file.size() == sizeof(Activity) &&
                    file.read(reinterpret_cast<uint8_t *>(&out), sizeof(Activity)) == sizeof(Activity);
    file.close();
    return ok;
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

}  // namespace

bool load()
{
    if (s_cache == nullptr)
        s_cache = static_cast<Cache *>(heap_caps_calloc(1, sizeof(Cache), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (s_cache == nullptr) return false;
    if (s_cache->loaded) return true;
    if (!storage_manager.isReady()) return false;

    for (uint8_t i = 0; i < MAX_ACTIVITIES; ++i) {
        s_cache->used[i] = false;
        s_cache->damaged[i] = false;
        char path[32];
        file_path(i, "bin", path, sizeof(path));
        const BankLittleFsPathStatus status = bank_littlefs.pathStatus(path);
        if (status == BankLittleFsPathStatus::MISSING) continue;
        if (status == BankLittleFsPathStatus::PRESENT && read_file(path, s_cache->slots[i]) &&
            valid(s_cache->slots[i])) {
            s_cache->used[i] = true;
        } else {
            s_cache->damaged[i] = true;
            Serial.printf("[Actividades] Archivo no valido: %s\n", path);
        }
    }
    s_cache->loaded = true;
    return true;
}

uint8_t damaged_count()
{
    uint8_t count = 0;
    if (s_cache != nullptr && s_cache->loaded)
        for (uint8_t i = 0; i < MAX_ACTIVITIES; ++i)
            if (s_cache->damaged[i]) ++count;
    return count;
}

const Activity *slot(uint8_t index)
{
    if (s_cache == nullptr || !s_cache->loaded || index >= MAX_ACTIVITIES || !s_cache->used[index])
        return nullptr;
    return &s_cache->slots[index];
}

int find(uint32_t id)
{
    for (uint8_t i = 0; i < MAX_ACTIVITIES; ++i) {
        const Activity *activity = slot(i);
        if (activity != nullptr && activity->id == id) return i;
    }
    return -1;
}

bool save(uint8_t index, const Activity &value)
{
    if (s_cache == nullptr || !s_cache->loaded || index >= MAX_ACTIVITIES || s_cache->damaged[index] ||
        !storage_manager.isReady())
        return false;

    Activity &outgoing = s_cache->outgoing;
    memcpy(&outgoing, &value, sizeof(Activity));
    outgoing.magic = MAGIC;
    outgoing.version = VERSION;
    outgoing.bytes = sizeof(Activity);
    outgoing.padding = 0;
    outgoing.checksum = checksum_of(outgoing);
    if (!valid(outgoing)) return false;

    char path[32];
    char temporary[32];
    file_path(index, "bin", path, sizeof(path));
    file_path(index, "tmp", temporary, sizeof(temporary));
    File file = bank_littlefs.open(temporary, FILE_WRITE);
    if (!file) return false;
    const size_t written = file.write(reinterpret_cast<const uint8_t *>(&outgoing), sizeof(Activity));
    file.flush();
    file.close();
    // Closing does not report errors: read the bytes back before replacing the good file.
    if (written != sizeof(Activity) || !read_file(temporary, s_cache->check) ||
        memcmp(&s_cache->check, &outgoing, sizeof(Activity)) != 0 ||
        !bank_littlefs.rename(temporary, path)) {
        Serial.printf("[Actividades] No se pudo guardar %s\n", path);
        return false;
    }
    memcpy(&s_cache->slots[index], &outgoing, sizeof(Activity));
    s_cache->used[index] = true;
    return true;
}

int free_slot()
{
    if (s_cache == nullptr || !s_cache->loaded) return -1;
    int oldest = -1;
    for (uint8_t i = 0; i < MAX_ACTIVITIES; ++i) {
        if (s_cache->damaged[i]) continue;
        if (!s_cache->used[i]) return i;
        const Activity &activity = s_cache->slots[i];
        if (activity.status == Status::ACTIVE) continue;
        bool pending = false;
        for (uint8_t p = 0; p < activity.count; ++p)
            if (activity.participants[p].mark == Mark::PENDING) pending = true;
        if (!pending && (oldest < 0 || activity.id < s_cache->slots[oldest].id)) oldest = i;
    }
    return oldest;
}

bool erase(uint8_t index)
{
    const Activity *activity = slot(index);
    if (activity == nullptr || activity->status == Status::ACTIVE || !storage_manager.isReady())
        return false;
    for (uint8_t p = 0; p < activity->count; ++p)
        if (activity->participants[p].mark == Mark::PENDING) return false;
    if (!remember_erased_id(activity->id)) return false;
    char path[32];
    file_path(index, "bin", path, sizeof(path));
    if (!bank_littlefs.remove(path)) return false;
    s_cache->used[index] = false;
    return true;
}

uint32_t next_id()
{
    uint32_t highest = last_erased_id();
    for (uint8_t i = 0; i < MAX_ACTIVITIES; ++i) {
        const Activity *activity = slot(i);
        if (activity != nullptr && activity->id > highest) highest = activity->id;
    }
    return highest + 1;
}

}  // namespace activity_store
