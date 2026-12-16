#pragma once

#include <stdint.h>
#include "lvgl.h"

namespace banco_ui {

struct PinScreenState {
    uint32_t user_id = 0;
    bool teacher = false;
    char digits[7] = {};
    uint8_t length = 0;
    lv_obj_t *mask_label = nullptr;
    lv_obj_t *message_label = nullptr;
};

// Valid only during this synchronous callback. The receiver must verify immediately
// and must not retain or log the PIN.
using PinComplete = void (*)(uint32_t user_id, const char *pin,
                             uint8_t entered_length, void *context);
using PinBack = void (*)(void *context);

struct PinScreenActions {
    PinComplete complete = nullptr;
    PinBack back = nullptr;
    void *context = nullptr;
};

// PIN input is transient UI state and is exposed only to the synchronous verifier callback.
lv_obj_t *create_pin_screen(lv_obj_t *screen, PinScreenState *state,
                            PinScreenActions actions = {});
void clear_pin_screen(PinScreenState *state);
void set_pin_screen_message(PinScreenState *state, const char *message);

} // namespace banco_ui
