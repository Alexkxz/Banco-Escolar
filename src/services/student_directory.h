#pragma once

#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>

#include "../data/roster_sd.h"

// Students shown at login, copied from the microSD roster (roster_sd) with their optional
// photo `banco_escolar/fotos/<list number>.jpg`. The copy only changes through reload(), so
// screens may keep pointers into it until they are redrawn.
namespace student_directory {

struct Student {
    uint8_t id;                  // list number, used as student_id
    uint8_t grade;
    char name[64];
    char grade_text[8];          // "3.º"
    const lv_img_dsc_t *photo;   // nullptr when there is no photo
};

// Call from loop() only. Returns true once the list is ready (it then stays ready).
bool load();
// Takes the roster again after roster_store changed the card. Call from the LVGL task, then
// redraw any screen that lists students. Photos already loaded are kept by list number; a new
// student's photo appears after a restart.
bool reload();
// Loads the photo of a student who had none. false if there is no photo or it cannot be shown.
bool load_photo(uint8_t id);
bool ready();
size_t count();                                  // 0 until ready
const Student *at(size_t index);                 // alphabetical order
const Student *find(uint8_t id);
// Private copy of the academic records taken by load(); it never changes either.
const roster::Roster *records();                 // nullptr until ready

}  // namespace student_directory
