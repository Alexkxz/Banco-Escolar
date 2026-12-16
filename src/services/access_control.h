#pragma once

#include <stddef.h>
#include <stdint.h>

// Teacher access data kept in NVS. Only a salted hash of the code and of the card UID is
// stored: neither value can be read back and nothing is written to logs.
// Independent of LVGL.
namespace access_control {

constexpr size_t CODE_LENGTH = 8;

bool has_teacher_code();
bool set_teacher_code(const char *code);    // exactly CODE_LENGTH digits
bool verify_teacher_code(const char *code);

bool has_teacher_card();
bool set_teacher_card(const uint8_t *uid, uint8_t length);
bool is_teacher_card(const uint8_t *uid, uint8_t length);

}  // namespace access_control
