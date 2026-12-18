#include "teacher_movement_screen.h"
#include "../art/art_images.h"

#include <new>
#include <stdio.h>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t QUICK_COUNT = 4;
constexpr uint32_t QUICK_VALUES[QUICK_COUNT] = {5, 10, 20, 50};
constexpr uint8_t MAX_DIGITS = 5;
constexpr uint8_t REASON_COUNT = 3;
const char *const ENTRY_REASONS[REASON_COUNT] = {"Dep\xC3\xB3sito", "Extra", "Correcci\xC3\xB3n"};
const char *const EXIT_REASONS[REASON_COUNT] = {"Compra", "Conducta", "Correcci\xC3\xB3n"};
constexpr uint32_t RESULT_MS = 3000;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t ORANGE_SOLID = 0xC2410C;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t SLATE_SOLID = 0x475569;

struct MoveState {
    TeacherMovementInfo info{};
    TeacherMovementActions actions{nullptr, nullptr};
    uint32_t amount = 0;
    lv_obj_t *number = nullptr;
    lv_obj_t *feedback = nullptr;
    lv_obj_t *quick[QUICK_COUNT] = {nullptr, nullptr, nullptr, nullptr};
    lv_obj_t *clear = nullptr;
    lv_obj_t *proceed = nullptr;
    lv_obj_t *warning = nullptr;
    lv_obj_t *overlay = nullptr;
    lv_obj_t *window = nullptr;
    const char *reason = nullptr;
    lv_obj_t *reasons[REASON_COUNT] = {nullptr, nullptr, nullptr};
    lv_obj_t *accept = nullptr;
    // keypad
    char digits[MAX_DIGITS + 1] = {0};
    lv_obj_t *pad_display = nullptr;
    lv_obj_t *pad_message = nullptr;
    lv_obj_t *pad_accept = nullptr;
    lv_timer_t *result_timer = nullptr;
    lv_timer_t *save_timer = nullptr;
    bool confirmed = false;
};

uint32_t vivid(const MoveState *s) { return s->info.is_entry ? COLOR_GREEN : COLOR_RED; }
uint32_t solid(const MoveState *s) { return s->info.is_entry ? GREEN_SOLID : ORANGE_SOLID; }
uint32_t pale(const MoveState *s) { return s->info.is_entry ? COLOR_GREEN_PALE : COLOR_RED_PALE; }

// Largest amount that may still be requested.
uint32_t limit_of(const MoveState *s)
{
    return s->info.is_entry ? s->info.max_entry : s->info.balance;
}

void paint_button(lv_obj_t *button, uint32_t color, uint32_t pressed)
{
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
}

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h, uint32_t color, uint32_t pressed)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    paint_button(button, color, pressed);
    return button;
}

void set_enabled(lv_obj_t *button, bool enabled)
{
    if (button == nullptr) return;
    if (enabled) lv_obj_clear_state(button, LV_STATE_DISABLED);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
}

void update_view(MoveState *s)
{
    char text[16];
    lv_snprintf(text, sizeof(text), "%s%u", s->amount == 0 ? "" : (s->info.is_entry ? "+" : "-"),
                static_cast<unsigned>(s->amount));
    lv_label_set_text(s->number, text);
    lv_obj_set_style_text_color(s->number,
        lv_color_hex(s->amount == 0 ? COLOR_MUTED : vivid(s)), 0);

    const uint32_t limit = limit_of(s);
    for (uint8_t i = 0; i < QUICK_COUNT; ++i)
        set_enabled(s->quick[i], s->amount + QUICK_VALUES[i] <= limit);
    set_enabled(s->clear, s->amount > 0);
    set_enabled(s->proceed, s->amount > 0 && s->amount <= limit);

    if (!s->info.is_entry && s->info.balance == 0)
        lv_label_set_text(s->feedback, "No tiene \xC3\x81ureos para retirar");
    else if (s->amount > 0 && s->amount + QUICK_VALUES[0] > limit && limit > 0)
        lv_label_set_text(s->feedback, s->info.is_entry ? "Llegaste al m\xC3\xA1ximo" :
                                                          "Es todo su saldo");
    else lv_label_set_text(s->feedback, "");
}

void close_overlay(MoveState *s)
{
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
    s->window = nullptr;
}

lv_obj_t *open_window(MoveState *s, lv_obj_t *screen, lv_coord_t w, lv_coord_t h, lv_coord_t y)
{
    s->overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(s->overlay);
    lv_obj_set_size(s->overlay, 800, 480);
    lv_obj_set_pos(s->overlay, 0, 0);
    lv_obj_set_style_bg_color(s->overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s->overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(s->overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->overlay, LV_OBJ_FLAG_CLICKABLE); // swallows taps, does not close

    s->window = create_panel(s->overlay, w, h);
    lv_obj_set_pos(s->window, (800 - w) / 2, y);
    lv_obj_set_style_border_color(s->window, lv_color_hex(vivid(s)), 0);
    lv_obj_set_style_border_width(s->window, 2, 0);
    lv_obj_set_style_pad_all(s->window, 0, 0);
    lv_obj_clear_flag(s->window, LV_OBJ_FLAG_SCROLLABLE);
    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
    return s->window;
}

// ---- Result window ----
void result_timer_cb(lv_timer_t *timer)
{
    auto *s = static_cast<MoveState *>(timer->user_data);
    lv_timer_pause(timer);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherMovementAction::DONE, s->amount, nullptr, s->actions.context);
}

void coin_y_cb(void *obj, int32_t value) { lv_obj_set_y(static_cast<lv_obj_t *>(obj), static_cast<lv_coord_t>(value)); }
void coin_opa_cb(void *obj, int32_t value)
{
    lv_obj_set_style_img_opa(static_cast<lv_obj_t *>(obj), static_cast<lv_opa_t>(value), 0);
}

// Entry: the coin falls into the slot of the piggy bank and disappears into it.
// Exit: it comes out of the slot and rises. Both repeat while the window is open.
void start_coin_animation(lv_obj_t *coin, bool entry)
{
    constexpr int32_t HIGH = 28, SLOT = 92; // y of the coin above the piggy / inside its slot
    lv_anim_t move;
    lv_anim_init(&move);
    lv_anim_set_var(&move, coin);
    lv_anim_set_exec_cb(&move, coin_y_cb);
    lv_anim_set_values(&move, entry ? HIGH : SLOT, entry ? SLOT : HIGH);
    lv_anim_set_time(&move, 900);
    lv_anim_set_playback_time(&move, 0);
    lv_anim_set_repeat_delay(&move, 500);
    lv_anim_set_repeat_count(&move, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&move, entry ? lv_anim_path_ease_in : lv_anim_path_ease_out);
    lv_anim_start(&move);

    lv_anim_t fade; // appears at the start (entry) or at the start of the rise (exit)
    lv_anim_init(&fade);
    lv_anim_set_var(&fade, coin);
    lv_anim_set_exec_cb(&fade, coin_opa_cb);
    lv_anim_set_values(&fade, entry ? LV_OPA_COVER : LV_OPA_TRANSP, entry ? LV_OPA_COVER : LV_OPA_COVER);
    lv_anim_set_time(&fade, 900);
    lv_anim_set_repeat_delay(&fade, 500);
    lv_anim_set_repeat_count(&fade, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&fade);
}

void understood_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherMovementAction::DONE, s->amount, nullptr, s->actions.context);
}

// The movement was not (or not fully) recorded: no animation and no automatic close.
void show_failure(MoveState *s, const char *message)
{
    lv_obj_clean(s->window);
    lv_obj_set_style_border_color(s->window, lv_color_hex(COLOR_RED), 0);
    lv_obj_t *title = create_label(s->window, "Atenci\xC3\xB3n", COLOR_RED);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 16);
    lv_obj_t *detail = create_label(s->window, message, COLOR_TEXT);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(detail, 552);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(detail, LV_ALIGN_TOP_MID, 0, 56);
    lv_obj_t *close = add_button(s->window, "Entendido", 175, 272, 250, 60, BLUE_SOLID, 0x1E3A8A);
    lv_obj_add_event_cb(close, understood_event, LV_EVENT_CLICKED, s);
}

void show_result(MoveState *s, const char *message)
{
    lv_obj_clean(s->window);
    // Piggy bank with the coin: on an entry the coin drops in, on an exit it comes out.
    // The coin is created first so the piggy covers it while it is inside.
    lv_obj_t *coin = lv_img_create(s->window);
    lv_img_set_src(coin, &art::moneda_aureo_48);
    lv_obj_clear_flag(coin, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_x(coin, 76);
    lv_obj_t *piggy = lv_img_create(s->window);
    lv_img_set_src(piggy, &art::alcancia_128);
    lv_obj_clear_flag(piggy, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_pos(piggy, 36, 96);
    start_coin_animation(coin, s->info.is_entry);

    lv_obj_t *title = create_label(s->window, "\xC2\xA1Listo!", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 230, 84);
    const uint32_t after = s->info.is_entry ? s->info.balance + s->amount
                                            : s->info.balance - s->amount;
    char text[64];
    if (s->info.group_count > 0)
        lv_snprintf(text, sizeof(text), "Se agregaron a %u alumnos", static_cast<unsigned>(s->info.group_count));
    else
        lv_snprintf(text, sizeof(text), "Saldo nuevo: %u \xC3\x81ureos", static_cast<unsigned>(after));
    lv_obj_t *detail = create_label(s->window, message != nullptr && message[0] != '\0' ? message : text,
                                    COLOR_GOLD);
    lv_obj_set_style_text_font(detail, ui_title_font(), 0);
    lv_obj_set_pos(detail, 230, 134);
    lv_obj_t *hint = create_label(s->window, "Volviendo a Finanzas...", COLOR_MUTED);
    lv_obj_set_pos(hint, 230, 184);
    s->result_timer = lv_timer_create(result_timer_cb, RESULT_MS, s);
}

// ---- Confirmation window ----
void spin_cb(void *obj, int32_t angle) { lv_img_set_angle(static_cast<lv_obj_t *>(obj), static_cast<int16_t>(angle)); }

// Replaces the confirmation with "Guardando..." so the screen stays calm while the files are written.
void show_saving(MoveState *s)
{
    lv_obj_clean(s->window);
    lv_obj_t *arrows = lv_img_create(s->window);
    lv_img_set_src(arrows, &art::icono_transfiriendo);
    lv_obj_clear_flag(arrows, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_align(arrows, LV_ALIGN_TOP_MID, 0, 56);
    lv_img_set_pivot(arrows, 48, 48);
    lv_anim_t spin;
    lv_anim_init(&spin);
    lv_anim_set_var(&spin, arrows);
    lv_anim_set_exec_cb(&spin, spin_cb);
    lv_anim_set_values(&spin, 0, 3600);
    lv_anim_set_time(&spin, 1100);
    lv_anim_set_repeat_count(&spin, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&spin, lv_anim_path_linear);
    lv_anim_start(&spin);
    lv_obj_t *title = create_label(s->window, "Guardando...", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 176);
    lv_obj_t *detail = create_label(s->window, "Un momento, no salgas de esta pantalla", COLOR_MUTED);
    lv_obj_align(detail, LV_ALIGN_TOP_MID, 0, 218);
}

// Runs once "Guardando..." has been drawn: writing the files holds the screen for a moment.
void save_timer_cb(lv_timer_t *timer)
{
    auto *s = static_cast<MoveState *>(timer->user_data);
    s->save_timer = nullptr;  // a repeat count of 1 deletes it after this call
    TeacherMovementOutcome outcome = {};
    s->actions.record(s->amount, s->reason, outcome, s->actions.context);
    // Last use of `s` if the caller replaced the screen: show_* only touch this window.
    if (outcome.ok) show_result(s, outcome.message);
    else show_failure(s, outcome.message);
}

void confirm_yes_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->confirmed || s->reason == nullptr) return;
    s->confirmed = true;
    if (s->actions.record != nullptr) {
        show_saving(s);
        s->save_timer = lv_timer_create(save_timer_cb, 150, s);
        lv_timer_set_repeat_count(s->save_timer, 1);
        return;
    }
    show_result(s, nullptr);
    // Last use of `s`: the caller may replace the screen while handling CONFIRMED.
    if (s->actions.action != nullptr)
        s->actions.action(TeacherMovementAction::CONFIRMED, s->amount, s->reason, s->actions.context);
}

void close_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_event_get_user_data(event));
    if (s != nullptr && !s->confirmed) close_overlay(s);
}

void reason_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    lv_obj_t *target = lv_event_get_target(event);
    auto *s = static_cast<MoveState *>(lv_obj_get_user_data(target));
    if (s == nullptr) return;
    s->reason = static_cast<const char *>(lv_event_get_user_data(event));
    for (uint8_t i = 0; i < REASON_COUNT; ++i) {
        const bool selected = s->reasons[i] == target;
        paint_button(s->reasons[i], selected ? BLUE_SOLID : uint32_t(COLOR_BUTTON_SECONDARY),
                     selected ? BLUE_SOLID : uint32_t(COLOR_BLUE_PALE));
    }
    set_enabled(s->accept, true);
}

void open_confirm(MoveState *s, lv_obj_t *screen)
{
    if (s->overlay != nullptr) return;
    lv_obj_t *window = open_window(s, screen, 600, 352, 56);
    s->reason = nullptr;
    char text[64];
    lv_snprintf(text, sizeof(text), s->info.is_entry ? "\xC2\xBF" "Agregar %u \xC3\x81ureos?"
                                                     : "\xC2\xBF" "Retirar %u \xC3\x81ureos?",
                static_cast<unsigned>(s->amount));
    lv_obj_t *title = create_label(window, text, vivid(s));
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 16);
    const bool group = s->info.group_count > 0;
    const uint32_t after = s->info.is_entry ? s->info.balance + s->amount
                                            : s->info.balance - s->amount;
    if (group) lv_snprintf(text, sizeof(text), "A cada uno de %u alumnos", static_cast<unsigned>(s->info.group_count));
    else lv_snprintf(text, sizeof(text), "Saldo actual: %u \xC3\x81ureos", static_cast<unsigned>(s->info.balance));
    lv_obj_t *before_label = create_label(window, text, COLOR_TEXT);
    lv_obj_set_style_text_font(before_label, ui_title_font(), 0);
    lv_obj_align(before_label, LV_ALIGN_TOP_MID, 0, 60);
    if (group)
        lv_snprintf(text, sizeof(text), "Total: %u \xC3\x81ureos",
                    static_cast<unsigned>(s->amount * s->info.group_count));
    else
        lv_snprintf(text, sizeof(text), "Saldo nuevo: %u \xC3\x81ureos", static_cast<unsigned>(after));
    lv_obj_t *after_label = create_label(window, text, COLOR_GOLD);
    lv_obj_set_style_text_font(after_label, ui_title_font(), 0);
    lv_obj_align(after_label, LV_ALIGN_TOP_MID, 0, 98);

    lv_obj_t *caption = create_label(window, "Elige el motivo:", COLOR_MUTED);
    lv_obj_align(caption, LV_ALIGN_TOP_MID, 0, 152);
    const char *const *reasons = s->info.is_entry ? ENTRY_REASONS : EXIT_REASONS;
    for (uint8_t i = 0; i < REASON_COUNT; ++i) {
        s->reasons[i] = add_button(window, reasons[i], static_cast<lv_coord_t>(30 + i * 184), 184,
                                   172, 52, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
        lv_obj_set_user_data(s->reasons[i], s);
        lv_obj_add_event_cb(s->reasons[i], reason_event, LV_EVENT_CLICKED,
                            const_cast<char *>(reasons[i]));
    }

    lv_obj_t *yes = add_button(window, "Confirmar", 40, 264, 250, 64, solid(s), solid(s));
    lv_obj_set_style_bg_color(yes, lv_color_hex(s->info.is_entry ? 0x166534 : 0x9A3412),
                              LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(yes, confirm_yes_event, LV_EVENT_CLICKED, s);
    s->accept = yes;
    set_enabled(yes, false); // until a reason is chosen
    lv_obj_t *no = add_button(window, "Cancelar", 310, 264, 250, 64, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(no, close_event, LV_EVENT_CLICKED, s);
}

// ---- Other amount keypad ----
void refresh_pad(MoveState *s)
{
    unsigned value = 0;
    for (const char *p = s->digits; *p != '\0'; ++p) value = value * 10 + static_cast<unsigned>(*p - '0');
    lv_label_set_text(s->pad_display, s->digits[0] == '\0' ? "0" : s->digits);
    lv_obj_set_style_text_color(s->pad_display,
        lv_color_hex(s->digits[0] == '\0' ? COLOR_MUTED : COLOR_TEXT), 0);
    const uint32_t limit = limit_of(s);
    const bool too_much = value > limit;
    char text[40];
    if (too_much) {
        lv_snprintf(text, sizeof(text), s->info.is_entry ? "M\xC3\xA1ximo %u" : "Solo tienes %u",
                    static_cast<unsigned>(limit));
        lv_label_set_text(s->pad_message, text);
    } else {
        lv_label_set_text(s->pad_message, "");
    }
    set_enabled(s->pad_accept, value > 0 && !too_much);
}

void pad_key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t key = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    size_t length = 0;
    while (s->digits[length] != '\0') ++length;
    if (key == 10) { if (length > 0) s->digits[length - 1] = '\0'; }
    else if (key == 11) s->digits[0] = '\0';
    else if (length < MAX_DIGITS && !(length == 0 && key == 0)) {
        s->digits[length] = static_cast<char>('0' + key);
        s->digits[length + 1] = '\0';
    }
    refresh_pad(s);
}

void pad_accept_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    unsigned value = 0;
    for (const char *p = s->digits; *p != '\0'; ++p) value = value * 10 + static_cast<unsigned>(*p - '0');
    if (value == 0 || value > limit_of(s)) return;
    s->amount = value;
    close_overlay(s);
    update_view(s);
}

void open_keypad(MoveState *s, lv_obj_t *screen)
{
    if (s->overlay != nullptr) return;
    s->digits[0] = '\0';
    lv_obj_t *window = open_window(s, screen, 640, 336, 56);
    lv_obj_t *title = create_label(window, "Otra cantidad", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 24, 12);

    static const char *const KEY_TEXT[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9",
                                             "Borrar", "0", "Limpiar"};
    static const intptr_t KEY_CODE[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 11};
    for (int i = 0; i < 12; ++i) {
        lv_obj_t *key = add_button(window, KEY_TEXT[i],
                                   static_cast<lv_coord_t>(24 + (i % 3) * 128),
                                   static_cast<lv_coord_t>(56 + (i / 3) * 60), 120, 54,
                                   COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        lv_obj_set_user_data(key, s);
        lv_obj_add_event_cb(key, pad_key_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(KEY_CODE[i]));
    }

    lv_obj_t *display = create_panel(window, 196, 84);
    lv_obj_set_pos(display, 420, 56);
    lv_obj_set_style_pad_all(display, 0, 0);
    lv_obj_set_style_border_color(display, lv_color_hex(vivid(s)), 0);
    lv_obj_clear_flag(display, LV_OBJ_FLAG_SCROLLABLE);
    s->pad_display = create_label(display, "0", COLOR_MUTED);
    lv_obj_set_style_text_font(s->pad_display, &lv_font_montserrat_48, 0);
    lv_obj_center(s->pad_display);
    s->pad_message = create_label(window, "", COLOR_GOLD);
    set_single_line_label(s->pad_message, 196);
    lv_obj_set_style_text_align(s->pad_message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->pad_message, 420, 148);

    s->pad_accept = add_button(window, "Aceptar", 420, 182, 196, 56, solid(s), solid(s));
    lv_obj_add_event_cb(s->pad_accept, pad_accept_event, LV_EVENT_CLICKED, s);
    lv_obj_t *cancel = add_button(window, "Cancelar", 420, 250, 196, 56, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(cancel, close_event, LV_EVENT_CLICKED, s);
    refresh_pad(s);
}

// ---- Main screen ----
void quick_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const uint32_t add = static_cast<uint32_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    if (s->amount + add <= limit_of(s)) s->amount += add;
    update_view(s);
}

void clear_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    s->amount = 0;
    update_view(s);
}

void other_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_event_get_user_data(event));
    if (s != nullptr) open_keypad(s, lv_obj_get_screen(lv_event_get_target(event)));
}

void proceed_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->amount == 0 || s->amount > limit_of(s)) return;
    open_confirm(s, lv_obj_get_screen(lv_event_get_target(event)));
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MoveState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherMovementAction::BACK, 0, nullptr, s->actions.context);
}

void idle_timeout(void *context)
{
    auto *s = static_cast<MoveState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherMovementAction::TIMEOUT, 0, nullptr, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<MoveState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    if (s->result_timer != nullptr) lv_timer_del(s->result_timer);
    if (s->save_timer != nullptr) lv_timer_del(s->save_timer);
    s->~MoveState();
    lv_mem_free(s);
}

void add_header(lv_obj_t *screen, const MoveState *s)
{
    lv_obj_t *card = create_panel(screen, 752, 68);
    lv_obj_set_pos(card, 24, 48);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(pale(s)), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(vivid(s)), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = create_label(card, s->info.is_entry ? "Registrar entrada" : "Registrar salida",
                                   vivid(s));
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 440);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 20, 5);
    lv_obj_t *name = create_label(card, "", COLOR_TEXT);
    set_name_label(name, s->info.student_name, 440, 22);
    lv_obj_align(name, LV_ALIGN_BOTTOM_LEFT, 20, -7);
    char text[48];
    if (s->info.group_count > 0) lv_snprintf(text, sizeof(text), "A cada uno");
    else lv_snprintf(text, sizeof(text), "Saldo: %u \xC3\x81ureos", static_cast<unsigned>(s->info.balance));
    lv_obj_t *balance = create_label(card, text, COLOR_GOLD);
    lv_obj_set_style_text_font(balance, ui_title_font(), 0);
    set_single_line_label(balance, 260);
    lv_obj_set_style_text_align(balance, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(balance, LV_ALIGN_RIGHT_MID, -20, 0);
}

} // namespace

lv_obj_t *create_teacher_movement_screen(lv_obj_t *screen, const TeacherMovementInfo &info,
                                         TeacherMovementActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(MoveState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) MoveState();
    s->info = info;
    s->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    add_header(screen, s);

    // Chosen amount: big number plus the unit.
    lv_obj_t *amount_box = create_panel(screen, 752, 84);
    lv_obj_set_pos(amount_box, 24, 122);
    lv_obj_set_style_pad_all(amount_box, 0, 0);
    lv_obj_set_style_radius(amount_box, 16, 0);
    lv_obj_set_style_border_color(amount_box, lv_color_hex(vivid(s)), 0);
    lv_obj_clear_flag(amount_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(amount_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(amount_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(amount_box, 14, 0);
    s->number = create_label(amount_box, "0", COLOR_MUTED);
    lv_obj_set_style_text_font(s->number, &lv_font_montserrat_48, 0);
    lv_obj_set_width(s->number, 120);  // fixed, so the unit does not move with the digits
    lv_obj_set_style_text_align(s->number, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_t *unit = create_label(amount_box, "\xC3\x81ureos", COLOR_MUTED);
    lv_obj_set_style_text_font(unit, ui_title_font(), 0);

    // Quick amounts.
    for (uint8_t i = 0; i < QUICK_COUNT; ++i) {
        char text[8];
        lv_snprintf(text, sizeof(text), "%s%u", info.is_entry ? "+" : "-",
                    static_cast<unsigned>(QUICK_VALUES[i]));
        lv_obj_t *button = add_button(screen, text, static_cast<lv_coord_t>(24 + i * 192), 220,
                                      176, 70, solid(s), solid(s));
        lv_obj_set_style_text_font(lv_obj_get_child(button, 0), ui_title_font(), 0);
        lv_obj_set_user_data(button, s);
        lv_obj_add_event_cb(button, quick_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(QUICK_VALUES[i])));
        s->quick[i] = button;
    }

    lv_obj_t *other = add_button(screen, "Otra cantidad", 24, 304, 368, 56, BLUE_SOLID, 0x1E3A8A);
    lv_obj_add_event_cb(other, other_event, LV_EVENT_CLICKED, s);
    s->clear = add_button(screen, "Poner en 0", 408, 304, 368, 56, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(s->clear, clear_event, LV_EVENT_CLICKED, s);

    s->feedback = create_label(screen, "", COLOR_GOLD);
    lv_obj_set_style_text_font(s->feedback, ui_title_font(), 0);
    set_single_line_label(s->feedback, 752);
    lv_obj_set_style_text_align(s->feedback, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->feedback, 24, 366);

    lv_obj_t *back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, 0x1E3A8A);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, s);
    s->proceed = add_button(screen, "Continuar", 556, 396, 220, 52, solid(s), solid(s));
    lv_obj_set_style_text_font(lv_obj_get_child(s->proceed, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(s->proceed, proceed_event, LV_EVENT_CLICKED, s);

    update_view(s);
    s->warning = start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
