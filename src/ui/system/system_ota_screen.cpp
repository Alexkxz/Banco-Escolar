#include "system_ota_screen.h"

#include <new>
#include <string.h>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t CODE_LENGTH = 8;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;

struct OtaState {
    SystemOtaInfo info{};
    SystemOtaActions actions{nullptr, nullptr, nullptr};
    lv_obj_t *check = nullptr;
    lv_obj_t *update = nullptr;
    lv_obj_t *warning = nullptr;
    lv_obj_t *overlay = nullptr;
    lv_obj_t *window = nullptr;
    lv_obj_t *code_display = nullptr;
    lv_obj_t *code_message = nullptr;
    lv_obj_t *code_accept = nullptr;
    char digits[CODE_LENGTH + 1] = {0};
};

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h, uint32_t color, uint32_t pressed)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    return button;
}

void set_enabled(lv_obj_t *button, bool enabled)
{
    if (button == nullptr) return;
    if (enabled) lv_obj_clear_state(button, LV_STATE_DISABLED);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
}

size_t digit_count(const OtaState *s)
{
    return strlen(s->digits);
}

// ---- Confirmation window with the teacher's numeric keypad ----
void close_overlay(OtaState *s)
{
    lv_obj_t *overlay = s->overlay;
    s->overlay = nullptr;
    if (overlay != nullptr) lv_obj_del(overlay); // safe from a child's own callback in LVGL 8
    s->window = nullptr;
    s->code_display = nullptr;
    s->code_message = nullptr;
    s->code_accept = nullptr;
    memset(s->digits, 0, sizeof(s->digits));
}

void refresh_code(OtaState *s)
{
    if (s->code_display == nullptr) return;
    char text[2 * CODE_LENGTH + 1];
    const size_t entered = digit_count(s);
    size_t pos = 0;
    for (uint8_t i = 0; i < CODE_LENGTH; ++i) {
        text[pos++] = i < entered ? '*' : '-';
        if (i + 1 < CODE_LENGTH) text[pos++] = ' ';
    }
    text[pos] = '\0';
    lv_label_set_text(s->code_display, text);
    lv_obj_set_style_text_color(s->code_display,
        lv_color_hex(entered == 0 ? COLOR_MUTED : COLOR_TEXT), 0);
    set_enabled(s->code_accept, entered == CODE_LENGTH);
}

void code_key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<OtaState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->overlay == nullptr) return;
    const intptr_t key = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    const size_t length = digit_count(s);
    if (key == 10) { if (length > 0) s->digits[length - 1] = '\0'; }
    else if (key == 11) memset(s->digits, 0, sizeof(s->digits));
    else if (length < CODE_LENGTH) {
        s->digits[length] = static_cast<char>('0' + key);
        s->digits[length + 1] = '\0';
    }
    if (s->code_message != nullptr) lv_label_set_text(s->code_message, "");
    refresh_code(s);
}

void code_accept_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<OtaState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay == nullptr || digit_count(s) != CODE_LENGTH) return;
    // Fail closed: without a verifier no code is accepted.
    if (s->actions.verify_code == nullptr ||
        !s->actions.verify_code(s->digits, s->actions.context)) {
        memset(s->digits, 0, sizeof(s->digits));
        lv_label_set_text(s->code_message, "Clave incorrecta");
        refresh_code(s);
        return;
    }
    close_overlay(s);
    if (s->actions.action != nullptr)
        s->actions.action(SystemOtaAction::UPDATE_CONFIRMED, s->actions.context);
}

void code_cancel_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<OtaState *>(lv_event_get_user_data(event));
    if (s != nullptr) close_overlay(s);
}

void open_confirm(OtaState *s, lv_obj_t *screen)
{
    if (s->overlay != nullptr) return;
    memset(s->digits, 0, sizeof(s->digits));

    s->overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(s->overlay);
    lv_obj_set_size(s->overlay, 800, 480);
    lv_obj_set_pos(s->overlay, 0, 0);
    lv_obj_set_style_bg_color(s->overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s->overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(s->overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->overlay, LV_OBJ_FLAG_CLICKABLE); // swallows taps, does not close

    lv_obj_t *window = create_panel(s->overlay, 680, 330);
    s->window = window;
    lv_obj_set_pos(window, 60, 56);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_clear_flag(window, LV_OBJ_FLAG_SCROLLABLE);
    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);

    lv_obj_t *title = create_label(window, "Actualizar ahora", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 24, 12);
    lv_obj_t *notice = create_label(window, "No apagues la terminal durante la actualización.",
                                    COLOR_GOLD);
    set_single_line_label(notice, 632);
    lv_obj_set_pos(notice, 24, 46);
    lv_obj_t *ask = create_label(window, "Clave del maestro (8 dígitos)", COLOR_MUTED);
    set_single_line_label(ask, 232);
    lv_obj_set_pos(ask, 424, 74);

    static const char *const KEY_TEXT[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9",
                                             "Borrar", "0", "Limpiar"};
    static const intptr_t KEY_CODE[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 11};
    for (int i = 0; i < 12; ++i) {
        lv_obj_t *key = add_button(window, KEY_TEXT[i],
                                   static_cast<lv_coord_t>(24 + (i % 3) * 128),
                                   static_cast<lv_coord_t>(80 + (i / 3) * 56), 120, 50,
                                   COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        lv_obj_set_user_data(key, s);
        lv_obj_add_event_cb(key, code_key_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(KEY_CODE[i]));
    }

    lv_obj_t *display = create_panel(window, 232, 56);
    lv_obj_set_pos(display, 424, 98);
    lv_obj_set_style_pad_all(display, 0, 0);
    lv_obj_set_style_border_color(display, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_clear_flag(display, LV_OBJ_FLAG_SCROLLABLE);
    s->code_display = create_label(display, "- - - - - - - -", COLOR_MUTED);
    lv_obj_set_style_text_font(s->code_display, &lv_font_montserrat_26, 0);
    lv_obj_center(s->code_display);

    s->code_message = create_label(window, "", COLOR_RED);
    set_single_line_label(s->code_message, 232);
    lv_obj_set_style_text_align(s->code_message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->code_message, 424, 162);

    s->code_accept = add_button(window, "Actualizar", 424, 194, 232, 56, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_add_event_cb(s->code_accept, code_accept_event, LV_EVENT_CLICKED, s);
    lv_obj_t *cancel = add_button(window, "Cancelar", 424, 258, 232, 56, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(cancel, code_cancel_event, LV_EVENT_CLICKED, s);
    refresh_code(s);
}

// ---- Main screen ----
void check_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<OtaState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(SystemOtaAction::CHECK_REQUESTED, s->actions.context);
}

void update_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<OtaState *>(lv_event_get_user_data(event));
    if (s != nullptr) open_confirm(s, lv_obj_get_screen(lv_event_get_target(event)));
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<OtaState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(SystemOtaAction::BACK, s->actions.context);
}

void idle_timeout(void *context)
{
    auto *s = static_cast<OtaState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(SystemOtaAction::TIMEOUT, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<OtaState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    memset(s->digits, 0, sizeof(s->digits));
    s->~OtaState();
    lv_mem_free(s);
}

void status_style(SystemOtaStatus status, const char **text, uint32_t *vivid, uint32_t *pale)
{
    switch (status) {
    case SystemOtaStatus::UP_TO_DATE:
        *text = "Al día"; *vivid = COLOR_GREEN; *pale = COLOR_GREEN_PALE; break;
    case SystemOtaStatus::UPDATE_AVAILABLE:
        *text = "Hay actualización"; *vivid = COLOR_GOLD; *pale = COLOR_GOLD_PALE; break;
    case SystemOtaStatus::UNAVAILABLE:
        *text = "No habilitadas"; *vivid = COLOR_MUTED; *pale = COLOR_BUTTON_SECONDARY; break;
    default:
        *text = "Sin conexión"; *vivid = COLOR_MUTED; *pale = COLOR_BUTTON_SECONDARY; break;
    }
}

void build_card(lv_obj_t *screen, const OtaState *s)
{
    const SystemOtaInfo &info = s->info;
    const char *status_text = "";
    uint32_t vivid = COLOR_MUTED;
    uint32_t pale = COLOR_BUTTON_SECONDARY;
    status_style(info.status, &status_text, &vivid, &pale);

    lv_obj_t *card = create_panel(screen, 752, info.updating ? 188 : 132);
    lv_obj_set_pos(card, 24, 92);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(vivid), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *caption = create_label(card, "Versión del firmware", COLOR_MUTED);
    set_single_line_label(caption, 360);
    lv_obj_set_pos(caption, 24, 14);
    lv_obj_t *version = create_label(card, info.current_version != nullptr ? info.current_version : "-",
                                     COLOR_TEXT);
    lv_obj_set_style_text_font(version, &lv_font_montserrat_48, 0);
    set_single_line_label(version, 360);
    lv_obj_set_pos(version, 24, 40);

    lv_obj_t *chip = lv_obj_create(card);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, 320, 48);
    lv_obj_set_pos(chip, 408, 18);
    lv_obj_set_style_radius(chip, 24, 0);
    lv_obj_set_style_bg_color(chip, lv_color_hex(pale), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(chip, 2, 0);
    lv_obj_set_style_border_color(chip, lv_color_hex(vivid), 0);
    lv_obj_clear_flag(chip, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *chip_label = create_label(chip, status_text, vivid);
    lv_obj_set_style_text_font(chip_label, ui_title_font(), 0);
    set_single_line_label(chip_label, 296);
    lv_obj_set_style_text_align(chip_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(chip_label);

    char text[72];
    if (info.available_version != nullptr && info.status == SystemOtaStatus::UPDATE_AVAILABLE)
        lv_snprintf(text, sizeof(text), "Versión nueva: %s", info.available_version);
    else if (info.last_check != nullptr)
        lv_snprintf(text, sizeof(text), "%s", info.last_check);
    else
        text[0] = '\0';
    lv_obj_t *detail = create_label(card, text,
        info.status == SystemOtaStatus::UPDATE_AVAILABLE ? COLOR_GOLD : COLOR_MUTED);
    set_single_line_label(detail, 320);
    lv_obj_set_pos(detail, 408, 80);

    if (info.updating) {
        lv_obj_t *bar = lv_bar_create(card);
        lv_obj_set_size(bar, 704, 28);
        lv_obj_set_pos(bar, 24, 118);
        lv_bar_set_range(bar, 0, 100);
        lv_bar_set_value(bar, info.progress_percent > 100 ? 100 : info.progress_percent,
                         LV_ANIM_OFF);
        lv_obj_set_style_radius(bar, 14, LV_PART_MAIN);
        lv_obj_set_style_radius(bar, 14, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_BLUE_PALE), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_BLUE), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_t *progress = create_label(card,
            info.progress_text != nullptr ? info.progress_text : "Actualizando...", COLOR_TEXT);
        set_single_line_label(progress, 704);
        lv_obj_set_pos(progress, 24, 154);
    }
}

} // namespace

lv_obj_t *create_system_ota_screen(lv_obj_t *screen, const SystemOtaInfo &info,
                                   SystemOtaActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(OtaState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) OtaState();
    s->info = info;
    s->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    lv_obj_t *heading = create_label(screen, "Actualizaciones", COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 752);
    lv_obj_set_pos(heading, 24, 52);

    build_card(screen, s);

    // Without the progress bar the card is shorter, so the buttons rise and grow a little.
    const lv_coord_t buttons_y = info.updating ? 296 : 244;
    const lv_coord_t buttons_h = info.updating ? 64 : 84;
    s->check = add_button(screen, "Buscar actualización", 24, buttons_y, 368, buttons_h, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(s->check, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(s->check, check_event, LV_EVENT_CLICKED, s);
    s->update = add_button(screen, "Actualizar ahora", 408, buttons_y, 368, buttons_h, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(s->update, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(s->update, update_event, LV_EVENT_CLICKED, s);
    set_enabled(s->check, !info.updating && info.status != SystemOtaStatus::OFFLINE &&
                         info.status != SystemOtaStatus::UNAVAILABLE);
    set_enabled(s->update,
                !info.updating && info.status == SystemOtaStatus::UPDATE_AVAILABLE);

    lv_obj_t *back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, s);

    if (!info.updating)
        s->warning = start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
