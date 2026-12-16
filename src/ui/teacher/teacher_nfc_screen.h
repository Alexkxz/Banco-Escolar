#pragma once

#include <stdint.h>

#include "lvgl.h"

namespace banco_ui {

// Teacher "Tarjetas NFC" screen (visual design only).
// ALL data shown here is EXAMPLE data supplied by the caller (Alumno A, UID "04 XX XX XX"...).
// The reader state is NOT invented by the screen: it comes from Info.reader_state.
// The "Acerca la tarjeta" window and its two "Demo:" buttons only simulate a card read; the
// screen keeps a local copy of the linked flags so the demo shows the result in the list.

enum class TeacherNfcReaderState : uint8_t {
    CONNECTED,     // green chip
    DISCONNECTED,  // red chip
    UNKNOWN,       // grey chip ("Sin comprobar")
};

enum class TeacherNfcAction : uint8_t {
    BACK,
    LINK_REQUESTED,    // "Vincular" / "Cambiar" tapped (index = student)
    REMOVE_REQUESTED,  // "Quitar" tapped (index = student)
    TIMEOUT,
};

struct TeacherNfcStudent {
    const char *initials;     // e.g. "AA"
    const char *name;         // e.g. "Alumno A"
    bool linked;              // initial state
    const char *uid_partial;  // only used when linked, e.g. "04 XX XX XX"
};

struct TeacherNfcInfo {
    TeacherNfcReaderState reader_state;
    const TeacherNfcStudent *students; // must outlive the screen
    uint8_t student_count;             // clamped to 32
};

struct TeacherNfcActions {
    void (*action)(TeacherNfcAction action, uint8_t index, void *context);
    void *context;
};

lv_obj_t *create_teacher_nfc_screen(lv_obj_t *screen, const TeacherNfcInfo &info,
                                    TeacherNfcActions actions);

} // namespace banco_ui
