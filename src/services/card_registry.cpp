#include "card_registry.h"

#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <mbedtls/md.h>
#include <stddef.h>
#include <string.h>

#include "access_control.h"

namespace card_registry {
namespace {

constexpr char NAMESPACE[] = "banco_cards";
constexpr char LINKS_KEY[] = "links";
constexpr uint8_t VERSION = 1;
constexpr uint8_t CAPACITY = 64;
constexpr size_t SALT_BYTES = 16;
constexpr size_t HASH_BYTES = 32;
constexpr uint16_t ROUNDS = 2000;  // same cost as access_control

// Only bytes, so there is no padding. NVS holds the header plus the `count` used entries.
struct Entry {
    uint8_t student_id;
    uint8_t hash[HASH_BYTES];
};

struct Table {
    uint8_t version;
    uint8_t count;
    uint8_t salt[SALT_BYTES];  // one salt for the whole table: a lookup derives the hash once
    Entry entries[CAPACITY];
};

Table *s_table = nullptr;  // PSRAM copy of what is stored

size_t stored_size(uint8_t count) { return offsetof(Table, entries) + count * sizeof(Entry); }

void reset(Table &value)
{
    memset(&value, 0, sizeof(value));
    value.version = VERSION;
    esp_fill_random(value.salt, sizeof(value.salt));
}

// nullptr when NVS or memory fail; it is tried again on the next call, so a read error can
// never end up overwriting the stored links with an empty table.
Table *table()
{
    if (s_table != nullptr) return s_table;
    Table *fresh = static_cast<Table *>(heap_caps_calloc(1, sizeof(Table), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (fresh == nullptr) return nullptr;
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) {
        heap_caps_free(fresh);
        return nullptr;
    }
    bool valid = false;
    if (preferences.isKey(LINKS_KEY)) {
        const size_t size = preferences.getBytesLength(LINKS_KEY);
        if (size >= stored_size(0) && size <= sizeof(Table)) {
            if (preferences.getBytes(LINKS_KEY, fresh, size) != size) {
                preferences.end();
                heap_caps_free(fresh);
                return nullptr;
            }
            valid = fresh->version == VERSION && fresh->count <= CAPACITY && size == stored_size(fresh->count);
        }
    }
    preferences.end();
    if (!valid) reset(*fresh);  // nothing stored yet, or an unknown format
    s_table = fresh;
    return s_table;
}

bool save(const Table &value)
{
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    const size_t size = stored_size(value.count);
    const bool ok = preferences.putBytes(LINKS_KEY, &value, size) == size;
    preferences.end();
    return ok;
}

bool derive(const uint8_t *salt, const uint8_t *secret, size_t length, uint8_t *hash)
{
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (info == nullptr) return false;
    mbedtls_md_context_t context;
    mbedtls_md_init(&context);
    bool ok = mbedtls_md_setup(&context, info, 1) == 0 &&
              mbedtls_md_hmac_starts(&context, salt, SALT_BYTES) == 0 &&
              mbedtls_md_hmac_update(&context, secret, length) == 0 &&
              mbedtls_md_hmac_finish(&context, hash) == 0;
    for (uint16_t round = 1; ok && round < ROUNDS; ++round) {
        ok = mbedtls_md_hmac_reset(&context) == 0 &&
             mbedtls_md_hmac_update(&context, hash, HASH_BYTES) == 0 &&
             mbedtls_md_hmac_update(&context, secret, length) == 0 &&
             mbedtls_md_hmac_finish(&context, hash) == 0;
    }
    mbedtls_md_free(&context);
    return ok;
}

bool valid_uid(const uint8_t *uid, uint8_t length) { return uid != nullptr && length >= 4; }

int index_of_student(const Table &value, uint8_t student_id)
{
    for (uint8_t i = 0; i < value.count; ++i)
        if (value.entries[i].student_id == student_id) return i;
    return -1;
}

int index_of_hash(const Table &value, const uint8_t *hash)
{
    for (uint8_t i = 0; i < value.count; ++i) {
        uint8_t difference = 0;
        for (size_t b = 0; b < HASH_BYTES; ++b)
            difference |= static_cast<uint8_t>(hash[b] ^ value.entries[i].hash[b]);
        if (difference == 0) return i;
    }
    return -1;
}

}  // namespace

uint8_t find_student(const uint8_t *uid, uint8_t length)
{
    if (!valid_uid(uid, length)) return 0;
    const Table *links = table();
    if (links == nullptr || links->count == 0) return 0;
    uint8_t hash[HASH_BYTES] = {};
    if (!derive(links->salt, uid, length, hash)) return 0;
    const int found = index_of_hash(*links, hash);
    memset(hash, 0, sizeof(hash));
    // A card that later became the teacher card stops working as a student card.
    if (found < 0 || access_control::is_teacher_card(uid, length)) return 0;
    return links->entries[found].student_id;
}

bool is_linked(uint8_t student_id)
{
    const Table *links = table();
    return student_id != 0 && links != nullptr && index_of_student(*links, student_id) >= 0;
}

LinkResult link(uint8_t student_id, const uint8_t *uid, uint8_t length)
{
    if (student_id == 0 || !valid_uid(uid, length)) return LinkResult::WRITE_FAILED;
    if (access_control::is_teacher_card(uid, length)) return LinkResult::TEACHER_CARD;
    Table *links = table();
    if (links == nullptr) return LinkResult::WRITE_FAILED;
    Entry entry = {};
    entry.student_id = student_id;
    if (!derive(links->salt, uid, length, entry.hash)) return LinkResult::WRITE_FAILED;

    const int owner = index_of_hash(*links, entry.hash);
    if (owner >= 0)
        return links->entries[owner].student_id == student_id ? LinkResult::OK
                                                              : LinkResult::USED_BY_OTHER_STUDENT;

    int slot = index_of_student(*links, student_id);
    const uint8_t old_count = links->count;
    if (slot < 0) {
        if (links->count >= CAPACITY) return LinkResult::WRITE_FAILED;
        slot = links->count++;
    }
    const Entry old_entry = links->entries[slot];
    links->entries[slot] = entry;
    if (save(*links)) return LinkResult::OK;
    links->entries[slot] = old_entry;
    links->count = old_count;
    return LinkResult::WRITE_FAILED;
}

bool remove(uint8_t student_id)
{
    Table *links = table();
    if (student_id == 0 || links == nullptr) return false;
    const int slot = index_of_student(*links, student_id);
    if (slot < 0) return true;
    const Entry old_entry = links->entries[slot];
    links->entries[slot] = links->entries[links->count - 1];
    --links->count;
    if (save(*links)) return true;
    ++links->count;
    links->entries[links->count - 1] = links->entries[slot];
    links->entries[slot] = old_entry;
    return false;
}

}  // namespace card_registry
