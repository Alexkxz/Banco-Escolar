#pragma once

#include <stdint.h>
#include "lvgl.h"

namespace banco_ui {

enum class CardWaitAction : uint8_t {
    BACK_TO_START,   // cancelled, timed out, or "not registered" message finished
    DEMO_CARD_READ   // demo "card read" message finished (no real session is opened)
};

using CardWaitActionHandler = void (*)(CardWaitAction action, void *context);

struct CardWaitActions {
    CardWaitActionHandler action = nullptr;
    void *context = nullptr;
};

// 5-second window to present a card, shown as a ring that empties. Visual only:
// it never reads the NFC reader. The two demo buttons only preview the result states.
lv_obj_t *create_card_wait_screen(lv_obj_t *screen, CardWaitActions actions = {});

} // namespace banco_ui
