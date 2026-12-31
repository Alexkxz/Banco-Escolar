#include "rubric_picker.h"

#include <new>
#include <stdio.h>
#include <string.h>

#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

constexpr uint8_t TRIMESTERS = 3;
constexpr lv_coord_t ROW_H = 40;
constexpr lv_coord_t ROW_STEP = 44;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;

struct PickerState {
    RubricSource source{};
    uint8_t trimester = 1;
    uint8_t rubric = 0;      // vinculo actual (solo se marca si coincide el trimestre)
    uint8_t link_trimester = 0;
    RubricPicked picked = nullptr;
    void *user = nullptr;
    lv_obj_t *overlay = nullptr;
    lv_obj_t *list = nullptr;
    lv_obj_t *tabs[TRIMESTERS] = {nullptr, nullptr, nullptr};
};

void apply_tab_style(PickerState *s)
{
    for (uint8_t i = 0; i < TRIMESTERS; ++i) {
        const bool on = s->trimester == i + 1;
        lv_obj_set_style_bg_color(s->tabs[i],
            lv_color_hex(on ? BLUE_SOLID : COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
        lv_obj_set_style_bg_color(s->tabs[i],
            lv_color_hex(on ? BLUE_PRESSED : COLOR_BLUE_PALE), LV_PART_MAIN | LV_STATE_PRESSED);
    }
}

void row_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<PickerState *>(lv_event_get_user_data(event));
    lv_obj_t *row = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || row == nullptr || s->overlay == nullptr) return;
    const intptr_t code = reinterpret_cast<intptr_t>(lv_obj_get_user_data(row));
    const uint8_t trimester = static_cast<uint8_t>((code >> 8) & 0xFF);
    const uint8_t rubric = static_cast<uint8_t>(code & 0xFF);
    RubricPicked picked = s->picked;
    void *user = s->user;
    lv_obj_t *overlay = s->overlay;
    s->overlay = nullptr;
    lv_obj_del(overlay);  // libera `s`
    if (picked != nullptr) picked(trimester, rubric, user);
}

void add_row(PickerState *s, lv_coord_t y, const char *text, uint8_t trimester, uint8_t rubric,
             bool current)
{
    lv_obj_t *row = create_panel(s->list, 540, ROW_H);
    lv_obj_set_pos(row, 0, y);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_radius(row, 12, 0);
    lv_obj_set_style_border_width(row, current ? 3 : 1, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(current ? COLOR_BLUE : COLOR_BORDER), 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SNAPPABLE);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(row, reinterpret_cast<void *>(
        static_cast<intptr_t>((static_cast<intptr_t>(trimester) << 8) | rubric)));
    lv_obj_add_event_cb(row, row_event, LV_EVENT_CLICKED, s);
    lv_obj_t *label = create_label(row, text, COLOR_TEXT);
    set_single_line_label(label, current ? 460 : 500);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 16, 0);
    if (current) {
        lv_obj_t *tick = create_label(row, LV_SYMBOL_OK, COLOR_BLUE);
        lv_obj_set_style_text_font(tick, &lv_font_montserrat_16, 0); // la fuente propia no trae el simbolo
        lv_obj_align(tick, LV_ALIGN_RIGHT_MID, -16, 0);
    }
}

void rebuild_list(PickerState *s)
{
    lv_obj_clean(s->list);
    lv_obj_scroll_to_y(s->list, 0, LV_ANIM_OFF);
    const bool none_current = s->rubric == 0;
    add_row(s, 0, "Sin vincular", 0, 0, none_current);
    const uint8_t count = s->source.count != nullptr ? s->source.count(s->trimester, s->source.ctx) : 0;
    if (count == 0) {
        lv_obj_t *empty = create_label(s->list, "Este trimestre no tiene rubros", COLOR_MUTED);
        lv_obj_set_pos(empty, 16, ROW_STEP + 10);
        return;
    }
    for (uint8_t i = 0; i < count; ++i) {
        const char *name = s->source.name != nullptr ? s->source.name(s->trimester, i, s->source.ctx) : nullptr;
        add_row(s, static_cast<lv_coord_t>((i + 1) * ROW_STEP), name != nullptr ? name : "",
                s->trimester, static_cast<uint8_t>(i + 1),
                s->rubric == i + 1 && s->link_trimester == s->trimester);
    }
}

void tab_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<PickerState *>(lv_event_get_user_data(event));
    lv_obj_t *tab = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || tab == nullptr) return;
    const uint8_t trimester = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(tab)));
    if (trimester < 1 || trimester > TRIMESTERS || trimester == s->trimester) return;
    s->trimester = trimester;
    apply_tab_style(s);
    rebuild_list(s);
}

void cancel_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<PickerState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay == nullptr) return;
    lv_obj_t *overlay = s->overlay;
    s->overlay = nullptr;
    lv_obj_del(overlay);
}

void free_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<PickerState *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~PickerState(); lv_mem_free(s); }
}

} // namespace

void rubric_link_text(const RubricSource *source, uint8_t trimester, uint8_t rubric,
                      char *out, size_t size)
{
    if (out == nullptr || size == 0) return;
    out[0] = '\0';
    if (rubric == 0) { snprintf(out, size, "Sin rubro"); return; }
    const char *name = (source != nullptr && source->name != nullptr)
        ? source->name(trimester, static_cast<uint8_t>(rubric - 1), source->ctx) : nullptr;
    const int n = snprintf(out, size, "T%u - %s", static_cast<unsigned>(trimester),
                           name != nullptr ? name : "");
    if (n >= 0 && static_cast<size_t>(n) >= size) {
        // Recorte: no dejar un caracter UTF-8 partido al final.
        const size_t end = size - 1;  // longitud conservada
        size_t p = end;
        while (p > 0 && (static_cast<uint8_t>(out[p - 1]) & 0xC0) == 0x80) --p;
        if (p > 0) {
            const uint8_t lead = static_cast<uint8_t>(out[p - 1]);
            const size_t len = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
            if (p - 1 + len > end)
                out[p - 1] = '\0';
        }
    }
}

lv_obj_t *open_rubric_picker(lv_obj_t *screen, const RubricSource &source, uint8_t trimester,
                             uint8_t rubric, RubricPicked picked, void *user)
{
    if (screen == nullptr) return nullptr;
    void *memory = lv_mem_alloc(sizeof(PickerState));
    if (memory == nullptr) return nullptr;
    auto *s = new (memory) PickerState();
    s->source = source;
    s->link_trimester = trimester;
    s->trimester = (trimester >= 1 && trimester <= TRIMESTERS) ? trimester : 1;
    s->rubric = rubric;
    s->picked = picked;
    s->user = user;

    lv_obj_t *overlay = lv_obj_create(screen);
    s->overlay = overlay;
    lv_obj_remove_style_all(overlay);
    lv_obj_set_size(overlay, 800, 480);
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(overlay, free_event, LV_EVENT_DELETE, s);

    lv_obj_t *window = create_panel(overlay, 600, 400);
    lv_obj_set_pos(window, 100, 40);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_clear_flag(window, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = create_label(window, "Vincular a un rubro", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 24, 12);

    static const char *const TAB_TEXT[TRIMESTERS] = {"Trimestre 1", "Trimestre 2", "Trimestre 3"};
    for (uint8_t i = 0; i < TRIMESTERS; ++i) {
        lv_obj_t *tab = create_button(window, TAB_TEXT[i]);
        lv_obj_set_size(tab, 176, 44);
        lv_obj_set_pos(tab, static_cast<lv_coord_t>(24 + i * 188), 56);
        lv_obj_set_style_pad_all(tab, 0, LV_PART_MAIN);
        make_button_solid(tab);
        lv_obj_set_user_data(tab, reinterpret_cast<void *>(static_cast<intptr_t>(i + 1)));
        lv_obj_add_event_cb(tab, tab_event, LV_EVENT_CLICKED, s);
        s->tabs[i] = tab;
    }
    apply_tab_style(s);

    s->list = lv_obj_create(window);
    lv_obj_remove_style_all(s->list);
    lv_obj_set_size(s->list, 552, 190);
    lv_obj_set_pos(s->list, 24, 112);
    lv_obj_add_flag(s->list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s->list, LV_DIR_VER);
    lv_obj_clear_flag(s->list, LV_OBJ_FLAG_SCROLL_MOMENTUM | LV_OBJ_FLAG_SCROLL_ELASTIC);
    rebuild_list(s);

    lv_obj_t *cancel = create_button(window, "Cancelar");
    lv_obj_set_size(cancel, 200, 50);
    lv_obj_set_pos(cancel, 200, 330);
    lv_obj_set_style_pad_all(cancel, 0, LV_PART_MAIN);
    make_button_solid(cancel);
    lv_obj_set_style_bg_color(cancel, lv_color_hex(COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_bg_color(cancel, lv_color_hex(COLOR_BLUE_PALE), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(cancel, cancel_event, LV_EVENT_CLICKED, s);

    refresh_button_contrast(overlay);
    return overlay;
}

} // namespace banco_ui
