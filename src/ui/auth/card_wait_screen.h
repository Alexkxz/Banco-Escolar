#pragma once

#include <stdint.h>
#include "lvgl.h"

namespace banco_ui {

enum class CardWaitAction : uint8_t {
    BACK_TO_START,   // cancelled, timed out, or "not registered" message finished
    CARD_READ        // the "accepted" message finished
};

using CardWaitActionHandler = void (*)(CardWaitAction action, void *context);

struct CardWaitActions {
    CardWaitActionHandler action = nullptr;
    void *context = nullptr;
    bool demo = true;                // show the two buttons that preview the results
    const char *title = nullptr;     // nullptr: "Con tarjeta"
    const char *subtitle = nullptr;
};

// 5-second window to present a card, shown as a ring that empties. Visual only:
// it never reads the NFC reader. The caller reports the outcome with the functions below,
// which act on the card wait screen currently open.
lv_obj_t *create_card_wait_screen(lv_obj_t *screen, CardWaitActions actions = {});
void card_wait_show_verifying();  // freezes the countdown until a result arrives
void card_wait_show_accepted(const char *title, const char *detail);
void card_wait_show_rejected(const char *title);
void card_wait_set_reader_ready(bool ready);

} // namespace banco_ui
