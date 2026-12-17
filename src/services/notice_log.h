#pragma once

#include <stdint.h>

// Teacher notices kept in NVS (newest first, at most MAX_NOTICES). Only the kind of event and
// its time are stored, never names or card data. Call everything from the LVGL task.
namespace notice_log {

enum class Type : uint8_t { TEACHER_LOCKOUT = 1, UNKNOWN_CARD, STUDENTS_UNAVAILABLE, WIFI_LOST, CLOCK_UNSYNCED, ACTIVITY_TIME_OVER };

struct Notice {
    uint8_t type;       // Type
    uint8_t read;       // 0 = new
    uint16_t repeats;   // times it happened while still unread
    uint32_t when;      // Unix seconds of the last time; 0 = clock not set
};

constexpr uint8_t MAX_NOTICES = 20;

// A notice of the same type that is still unread is refreshed instead of repeated.
void add(Type type, uint32_t when);
uint8_t count();
const Notice *at(uint8_t index);  // 0 = newest
uint8_t unread();
void mark_all_read();

}  // namespace notice_log
