#include "access_control.h"

#include <Preferences.h>
#include <esp_system.h>
#include <stdio.h>
#include <mbedtls/md.h>
#include <string.h>

namespace access_control {
namespace {

constexpr char NAMESPACE[] = "banco_acc";
constexpr char CODE_KEY[] = "t_code";
constexpr char CARD_KEY[] = "t_card";
constexpr size_t SALT_BYTES = 16;
constexpr size_t HASH_BYTES = 32;
constexpr uint16_t ROUNDS = 2000;  // keeps one check well under a frame or two

struct Record {
    uint8_t salt[SALT_BYTES];
    uint8_t hash[HASH_BYTES];
};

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

bool read_record(const char *key, Record &record)
{
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, true)) return false;  // nothing stored yet
    const bool ok = preferences.getBytesLength(key) == sizeof(record) &&
                    preferences.getBytes(key, &record, sizeof(record)) == sizeof(record);
    preferences.end();
    return ok;
}

bool store(const char *key, const uint8_t *secret, size_t length)
{
    Record record = {};
    esp_fill_random(record.salt, sizeof(record.salt));
    if (!derive(record.salt, secret, length, record.hash)) return false;
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    const bool ok = preferences.putBytes(key, &record, sizeof(record)) == sizeof(record);
    preferences.end();
    return ok;
}

bool matches(const char *key, const uint8_t *secret, size_t length)
{
    Record record = {};
    uint8_t hash[HASH_BYTES] = {};
    if (!read_record(key, record) || !derive(record.salt, secret, length, hash)) return false;
    uint8_t difference = 0;
    for (size_t i = 0; i < HASH_BYTES; ++i) difference |= static_cast<uint8_t>(hash[i] ^ record.hash[i]);
    memset(hash, 0, sizeof(hash));
    return difference == 0;
}

bool valid_code(const char *code)
{
    if (code == nullptr || strlen(code) != CODE_LENGTH) return false;
    for (size_t i = 0; i < CODE_LENGTH; ++i)
        if (code[i] < '0' || code[i] > '9') return false;
    return true;
}

void student_key(uint8_t id, char (&key)[8])
{
    snprintf(key, sizeof(key), "s%u", static_cast<unsigned>(id));
}

}  // namespace

bool has_teacher_code()
{
    Record record = {};
    return read_record(CODE_KEY, record);
}

bool set_teacher_code(const char *code)
{
    return valid_code(code) && store(CODE_KEY, reinterpret_cast<const uint8_t *>(code), CODE_LENGTH);
}

bool verify_teacher_code(const char *code)
{
    return valid_code(code) && matches(CODE_KEY, reinterpret_cast<const uint8_t *>(code), CODE_LENGTH);
}

bool has_student_code(uint8_t id)
{
    if (id == 0) return false;
    char key[8];
    student_key(id, key);
    Record record = {};
    return read_record(key, record);
}

bool set_student_code(uint8_t id, const char *code)
{
    if (id == 0 || !valid_code(code)) return false;
    char key[8];
    student_key(id, key);
    return store(key, reinterpret_cast<const uint8_t *>(code), CODE_LENGTH);
}

bool verify_student_code(uint8_t id, const char *code)
{
    if (id == 0 || !valid_code(code)) return false;
    char key[8];
    student_key(id, key);
    return matches(key, reinterpret_cast<const uint8_t *>(code), CODE_LENGTH);
}

bool clear_student_code(uint8_t id)
{
    if (id == 0) return false;
    char key[8];
    student_key(id, key);
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    if (preferences.isKey(key)) preferences.remove(key);
    preferences.end();
    return true;
}

bool has_teacher_card()
{
    Record record = {};
    return read_record(CARD_KEY, record);
}

bool set_teacher_card(const uint8_t *uid, uint8_t length)
{
    return uid != nullptr && length >= 4 && store(CARD_KEY, uid, length);
}

bool is_teacher_card(const uint8_t *uid, uint8_t length)
{
    return uid != nullptr && length >= 4 && matches(CARD_KEY, uid, length);
}

}  // namespace access_control
