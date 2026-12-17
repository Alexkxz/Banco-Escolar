#include "notice_log.h"

#include <Preferences.h>
#include <string.h>

namespace notice_log {
namespace {

constexpr char NAMESPACE[] = "banco_notice";
constexpr char KEY[] = "list";

Notice s_list[MAX_NOTICES] = {};
uint8_t s_count = 0;
bool s_loaded = false;

void load()
{
    if (s_loaded) return;
    s_loaded = true;
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, true)) return;  // nothing stored yet
    const size_t size = preferences.getBytesLength(KEY);
    if (size > 0 && size <= sizeof(s_list) && size % sizeof(Notice) == 0 &&
        preferences.getBytes(KEY, s_list, size) == size)
        s_count = static_cast<uint8_t>(size / sizeof(Notice));
    preferences.end();
}

void save()
{
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return;
    preferences.putBytes(KEY, s_list, s_count * sizeof(Notice));
    preferences.end();
}

}  // namespace

void add(Type type, uint32_t when)
{
    load();
    Notice fresh = {static_cast<uint8_t>(type), 0, 1, when};
    uint8_t drop = s_count < MAX_NOTICES ? s_count : MAX_NOTICES - 1;  // slot that gets overwritten
    for (uint8_t i = 0; i < s_count; ++i) {
        if (s_list[i].type != fresh.type || s_list[i].read != 0) continue;
        fresh.repeats = s_list[i].repeats < 999 ? s_list[i].repeats + 1 : 999;
        drop = i;
        break;
    }
    if (drop == s_count && s_count < MAX_NOTICES) ++s_count;
    memmove(&s_list[1], &s_list[0], drop * sizeof(Notice));
    s_list[0] = fresh;
    save();
}

uint8_t count() { load(); return s_count; }

const Notice *at(uint8_t index)
{
    load();
    return index < s_count ? &s_list[index] : nullptr;
}

uint8_t unread()
{
    load();
    uint8_t total = 0;
    for (uint8_t i = 0; i < s_count; ++i)
        if (s_list[i].read == 0) ++total;
    return total;
}

void mark_all_read()
{
    load();
    if (unread() == 0) return;
    for (uint8_t i = 0; i < s_count; ++i) s_list[i].read = 1;
    save();
}

}  // namespace notice_log
