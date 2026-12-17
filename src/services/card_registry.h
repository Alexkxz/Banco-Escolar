#pragma once

#include <stdint.h>

// Student card links kept in NVS. Only a salted hash of each card UID is stored: it cannot be
// read back and nothing is written to logs. Links are keyed by student_id (list number).
// Each student has at most one card and each card belongs to at most one student.
// Independent of LVGL. Not thread safe: call everything from the same task (the LVGL task).
namespace card_registry {

enum class LinkResult : uint8_t { OK, USED_BY_OTHER_STUDENT, TEACHER_CARD, WRITE_FAILED };

uint8_t find_student(const uint8_t *uid, uint8_t length);  // 0 = unknown card
bool is_linked(uint8_t student_id);
// Replaces the previous card of the student, if any.
LinkResult link(uint8_t student_id, const uint8_t *uid, uint8_t length);
bool remove(uint8_t student_id);  // true when the student ends up without a card

}  // namespace card_registry
