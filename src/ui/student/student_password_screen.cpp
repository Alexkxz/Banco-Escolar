#include "student_password_screen.h"

#include <new>
#include <string.h>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t PASSWORD_LENGTH = 8;
constexpr uint8_t MAX_FAILURES = 5;
constexpr uint32_t SUCCESS_MS = 1500;
constexpr lv_coord_t DOT_SIZE = 26;

enum class Step : uint8_t { CURRENT, NEW_PASSWORD, REPEAT };

struct PasswordState {
    StudentPasswordActions actions{nullptr, nullptr, nullptr, nullptr};
    Step step = Step::CURRENT;
    char digits[PASSWORD_LENGTH + 1] = {};
    uint8_t length = 0;
    char current[PASSWORD_LENGTH + 1] = {};   // contraseña actual ya verificada
    char fresh[PASSWORD_LENGTH + 1] = {};     // contraseña nueva del paso 2
    uint8_t failures = 0;
    bool finished = false;                    // guardada: ya no se aceptan teclas

    lv_obj_t *title = nullptr;
    lv_obj_t *subtitle = nullptr;
    lv_obj_t *dots[PASSWORD_LENGTH] = {};
    lv_obj_t *message = nullptr;
    lv_obj_t *keys = nullptr;
    lv_timer_t *timer = nullptr;
};

struct KeyContext { PasswordState *state; char key; };

void style_solid(lv_obj_t *button, uint32_t color, uint32_t pressed)
{
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
}

void wipe(char *buffer, size_t size) { memset(buffer, 0, size); }

void wipe_all(PasswordState *state)
{
    wipe(state->digits, sizeof(state->digits));
    wipe(state->current, sizeof(state->current));
    wipe(state->fresh, sizeof(state->fresh));
    state->length = 0;
}

void paint_dots(PasswordState *state)
{
    for (uint8_t i = 0; i < PASSWORD_LENGTH; ++i)
        lv_obj_set_style_bg_color(state->dots[i],
            lv_color_hex(i < state->length ? COLOR_GOLD : COLOR_BORDER), 0);
}

void clear_entry(PasswordState *state)
{
    wipe(state->digits, sizeof(state->digits));
    state->length = 0;
    paint_dots(state);
}

void set_message(PasswordState *state, const char *text, uint32_t color)
{
    lv_label_set_text(state->message, text);
    lv_obj_set_style_text_color(state->message, lv_color_hex(color), 0);
}

void show_step(PasswordState *state)
{
    static const char *const PROMPTS[] = {
        "Escribe tu contraseña actual", "Escribe la contraseña nueva", "Repite la contraseña nueva"};
    static const char *const STEPS[] = {
        "Paso 1 de 3 · 8 números", "Paso 2 de 3 · 8 números", "Paso 3 de 3 · 8 números"};
    const uint8_t index = static_cast<uint8_t>(state->step);
    lv_label_set_text(state->title, PROMPTS[index]);
    lv_label_set_text(state->subtitle, STEPS[index]);
}

void set_keys_enabled(PasswordState *state, bool enabled)
{
    const uint32_t count = lv_obj_get_child_cnt(state->keys);
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *key = lv_obj_get_child(state->keys, i);
        if (enabled) lv_obj_clear_state(key, LV_STATE_DISABLED);
        else lv_obj_add_state(key, LV_STATE_DISABLED);
    }
}

void success_tick(lv_timer_t *timer)
{
    auto *state = static_cast<PasswordState *>(timer->user_data);
    if (state == nullptr) return;
    state->timer = nullptr; // LVGL borra este temporizador de un solo uso al volver
    const StudentPasswordActions actions = state->actions;
    // Último uso de `state`: la acción puede reemplazar la pantalla.
    if (actions.action != nullptr) actions.action(StudentPasswordAction::DONE, actions.context);
}

// Vuelve al paso 2 tras un error, borrando lo escrito y la nueva anterior.
void restart_new_password(PasswordState *state, const char *text)
{
    wipe(state->fresh, sizeof(state->fresh));
    state->step = Step::NEW_PASSWORD;
    clear_entry(state);
    show_step(state);
    set_message(state, text, COLOR_RED);
}

void submit(PasswordState *state)
{
    switch (state->step) {
    case Step::CURRENT: {
        const bool ok = state->actions.verify_current != nullptr &&
                        state->actions.verify_current(state->digits, state->actions.context);
        if (ok) {
            state->failures = 0;
            memcpy(state->current, state->digits, sizeof(state->current));
            state->step = Step::NEW_PASSWORD;
            clear_entry(state);
            show_step(state);
            set_message(state, "", COLOR_MUTED);
            return;
        }
        ++state->failures;
        clear_entry(state);
        if (state->failures >= MAX_FAILURES) {
            wipe_all(state);
            const StudentPasswordActions actions = state->actions;
            // Último uso de `state`: la acción puede reemplazar la pantalla.
            if (actions.action != nullptr) actions.action(StudentPasswordAction::TIMEOUT, actions.context);
            return;
        }
        set_message(state, "Contraseña incorrecta", COLOR_RED);
        return;
    }
    case Step::NEW_PASSWORD:
        if (memcmp(state->digits, state->current, sizeof(state->current)) == 0) {
            clear_entry(state);
            set_message(state, "La nueva debe ser distinta", COLOR_RED);
            return;
        }
        memcpy(state->fresh, state->digits, sizeof(state->fresh));
        state->step = Step::REPEAT;
        clear_entry(state);
        show_step(state);
        set_message(state, "", COLOR_MUTED);
        return;
    case Step::REPEAT: {
        if (memcmp(state->digits, state->fresh, sizeof(state->fresh)) != 0) {
            restart_new_password(state, "No coinciden, escribe la nueva otra vez");
            return;
        }
        const bool saved = state->actions.save_new != nullptr &&
                           state->actions.save_new(state->digits, state->actions.context);
        if (!saved) {
            restart_new_password(state, "No se pudo guardar");
            return;
        }
        wipe_all(state);
        paint_dots(state);
        state->finished = true;
        set_keys_enabled(state, false);
        set_message(state, "¡Contraseña cambiada!", COLOR_GREEN);
        state->timer = lv_timer_create(success_tick, SUCCESS_MS, state);
        lv_timer_set_repeat_count(state->timer, 1);
        return;
    }
    }
}

void key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *key = static_cast<KeyContext *>(lv_event_get_user_data(event));
    if (key == nullptr || key->state == nullptr || key->state->finished) return;
    PasswordState *state = key->state;
    if (key->key == '<') {
        if (state->length > 0) state->digits[--state->length] = '\0';
        paint_dots(state);
        return;
    }
    if (key->key == 'C') {
        clear_entry(state);
        set_message(state, "", COLOR_MUTED);
        return;
    }
    if (key->key >= '0' && key->key <= '9' && state->length < PASSWORD_LENGTH) {
        if (state->length == 0) set_message(state, "", COLOR_MUTED);
        state->digits[state->length++] = key->key;
        state->digits[state->length] = '\0';
        paint_dots(state);
        if (state->length == PASSWORD_LENGTH) submit(state); // puede liberar `state`: no usarlo después
    }
}

void free_key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *key = static_cast<KeyContext *>(lv_event_get_user_data(event));
    if (key != nullptr) { key->~KeyContext(); lv_mem_free(key); }
}

void add_key(PasswordState *state, const char *label, char key, lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *button = create_button(state->keys, label, false);
    lv_obj_set_size(button, 138, 52);
    lv_obj_set_pos(button, x, y);
    if (key == '<') style_solid(button, COLOR_RED_PALE, COLOR_RED);
    else style_solid(button, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text != nullptr && key >= '0' && key <= '9') lv_obj_set_style_text_font(text, ui_title_font(), 0);
    void *memory = lv_mem_alloc(sizeof(KeyContext));
    if (memory == nullptr) return;
    auto *context = new (memory) KeyContext{state, key};
    lv_obj_add_event_cb(button, key_event, LV_EVENT_CLICKED, context);
    lv_obj_add_event_cb(button, free_key_event, LV_EVENT_DELETE, context);
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<PasswordState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    wipe_all(state);
    const StudentPasswordActions actions = state->actions;
    if (actions.action != nullptr) actions.action(StudentPasswordAction::BACK, actions.context);
}

void idle_timeout(void *context)
{
    auto *state = static_cast<PasswordState *>(context);
    if (state == nullptr) return;
    wipe_all(state);
    const StudentPasswordActions actions = state->actions;
    if (actions.action != nullptr) actions.action(StudentPasswordAction::TIMEOUT, actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<PasswordState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    if (state->timer != nullptr) lv_timer_del(state->timer);
    wipe_all(state);
    state->~PasswordState();
    lv_mem_free(state);
}

} // namespace

lv_obj_t *create_student_password_screen(lv_obj_t *screen, StudentPasswordActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    void *memory = lv_mem_alloc(sizeof(PasswordState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) PasswordState();
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    state->title = create_label(screen, "", COLOR_NAVY);
    lv_obj_set_style_text_font(state->title, ui_title_font(), 0);
    set_single_line_label(state->title, 744);
    lv_obj_align(state->title, LV_ALIGN_TOP_LEFT, 28, 52);
    state->subtitle = create_label(screen, "", COLOR_MUTED);
    set_single_line_label(state->subtitle, 744);
    lv_obj_align(state->subtitle, LV_ALIGN_TOP_LEFT, 30, 84);

    lv_obj_t *back = create_button(screen, "Regresar");
    style_solid(back, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_set_size(back, 160, 44);
    lv_obj_set_pos(back, 24, 400);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, state);

    lv_obj_t *entry = lv_obj_create(screen);
    lv_obj_remove_style_all(entry);
    lv_obj_set_size(entry, 800, 290);
    lv_obj_set_pos(entry, 0, 108);
    lv_obj_clear_flag(entry, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

    lv_obj_t *lock = lv_obj_create(entry);
    lv_obj_remove_style_all(lock);
    lv_obj_set_size(lock, 132, 132);
    lv_obj_set_pos(lock, 102, 60);
    lv_obj_set_style_radius(lock, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(lock, lv_color_hex(COLOR_GOLD_PALE), 0);
    lv_obj_set_style_bg_opa(lock, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(lock, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(lock, 3, 0);
    lv_obj_clear_flag(lock, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    add_art_image(lock, &art::icono_candado);

    for (uint8_t i = 0; i < PASSWORD_LENGTH; ++i) {
        lv_obj_t *dot = lv_obj_create(entry);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, DOT_SIZE, DOT_SIZE);
        lv_obj_set_pos(dot, static_cast<lv_coord_t>(400 + i * (DOT_SIZE + 14)), 4);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        state->dots[i] = dot;
    }
    state->message = create_label(entry, "", COLOR_MUTED);
    lv_obj_set_width(state->message, 446);
    lv_obj_set_style_text_align(state->message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(state->message, 330, 40);

    state->keys = lv_obj_create(entry);
    lv_obj_remove_style_all(state->keys);
    lv_obj_set_size(state->keys, 434, 226);
    lv_obj_set_pos(state->keys, 336, 64);
    lv_obj_clear_flag(state->keys, LV_OBJ_FLAG_SCROLLABLE);
    const char *labels[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "Borrar", "0", "Limpiar"};
    const char keys[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9', '<', '0', 'C'};
    for (uint8_t i = 0; i < 12; ++i)
        add_key(state, labels[i], keys[i], static_cast<lv_coord_t>((i % 3) * 148),
                static_cast<lv_coord_t>((i / 3) * 58));

    paint_dots(state);
    show_step(state);
    start_student_idle_guard(screen, 196, 406, 330, idle_timeout, state);
    return screen;
}

} // namespace banco_ui
