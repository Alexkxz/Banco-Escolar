#include "student_chart_common.h"

#include <string.h>

#include <new>

#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace student_chart {
namespace {

constexpr lv_coord_t CHART_X = 24;
constexpr lv_coord_t CHART_Y = 192;
constexpr lv_coord_t CHART_W = 752;
constexpr lv_coord_t CHART_H = 196;
constexpr lv_coord_t BASELINE = 164;
constexpr lv_coord_t MAX_BAR_HEIGHT = 100;
constexpr lv_coord_t MIN_BAR_HEIGHT = 6;
constexpr lv_coord_t BAR_AREA_X = 16;
constexpr lv_coord_t BAR_AREA_W = 720;

struct State {
    Handler handler{nullptr, nullptr};
};

void fire(State *state, Event event)
{
    if (state != nullptr && state->handler.on_event != nullptr)
        state->handler.on_event(event, state->handler.context);
}

void button_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<State *>(lv_event_get_user_data(event));
    lv_obj_t *target = static_cast<lv_obj_t *>(lv_event_get_target(event));
    const intptr_t kind = reinterpret_cast<intptr_t>(lv_obj_get_user_data(target));
    fire(state, static_cast<Event>(kind));
}

void idle_timeout(void *context)
{
    fire(static_cast<State *>(context), Event::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<State *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~State(); lv_mem_free(state); }
}

void make_static(lv_obj_t *obj)
{
    lv_obj_clear_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
}

lv_obj_t *add_button(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_coord_t x,
                     lv_coord_t y, lv_coord_t w, lv_coord_t h, Event kind, State *state)
{
    lv_obj_t *button = create_button(parent, "");
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);
    lv_obj_t *label = create_label(button, text, COLOR_TEXT);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_center(label);
    lv_obj_set_user_data(button, reinterpret_cast<void *>(static_cast<intptr_t>(kind)));
    lv_obj_add_event_cb(button, button_event, LV_EVENT_CLICKED, state);
    return button;
}

void add_month_selector(lv_obj_t *screen, const char *month, State *state)
{
    lv_obj_t *prev = add_button(screen, LV_SYMBOL_LEFT, &lv_font_montserrat_26, 496, 52, 56, 44,
                                Event::PREVIOUS_MONTH, state);
    style_pager_button(prev);
    lv_obj_set_style_border_width(prev, 1, LV_PART_MAIN);
    lv_obj_t *next = add_button(screen, LV_SYMBOL_RIGHT, &lv_font_montserrat_26, 720, 52, 56, 44,
                                Event::NEXT_MONTH, state);
    style_pager_button(next);
    lv_obj_set_style_border_width(next, 1, LV_PART_MAIN);

    lv_obj_t *name = create_label(screen, month != nullptr ? month : "", COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_title_font(), 0);
    set_single_line_label(name, 160);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(name, 556, 59);
}

void add_summary_card(lv_obj_t *screen, const Summary &summary, lv_coord_t x)
{
    lv_obj_t *card = create_panel(screen, 240, 76);
    lv_obj_set_pos(card, x, 106);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(summary.color), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    make_static(card);

    lv_obj_t *caption = create_label(card, summary.caption != nullptr ? summary.caption : "",
                                     COLOR_MUTED);
    set_single_line_label(caption, 236);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(caption, 0, 8);
    lv_obj_t *value = create_label(card, summary.value, summary.color);
    const bool fits = lv_txt_get_width(summary.value, static_cast<uint32_t>(strlen(summary.value)),
                                       ui_title_font(), 0, LV_TEXT_FLAG_NONE) <= 224;
    lv_obj_set_style_text_font(value, fits ? ui_title_font() : ui_body_font(), 0);
    set_single_line_label(value, 236);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(value, 0, 34);
}

void add_legend_item(lv_obj_t *row, const LegendItem &item)
{
    lv_obj_t *box = lv_obj_create(row);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(box, 6, 0);
    make_static(box);

    lv_obj_t *dot = lv_obj_create(box);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, 14, 14);
    lv_obj_set_style_radius(dot, 4, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(item.color), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    make_static(dot);
    create_label(box, item.text, COLOR_MUTED);
}

void add_legend(lv_obj_t *panel, const Spec &spec)
{
    if (spec.legend_count > 0) {
        lv_obj_t *row = lv_obj_create(panel);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 18, 0);
        lv_obj_set_pos(row, 16, 7);
        make_static(row);
        const uint8_t count = spec.legend_count > MAX_LEGEND ? MAX_LEGEND : spec.legend_count;
        for (uint8_t i = 0; i < count; ++i) add_legend_item(row, spec.legend[i]);
    }
    if (spec.note != nullptr && spec.note[0] != '\0') {
        lv_obj_t *note = create_label(panel, spec.note, spec.note_color);
        lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(note, LV_ALIGN_TOP_RIGHT, -16, 7);
    }
}

// ---- Graded chart (dictation): bars colored by level, with a symbol, the error % and the words ----
constexpr lv_coord_t G_HEIGHT = 78; // tallest bar in graded charts

lv_obj_t *add_box(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                  uint32_t color, lv_coord_t radius)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, w, h);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_style_radius(box, radius, 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    make_static(box);
    return box;
}

void add_small_label(lv_obj_t *panel, const char *text, uint32_t color, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w)
{
    lv_obj_t *label = create_label(panel, text, color);
    set_single_line_label(label, w);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(label, x, y);
}

void add_graded_bars(lv_obj_t *panel, const Spec &spec, uint8_t count)
{
    const lv_coord_t slot = static_cast<lv_coord_t>(BAR_AREA_W / count);
    lv_coord_t bar_width = static_cast<lv_coord_t>(slot * 6 / 10);
    if (bar_width > 72) bar_width = 72;
    uint16_t max_errors = 1;
    for (uint8_t i = 0; i < count; ++i)
        if (!spec.bars[i].unavailable && spec.bars[i].magnitude > max_errors) max_errors = spec.bars[i].magnitude;

    for (uint8_t i = 0; i < count; ++i) {
        const Bar &bar = spec.bars[i];
        lv_coord_t height = MIN_BAR_HEIGHT;
        if (!bar.unavailable) {
            height = static_cast<lv_coord_t>(static_cast<int32_t>(bar.magnitude) * G_HEIGHT / max_errors);
            if (height < 30) height = 30; // room for the symbol
        }
        const lv_coord_t slot_x = static_cast<lv_coord_t>(BAR_AREA_X + slot * i);
        const lv_coord_t top = static_cast<lv_coord_t>(BASELINE - height);
        lv_obj_t *rect = add_box(panel, static_cast<lv_coord_t>(slot_x + (slot - bar_width) / 2), top,
                                 bar_width, height, bar.unavailable ? 0x475569 : bar.color, 8);
        if (!bar.unavailable) { // the symbol repeats the level, so it does not depend on color
            lv_obj_t *mark = lv_label_create(rect);
            lv_label_set_text(mark, bar.level == 0 ? LV_SYMBOL_CLOSE : bar.level == 1 ? LV_SYMBOL_WARNING : LV_SYMBOL_OK);
            lv_obj_set_style_text_font(mark, &lv_font_montserrat_26, 0);
            lv_obj_set_style_text_color(mark, lv_color_white(), 0);
            lv_obj_center(mark); // centered in the bar
        }
        add_small_label(panel, bar.detail, COLOR_MUTED, slot_x, static_cast<lv_coord_t>(top - 22), slot);
        lv_obj_t *value = create_label(panel, bar.value, bar.unavailable ? COLOR_MUTED : COLOR_TEXT);
        lv_obj_set_style_text_font(value, ui_title_font(), 0);
        set_single_line_label(value, slot);
        lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(value, slot_x, static_cast<lv_coord_t>(top - 52));
        add_small_label(panel, bar.date != nullptr ? bar.date : "", COLOR_MUTED, slot_x, BASELINE + 6, slot);
    }
}

// ---- Fluency design samples (styles 11..15): same data, five looks ----
const char *level_word(uint8_t level)
{
    return level == 0 ? "Apoyo" : level == 1 ? "Se acerca" : level == 2 ? "Est\xC3\xA1ndar" : level == 3 ? "Avanzado" : "";
}

void add_text(lv_obj_t *panel, const char *text, uint32_t color, lv_coord_t x, lv_coord_t y,
              lv_coord_t w, lv_text_align_t align, const lv_font_t *font = nullptr)
{
    lv_obj_t *label = create_label(panel, text, color);
    if (font != nullptr) lv_obj_set_style_text_font(label, font, 0);
    set_single_line_label(label, w);
    lv_obj_set_style_text_align(label, align, 0);
    lv_obj_set_pos(label, x, y);
}

// One card per reading with a sign showing the level (sample 1), or progress rings (sample 2).
void add_fluency_cards(lv_obj_t *panel, const Spec &spec, uint8_t count)
{
    const lv_coord_t slot = static_cast<lv_coord_t>(BAR_AREA_W / count);
    const lv_coord_t card_w = static_cast<lv_coord_t>(LV_MIN(slot - 12, 128));
    for (uint8_t i = 0; i < count; ++i) {
        const Bar &bar = spec.bars[i];
        const lv_coord_t x = static_cast<lv_coord_t>(BAR_AREA_X + slot * i + (slot - card_w) / 2);
        lv_obj_t *card = create_panel(panel, card_w, 124);
        lv_obj_set_pos(card, x, 34);
        lv_obj_set_style_pad_all(card, 0, 0);
        lv_obj_set_style_radius(card, 14, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(bar.unavailable ? 0x475569 : bar.color), 0);
        lv_obj_set_style_border_width(card, 2, 0);
        make_static(card);
        lv_obj_t *band = add_box(card, 0, 0, card_w - 4, 26, bar.unavailable ? 0x475569 : bar.color, 12);
        if (!bar.unavailable) {
            // The sign shows the level, not the change: red and amber down, green "-", blue up.
            const char *arrow = bar.level >= 3 ? LV_SYMBOL_UP : bar.level == 2 ? LV_SYMBOL_MINUS : LV_SYMBOL_DOWN;
            lv_obj_t *mark = lv_label_create(band);
            lv_label_set_text(mark, arrow);
            lv_obj_set_style_text_font(mark, &lv_font_montserrat_16, 0); // the symbols are not in the text font
            lv_obj_set_style_text_color(mark, lv_color_white(), 0);
            lv_obj_center(mark);
        }
        add_text(card, bar.value, bar.unavailable ? COLOR_MUTED : COLOR_TEXT, 0, 32, card_w - 4, LV_TEXT_ALIGN_CENTER, ui_title_font());
        if (!bar.unavailable) {
            add_text(card, "PPM", COLOR_MUTED, 0, 66, card_w - 4, LV_TEXT_ALIGN_CENTER);
            add_text(card, level_word(bar.level), bar.color, 0, 90, card_w - 4, LV_TEXT_ALIGN_CENTER);
        }
        add_text(panel, bar.date != nullptr ? bar.date : "", COLOR_MUTED, BAR_AREA_X + slot * i, BASELINE + 6, slot, LV_TEXT_ALIGN_CENTER);
    }
}

void add_fluency_rings(lv_obj_t *panel, const Spec &spec, uint8_t count)
{
    constexpr lv_coord_t SIZE = 84;
    const lv_coord_t slot = static_cast<lv_coord_t>(BAR_AREA_W / count);
    const uint16_t full = spec.cut_standard > 0 ? spec.cut_standard : 100; // a full ring = Estándar
    for (uint8_t i = 0; i < count; ++i) {
        const Bar &bar = spec.bars[i];
        const lv_coord_t x = static_cast<lv_coord_t>(BAR_AREA_X + slot * i + (slot - SIZE) / 2);
        lv_obj_t *arc = lv_arc_create(panel);
        lv_obj_set_size(arc, SIZE, SIZE);
        lv_obj_set_pos(arc, x, 34);
        lv_arc_set_rotation(arc, 270);
        lv_arc_set_bg_angles(arc, 0, 360);
        lv_arc_set_range(arc, 0, 100);
        lv_arc_set_value(arc, bar.unavailable ? 0 : static_cast<int16_t>(LV_MIN(100, bar.magnitude * 100 / full)));
        lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
        lv_obj_clear_flag(arc, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_set_style_arc_width(arc, 10, LV_PART_MAIN);
        lv_obj_set_style_arc_width(arc, 10, LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(arc, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
        lv_obj_set_style_arc_color(arc, lv_color_hex(bar.color), LV_PART_INDICATOR);
        lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
        add_text(panel, bar.value, bar.unavailable ? COLOR_MUTED : COLOR_TEXT, x, 34 + (SIZE - 30) / 2, SIZE,
                 LV_TEXT_ALIGN_CENTER, bar.unavailable ? ui_body_font() : ui_title_font());
        if (!bar.unavailable)
            add_text(panel, level_word(bar.level), bar.color, BAR_AREA_X + slot * i, 124, slot, LV_TEXT_ALIGN_CENTER);
        add_text(panel, bar.date != nullptr ? bar.date : "", COLOR_MUTED, BAR_AREA_X + slot * i, BASELINE + 6, slot, LV_TEXT_ALIGN_CENTER);
    }
}

// ---- More design samples (fluency 11..13, dictation 2..5) ----
const uint8_t PATTERN_DIAG_DATA[8] = {0x03, 0x06, 0x0C, 0x18, 0x30, 0x60, 0xC0, 0x81};
const uint8_t PATTERN_DOTS_DATA[8] = {0x00, 0x00, 0x22, 0x00, 0x00, 0x00, 0x22, 0x00};
const lv_img_dsc_t PATTERN_DIAG = {{LV_IMG_CF_ALPHA_1BIT, 0, 0, 8, 8}, 8, PATTERN_DIAG_DATA};
const lv_img_dsc_t PATTERN_DOTS = {{LV_IMG_CF_ALPHA_1BIT, 0, 0, 8, 8}, 8, PATTERN_DOTS_DATA};

uint32_t level_color_of(uint8_t level)
{
    return level == 0 ? COLOR_RED : level == 1 ? 0xF59E0B : level == 2 ? COLOR_GREEN : level == 3 ? COLOR_BLUE : COLOR_MUTED;
}

lv_obj_t *add_zone(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, uint32_t color)
{
    if (h <= 0 || w <= 0) return nullptr;
    lv_obj_t *zone = add_box(parent, x, y, w, h, color, 0);
    lv_obj_set_style_bg_opa(zone, LV_OPA_20, 0);
    return zone;
}

// Fluency zones in PPM: [0,near) red, [near,standard) amber, [standard,advanced) green, [advanced,top) blue.
uint16_t fluency_scale(const Spec &spec, uint8_t count)
{
    uint32_t top = spec.cut_advanced > 0 ? static_cast<uint32_t>(spec.cut_advanced) * 115 / 100 : 100;
    for (uint8_t i = 0; i < count; ++i)
        if (!spec.bars[i].unavailable && spec.bars[i].magnitude > top) top = spec.bars[i].magnitude;
    return static_cast<uint16_t>((top + 9) / 10 * 10);
}

void add_fluency_zones_h(lv_obj_t *panel, const Spec &spec, uint16_t scale, lv_coord_t x, lv_coord_t y_bottom,
                         lv_coord_t w, lv_coord_t h)
{ // horizontal bands over a plot of height h
    const uint16_t cuts[5] = {0, spec.cut_near, spec.cut_standard, spec.cut_advanced, scale};
    for (uint8_t band = 0; band < 4; ++band) {
        const lv_coord_t low = static_cast<lv_coord_t>(h * cuts[band] / scale);
        const lv_coord_t high = static_cast<lv_coord_t>(h * cuts[band + 1] / scale);
        add_zone(panel, x, static_cast<lv_coord_t>(y_bottom - high), w, static_cast<lv_coord_t>(high - low), level_color_of(band));
    }
}

lv_obj_t *add_dashed_line(lv_obj_t *panel, lv_point_t *points, uint32_t color)
{
    lv_obj_t *line = lv_line_create(panel);
    lv_line_set_points(line, points, 2);
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
    lv_obj_set_style_line_dash_width(line, 6, 0);
    lv_obj_set_style_line_dash_gap(line, 4, 0);
    lv_obj_set_pos(line, 0, 0);
    make_static(line);
    return line;
}

// Fluency 11: bars with dashed goal lines.
void add_fluency_goal_bars(lv_obj_t *panel, const Spec &spec, uint8_t count)
{
    constexpr lv_coord_t H = 100, AREA_W = 620;
    const uint16_t scale = fluency_scale(spec, count);
    static lv_point_t cut_points[3][2];
    const uint16_t cuts[3] = {spec.cut_near, spec.cut_standard, spec.cut_advanced};
    for (int c = 0; c < 3; ++c) {
        if (cuts[c] == 0) continue;
        const lv_coord_t y = static_cast<lv_coord_t>(BASELINE - H * cuts[c] / scale);
        cut_points[c][0] = {BAR_AREA_X, y};
        cut_points[c][1] = {static_cast<lv_coord_t>(BAR_AREA_X + AREA_W), y};
        add_dashed_line(panel, cut_points[c], level_color_of(static_cast<uint8_t>(c + 1)));
        char text[16];
        lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(cuts[c]));
        add_text(panel, text, level_color_of(static_cast<uint8_t>(c + 1)), BAR_AREA_X + AREA_W + 6, y - 10, 60, LV_TEXT_ALIGN_LEFT);
    }
    const lv_coord_t slot = static_cast<lv_coord_t>(AREA_W / count);
    lv_coord_t bar_width = static_cast<lv_coord_t>(slot * 6 / 10);
    if (bar_width > 72) bar_width = 72;
    for (uint8_t i = 0; i < count; ++i) {
        const Bar &bar = spec.bars[i];
        lv_coord_t height = MIN_BAR_HEIGHT;
        if (!bar.unavailable) height = static_cast<lv_coord_t>(LV_MAX(MIN_BAR_HEIGHT, H * bar.magnitude / scale));
        const lv_coord_t slot_x = static_cast<lv_coord_t>(BAR_AREA_X + slot * i);
        const lv_coord_t top = static_cast<lv_coord_t>(BASELINE - height);
        add_box(panel, static_cast<lv_coord_t>(slot_x + (slot - bar_width) / 2), top, bar_width, height,
                bar.unavailable ? 0x475569 : bar.color, 8);
        add_text(panel, bar.value, bar.unavailable ? COLOR_MUTED : COLOR_TEXT, slot_x, top - 33, slot,
                 LV_TEXT_ALIGN_CENTER, ui_title_font());
        add_text(panel, bar.date != nullptr ? bar.date : "", COLOR_MUTED, slot_x, BASELINE + 6, slot, LV_TEXT_ALIGN_CENTER);
    }
}

// Fluency 12: line with colored dots over the four zones.
void add_fluency_line(lv_obj_t *panel, const Spec &spec, uint8_t count)
{
    constexpr lv_coord_t H = 84, BOTTOM = 150;
    const uint16_t scale = fluency_scale(spec, count);
    add_fluency_zones_h(panel, spec, scale, BAR_AREA_X, BOTTOM, BAR_AREA_W, H);
    const lv_coord_t slot = static_cast<lv_coord_t>(BAR_AREA_W / count);
    static lv_point_t segments[MAX_BARS][2];
    bool have_previous = false;
    lv_point_t previous{0, 0};
    for (uint8_t i = 0; i < count; ++i) {
        const Bar &bar = spec.bars[i];
        const lv_coord_t x = static_cast<lv_coord_t>(BAR_AREA_X + slot * i + slot / 2);
        add_text(panel, bar.date != nullptr ? bar.date : "", COLOR_MUTED, BAR_AREA_X + slot * i, BASELINE + 6, slot, LV_TEXT_ALIGN_CENTER);
        if (bar.unavailable) {
            add_text(panel, "Sin dato", COLOR_MUTED, BAR_AREA_X + slot * i, BOTTOM - 22, slot, LV_TEXT_ALIGN_CENTER);
            have_previous = false;
            continue;
        }
        const lv_coord_t y = static_cast<lv_coord_t>(BOTTOM - H * LV_MIN(bar.magnitude, scale) / scale);
        if (have_previous) {
            segments[i][0] = previous;
            segments[i][1] = {x, y};
            lv_obj_t *line = lv_line_create(panel);
            lv_line_set_points(line, segments[i], 2);
            lv_obj_set_style_line_width(line, 3, 0);
            lv_obj_set_style_line_color(line, lv_color_hex(0x94A3B8), 0);
            lv_obj_set_style_line_rounded(line, true, 0);
            lv_obj_set_pos(line, 0, 0);
            make_static(line);
        }
        previous = {x, y};
        have_previous = true;
    }
    for (uint8_t i = 0; i < count; ++i) { // dots above the lines
        const Bar &bar = spec.bars[i];
        if (bar.unavailable) continue;
        const lv_coord_t x = static_cast<lv_coord_t>(BAR_AREA_X + slot * i + slot / 2);
        const lv_coord_t y = static_cast<lv_coord_t>(BOTTOM - H * LV_MIN(bar.magnitude, scale) / scale);
        lv_obj_t *dot = add_box(panel, x - 9, y - 9, 18, 18, bar.color, LV_RADIUS_CIRCLE);
        lv_obj_set_style_border_width(dot, 3, 0);
        lv_obj_set_style_border_color(dot, lv_color_hex(COLOR_SURFACE), 0);
        add_text(panel, bar.value, COLOR_TEXT, BAR_AREA_X + slot * i, y - 40, slot, LV_TEXT_ALIGN_CENTER, ui_title_font());
    }
}

// Fluency 13: one horizontal row per reading over the four zones.
void add_fluency_rows(lv_obj_t *panel, const Spec &spec, uint8_t count)
{
    constexpr lv_coord_t TRACK_X = 96, TRACK_W = 380, ROW_Y = 34, PITCH = 26;
    const uint16_t scale = fluency_scale(spec, count);
    const uint16_t cuts[5] = {0, spec.cut_near, spec.cut_standard, spec.cut_advanced, scale};
    for (uint8_t i = 0; i < count; ++i) {
        const Bar &bar = spec.bars[i];
        const lv_coord_t y = static_cast<lv_coord_t>(ROW_Y + i * PITCH);
        add_text(panel, bar.date != nullptr ? bar.date : "", COLOR_MUTED, 16, y + 1, 76, LV_TEXT_ALIGN_LEFT);
        for (uint8_t band = 0; band < 4; ++band) {
            const lv_coord_t low = static_cast<lv_coord_t>(TRACK_W * cuts[band] / scale);
            const lv_coord_t high = static_cast<lv_coord_t>(TRACK_W * cuts[band + 1] / scale);
            add_zone(panel, TRACK_X + low, y + 3, static_cast<lv_coord_t>(high - low), 16, level_color_of(band));
        }
        if (!bar.unavailable) {
            const lv_coord_t w = static_cast<lv_coord_t>(TRACK_W * LV_MIN(bar.magnitude, scale) / scale);
            add_box(panel, TRACK_X, y + 6, LV_MAX(w, 6), 10, bar.color, 5);
        }
        add_text(panel, bar.value, bar.unavailable ? COLOR_MUTED : COLOR_TEXT, 490, y + 1, 90, LV_TEXT_ALIGN_RIGHT);
        if (!bar.unavailable) {
            add_text(panel, "PPM", COLOR_MUTED, 586, y + 1, 50, LV_TEXT_ALIGN_LEFT);
            add_text(panel, level_word(bar.level), bar.color, 636, y + 1, 100, LV_TEXT_ALIGN_LEFT);
        }
    }
}

// Dictation 2..5: same data, other looks. 2 solid, 3 patterns, 4 zones by percent, 5 horizontal rows.
uint8_t dictation_scale(const Spec &spec, uint8_t count)
{
    uint32_t scale = static_cast<uint32_t>(spec.ra) * 3 / 2;
    for (uint8_t i = 0; i < count; ++i)
        if (!spec.bars[i].unavailable && spec.bars[i].percent > scale) scale = spec.bars[i].percent;
    return static_cast<uint8_t>(scale < 10 ? 10 : scale > 200 ? 200 : scale);
}

void add_dictation_rows(lv_obj_t *panel, const Spec &spec, uint8_t count)
{
    constexpr lv_coord_t TRACK_X = 96, TRACK_W = 330, ROW_Y = 34, PITCH = 26;
    const uint8_t scale = dictation_scale(spec, count);
    const lv_coord_t ce_w = static_cast<lv_coord_t>(TRACK_W * spec.ce / scale);
    const lv_coord_t ra_w = static_cast<lv_coord_t>(TRACK_W * spec.ra / scale);
    for (uint8_t i = 0; i < count; ++i) {
        const Bar &bar = spec.bars[i];
        const lv_coord_t y = static_cast<lv_coord_t>(ROW_Y + i * PITCH);
        add_text(panel, bar.date != nullptr ? bar.date : "", COLOR_MUTED, 16, y + 1, 76, LV_TEXT_ALIGN_LEFT);
        add_zone(panel, TRACK_X, y + 3, ce_w, 16, COLOR_GREEN);
        add_zone(panel, TRACK_X + ce_w, y + 3, static_cast<lv_coord_t>(ra_w - ce_w), 16, 0xF59E0B);
        add_zone(panel, TRACK_X + ra_w, y + 3, static_cast<lv_coord_t>(TRACK_W - ra_w), 16, COLOR_RED);
        if (!bar.unavailable) {
            const lv_coord_t w = static_cast<lv_coord_t>(TRACK_W * LV_MIN(bar.percent, scale) / scale);
            add_box(panel, TRACK_X, y + 6, LV_MAX(w, 6), 10, bar.color, 5);
        }
        add_text(panel, bar.value, bar.unavailable ? COLOR_MUTED : COLOR_TEXT, 440, y + 1, 70, LV_TEXT_ALIGN_RIGHT);
        add_text(panel, bar.detail, COLOR_MUTED, 520, y + 1, 216, LV_TEXT_ALIGN_LEFT);
    }
}

void add_dictation_variant(lv_obj_t *panel, const Spec &spec, uint8_t count)
{
    if (spec.style == 5) { add_dictation_rows(panel, spec, count); return; }
    const bool zones = spec.style == 4;
    const uint8_t scale = dictation_scale(spec, count);
    const lv_coord_t area_w = zones ? 628 : BAR_AREA_W;
    if (zones) {
        const lv_coord_t ce_h = static_cast<lv_coord_t>(G_HEIGHT * spec.ce / scale);
        const lv_coord_t ra_h = static_cast<lv_coord_t>(G_HEIGHT * spec.ra / scale);
        add_zone(panel, BAR_AREA_X, BASELINE - ce_h, area_w, ce_h, COLOR_GREEN);
        add_zone(panel, BAR_AREA_X, BASELINE - ra_h, area_w, static_cast<lv_coord_t>(ra_h - ce_h), 0xF59E0B);
        add_zone(panel, BAR_AREA_X, BASELINE - G_HEIGHT, area_w, static_cast<lv_coord_t>(G_HEIGHT - ra_h), COLOR_RED);
        char text[16];
        lv_snprintf(text, sizeof(text), "%u %%", static_cast<unsigned>(spec.ra));
        add_text(panel, text, COLOR_RED, BAR_AREA_X + area_w + 6, BASELINE - ra_h - 10, 70, LV_TEXT_ALIGN_LEFT);
        lv_snprintf(text, sizeof(text), "%u %%", static_cast<unsigned>(spec.ce));
        add_text(panel, text, COLOR_GREEN, BAR_AREA_X + area_w + 6, BASELINE - ce_h - 10, 70, LV_TEXT_ALIGN_LEFT);
    }
    const lv_coord_t slot = static_cast<lv_coord_t>(area_w / count);
    lv_coord_t bar_width = static_cast<lv_coord_t>(slot * 6 / 10);
    if (bar_width > 72) bar_width = 72;
    uint16_t max_errors = 1;
    for (uint8_t i = 0; i < count; ++i)
        if (!spec.bars[i].unavailable && spec.bars[i].magnitude > max_errors) max_errors = spec.bars[i].magnitude;
    for (uint8_t i = 0; i < count; ++i) {
        const Bar &bar = spec.bars[i];
        lv_coord_t height = MIN_BAR_HEIGHT;
        if (!bar.unavailable) {
            const int32_t basis = zones ? static_cast<int32_t>(LV_MIN(bar.percent, scale)) * G_HEIGHT / scale
                                        : static_cast<int32_t>(bar.magnitude) * G_HEIGHT / max_errors;
            height = static_cast<lv_coord_t>(LV_MAX(basis, MIN_BAR_HEIGHT));
        }
        const lv_coord_t slot_x = static_cast<lv_coord_t>(BAR_AREA_X + slot * i);
        const lv_coord_t top = static_cast<lv_coord_t>(BASELINE - height);
        lv_obj_t *rect = add_box(panel, static_cast<lv_coord_t>(slot_x + (slot - bar_width) / 2), top, bar_width,
                                 height, bar.unavailable ? 0x475569 : bar.color, 8);
        if (!bar.unavailable && spec.style == 3 && bar.level < 2) { // pattern differs by level
            lv_obj_set_style_bg_img_src(rect, bar.level == 0 ? &PATTERN_DIAG : &PATTERN_DOTS, 0);
            lv_obj_set_style_bg_img_tiled(rect, true, 0);
            lv_obj_set_style_bg_img_recolor(rect, lv_color_white(), 0);
            lv_obj_set_style_bg_img_recolor_opa(rect, LV_OPA_70, 0);
        }
        add_small_label(panel, bar.detail, COLOR_MUTED, slot_x, static_cast<lv_coord_t>(top - 22), slot);
        lv_obj_t *value = create_label(panel, bar.value, bar.unavailable ? COLOR_MUTED : COLOR_TEXT);
        lv_obj_set_style_text_font(value, ui_title_font(), 0);
        set_single_line_label(value, slot);
        lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(value, slot_x, static_cast<lv_coord_t>(top - 52));
        add_small_label(panel, bar.date != nullptr ? bar.date : "", COLOR_MUTED, slot_x, BASELINE + 6, slot);
    }
}

void add_bars(lv_obj_t *panel, const Spec &spec)
{
    lv_obj_t *base = lv_obj_create(panel);
    lv_obj_remove_style_all(base);
    lv_obj_set_size(base, BAR_AREA_W, 2);
    lv_obj_set_pos(base, BAR_AREA_X, BASELINE);
    lv_obj_set_style_bg_color(base, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_set_style_bg_opa(base, LV_OPA_COVER, 0);
    make_static(base);

    const uint8_t count = spec.bar_count > MAX_BARS ? MAX_BARS : spec.bar_count;
    if (count == 0) {
        lv_obj_t *empty = create_label(panel,
            spec.empty_text != nullptr ? spec.empty_text : "Aún no hay registros", COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_align(empty, LV_ALIGN_CENTER, 0, 10);
        return;
    }

    switch (spec.style) {
    case 1: add_graded_bars(panel, spec, count); return;
    case 2: case 3: case 4: case 5: add_dictation_variant(panel, spec, count); return;
    case 11: add_fluency_goal_bars(panel, spec, count); return;
    case 12: add_fluency_line(panel, spec, count); return;
    case 13: add_fluency_rows(panel, spec, count); return;
    case 14: add_fluency_cards(panel, spec, count); return;
    case 15: add_fluency_rings(panel, spec, count); return;
    default: break;
    }

    uint16_t max_value = 0;
    for (uint8_t i = 0; i < count; ++i)
        if (!spec.bars[i].unavailable && spec.bars[i].magnitude > max_value)
            max_value = spec.bars[i].magnitude;

    const lv_coord_t slot = static_cast<lv_coord_t>(BAR_AREA_W / count);
    lv_coord_t bar_width = static_cast<lv_coord_t>(slot * 6 / 10);
    if (bar_width > 88) bar_width = 88;

    for (uint8_t i = 0; i < count; ++i) {
        const Bar &bar = spec.bars[i];
        lv_coord_t height = MIN_BAR_HEIGHT;
        if (!bar.unavailable && max_value > 0) {
            height = static_cast<lv_coord_t>(
                (static_cast<int32_t>(bar.magnitude) * MAX_BAR_HEIGHT) / max_value);
            if (height < MIN_BAR_HEIGHT) height = MIN_BAR_HEIGHT;
        }
        const lv_coord_t slot_x = static_cast<lv_coord_t>(BAR_AREA_X + slot * i);
        const lv_coord_t top = static_cast<lv_coord_t>(BASELINE - height);

        lv_obj_t *rect = lv_obj_create(panel);
        lv_obj_remove_style_all(rect);
        lv_obj_set_size(rect, bar_width, height);
        lv_obj_set_pos(rect, static_cast<lv_coord_t>(slot_x + (slot - bar_width) / 2), top);
        lv_obj_set_style_radius(rect, 8, 0);
        lv_obj_set_style_bg_color(rect, lv_color_hex(bar.unavailable ? 0x475569 : bar.color), 0);
        lv_obj_set_style_bg_opa(rect, LV_OPA_COVER, 0);
        make_static(rect);

        lv_obj_t *value = create_label(panel, bar.value,
                                       bar.unavailable ? COLOR_MUTED : COLOR_TEXT);
        lv_obj_set_style_text_font(value, ui_title_font(), 0);
        set_single_line_label(value, slot);
        lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(value, slot_x, static_cast<lv_coord_t>(top - 33));

        lv_obj_t *date = create_label(panel, bar.date != nullptr ? bar.date : "", COLOR_MUTED);
        set_single_line_label(date, slot);
        lv_obj_set_style_text_align(date, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(date, slot_x, BASELINE + 6);
    }
}

} // namespace

lv_obj_t *build(lv_obj_t *screen, const Spec &spec, Handler handler)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(State));
    if (memory == nullptr) return screen;
    auto *state = new (memory) State();
    state->handler = handler;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    lv_obj_t *title = create_label(screen, spec.title != nullptr ? spec.title : "", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 450);
    lv_obj_set_pos(title, 28, 59);

    add_month_selector(screen, spec.month_text, state);
    for (uint8_t i = 0; i < 3; ++i)
        add_summary_card(screen, spec.summary[i], static_cast<lv_coord_t>(24 + i * 256));

    lv_obj_t *panel = create_panel(screen, CHART_W, CHART_H);
    lv_obj_set_pos(panel, CHART_X, CHART_Y);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_set_style_radius(panel, 20, 0);
    make_static(panel);
    add_legend(panel, spec);
    add_bars(panel, spec);

    lv_obj_t *back = add_button(screen, "Regresar", ui_body_font(), 24, 400, 160, 44,
                                Event::BACK, state);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);

    start_student_idle_guard(screen, 196, 404, 350, idle_timeout, state);
    return screen;
}

} // namespace student_chart
} // namespace banco_ui
