#pragma once

#include <stdint.h>

#include "lvgl.h"

// Teacher "Tarjetas NFC" view on real data: links a card to each student of the microSD list.
// It never touches the reader: the firmware (main.cpp) passes the cards in.
// Every function must be called from the LVGL task.
namespace teacher_cards {

void create(lv_obj_t *screen);                        // the CARDS view
bool waiting_for_card();                              // true while the link window is open
void show_verifying();  // a card was read and is about to be checked
void on_card(const uint8_t *uid, uint8_t length);     // a card was read while waiting
void set_reader_ready(bool ready);                    // optional: updates the reader chip

}  // namespace teacher_cards
