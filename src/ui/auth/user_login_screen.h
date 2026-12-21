#pragma once

#include <stddef.h>
#include <stdint.h>
#include "lvgl.h"
#include "login_screen.h" // reuses LoginUser (id, display name, role label, optional avatar)

namespace banco_ui {

// Verifier supplied by the caller. The password is valid only during this synchronous call;
// the receiver must not keep or log it. Returns true when the password is correct.
using UserPasswordVerify = bool (*)(uint32_t user_id, const char *password, void *context);
using UserLoginEvent = void (*)(uint32_t user_id, void *context);
using UserLoginBack = void (*)(void *context);

struct UserLoginActions {
    UserPasswordVerify verify = nullptr;
    UserLoginEvent accepted = nullptr; // password verified
    UserLoginEvent locked = nullptr;   // 3 failed attempts: notify the teacher
    UserLoginBack back = nullptr;      // left the picker without choosing
    void *context = nullptr;
    // Optional. When it returns false the user enters by tapping the tile, with no password.
    bool (*needs_password)(uint32_t user_id, void *context) = nullptr;
    // Optional. With create_password set, a user who has none types a new one twice.
    bool (*has_password)(uint32_t user_id, void *context) = nullptr;
    bool (*create_password)(uint32_t user_id, const char *password, void *context) = nullptr;
    bool replace_password = false;     // open the first user directly to choose a new one
    uint32_t open_user_id = 0xFFFFFFFFu; // open this user's password view directly (e.g. after a card read)
    bool demo = true;                  // say on screen that no session is opened
    const char *picker_note = nullptr; // replaces "Toca tu nombre"
};

// Failed attempts and the lock survive leaving the screen (until restart).
// Two views on one screen: a paged avatar picker (teacher first, then the rest in the
// order given) and the 8-digit numeric password entry for the chosen user.
// Visual component only: it stores no password and grants no access by itself.
lv_obj_t *create_user_login_screen(lv_obj_t *screen, const LoginUser *users,
                                   size_t user_count, UserLoginActions actions = {});

} // namespace banco_ui
