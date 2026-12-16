#include "pin_screen.h"

#include <string.h>
#include <new>

#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

struct KeyContext {
    PinScreenState *state;
    PinScreenActions actions;
    char key;
};

void refresh_mask(PinScreenState *state)
{
    if (state == nullptr || state->mask_label == nullptr) return;
    char mask[7] = {};
    for (uint8_t i = 0; i < state->length && i < sizeof(mask) - 1; ++i) mask[i] = '*';
    lv_label_set_text(state->mask_label, mask);
}

void key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *key = static_cast<KeyContext *>(lv_event_get_user_data(event));
    if (key == nullptr || key->state == nullptr) return;
    PinScreenState *state = key->state;
    const uint8_t required = state->teacher ? 6 : 5;

    if (key->key == '<') {
        if (state->length > 0) state->digits[--state->length] = '\0';
        refresh_mask(state);
        return;
    }
    if (key->key == 'C') {
        clear_pin_screen(state);
        if (state->message_label != nullptr) lv_label_set_text(state->message_label, "");
        return;
    }
    if (key->key == 'B') {
        clear_pin_screen(state);
        if (key->actions.back != nullptr) key->actions.back(key->actions.context);
        return;
    }
    if (key->key == 'E') {
        if (state->length != required) {
            if (state->message_label != nullptr) lv_label_set_text(state->message_label, "PIN incompleto");
            return;
        }
        const uint8_t entered_length = state->length;
        const uint32_t user_id = state->user_id;
        char pin[sizeof(state->digits)] = {};
        memcpy(pin, state->digits, sizeof(pin));
        clear_pin_screen(state);
        if (key->actions.complete != nullptr)
            key->actions.complete(user_id, pin, entered_length, key->actions.context);
        memset(pin, 0, sizeof(pin));
        if (state->message_label != nullptr)
            lv_label_set_text(state->message_label, "Validación pendiente de servicio autorizado");
        return;
    }
    if (key->key >= '0' && key->key <= '9' && state->length < required) {
        state->digits[state->length++] = key->key;
        state->digits[state->length] = '\0';
        if (state->message_label != nullptr) lv_label_set_text(state->message_label, "");
        refresh_mask(state);
    }
}

void pin_screen_deleted_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<PinScreenState *>(lv_event_get_user_data(event));
    if (state != nullptr) {
        memset(state->digits, 0, sizeof(state->digits));
        state->length = 0;
        state->mask_label = nullptr;
        state->message_label = nullptr;
    }
}

void create_key(lv_obj_t *parent, PinScreenState *state, PinScreenActions actions,
                const char *label, char key, lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *button = create_button(parent, label, key == 'E');
    lv_obj_set_size(button, 144, key == 'B' ? 48 : 56);
    if (key == '<')
        lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_RED_PALE), LV_PART_MAIN);
    lv_obj_set_pos(button, x, y);
    // Event contexts live on the screen and are deleted with it.
    void *memory = lv_mem_alloc(sizeof(KeyContext));
    if (memory == nullptr) return;
    auto *context = new (memory) KeyContext{state, actions, key};
    lv_obj_add_event_cb(button, key_event, LV_EVENT_CLICKED, context);
    lv_obj_add_event_cb(button, [](lv_event_t *event) {
        if (event != nullptr && lv_event_get_code(event) == LV_EVENT_DELETE) {
            auto *context = static_cast<KeyContext *>(lv_event_get_user_data(event));
            if (context != nullptr) { context->~KeyContext(); lv_mem_free(context); }
        }
    }, LV_EVENT_DELETE, context);
}

} // namespace

void clear_pin_screen(PinScreenState *state)
{
    if (state == nullptr) return;
    memset(state->digits, 0, sizeof(state->digits));
    state->length = 0;
    refresh_mask(state);
}

void set_pin_screen_message(PinScreenState *state, const char *message)
{
    if (state != nullptr && state->message_label != nullptr)
        lv_label_set_text(state->message_label, message != nullptr ? message : "");
}

lv_obj_t *create_pin_screen(lv_obj_t *screen, PinScreenState *state, PinScreenActions actions)
{
    if (screen == nullptr || state == nullptr) return nullptr;
    style_screen(screen);
    lv_obj_add_event_cb(screen, pin_screen_deleted_event, LV_EVENT_DELETE, state);
    create_page_heading(screen, "Verificación de usuario",
        state->teacher ? "Maestro · introduce 6 dígitos" : "Alumno · introduce 5 dígitos");
    lv_obj_t *panel = create_panel(screen, 492, 318);
    lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 112);
    state->mask_label = create_label(screen, "", COLOR_TEXT);
    lv_obj_set_width(state->mask_label, 360);
    lv_obj_set_style_text_font(state->mask_label, ui_title_font(), 0);
    lv_obj_set_style_text_align(state->mask_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(state->mask_label, LV_ALIGN_TOP_MID, 0, 114);
    state->message_label = create_label(screen, "", COLOR_RED);
    set_single_line_label(state->message_label, 452);
    lv_obj_set_style_text_align(state->message_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(state->message_label, LV_ALIGN_TOP_MID, 0, 148);

    lv_obj_t *pad = lv_obj_create(screen);
    lv_obj_remove_style_all(pad);
    lv_obj_set_size(pad, 468, 248);
    lv_obj_align(pad, LV_ALIGN_TOP_MID, 0, 180);
    lv_obj_clear_flag(pad, LV_OBJ_FLAG_SCROLLABLE);
    const char *labels[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "Borrar", "0", "Entrar"};
    const char keys[] = {'1','2','3','4','5','6','7','8','9','<','0','E'};
    for (uint8_t i = 0; i < 12; ++i) {
        const lv_coord_t x = (i % 3) * 156;
        const lv_coord_t y = (i / 3) * 62;
        create_key(pad, state, actions, labels[i], keys[i], x, y);
    }
    create_key(screen, state, actions, "Volver", 'B', 32, 400);
    refresh_mask(state);
    return screen;
}

} // namespace banco_ui
