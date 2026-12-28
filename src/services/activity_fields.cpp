#include "activity_fields.h"

#include <Preferences.h>
#include <stdio.h>
#include <string.h>

namespace activity_fields {
namespace {

constexpr char NAMESPACE[] = "banco_fld";
constexpr char COUNT_KEY[] = "n";

char s_names[MAX_FIELDS][NAME_BYTES];
const char *s_pointers[MAX_FIELDS];
uint8_t s_count = 0;
bool s_loaded = false;

void key_for(uint8_t index, char (&key)[8]) { snprintf(key, sizeof(key), "f%u", static_cast<unsigned>(index)); }

void load()
{
    if (s_loaded) return;
    s_loaded = true;
    s_count = 0;
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, true)) return;  // nada guardado todavia
    const uint8_t stored = preferences.getUChar(COUNT_KEY, 0);
    for (uint8_t i = 0; i < stored && i < MAX_FIELDS; ++i) {
        char key[8];
        key_for(i, key);
        String value = preferences.getString(key, "");
        if (value.isEmpty()) break;
        snprintf(s_names[i], sizeof(s_names[i]), "%s", value.c_str());
        s_pointers[i] = s_names[i];
        ++s_count;
    }
    preferences.end();
}

bool same_name(const char *a, const char *b)
{
    for (;; ++a, ++b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x + 32);
        if (y >= 'A' && y <= 'Z') y = static_cast<char>(y + 32);
        if (x != y) return false;
        if (x == '\0') return true;
    }
}

}  // namespace

uint8_t count()
{
    load();
    return s_count;
}

const char *const *names()
{
    load();
    return s_pointers;
}

uint8_t find(const char *name)
{
    load();
    if (name == nullptr) return 0;
    for (uint8_t i = 0; i < s_count; ++i)
        if (same_name(s_names[i], name)) return static_cast<uint8_t>(i + 1);
    return 0;
}

const char *name_of(uint8_t number)
{
    load();
    return number >= 1 && number <= s_count ? s_names[number - 1] : nullptr;
}

int add(const char *name)
{
    load();
    if (name == nullptr) return 0;
    while (*name == ' ') ++name;
    size_t length = strlen(name);
    while (length > 0 && name[length - 1] == ' ') --length;
    if (length == 0 || length >= NAME_BYTES) return 0;
    char clean[NAME_BYTES];
    memcpy(clean, name, length);
    clean[length] = '\0';
    if (find(clean) != 0) return s_count;
    if (s_count >= MAX_FIELDS) return 0;
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return 0;
    char key[8];
    key_for(s_count, key);
    const bool written = preferences.putString(key, clean) == length &&
                         preferences.putUChar(COUNT_KEY, static_cast<uint8_t>(s_count + 1)) == 1;
    preferences.end();
    if (!written) return 0;
    snprintf(s_names[s_count], sizeof(s_names[s_count]), "%s", clean);
    s_pointers[s_count] = s_names[s_count];
    ++s_count;
    return s_count;
}

}  // namespace activity_fields
