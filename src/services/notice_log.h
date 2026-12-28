#pragma once

#include <stdint.h>

// Teacher notices kept in NVS (newest first, at most MAX_NOTICES). Only the kind of event and
// its time are stored, never names or card data. Access is protected by a mutex.
namespace notice_log {

enum class Type : uint8_t {
    TEACHER_LOCKOUT = 1, UNKNOWN_CARD, STUDENTS_UNAVAILABLE, WIFI_LOST, CLOCK_UNSYNCED, ACTIVITY_TIME_OVER,
    // Almacenamiento y respaldos (se pueden agregar desde cualquier tarea)
    SD_PROBLEM, SD_RECOVERED, BACKUP_DAILY_OK, BACKUP_DAILY_FAILED, BACKUP_WEEKLY_OK, BACKUP_WEEKLY_FAILED,
    HISTORY_REBUILT, JOURNAL_RECOVERED, JOURNAL_DAMAGED, DATA_RESET, STORAGE_FAULT
};

struct Notice {
    uint8_t type;       // Type
    uint8_t read;       // 0 = new
    uint16_t repeats;   // times it happened while still unread
    uint32_t when;      // Unix seconds of the last time; 0 = clock not set
};

constexpr uint8_t MAX_NOTICES = 30;

// A notice of the same type that is still unread is refreshed instead of repeated.
void add(Type type, uint32_t when);
// Igual, con la hora actual (0 si el reloj no está sincronizado). Seguro desde cualquier tarea.
void add_now(Type type);
uint8_t count();
const Notice *at(uint8_t index);  // 0 = newest
uint8_t unread();
void mark_all_read();

}  // namespace notice_log
