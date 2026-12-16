#pragma once

#include <stddef.h>
#include <stdint.h>
#include "lvgl.h"

namespace banco_ui {

struct LoginUser {
    uint32_t user_id;
    const char *display_name;
    const char *role_label;
    const lv_img_dsc_t *avatar = nullptr;
};

using LoginUserSelected = void (*)(uint32_t user_id, void *context);

struct LoginScreenActions {
    LoginUserSelected user_selected = nullptr;
    void *context = nullptr;
};

// Renders a user picker only. The supplied user list remains owned by the caller.
lv_obj_t *create_login_screen(lv_obj_t *screen, const LoginUser *users,
                              size_t user_count, LoginScreenActions actions = {});
void set_login_screen_message(lv_obj_t *screen, const char *message);

} // namespace banco_ui
