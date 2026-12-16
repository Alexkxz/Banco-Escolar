#pragma once

#include <stdint.h>
#include "lvgl.h"

namespace banco_ui {

enum class WelcomeAction : uint8_t {
    OPEN_CARD_LOGIN,
    OPEN_USER_LOGIN
};

using WelcomeActionHandler = void (*)(WelcomeAction action, void *context);

struct WelcomeScreenActions {
    WelcomeActionHandler action = nullptr;
    void *context = nullptr;
};

// Start screen: choose how to sign in. Visual only; it never reads a card or grants access.
lv_obj_t *create_welcome_screen(lv_obj_t *screen,
                                WelcomeScreenActions actions = {});

} // namespace banco_ui
