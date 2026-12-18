#pragma once

#include <stdint.h>

#include "lvgl.h"

namespace banco_ui {

// Teacher "Tarjetas NFC" screen. The screen never reads the NFC reader and never stores
// anything; the reader state comes from Info.reader_state.
//
// Preview mode (Info.demo = true): all data is EXAMPLE data supplied by the caller. The
// "Acerca la tarjeta" window and its two "Demo:" buttons only simulate a card read; the screen
// keeps a local copy of the linked flags so the demo shows the result in the list.
//
// Real mode (Info.demo = false): no "Demo:" buttons and no UIDs on screen. The window waits
// 5 s and the caller reports the outcome with the teacher_nfc_* functions below, which act on
// the screen currently open. The list only changes when the caller reports success. "Quitar"
// asks for confirmation before sending REMOVE_REQUESTED.

enum class TeacherNfcReaderState : uint8_t {
    CONNECTED,     // green chip
    DISCONNECTED,  // red chip
    UNKNOWN,       // grey chip ("Sin comprobar")
};

enum class TeacherNfcAction : uint8_t {
    BACK,
    LINK_REQUESTED,    // "Vincular" / "Cambiar" tapped (index = student)
    REMOVE_REQUESTED,  // "Quitar" tapped; in real mode, after confirming (index = student)
    TIMEOUT,
};

struct TeacherNfcStudent {
    const char *initials;     // e.g. "AA"
    const char *name;         // e.g. "Alumno A"
    bool linked;              // initial state
    const char *uid_partial;  // preview only, used when linked, e.g. "04 XX XX XX"
    const lv_img_dsc_t *photo = nullptr; // foto cuadrada del alumno; sin ella se usa el monito generico
};

struct TeacherNfcInfo {
    TeacherNfcReaderState reader_state;
    const TeacherNfcStudent *students; // must outlive the screen
    uint8_t student_count;             // clamped to 40
    bool demo = true;                  // false: real mode
    const char *empty_text = nullptr;  // shown with no students; nullptr: default text
};

struct TeacherNfcActions {
    void (*action)(TeacherNfcAction action, uint8_t index, void *context);
    void *context;
};

lv_obj_t *create_teacher_nfc_screen(lv_obj_t *screen, const TeacherNfcInfo &info,
                                    TeacherNfcActions actions);

// Real mode. All of them do nothing when the screen is not open.
bool teacher_nfc_waiting();                               // the 5 s window is waiting for a card
void teacher_nfc_show_verifying();  // freezes the countdown until a result arrives
void teacher_nfc_show_linked();                           // only while waiting: card was saved
void teacher_nfc_show_rejected(const char *message);      // only while waiting: then it retries
void teacher_nfc_set_linked(uint8_t index, bool linked);  // e.g. after a successful removal
void teacher_nfc_set_reader_state(TeacherNfcReaderState state);

} // namespace banco_ui
