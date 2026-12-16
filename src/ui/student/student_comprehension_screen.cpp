#include "student_comprehension_screen.h"

#include <new>

#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t ROWS_PER_PAGE = 4;
constexpr lv_coord_t ROW_Y = 138;
constexpr lv_coord_t ROW_PITCH = 62;
constexpr lv_coord_t COLUMN_X[3] = {200, 392, 584}; // inside a 752 px row, 160 px each

struct State {
    StudentComprehensionInfo info{nullptr, 0};
    StudentComprehensionActions actions{nullptr, nullptr};
    uint8_t page = 0;
    lv_obj_t *rows = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *previous = nullptr;
    lv_obj_t *next = nullptr;
    lv_obj_t *headers[4] = {};   // caption + Literal / Inferencial / Crítica
};

uint8_t page_count(const State *s)
{
    const uint8_t total = s->info.records != nullptr ? s->info.record_count : 0;
    return total == 0 ? 1 : static_cast<uint8_t>((total + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
}

uint32_t heat_color(int8_t score);

void add_score(lv_obj_t *row, lv_coord_t x, int8_t score)
{
    if (score < 0) {
        lv_obj_t *none = create_label(row, "Sin dato", COLOR_MUTED);
        lv_obj_set_width(none, 160);
        lv_obj_set_style_text_align(none, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(none, LV_ALIGN_LEFT_MID, x, 0);
        return;
    }
    const int value = score > 30 ? 30 : score;
    lv_obj_t *bar = lv_bar_create(row);
    lv_obj_set_size(bar, 96, 22);
    lv_obj_align(bar, LV_ALIGN_LEFT_MID, static_cast<lv_coord_t>(x + 12), 0);
    lv_bar_set_range(bar, 0, 30);
    lv_bar_set_value(bar, value, LV_ANIM_OFF);
    lv_obj_set_style_radius(bar, 11, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, 11, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(heat_color(static_cast<int8_t>(value))), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, value == 0 ? LV_OPA_TRANSP : LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_clear_flag(bar, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    // The number too, so the value does not depend on reading the bar.
    char text[8];
    if (value % 10 == 0) lv_snprintf(text, sizeof(text), "%d", value / 10);
    else lv_snprintf(text, sizeof(text), "%d.%d", value / 10, value % 10);
    lv_obj_t *number = create_label(row, text, COLOR_TEXT);
    lv_obj_set_style_text_font(number, ui_title_font(), 0);
    lv_obj_align(number, LV_ALIGN_LEFT_MID, static_cast<lv_coord_t>(x + 116), 0);
}

// Levels by score (tenths): 0 to 1 red, 1 to 2 amber, 2 to 3 green. Same in every design.
uint32_t heat_color(int8_t score)
{
    if (score < 10) return 0xF2555A;
    if (score < 20) return 0xFFC000;
    return 0x6CC24A;
}

void score_text(char *out, size_t size, int8_t score)
{
    if (score < 0) { lv_snprintf(out, static_cast<uint32_t>(size), "-"); return; }
    const int value = score > 30 ? 30 : score;
    if (value % 10 == 0) lv_snprintf(out, static_cast<uint32_t>(size), "%d", value / 10);
    else lv_snprintf(out, static_cast<uint32_t>(size), "%d.%d", value / 10, value % 10);
}

bool not_done(const StudentComprehensionRecord &record)
{
    return record.literal_x10 == COMPREHENSION_NO_DATA && record.inferential_x10 == COMPREHENSION_NO_DATA &&
           record.critical_x10 == COMPREHENSION_NO_DATA;
}

int8_t score_of(const StudentComprehensionRecord &record, int k)
{
    return k == 0 ? record.literal_x10 : k == 1 ? record.inferential_x10 : record.critical_x10;
}

// Sample 2: heat table, one colored cell per criterion.
void add_heat_cells(lv_obj_t *row, const StudentComprehensionRecord &record)
{
    for (int k = 0; k < 3; ++k) {
        const int8_t score = score_of(record, k);
        lv_obj_t *cell = lv_obj_create(row);
        lv_obj_remove_style_all(cell);
        lv_obj_set_size(cell, 168, 40);
        lv_obj_align(cell, LV_ALIGN_LEFT_MID, static_cast<lv_coord_t>(COLUMN_X[k] - 4), 0);
        lv_obj_set_style_radius(cell, 10, 0);
        lv_obj_set_style_bg_color(cell, lv_color_hex(score < 0 ? 0x475569 : heat_color(score)), 0);
        lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, 0);
        lv_obj_clear_flag(cell, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        char text[8];
        score_text(text, sizeof(text), score);
        lv_obj_t *label = lv_label_create(cell);
        lv_label_set_text(label, score < 0 ? "Sin dato" : text);
        lv_obj_set_style_text_font(label, score < 0 ? ui_body_font() : ui_title_font(), 0);
        lv_obj_set_style_text_color(label, lv_color_hex(score < 0 ? 0xFFFFFF : 0x1F2937), 0);
        lv_obj_center(label);
    }
}

// Sample 3: three dots per criterion, filled by score (a point each), plus the number.
void add_dot_scores(lv_obj_t *row, const StudentComprehensionRecord &record)
{
    for (int k = 0; k < 3; ++k) {
        const int8_t score = score_of(record, k);
        if (score < 0) {
            lv_obj_t *none = create_label(row, "Sin dato", COLOR_MUTED);
            lv_obj_set_width(none, 160);
            lv_obj_set_style_text_align(none, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_align(none, LV_ALIGN_LEFT_MID, COLUMN_X[k], 0);
            continue;
        }
        for (int d = 0; d < 3; ++d) {
            lv_obj_t *dot = lv_obj_create(row);
            lv_obj_remove_style_all(dot);
            lv_obj_set_size(dot, 22, 22);
            lv_obj_align(dot, LV_ALIGN_LEFT_MID, static_cast<lv_coord_t>(COLUMN_X[k] + 6 + d * 28), 0);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_border_width(dot, 2, 0);
            lv_obj_set_style_border_color(dot, lv_color_hex(heat_color(score)), 0);
            lv_obj_set_style_bg_color(dot, lv_color_hex(heat_color(score)), 0);
            const int filled = score - d * 10; // tenths that reach this dot
            lv_obj_set_style_bg_opa(dot, filled >= 10 ? LV_OPA_COVER : filled >= 5 ? LV_OPA_50 : LV_OPA_TRANSP, 0);
            lv_obj_clear_flag(dot, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        }
        char text[8];
        score_text(text, sizeof(text), score);
        lv_obj_t *number = create_label(row, text, COLOR_TEXT);
        lv_obj_set_style_text_font(number, ui_title_font(), 0);
        lv_obj_align(number, LV_ALIGN_LEFT_MID, static_cast<lv_coord_t>(COLUMN_X[k] + 96), 0);
    }
}

// Sample 5: average ring plus one colored chip per criterion.
void add_average_row(lv_obj_t *row, const StudentComprehensionRecord &record)
{
    int sum = 0, n = 0;
    for (int k = 0; k < 3; ++k) if (score_of(record, k) >= 0) { sum += score_of(record, k); ++n; }
    lv_obj_t *arc = lv_arc_create(row);
    lv_obj_set_size(arc, 46, 46);
    lv_obj_align(arc, LV_ALIGN_LEFT_MID, 196, 0);
    lv_arc_set_rotation(arc, 270);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_range(arc, 0, 30);
    lv_arc_set_value(arc, static_cast<int16_t>(n > 0 ? sum / n : 0));
    lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(arc, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_style_arc_width(arc, 7, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 7, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(n > 0 ? heat_color(static_cast<int8_t>(sum / n)) : COLOR_MUTED), LV_PART_INDICATOR);
    char avg[8];
    if (n > 0) { const int a = sum * 10 / n / 10; score_text(avg, sizeof(avg), static_cast<int8_t>(a)); }
    else lv_snprintf(avg, sizeof(avg), "-");
    lv_obj_t *avg_label = create_label(arc, avg, COLOR_TEXT); // child of the ring: centered in it
    lv_obj_set_style_text_font(avg_label, ui_body_font(), 0); // "2.8" does not fit inside the ring in the larger font
    lv_obj_set_width(avg_label, 46);
    lv_obj_set_style_text_align(avg_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(avg_label);
    static const char *const SHORT[3] = {"Literal", "Inferencial", "Cr\xC3\xADtica"};
    for (int k = 0; k < 3; ++k) {
        const int8_t score = score_of(record, k);
        lv_obj_t *chip = lv_obj_create(row);
        lv_obj_remove_style_all(chip);
        lv_obj_set_size(chip, 152, 34);
        lv_obj_align(chip, LV_ALIGN_LEFT_MID, static_cast<lv_coord_t>(262 + k * 162), 0);
        lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(chip, lv_color_hex(score < 0 ? 0x475569 : heat_color(score)), 0);
        lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
        lv_obj_clear_flag(chip, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        char text[32], value[8];
        score_text(value, sizeof(value), score);
        lv_snprintf(text, sizeof(text), "%s %s", SHORT[k], score < 0 ? "-" : value);
        lv_obj_t *label = lv_label_create(chip);
        lv_label_set_text(label, text);
        lv_obj_set_style_text_font(label, ui_body_font(), 0);
        lv_obj_set_style_text_color(label, lv_color_hex(score < 0 ? 0xFFFFFF : 0x1F2937), 0);
        lv_obj_center(label);
    }
}

// Sample 4: one card per reading with three vertical bars.
void add_reading_card(lv_obj_t *parent, const StudentComprehensionRecord &record, lv_coord_t x)
{
    lv_obj_t *card = create_panel(parent, 176, 240);
    lv_obj_set_pos(card, x, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_t *title = create_label(card, record.label != nullptr ? record.label : "", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 160);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 8);
    if (not_done(record)) {
        lv_obj_t *none = create_label(card, "No realizada", COLOR_MUTED);
        lv_obj_center(none);
        return;
    }
    static const char *const SHORT[3] = {"Lit.", "Inf.", "Cr\xC3\xADt."};
    for (int k = 0; k < 3; ++k) {
        const int8_t score = score_of(record, k);
        const lv_coord_t bx = static_cast<lv_coord_t>(16 + k * 52);
        const lv_coord_t height = score < 0 ? 6 : static_cast<lv_coord_t>(LV_MAX(6, 120 * score / 30));
        lv_obj_t *bar = lv_obj_create(card);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, 40, height);
        lv_obj_set_pos(bar, bx, static_cast<lv_coord_t>(196 - height));
        lv_obj_set_style_radius(bar, 8, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(score < 0 ? 0x475569 : heat_color(score)), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_clear_flag(bar, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        char value[8];
        score_text(value, sizeof(value), score);
        lv_obj_t *number = create_label(card, value, score < 0 ? COLOR_MUTED : COLOR_TEXT);
        lv_obj_set_style_text_font(number, ui_title_font(), 0);
        lv_obj_set_width(number, 52);
        lv_obj_set_style_text_align(number, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(number, static_cast<lv_coord_t>(bx - 6), static_cast<lv_coord_t>(196 - height - 32));
        lv_obj_t *name = create_label(card, SHORT[k], COLOR_MUTED);
        lv_obj_set_width(name, 52);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(name, static_cast<lv_coord_t>(bx - 6), 202);
    }
}

void refresh(State *s)
{
    lv_obj_clean(s->rows);
    const uint8_t total = s->info.records != nullptr ? s->info.record_count : 0;
    if (total == 0) {
        lv_obj_t *empty = create_label(s->rows, "Aún no hay lecturas", COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_center(empty);
    }
    const uint8_t sample = s->info.sample >= 1 && s->info.sample <= 5 ? s->info.sample : 1;
    for (lv_obj_t *header : s->headers)
        if (header != nullptr) {
            if (sample >= 4) lv_obj_add_flag(header, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_clear_flag(header, LV_OBJ_FLAG_HIDDEN);
        }
    for (uint8_t slot = 0; slot < ROWS_PER_PAGE; ++slot) {
        const int position = s->page * ROWS_PER_PAGE + slot;
        if (position >= total) break;
        const StudentComprehensionRecord &record = s->info.records[total - 1 - position];
        if (sample == 4) { // cards, newest first
            add_reading_card(s->rows, record, static_cast<lv_coord_t>(slot * 192));
            continue;
        }
        lv_obj_t *row = create_panel(s->rows, 752, 56);
        lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(slot * ROW_PITCH));
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_radius(row, 14, 0);
        lv_obj_t *label = create_label(row, record.label != nullptr ? record.label : "", COLOR_TEXT);
        lv_obj_set_style_text_font(label, ui_title_font(), 0);
        set_single_line_label(label, 176);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 18, 0);
        if (record.literal_x10 == COMPREHENSION_NO_DATA &&
            record.inferential_x10 == COMPREHENSION_NO_DATA &&
            record.critical_x10 == COMPREHENSION_NO_DATA) { // the whole reading was not done
            lv_obj_t *none = create_label(row, "No realizada", COLOR_MUTED);
            lv_obj_set_style_text_font(none, ui_title_font(), 0);
            lv_obj_set_width(none, 544);
            lv_obj_set_style_text_align(none, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_align(none, LV_ALIGN_LEFT_MID, COLUMN_X[0], 0);
        } else if (sample == 2) {
            add_heat_cells(row, record);
        } else if (sample == 3) {
            add_dot_scores(row, record);
        } else if (sample == 5) {
            add_average_row(row, record);
        } else {
            add_score(row, COLUMN_X[0], record.literal_x10);
            add_score(row, COLUMN_X[1], record.inferential_x10);
            add_score(row, COLUMN_X[2], record.critical_x10);
        }
    }

    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->page + 1),
                static_cast<unsigned>(page_count(s)));
    lv_label_set_text(s->page_label, text);
    lv_obj_t *const pager[] = {s->previous, s->page_label, s->next};
    for (lv_obj_t *item : pager) {
        if (page_count(s) > 1) lv_obj_clear_flag(item, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(item, LV_OBJ_FLAG_HIDDEN);
    }
    if (s->page == 0) lv_obj_add_state(s->previous, LV_STATE_DISABLED);
    else lv_obj_clear_state(s->previous, LV_STATE_DISABLED);
    if (s->page + 1 >= page_count(s)) lv_obj_add_state(s->next, LV_STATE_DISABLED);
    else lv_obj_clear_state(s->next, LV_STATE_DISABLED);
}

void previous_event(lv_event_t *event)
{
    auto *s = static_cast<State *>(lv_event_get_user_data(event));
    if (s != nullptr && s->page > 0) { --s->page; refresh(s); }
}

void next_event(lv_event_t *event)
{
    auto *s = static_cast<State *>(lv_event_get_user_data(event));
    if (s != nullptr && s->page + 1 < page_count(s)) { ++s->page; refresh(s); }
}

void notify(State *s, StudentComprehensionAction action)
{
    if (s != nullptr && s->actions.action != nullptr) s->actions.action(action, s->actions.context);
}

void term_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    lv_obj_t *target = static_cast<lv_obj_t *>(lv_event_get_target(event));
    notify(static_cast<State *>(lv_event_get_user_data(event)),
           static_cast<StudentComprehensionAction>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(target))));
}

void back_event(lv_event_t *event)
{
    notify(static_cast<State *>(lv_event_get_user_data(event)), StudentComprehensionAction::BACK);
}

void idle_timeout(void *context)
{
    notify(static_cast<State *>(context), StudentComprehensionAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<State *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~State(); lv_mem_free(s); }
}

lv_obj_t *add_button(lv_obj_t *screen, const char *text, lv_coord_t x, lv_coord_t width)
{
    lv_obj_t *button = create_button(screen, text);
    lv_obj_set_size(button, width, 44);
    lv_obj_set_pos(button, x, 400);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    return button;
}

} // namespace

lv_obj_t *create_student_comprehension_screen(lv_obj_t *screen, const StudentComprehensionInfo &info,
                                              StudentComprehensionActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(State));
    if (memory == nullptr) return screen;
    auto *s = new (memory) State();
    s->info = info;
    s->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    lv_obj_t *title = create_label(screen, "Comprensión lectora", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, info.term_text != nullptr ? 450 : 744);
    lv_obj_set_pos(title, 28, 52);

    if (info.term_text != nullptr) { // same selector as the month in Fluidez and Dictado
        const struct { const char *symbol; lv_coord_t x; StudentComprehensionAction action; } arrows[2] = {
            {LV_SYMBOL_LEFT, 496, StudentComprehensionAction::PREVIOUS_TERM},
            {LV_SYMBOL_RIGHT, 720, StudentComprehensionAction::NEXT_TERM}};
        for (const auto &arrow : arrows) {
            lv_obj_t *button = create_button(screen, "");
            lv_obj_set_size(button, 56, 44);
            lv_obj_set_pos(button, arrow.x, 52);
            lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
            make_button_solid(button);
            style_pager_button(button);
            lv_obj_set_style_border_width(button, 1, LV_PART_MAIN);
            lv_obj_t *symbol = create_label(button, arrow.symbol, COLOR_TEXT);
            lv_obj_set_style_text_font(symbol, &lv_font_montserrat_26, 0);
            lv_obj_center(symbol);
            lv_obj_set_user_data(button, reinterpret_cast<void *>(static_cast<intptr_t>(arrow.action)));
            lv_obj_add_event_cb(button, term_event, LV_EVENT_CLICKED, s);
        }
        lv_obj_t *term = create_label(screen, info.term_text, COLOR_TEXT);
        lv_obj_set_style_text_font(term, ui_title_font(), 0);
        set_single_line_label(term, 160);
        lv_obj_set_style_text_align(term, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(term, 556, 59);
    }

    static const char *const HEADERS[3] = {"Literal", "Inferencial", "Crítica"};
    lv_obj_t *caption = create_label(screen, "Lectura  (puntos de 0 a 3)", COLOR_MUTED);
    lv_obj_set_pos(caption, 42, 108);
    s->headers[3] = caption;
    for (int i = 0; i < 3; ++i) {
        lv_obj_t *header = create_label(screen, HEADERS[i], COLOR_MUTED);
        lv_obj_set_width(header, 160);
        lv_obj_set_style_text_align(header, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(header, static_cast<lv_coord_t>(24 + COLUMN_X[i]), 108);
        s->headers[i] = header;
    }

    s->rows = lv_obj_create(screen);
    lv_obj_remove_style_all(s->rows);
    lv_obj_set_size(s->rows, 752, ROWS_PER_PAGE * ROW_PITCH);
    lv_obj_set_pos(s->rows, 24, ROW_Y);
    lv_obj_clear_flag(s->rows, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));

    lv_obj_t *back = add_button(screen, "Regresar", 24, 160);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, s);

    s->previous = add_button(screen, "", 212, 64);
    lv_label_set_text(lv_obj_get_child(s->previous, 0), LV_SYMBOL_LEFT);
    lv_obj_set_style_text_font(lv_obj_get_child(s->previous, 0), &lv_font_montserrat_26, 0);
    style_pager_button(s->previous);
    lv_obj_add_event_cb(s->previous, previous_event, LV_EVENT_CLICKED, s);
    s->page_label = create_label(screen, "1 / 1", COLOR_TEXT);
    lv_obj_set_width(s->page_label, 80);
    lv_obj_set_style_text_align(s->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->page_label, 280, 412);
    s->next = add_button(screen, "", 364, 64);
    lv_label_set_text(lv_obj_get_child(s->next, 0), LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(lv_obj_get_child(s->next, 0), &lv_font_montserrat_26, 0);
    style_pager_button(s->next);
    lv_obj_add_event_cb(s->next, next_event, LV_EVENT_CLICKED, s);

    refresh(s);
    lv_obj_t *warning = start_student_idle_guard(screen, 192, 404, 348, idle_timeout, s);
    if (warning != nullptr) { // covers the pager while the session is closing
        lv_obj_set_style_bg_color(warning, lv_obj_get_style_bg_color(screen, LV_PART_MAIN), 0);
        lv_obj_set_style_bg_opa(warning, LV_OPA_COVER, 0);
    }
    return screen;
}

} // namespace banco_ui
