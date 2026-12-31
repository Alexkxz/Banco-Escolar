#pragma once

#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>

// Writes the school files of the microSD (banco_escolar/), which are the only up-to-date copy.
//
// Every change may touch several files and is all or nothing:
//   1. the previous version of each file is copied to banco_escolar/respaldo/ (the first one
//      ever seen is also kept as respaldo/original_*),
//   2. a journal (respaldo/pendiente.json) is written,
//   3. the new files are written and read back with roster::load(),
//   4. the journal is removed.
// If anything fails, or power is cut, the files are restored from the copies: at once, or by
// recover() before the next load. Nothing about money or cards is touched here.
//
// Call from one task at a time, only while student_directory is ready (it gives the committed
// records), except recover(). After a change returns true, call student_directory::reload().
namespace roster_store {

constexpr uint8_t MAX_ID = 99;

// Restores an interrupted change. true when the files are consistent (or there is no card).
bool recover();

// List numbers of removed students. They are never given to somebody else.
bool read_retired(bool (&retired)[MAX_ID + 1]);
bool student_file_exists(uint8_t id, bool &exists);

bool add_student(uint8_t id, const char *name, uint8_t grade);
bool update_student(uint8_t id, const char *name, uint8_t grade);
bool remove_student(uint8_t id);  // the record file stays on the card

// `index` is the position in the manifest, or -1 to look for `date` (AAAA-MM-DD) and add it
// when missing. Negative values mean "no data".
bool set_fluency(uint8_t id, int index, const char *date, int16_t ppm);
// `words` belongs to the dictation, so it changes for the whole group. A first trimester
// dictation also recalculates calificacion_dictado_t1.
bool set_dictation(uint8_t id, int index, const char *date, uint16_t words, int16_t errors);
// Scores in tenths (0..30). `remove` deletes the record (reading not done).
bool set_reading(uint8_t id, uint8_t term, uint8_t number, const int16_t (&score_x10)[3], bool remove);

// Replaces whole files received from the teacher's Panel (keys relative to banco_escolar/), with the
// same copies, journal and read-back as any other change. The caller decides which names are allowed.
bool apply_files(JsonObjectConst files);

const char *error();  // why the last call failed, in Spanish, for the teacher

}  // namespace roster_store
