#include "system_dev_screen.h"

#include <new>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;

struct DevState {
    SystemDevActions actions{nullptr, nullptr};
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

lv_obj_t *add_card(lv_obj_t *screen, lv_coord_t y, lv_coord_t h, uint32_t border)
{
    lv_obj_t *card = create_panel(screen, 752, h);
    lv_obj_set_pos(card, 24, y);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

void capture_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<DevState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(SystemDevAction::CAPTURE_REQUESTED, s->actions.context);
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<DevState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(SystemDevAction::BACK, s->actions.context);
}

void idle_timeout(void *context)
{
    auto *s = static_cast<DevState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(SystemDevAction::TIMEOUT, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<DevState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    s->~DevState();
    lv_mem_free(s);
}

} // namespace

lv_obj_t *create_system_dev_screen(lv_obj_t *screen, const SystemDevInfo &info,
                                   SystemDevActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(DevState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) DevState();
    s->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    lv_obj_t *heading = create_label(screen, "Desarrollo", COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 752);
    lv_obj_set_pos(heading, 24, 52);

    // ---- Capture card ----
    const char *state_text = "No conectada";
    uint32_t vivid = COLOR_MUTED;
    uint32_t pale = COLOR_BUTTON_SECONDARY;
    if (info.capture_state == SystemDevCaptureState::READY) {
        state_text = "Lista"; vivid = COLOR_GREEN; pale = COLOR_GREEN_PALE;
    } else if (info.capture_state == SystemDevCaptureState::CAPTURING) {
        state_text = "Capturando"; vivid = COLOR_GOLD; pale = COLOR_GOLD_PALE;
    }
    lv_obj_t *capture = add_card(screen, 92, 168, vivid);
    lv_obj_t *capture_title = create_label(capture, "Capturar pantalla por USB", COLOR_TEXT);
    lv_obj_set_style_text_font(capture_title, ui_title_font(), 0);
    set_single_line_label(capture_title, 470);
    lv_obj_set_pos(capture_title, 20, 16);

    lv_obj_t *chip = lv_obj_create(capture);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, 190, 38);
    lv_obj_set_pos(chip, 540, 14);
    lv_obj_set_style_radius(chip, 19, 0);
    lv_obj_set_style_bg_color(chip, lv_color_hex(pale), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(chip, 2, 0);
    lv_obj_set_style_border_color(chip, lv_color_hex(vivid), 0);
    lv_obj_clear_flag(chip, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *chip_label = create_label(chip, state_text, vivid);
    set_single_line_label(chip_label, 176);
    lv_obj_set_style_text_align(chip_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(chip_label);

    lv_obj_t *hint = create_label(capture,
        "Envía una imagen de la pantalla al computador por el cable USB.", COLOR_MUTED);
    set_single_line_label(hint, 712);
    lv_obj_set_pos(hint, 20, 56);
    if (info.last_capture != nullptr) {
        lv_obj_t *last = create_label(capture, info.last_capture, COLOR_MUTED);
        set_single_line_label(last, 712);
        lv_obj_set_pos(last, 20, 80);
    }

    lv_obj_t *button = add_button(capture, "Capturar ahora", 20, 102, 320, 52, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(button, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(button, capture_event, LV_EVENT_CLICKED, s);
    if (info.capture_state != SystemDevCaptureState::READY) lv_obj_add_state(button, LV_STATE_DISABLED);

    // ---- Build information card ----
    lv_obj_t *build = add_card(screen, 272, 114, COLOR_BORDER);
    lv_obj_t *build_title = create_label(build, "Información de la compilación", COLOR_TEXT);
    lv_obj_set_style_text_font(build_title, ui_title_font(), 0);
    set_single_line_label(build_title, 712);
    lv_obj_set_pos(build_title, 20, 12);

    char text[80];
    lv_snprintf(text, sizeof(text), "Versión: %s",
                info.build_version != nullptr ? info.build_version : "-");
    lv_obj_t *version = create_label(build, text, COLOR_GOLD);
    set_single_line_label(version, 712);
    lv_obj_set_pos(version, 20, 54);
    lv_snprintf(text, sizeof(text), "Fecha: %s",
                info.build_date != nullptr ? info.build_date : "-");
    lv_obj_t *date = create_label(build, text, COLOR_TEXT);
    set_single_line_label(date, 712);
    lv_obj_set_pos(date, 20, 80);

    lv_obj_t *back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, s);

    start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
