#include "system_settings_screen.h"

#include <new>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr lv_coord_t CARD_W = 368;
constexpr lv_coord_t CARD_H = 110;
constexpr lv_coord_t SWITCH_W = 64;
constexpr lv_coord_t SWITCH_H = 32;

enum CardId : intptr_t { CARD_WIFI = 0, CARD_TIME = 1, CARD_THEME = 2, CARD_STORAGE = 3, CARD_BACKUPS = 4, CARD_SYNC = 5 };

struct SettingsState {
    SystemSettingsInfo info{};
    SystemSettingsActions actions{nullptr, nullptr};
    bool dark = true;
    lv_obj_t *theme_value = nullptr;
    lv_obj_t *track = nullptr;
    lv_obj_t *knob = nullptr;
    lv_obj_t *pager = nullptr;
    lv_obj_t *dot[2] = {nullptr, nullptr};
};

void send_action(SettingsState *state, SystemSettingsAction action)
{
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(action, state->actions.context);
}

void refresh_theme(SettingsState *state)
{
    lv_label_set_text(state->theme_value, state->dark ? "Oscuro" : "Claro");
    lv_obj_set_style_bg_color(state->track,
        lv_color_hex(state->dark ? 0x1D4ED8 : 0x475569), 0);
    lv_obj_set_x(state->knob,
        static_cast<lv_coord_t>(state->dark ? SWITCH_W - 28 : 4));
}

void card_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<SettingsState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (state == nullptr) return;
    switch (reinterpret_cast<intptr_t>(lv_event_get_user_data(event))) {
    case CARD_WIFI: send_action(state, SystemSettingsAction::OPEN_WIFI); break;
    case CARD_TIME: send_action(state, SystemSettingsAction::OPEN_TIME); break;
    case CARD_THEME:
        state->dark = !state->dark; // local visual change only
        refresh_theme(state);
        send_action(state, SystemSettingsAction::TOGGLE_THEME);
        break;
    case CARD_STORAGE: send_action(state, SystemSettingsAction::OPEN_STORAGE); break;
    case CARD_BACKUPS: send_action(state, SystemSettingsAction::OPEN_BACKUPS); break;
    case CARD_SYNC: send_action(state, SystemSettingsAction::OPEN_SYNC); break;
    default: break;
    }
}

void refresh_dots(SettingsState *state)
{
    if (state == nullptr || state->pager == nullptr) return;
    const bool second = lv_obj_get_scroll_x(state->pager) > 400;
    for (uint8_t i = 0; i < 2; ++i) {
        if (state->dot[i] == nullptr) continue;
        const bool on = (i == 1) == second;
        lv_obj_set_style_bg_color(state->dot[i], lv_color_hex(on ? COLOR_BLUE : COLOR_BORDER), 0);
        lv_obj_set_size(state->dot[i], on ? 22 : 12, 12);
    }
}

void pager_scroll_event(lv_event_t *event)
{
    if (event == nullptr) return;
    refresh_dots(static_cast<SettingsState *>(lv_event_get_user_data(event)));
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    send_action(static_cast<SettingsState *>(lv_event_get_user_data(event)),
                SystemSettingsAction::BACK);
}

void idle_timeout(void *context)
{
    send_action(static_cast<SettingsState *>(context), SystemSettingsAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<SettingsState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~SettingsState(); lv_mem_free(state); }
}

lv_obj_t *plain_object(lv_obj_t *parent, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return obj;
}

// Card with a drawn letter badge. Returns the detail label.
lv_obj_t *add_card(lv_obj_t *screen, SettingsState *state, intptr_t id, lv_coord_t x, lv_coord_t y,
                   uint32_t accent, uint32_t pale, const char *badge, const char *title,
                   const char *detail, lv_coord_t text_width)
{
    lv_obj_t *card = create_panel(screen, CARD_W, CARD_H);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 20, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(accent), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_BUTTON_PRESSED), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(card, state);
    lv_obj_add_event_cb(card, card_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(id));

    lv_obj_t *chip = plain_object(card, 56, 56);
    lv_obj_align(chip, LV_ALIGN_LEFT_MID, 16, 0);
    lv_obj_set_style_radius(chip, 16, 0);
    lv_obj_set_style_bg_color(chip, lv_color_hex(pale), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(chip, lv_color_hex(accent), 0);
    lv_obj_set_style_border_width(chip, 2, 0);
    add_badge_mark(chip, badge, accent);

    lv_obj_t *heading = create_label(card, title, COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, text_width);
    lv_obj_set_pos(heading, 88, 20);

    lv_obj_t *value = create_label(card, detail != nullptr ? detail : "", COLOR_MUTED);
    set_single_line_label(value, text_width);
    lv_obj_set_pos(value, 88, 62);
    return value;
}

void add_switch(lv_obj_t *card, SettingsState *state)
{
    state->track = plain_object(card, SWITCH_W, SWITCH_H);
    lv_obj_align(state->track, LV_ALIGN_TOP_RIGHT, -16, 39);
    lv_obj_set_style_radius(state->track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(state->track, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(state->track, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_set_style_border_width(state->track, 1, 0);

    state->knob = plain_object(state->track, 24, 24);
    lv_obj_set_y(state->knob, 3);
    lv_obj_set_style_radius(state->knob, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(state->knob, lv_color_hex(0xF4F7FC), 0);
    lv_obj_set_style_bg_opa(state->knob, LV_OPA_COVER, 0);
}

void extra_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<SettingsState *>(lv_event_get_user_data(event));
    lv_obj_t *button = static_cast<lv_obj_t *>(lv_event_get_target(event));
    send_action(state, static_cast<SystemSettingsAction>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(button))));
}

} // namespace

lv_obj_t *create_system_settings_screen(lv_obj_t *screen, const SystemSettingsInfo &info,
                                        SystemSettingsActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Configuración", "Elige qué quieres ajustar");

    void *memory = lv_mem_alloc(sizeof(SettingsState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) SettingsState();
    state->info = info;
    state->actions = actions;
    state->dark = info.dark_theme;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    // Paginas que se deslizan a los lados: pagina 1 (cuatro tarjetas) y pagina 2 (Respaldos).
    lv_obj_t *pager = lv_obj_create(screen);
    lv_obj_remove_style_all(pager);
    lv_obj_set_size(pager, 800, 262);
    lv_obj_set_pos(pager, 0, 116);
    lv_obj_set_scroll_dir(pager, LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(pager, LV_SCROLL_SNAP_START);
    lv_obj_set_scrollbar_mode(pager, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(pager, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_add_flag(pager, LV_OBJ_FLAG_SCROLL_ONE);
    state->pager = pager;
    // Una "pagina" invisible de 800 px por cada pagina: el deslizador se ajusta a ellas (no a las tarjetas)
    // y el contenido mide exactamente 2 paginas.
    for (uint8_t i = 0; i < 2; ++i) {
        lv_obj_t *anchor = lv_obj_create(pager);
        lv_obj_remove_style_all(anchor);
        lv_obj_set_size(anchor, 800, 262);
        lv_obj_set_pos(anchor, static_cast<lv_coord_t>(i * 800), 0);
        lv_obj_clear_flag(anchor, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_add_flag(anchor, LV_OBJ_FLAG_SNAPPABLE);
    }
    lv_obj_add_event_cb(pager, pager_scroll_event, LV_EVENT_SCROLL, state);
    lv_obj_add_event_cb(pager, pager_scroll_event, LV_EVENT_SCROLL_END, state);

    const lv_coord_t left = 24;
    const lv_coord_t right = 408;
    const lv_coord_t top = 12;      // dentro del deslizador (y 116 en pantalla)
    const lv_coord_t bottom = 136;

    add_card(pager, state, CARD_WIFI, left, top, COLOR_BLUE, COLOR_BLUE_PALE, "WIF", "Wi-Fi",
             info.wifi_status, 296);
    add_card(pager, state, CARD_TIME, right, top, COLOR_GOLD, COLOR_GOLD_PALE, "HOR",
             "Hora y fecha", info.time_status, 296);

    state->theme_value = add_card(pager, state, CARD_THEME, left, bottom, COLOR_GREEN,
                                  COLOR_GREEN_PALE, "TEM", "Tema", "", 184);
    add_switch(lv_obj_get_parent(state->theme_value), state);
    refresh_theme(state);

    add_card(pager, state, CARD_STORAGE, right, bottom, COLOR_RED, COLOR_RED_PALE, "ALM",
             "Almacenamiento", info.storage_status, 296);
    add_card(pager, state, CARD_BACKUPS, 800 + left, top, COLOR_BLUE, COLOR_BLUE_PALE, "RES",
             "Respaldos", "Copias de seguridad y horarios", 296);
    add_card(pager, state, CARD_SYNC, 800 + right, top, COLOR_GREEN, COLOR_GREEN_PALE, "WIF",
             "Sincronizar", "Con el Panel, por Wi-Fi", 296);

    // LVGL marca los objetos como "snappable" por omision: solo los dos anclajes (hijos 0 y 1) deben serlo,
    // para que el deslizador se acomode en la pagina completa y no en cada tarjeta.
    for (uint32_t i = 2; i < lv_obj_get_child_cnt(pager); ++i)
        lv_obj_clear_flag(lv_obj_get_child(pager, static_cast<int32_t>(i)), LV_OBJ_FLAG_SNAPPABLE);

    // Indicador de pagina (se actualiza al deslizar).
    for (uint8_t i = 0; i < 2; ++i) {
        lv_obj_t *dot = lv_obj_create(screen);
        lv_obj_remove_style_all(dot);
        lv_obj_set_style_radius(dot, 6, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_clear_flag(dot, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_set_pos(dot, static_cast<lv_coord_t>(384 + i * 24), 372);
        state->dot[i] = dot;
    }
    refresh_dots(state);

    lv_obj_t *back = create_button(screen, "Regresar");
    lv_obj_set_size(back, 160, 44);
    lv_obj_set_pos(back, 24, 400);
    lv_obj_set_style_pad_all(back, 0, LV_PART_MAIN);
    make_button_solid(back);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, state);

    const struct { const char *text; SystemSettingsAction action; lv_coord_t x; } EXTRA[2] = {
        {"Vincular tarjeta", SystemSettingsAction::LINK_CARD, 456},
        {"Cambiar clave", SystemSettingsAction::CHANGE_CODE, 620}};
    for (const auto &extra : EXTRA) {
        lv_obj_t *button = create_button(screen, extra.text);
        lv_obj_set_size(button, 156, 52);
        lv_obj_set_pos(button, extra.x, 396);
        lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
        make_button_solid(button);
        // Secondary color with a blue border, same language as the cards above.
        lv_obj_set_style_radius(button, 16, LV_PART_MAIN);
        lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
        lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_BLUE_PALE), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_border_width(button, 2, LV_PART_MAIN);
        lv_obj_set_style_border_color(button, lv_color_hex(COLOR_BLUE), LV_PART_MAIN);
        lv_obj_add_event_cb(button, extra_event, LV_EVENT_CLICKED, state);
        lv_obj_set_user_data(button, reinterpret_cast<void *>(static_cast<intptr_t>(extra.action)));
    }

    start_student_idle_guard(screen, 196, 404, 254, idle_timeout, state);
    return screen;
}

} // namespace banco_ui
