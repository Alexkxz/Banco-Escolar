#pragma once

#include <stddef.h>
#include <stdint.h>

// Teacher activities (rewards and charges) kept in LittleFS, one file per activity:
// /data/tact_NN.bin. A file is replaced as a whole (temporary file + rename), so a power
// cut leaves either the previous version or the new one. Call from the LVGL task only.
namespace activity_store {

constexpr uint8_t MAX_ACTIVITIES = 40;
constexpr uint8_t MAX_PARTICIPANTS = 40;
constexpr size_t NAME_BYTES = 40;

enum class Kind : uint8_t { REWARD, CHARGE };
enum class Status : uint8_t { ACTIVE, FINISHED, CANCELLED };

// PENDING is written before the money moves: after a failure or a power cut the movement
// `movement_id` tells whether it happened.
enum class Mark : uint8_t { NONE, PENDING, DONE };

struct Participant {
    uint64_t movement_id;  // PENDING: the id the movement will take. DONE: the id it took
    uint8_t student_id;
    Mark mark;
    uint8_t reserved[6];
};

struct Activity {
    uint32_t magic;    // set by save()
    uint16_t version;  // set by save()
    uint16_t bytes;    // set by save()
    uint32_t id;
    uint32_t amount;            // per student, in Aureos
    int64_t created_at;         // Unix seconds
    int64_t closed_at;          // 0 while active
    uint16_t duration_minutes;  // 0: no time limit
    Kind kind;
    Status status;
    uint8_t count;  // participants in use
    uint8_t field;  // campo formativo: numero 1-based de activity_fields (0: ninguno); antes reserved
    uint8_t reserved[2];
    char name[NAME_BYTES];
    Participant participants[MAX_PARTICIPANTS];
    uint32_t checksum;  // set by save()
    uint32_t padding;
};

static_assert(sizeof(Participant) == 16, "activity participant layout");
static_assert(sizeof(Activity) == 728, "activity file layout");

// Reads every file once. false while storage is not ready or there is no memory.
bool load();
// Files that exist but cannot be read or are not valid. They are never overwritten.
uint8_t damaged_count();
const Activity *slot(uint8_t index);  // nullptr when empty or damaged
int find(uint32_t id);                // slot index, or -1
// Writes and verifies the activity. On failure the stored (and cached) version is unchanged.
bool save(uint8_t index, const Activity &value);
// A slot for a new activity: an empty one, or else the oldest closed activity without
// unconfirmed movements. -1 when there is none.
int free_slot();
// Deletes a closed activity without unconfirmed movements. Money movements stay in the
// account histories.
bool erase(uint8_t index);
uint32_t next_id();  // never repeats, also after erase()

}  // namespace activity_store
