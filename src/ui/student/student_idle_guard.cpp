#include "student_idle_guard.h"

#include <new>

#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

struct GuardState {
    lv_obj_t *warning = nullptr;
    lv_timer_t *timer = nullptr;
    void (*on_timeout)(void *) = nullptr;
    void *context = nullptr;
};

void guard_timer(lv_timer_t *timer)
{
    auto *state = static_cast<GuardState *>(timer->user_data);
    if (state == nullptr) return;
    const uint32_t idle = lv_disp_get_inactive_time(nullptr);
    if (idle >= STUDENT_IDLE_LIMIT_MS) {
        lv_timer_pause(timer); // fire once
        if (state->on_timeout != nullptr) state->on_timeout(state->context);
        return;
    }
    if (state->warning == nullptr) return;
    if (idle >= STUDENT_IDLE_WARNING_MS) {
        const uint32_t remaining = (STUDENT_IDLE_LIMIT_MS - idle + 999) / 1000;
        char text[40];
        lv_snprintf(text, sizeof(text), "Cerrando sesión en %u...", static_cast<unsigned>(remaining));
        lv_label_set_text(state->warning, text);
        lv_obj_clear_flag(state->warning, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(state->warning, LV_OBJ_FLAG_HIDDEN);
    }
}

void free_guard_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<GuardState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    if (state->timer != nullptr) lv_timer_del(state->timer);
    state->~GuardState();
    lv_mem_free(state);
}

} // namespace

lv_obj_t *start_student_idle_guard(lv_obj_t *screen, lv_coord_t x, lv_coord_t y, lv_coord_t width,
                              void (*on_timeout)(void *context), void *context)
{
    if (screen == nullptr) return nullptr;
    void *memory = lv_mem_alloc(sizeof(GuardState));
    if (memory == nullptr) return nullptr;
    auto *state = new (memory) GuardState();
    state->on_timeout = on_timeout;
    state->context = context;
    lv_obj_add_event_cb(screen, free_guard_event, LV_EVENT_DELETE, state);

    state->warning = create_label(screen, "", COLOR_GOLD);
    lv_obj_set_style_text_font(state->warning, ui_title_font(), 0);
    set_single_line_label(state->warning, width);
    lv_obj_set_style_text_align(state->warning, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(state->warning, x, y);
    lv_obj_add_flag(state->warning, LV_OBJ_FLAG_HIDDEN);
    lv_disp_trig_activity(nullptr); // count from now
    state->timer = lv_timer_create(guard_timer, 1000, state);
    return state->warning;
}

} // namespace banco_ui
