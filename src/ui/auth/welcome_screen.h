#pragma once

#include <stdint.h>
#include "lvgl.h"

namespace banco_ui {

enum class WelcomeAction : uint8_t {
    OPEN_CARD_LOGIN,
    OPEN_USER_LOGIN,
    OPEN_TRANSFER       // tarjeta, clave y directo a Transferir
};

using WelcomeActionHandler = void (*)(WelcomeAction action, void *context);

struct WelcomeScreenActions {
    WelcomeActionHandler action = nullptr;
    void *context = nullptr;
};

// Live values for the status row. Texts are copied.
struct WelcomeStatus {
    const char *nfc;
    bool nfc_ok;
    const char *wifi;
    bool wifi_ok;
    const char *sd;
    bool sd_ok;
};


// Start screen: choose how to sign in. Visual only; it never reads a card or grants access.
// With `live` false the status row shows example values.
lv_obj_t *create_welcome_screen(lv_obj_t *screen,
                                WelcomeScreenActions actions = {}, bool live = false);

// Refreshes the status row of the live welcome screen currently open, if any.
void update_welcome_status(const WelcomeStatus &status);

} // namespace banco_ui
