#include "teacher_edit_data_screen.h"

#include <new>
#include <stdio.h>
#include <string.h>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint8_t ROWS_PER_PAGE = 4;
constexpr uint8_t MAX_GRADES = 6;
constexpr uint16_t MAX_LIST = 64;

const char *const SHORT_MONTHS[12] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};

enum Step : uint8_t { S_STUDENT, S_KIND, S_RECORD, S_DATE, S_EDIT };
enum Code : uint8_t {
    A_BACK, A_STUDENT, A_GRADE, A_PAGE, A_KIND, A_RECORD, A_NEW, A_CANCEL, A_SAVE,
    A_FLU, A_ERR, A_WORDS, A_SCORE, A_SIN, A_NOTDONE, A_PICK_DAY, A_MONTH, A_TERM, A_PICK_READING, A_CONTINUE
};

struct State {
    EditDataSource src{};
    Step step = S_STUDENT;
    uint16_t filtered[MAX_LIST];
    uint16_t filtered_count = 0;
    char grades[MAX_GRADES][12];
    uint8_t grade_count = 0;
    int8_t grade_sel = -1; // -1 = Todos
    uint16_t student = 0;
    EditDataKind kind = EditDataKind::FLUENCY;
    EditDataRecord records[EDIT_MAX_RECORDS];
    uint8_t rec_count = 0;
    uint8_t kind_counts[3] = {0, 0, 0};
    int8_t rec_sel = -1; // -1 = new record
    EditDataRecord draft{};
    uint8_t new_month = 12, new_term = 2;
    uint8_t new_day = 0, new_reading = 0; // chosen but not yet confirmed (0 = none)
    uint8_t page = 0;
    bool toast = false;
    lv_obj_t *content = nullptr;
    lv_obj_t *busy = nullptr;       // "Guardando..."
    lv_timer_t *saving = nullptr;
};

// ---- helpers ----
uint8_t grade_of(const State *s)
{
    const char *g = s->src.students[s->student].grade_group;
    return g != nullptr && g[0] >= '1' && g[0] <= '6' ? static_cast<uint8_t>(g[0] - '0') : 3;
}

uint32_t level_color(int level) // 0 red, 1 amber, 2 green, 3 blue
{
    static const uint32_t COLORS[4] = {0xF2555A, 0xF59E0B, 0x3DBE7A, 0x3B82F6};
    return COLORS[level < 0 ? 0 : level > 3 ? 3 : level];
}

int fluency_level(uint8_t grade, int ppm)
{
    static const uint16_t CUTS[7][3] = {{0, 0, 0}, {15, 35, 60}, {35, 60, 85}, {60, 85, 100},
                                        {85, 100, 115}, {100, 115, 125}, {115, 125, 135}};
    const uint16_t *c = CUTS[grade > 6 ? 0 : grade];
    return ppm >= c[2] ? 3 : ppm >= c[1] ? 2 : ppm >= c[0] ? 1 : 0;
}

const char *fluency_word(int level)
{
    static const char *const W[4] = {"Requiere apoyo", "Se acerca al est\xC3\xA1ndar", "Est\xC3\xA1ndar", "Avanzado"};
    return W[level < 0 ? 0 : level > 3 ? 3 : level];
}

// Dictation: error % = errors / words. Red from RA, green up to CE (per grade, from the school sheet).
int dictation_level(uint8_t grade, int errors, int words, int *percent)
{
    static const uint8_t RA[7] = {0, 60, 45, 30, 20, 10, 5};
    static const uint8_t CE[7] = {0, 40, 30, 20, 10, 5, 0};
    const int pct = words > 0 ? errors * 100 / words : 0;
    if (percent != nullptr) *percent = pct;
    const uint8_t g = grade > 6 ? 0 : grade;
    return pct >= RA[g] ? 0 : pct <= CE[g] ? 2 : 1;
}

int score_level(int x10) { return x10 < 10 ? 0 : x10 < 20 ? 1 : 2; }

void score_text(char *out, size_t size, int x10)
{
    if (x10 % 10 == 0) lv_snprintf(out, static_cast<uint32_t>(size), "%d", x10 / 10);
    else lv_snprintf(out, static_cast<uint32_t>(size), "%d.%d", x10 / 10, x10 % 10);
}

uint32_t data_of(Code code, uint8_t sub = 0, int8_t delta = 0)
{
    return (static_cast<uint32_t>(code) << 16) | (static_cast<uint32_t>(sub) << 8) | static_cast<uint8_t>(delta);
}

lv_obj_t *add_label(lv_obj_t *parent, const char *text, uint32_t color, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                    const lv_font_t *font = nullptr, lv_text_align_t align = LV_TEXT_ALIGN_LEFT)
{
    lv_obj_t *label = create_label(parent, text, color);
    if (font != nullptr) lv_obj_set_style_text_font(label, font, 0);
    set_single_line_label(label, w);
    lv_obj_set_style_text_align(label, align, 0);
    lv_obj_set_pos(label, x, y);
    return label;
}

void on_event(lv_event_t *event);

lv_obj_t *add_button(State *s, lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                     lv_coord_t h, uint32_t color, uint32_t pressed, uint32_t data, const lv_font_t *font = nullptr)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    if (font != nullptr) lv_obj_set_style_text_font(lv_obj_get_child(button, 0), font, 0);
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, on_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<uintptr_t>(data)));
    return button;
}

lv_obj_t *add_soft_button(State *s, lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                          lv_coord_t h, uint32_t data, const lv_font_t *font = nullptr)
{
    return add_button(s, parent, text, x, y, w, h, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE, data, font);
}

// A clickable card (row or big card).
lv_obj_t *add_card(State *s, lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                   uint32_t border, uint32_t data, bool clickable = true)
{
    lv_obj_t *card = create_panel(parent, w, h);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(border), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    if (clickable) {
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_BLUE_PALE), LV_STATE_PRESSED);
        lv_obj_set_user_data(card, s);
        lv_obj_add_event_cb(card, on_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<uintptr_t>(data)));
    }
    return card;
}

// (cx, cy) is the visual center of the avatar inside `parent`; the zoom pivots on the center of the 128 px image.
lv_obj_t *add_avatar(lv_obj_t *parent, lv_coord_t cx, lv_coord_t cy, int zoom_percent)
{
    lv_obj_t *image = lv_img_create(parent);
    lv_img_set_src(image, &art::avatar_alumno_128);
    lv_img_set_zoom(image, static_cast<uint16_t>(256 * zoom_percent / 100));
    lv_obj_set_pos(image, static_cast<lv_coord_t>(cx - 64), static_cast<lv_coord_t>(cy - 64));
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    return image;
}

const char *kind_name(EditDataKind kind)
{
    return kind == EditDataKind::FLUENCY ? "Fluidez lectora"
         : kind == EditDataKind::DICTATION ? "Dictado de oraciones" : "Comprensi\xC3\xB3n lectora";
}

uint32_t kind_color(EditDataKind kind)
{
    return kind == EditDataKind::FLUENCY ? 0x3B82F6 : kind == EditDataKind::DICTATION ? 0xF97316 : 0x3DBE7A;
}

void format_record(const State *s, EditDataKind kind, const EditDataRecord &r, char *out, size_t size, uint32_t *color)
{
    const uint8_t grade = grade_of(s);
    *color = COLOR_TEXT;
    if (kind == EditDataKind::FLUENCY) {
        if (r.a < 0) { lv_snprintf(out, size, "Sin dato"); *color = COLOR_MUTED; return; }
        const int level = fluency_level(grade, r.a);
        lv_snprintf(out, size, "%d PPM  %s", r.a, fluency_word(level));
        *color = level_color(level);
    } else if (kind == EditDataKind::DICTATION) {
        if (r.a < 0) { lv_snprintf(out, size, "Sin dato"); *color = COLOR_MUTED; return; }
        int pct = 0;
        const int level = dictation_level(grade, r.a, r.b, &pct);
        lv_snprintf(out, size, "%d errores  %d %%", r.a, pct);
        *color = level_color(level);
    } else {
        if (r.not_done) { lv_snprintf(out, size, "No realizada"); *color = COLOR_MUTED; return; }
        char a[8], b[8], c[8];
        score_text(a, sizeof(a), r.a < 0 ? 0 : r.a);
        score_text(b, sizeof(b), r.b < 0 ? 0 : r.b);
        score_text(c, sizeof(c), r.c < 0 ? 0 : r.c);
        lv_snprintf(out, size, "L %s   I %s   C %s", r.a < 0 ? "-" : a, r.b < 0 ? "-" : b, r.c < 0 ? "-" : c);
    }
}

void render(State *s);
void render_async(void *context) { render(static_cast<State *>(context)); }
void request_render(State *s) { lv_async_call(render_async, s); }

void rebuild_filter(State *s)
{
    s->filtered_count = 0;
    for (uint16_t i = 0; i < s->src.student_count && s->filtered_count < MAX_LIST; ++i) {
        if (s->grade_sel >= 0 && strcmp(s->src.students[i].grade_group, s->grades[s->grade_sel]) != 0) continue;
        s->filtered[s->filtered_count++] = i;
    }
}

void load_kind(State *s)
{
    s->rec_count = s->src.load != nullptr
        ? s->src.load(s->src.context, s->student, s->kind, s->records, EDIT_MAX_RECORDS) : 0;
    if (s->rec_count > EDIT_MAX_RECORDS) s->rec_count = EDIT_MAX_RECORDS;
}

void load_counts(State *s)
{
    for (uint8_t k = 0; k < 3; ++k) {
        s->kind = static_cast<EditDataKind>(k);
        load_kind(s);
        s->kind_counts[k] = s->rec_count;
    }
}

// ---- footer shared by list steps ----
void add_pager(State *s, lv_obj_t *parent, uint16_t total)
{
    const uint8_t pages = total == 0 ? 1 : static_cast<uint8_t>((total + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
    lv_obj_t *prev = create_button(parent, LV_SYMBOL_LEFT);
    lv_obj_set_size(prev, 64, 44);
    lv_obj_set_pos(prev, 536, 400);
    lv_obj_set_style_text_font(lv_obj_get_child(prev, 0), &lv_font_montserrat_16, 0);
    lv_obj_t *next = create_button(parent, LV_SYMBOL_RIGHT);
    lv_obj_set_size(next, 64, 44);
    lv_obj_set_pos(next, 712, 400);
    lv_obj_set_style_text_font(lv_obj_get_child(next, 0), &lv_font_montserrat_16, 0);
    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->page + 1), static_cast<unsigned>(pages));
    add_label(parent, text, COLOR_TEXT, 600, 412, 112, nullptr, LV_TEXT_ALIGN_CENTER);
    lv_obj_t *buttons[2] = {prev, next};
    for (int i = 0; i < 2; ++i) {
        lv_obj_set_user_data(buttons[i], s);
        lv_obj_add_event_cb(buttons[i], on_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<uintptr_t>(data_of(A_PAGE, 0, i == 0 ? -1 : 1))));
        style_pager_button(buttons[i]);
    }
    if (s->page == 0) lv_obj_add_state(prev, LV_STATE_DISABLED);
    if (s->page + 1 >= pages) lv_obj_add_state(next, LV_STATE_DISABLED);
}

void add_steps(State *s, lv_obj_t *parent) // numbered circles, like the new-activity wizard
{
    static const char *const TITLES[4] = {"Alumno", "Dato", "Fecha o lectura", "Valor"};
    const uint8_t current_step = s->step == S_STUDENT ? 1 : s->step == S_KIND ? 2 : s->step == S_EDIT ? 4 : 3;
    for (uint8_t i = 0; i < 4; ++i) {
        const uint8_t number = static_cast<uint8_t>(i + 1);
        const bool current = number == current_step;
        const bool done = number < current_step;
        const lv_coord_t x = static_cast<lv_coord_t>(24 + i * 196);
        lv_obj_t *circle = lv_obj_create(parent);
        lv_obj_remove_style_all(circle);
        lv_obj_set_size(circle, 36, 36);
        lv_obj_set_pos(circle, x, 50);
        lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(circle, lv_color_hex(current ? BLUE_SOLID : done ? static_cast<uint32_t>(COLOR_GREEN_PALE)
                                                                                  : static_cast<uint32_t>(COLOR_SURFACE)), 0);
        lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(circle, 2, 0);
        lv_obj_set_style_border_color(circle, lv_color_hex(current ? COLOR_BLUE : done ? COLOR_GREEN : COLOR_BORDER), 0);
        lv_obj_clear_flag(circle, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        if (done) {
            lv_obj_t *check = create_label(circle, LV_SYMBOL_OK, COLOR_GREEN);
            lv_obj_set_style_text_font(check, &lv_font_montserrat_16, 0);
            lv_obj_center(check);
        } else {
            char text[4];
            lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(number));
            lv_obj_t *num = create_label(circle, text, current ? static_cast<uint32_t>(0xFFFFFF) : static_cast<uint32_t>(COLOR_MUTED));
            lv_obj_set_style_text_font(num, ui_title_font(), 0);
            lv_obj_center(num);
        }
        add_label(parent, TITLES[i], current ? COLOR_TEXT : COLOR_MUTED, static_cast<lv_coord_t>(x + 46), 59, 146);
    }
    if (s->toast) {
        lv_obj_t *chip = lv_obj_create(parent);
        lv_obj_remove_style_all(chip);
        lv_obj_set_size(chip, 176, 30);
        lv_obj_set_pos(chip, 366, 156);
        lv_obj_set_style_radius(chip, 15, 0);
        lv_obj_set_style_bg_color(chip, lv_color_hex(GREEN_SOLID), 0);
        lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
        lv_obj_clear_flag(chip, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_t *label = create_label(chip, "Cambio guardado", 0xFFFFFF);
        lv_obj_center(label);
    }
}

void add_student_strip(State *s, lv_obj_t *parent, lv_coord_t y)
{
    const TeacherStudentRow &row = s->src.students[s->student];
    lv_obj_t *strip = create_panel(parent, 752, 56);
    lv_obj_set_pos(strip, 24, y);
    lv_obj_set_style_pad_all(strip, 0, 0);
    lv_obj_clear_flag(strip, LV_OBJ_FLAG_SCROLLABLE);
    add_avatar(strip, 32, 28, 36);
    lv_obj_t *name = create_label(strip, row.display_name, COLOR_TEXT);
    set_name_label(name, row.display_name, 560, 44);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 68, 0);
    add_label(strip, row.grade_group, COLOR_MUTED, 640, 17, 96, nullptr, LV_TEXT_ALIGN_RIGHT);
}

lv_obj_t *add_pill(lv_obj_t *parent, const char *text, uint32_t color, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *pill = lv_obj_create(parent);
    lv_obj_remove_style_all(pill);
    lv_obj_set_size(pill, w, h);
    lv_obj_set_pos(pill, x, y);
    lv_obj_set_style_radius(pill, h / 2, 0);
    lv_obj_set_style_bg_color(pill, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_clear_flag(pill, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_t *label = create_label(pill, text, 0xFFFFFF);
    lv_obj_center(label);
    return pill;
}

// ---- Step 1: choose the student ----
void render_students(State *s)
{
    lv_obj_t *c = s->content;
    add_steps(s, c);
    add_label(c, "Grado", COLOR_MUTED, 24, 100, 60);
    lv_coord_t x = 86;
    for (int i = -1; i < s->grade_count; ++i) {
        const char *text = i < 0 ? "Todos" : s->grades[i];
        const bool on = s->grade_sel == i;
        add_button(s, c, text, x, 92, i < 0 ? 84 : 76, 36, on ? BLUE_SOLID : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY),
                   on ? BLUE_PRESSED : static_cast<uint32_t>(COLOR_BLUE_PALE), data_of(A_GRADE, static_cast<uint8_t>(i + 1)));
        x = static_cast<lv_coord_t>(x + (i < 0 ? 92 : 84));
    }
    const uint16_t first = static_cast<uint16_t>(s->page * ROWS_PER_PAGE);
    for (uint8_t slot = 0; slot < ROWS_PER_PAGE; ++slot) {
        const uint16_t pos = static_cast<uint16_t>(first + slot);
        if (pos >= s->filtered_count) break;
        const TeacherStudentRow &row = s->src.students[s->filtered[pos]];
        lv_obj_t *card = add_card(s, c, 24, static_cast<lv_coord_t>(140 + slot * 62), 752, 56, COLOR_BORDER,
                                  data_of(A_STUDENT, static_cast<uint8_t>(pos)));
        add_avatar(card, 32, 28, 36);
        lv_obj_t *name = create_label(card, row.display_name, COLOR_TEXT);
        set_name_label(name, row.display_name, 520, 44);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 68, 0);
        add_label(card, row.grade_group, COLOR_MUTED, 600, 17, 80, nullptr, LV_TEXT_ALIGN_RIGHT);
        lv_obj_t *arrow = create_label(card, LV_SYMBOL_RIGHT, COLOR_BLUE);
        lv_obj_set_style_text_font(arrow, &lv_font_montserrat_16, 0);
        lv_obj_set_pos(arrow, 706, 18);
    }
    add_button(s, c, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED, data_of(A_BACK));
    add_pager(s, c, s->filtered_count);
}

// ---- Step 2: choose what to correct ----
void render_kinds(State *s)
{
    lv_obj_t *c = s->content;
    add_steps(s, c);
    add_student_strip(s, c, 96);
    static const char *const TITLE[3] = {"Fluidez", "Dictado", "Comprensi\xC3\xB3n"};
    static const char *const SUB[3] = {"Palabras por minuto", "Errores por dictado", "Literal, inferencial y cr\xC3\xADtica"};
    static const lv_img_dsc_t *const ICON[3] = {&art::icono_fluidez, &art::icono_dictado, &art::icono_comprension};
    static const EditDataKind ORDER[3] = {EditDataKind::FLUENCY, EditDataKind::DICTATION, EditDataKind::COMPREHENSION};
    for (int i = 0; i < 3; ++i) {
        const uint32_t color = kind_color(ORDER[i]);
        lv_obj_t *card = add_card(s, c, static_cast<lv_coord_t>(24 + i * 256), 170, 240, 210, color,
                                  data_of(A_KIND, static_cast<uint8_t>(ORDER[i])));
        lv_obj_t *icon = lv_img_create(card);
        lv_img_set_src(icon, ICON[i]);
        lv_obj_clear_flag(icon, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_set_pos(icon, 84, 18);
        add_label(card, TITLE[i], COLOR_TEXT, 8, 102, 224, ui_title_font(), LV_TEXT_ALIGN_CENTER);
        add_label(card, SUB[i], COLOR_MUTED, 8, 138, 224, nullptr, LV_TEXT_ALIGN_CENTER);
        char count[24];
        lv_snprintf(count, sizeof(count), "%u registros", static_cast<unsigned>(s->kind_counts[static_cast<uint8_t>(ORDER[i])]));
        add_label(card, count, color, 8, 168, 224, nullptr, LV_TEXT_ALIGN_CENTER);
    }
    add_button(s, c, "Atr\xC3\xA1s", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED, data_of(A_BACK));
}

// ---- Step 3: choose the record ----
void render_records(State *s)
{
    lv_obj_t *c = s->content;
    add_steps(s, c);
    add_student_strip(s, c, 90);
    add_pill(c, kind_name(s->kind), kind_color(s->kind), 24, 154, 330, 34);
    add_button(s, c, "+ Agregar nuevo", 556, 150, 220, 40, GREEN_SOLID, GREEN_PRESSED, data_of(A_NEW));
    const uint16_t first = static_cast<uint16_t>(s->page * ROWS_PER_PAGE);
    for (uint8_t slot = 0; slot < ROWS_PER_PAGE; ++slot) {
        const uint16_t pos = static_cast<uint16_t>(first + slot);
        if (pos >= s->rec_count) break;
        const uint8_t index = static_cast<uint8_t>(s->rec_count - 1 - pos); // newest first
        const EditDataRecord &r = s->records[index];
        char text[48];
        uint32_t color;
        format_record(s, s->kind, r, text, sizeof(text), &color);
        lv_obj_t *card = add_card(s, c, 24, static_cast<lv_coord_t>(196 + slot * 50), 752, 44, COLOR_BORDER,
                                  data_of(A_RECORD, index));
        add_label(card, r.label, COLOR_TEXT, 16, 6, 220, ui_title_font());
        add_label(card, text, color, 250, 12, 440, nullptr, LV_TEXT_ALIGN_RIGHT);
        lv_obj_t *pencil = create_label(card, LV_SYMBOL_EDIT, COLOR_BLUE);
        lv_obj_set_style_text_font(pencil, &lv_font_montserrat_16, 0);
        lv_obj_set_pos(pencil, 710, 12);
    }
    if (s->rec_count == 0) add_label(c, "Todav\xC3\xAD" "a no hay registros. Usa \"Agregar nuevo\".", COLOR_MUTED, 24, 220, 752);
    add_button(s, c, "Atr\xC3\xA1s", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED, data_of(A_BACK));
    add_pager(s, c, s->rec_count);
}

// ---- New record, first pick: the date (calendar) or the reading ----
int find_record(const State *s, const char *label)
{
    for (uint8_t i = 0; i < s->rec_count; ++i)
        if (strcmp(s->records[i].label, label) == 0) return i;
    return -1;
}

// School cycle: August to December fall in 2026, January to July in 2027.
int cycle_year(uint8_t month) { return month >= 8 ? 2026 : 2027; }

uint8_t days_in(int year, uint8_t month)
{
    static const uint8_t DAYS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return month == 2 && leap ? 29 : DAYS[(month - 1) % 12];
}

uint8_t monday_column(int year, uint8_t month) // column (0 = Monday) of day 1
{
    static const uint8_t T[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    const int y = month < 3 ? year - 1 : year;
    const int sunday_based = (y + y / 4 - y / 100 + y / 400 + T[(month - 1) % 12] + 1) % 7;
    return static_cast<uint8_t>((sunday_based + 6) % 7);
}

void date_label(char *out, size_t size, uint8_t day, uint8_t month)
{
    lv_snprintf(out, static_cast<uint32_t>(size), "%02u %s", static_cast<unsigned>(day), SHORT_MONTHS[(month - 1) % 12]);
}

void mark_selected(lv_obj_t *button)
{
    lv_obj_set_style_border_width(button, 3, LV_PART_MAIN);
    lv_obj_set_style_border_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(button, lv_color_hex(COLOR_TEXT), LV_PART_MAIN);
}

void add_continue(State *s, bool enabled)
{
    lv_obj_t *button = add_button(s, s->content, "Continuar", 556, 396, 220, 52, GREEN_SOLID, GREEN_PRESSED,
                                  data_of(A_CONTINUE), ui_title_font());
    if (!enabled) lv_obj_add_state(button, LV_STATE_DISABLED);
}

void render_calendar(State *s)
{
    lv_obj_t *c = s->content;
    static const char *const LONG[12] = {"Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio",
                                         "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"};
    add_soft_button(s, c, LV_SYMBOL_LEFT, 160, 128, 64, 40, data_of(A_MONTH, 0, -1), &lv_font_montserrat_16);
    char head[24];
    lv_snprintf(head, sizeof(head), "%s %d", LONG[(s->new_month - 1) % 12], cycle_year(s->new_month));
    add_label(c, head, COLOR_TEXT, 232, 134, 336, ui_title_font(), LV_TEXT_ALIGN_CENTER);
    add_soft_button(s, c, LV_SYMBOL_RIGHT, 576, 128, 64, 40, data_of(A_MONTH, 0, 1), &lv_font_montserrat_16);
    static const char *const WEEK[7] = {"Lun", "Mar", "Mi\xC3\xA9", "Jue", "Vie", "S\xC3\xA1" "b", "Dom"};
    for (int i = 0; i < 7; ++i)
        add_label(c, WEEK[i], COLOR_MUTED, static_cast<lv_coord_t>(50 + i * 100), 174, 96, nullptr, LV_TEXT_ALIGN_CENTER);
    const int year = cycle_year(s->new_month);
    const uint8_t first = monday_column(year, s->new_month);
    const uint8_t total = days_in(year, s->new_month);
    for (uint8_t day = 1; day <= total; ++day) {
        const int cell = first + day - 1;
        char label[16], number[4];
        date_label(label, sizeof(label), day, s->new_month);
        lv_snprintf(number, sizeof(number), "%u", static_cast<unsigned>(day));
        const bool used = find_record(s, label) >= 0;
        const bool on = s->new_day == day;
        lv_obj_t *button = add_button(s, c, number, static_cast<lv_coord_t>(50 + (cell % 7) * 100), static_cast<lv_coord_t>(194 + (cell / 7) * 33), 96, 31,
                   on ? GREEN_SOLID : used ? kind_color(s->kind) : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY),
                   on ? GREEN_PRESSED : used ? BLUE_PRESSED : static_cast<uint32_t>(COLOR_BLUE_PALE), data_of(A_PICK_DAY, day));
        if (on) mark_selected(button);
    }
    char chosen[64] = "En color: ya tiene registro";
    if (s->new_day > 0) {
        char label[16];
        date_label(label, sizeof(label), s->new_day, s->new_month);
        lv_snprintf(chosen, sizeof(chosen), "Elegido: %s%s", label, find_record(s, label) >= 0 ? " (ya tiene registro)" : "");
    }
    add_label(c, chosen, s->new_day > 0 ? COLOR_TEXT : COLOR_MUTED, 192, 412, 356, nullptr, LV_TEXT_ALIGN_CENTER);
    add_continue(s, s->new_day > 0);
}

void render_reading_picker(State *s)
{
    lv_obj_t *c = s->content;
    add_label(c, "Trimestre", COLOR_MUTED, 24, 140, 120);
    for (uint8_t t = 1; t <= 3; ++t) {
        char text[20];
        lv_snprintf(text, sizeof(text), "Trimestre %u", static_cast<unsigned>(t));
        const bool on = s->new_term == t;
        add_button(s, c, text, static_cast<lv_coord_t>(160 + (t - 1) * 168), 130, 160, 40,
                   on ? BLUE_SOLID : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY),
                   on ? BLUE_PRESSED : static_cast<uint32_t>(COLOR_BLUE_PALE), data_of(A_TERM, t));
    }
    add_label(c, "Lectura", COLOR_MUTED, 24, 186, 120);
    for (uint8_t n = 1; n <= 9; ++n) {
        char label[16], number[16];
        lv_snprintf(label, sizeof(label), "Lectura %u (T%u)", static_cast<unsigned>(n), static_cast<unsigned>(s->new_term));
        lv_snprintf(number, sizeof(number), "Lectura %u", static_cast<unsigned>(n));
        const bool used = find_record(s, label) >= 0;
        const int cell = n - 1;
        const bool on = s->new_reading == n;
        lv_obj_t *button = add_button(s, c, number, static_cast<lv_coord_t>(160 + (cell % 3) * 168), static_cast<lv_coord_t>(186 + (cell / 3) * 66), 160, 58,
                   on ? GREEN_SOLID : used ? kind_color(s->kind) : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY),
                   on ? GREEN_PRESSED : used ? BLUE_PRESSED : static_cast<uint32_t>(COLOR_BLUE_PALE), data_of(A_PICK_READING, n));
        if (on) mark_selected(button);
    }
    char chosen[64] = "En color: ya tiene registro";
    if (s->new_reading > 0) {
        char label[16];
        lv_snprintf(label, sizeof(label), "Lectura %u (T%u)", static_cast<unsigned>(s->new_reading), static_cast<unsigned>(s->new_term));
        lv_snprintf(chosen, sizeof(chosen), "Elegido: %s%s", label, find_record(s, label) >= 0 ? " - ya existe" : "");
    }
    add_label(c, chosen, s->new_reading > 0 ? COLOR_TEXT : COLOR_MUTED, 192, 412, 356, nullptr, LV_TEXT_ALIGN_CENTER);
    add_continue(s, s->new_reading > 0);
}

void render_date(State *s)
{
    lv_obj_t *c = s->content;
    const bool reading = s->kind == EditDataKind::COMPREHENSION;
    add_steps(s, c);
    char head[96];
    lv_snprintf(head, sizeof(head), "%s \xC2\xB7 %s", kind_name(s->kind), s->src.students[s->student].display_name);
    add_pill(c, head, kind_color(s->kind), 24, 90, 752, 32);
    if (reading) render_reading_picker(s);
    else render_calendar(s);
    add_button(s, c, "Atr\xC3\xA1s", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED, data_of(A_BACK));
}

// ---- Step 4 (5 for a new record): edit ----
void add_stepper_row(State *s, lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, const char *caption,
                     const char *value, uint32_t color, Code code, const int8_t *deltas)
{
    // value == nullptr: caption and buttons only (the value is shown elsewhere).
    add_label(parent, caption, COLOR_MUTED, x, y, w, nullptr, LV_TEXT_ALIGN_CENTER);
    if (value != nullptr)
        add_label(parent, value, color, x, static_cast<lv_coord_t>(y + 22), w, &lv_font_montserrat_30, LV_TEXT_ALIGN_CENTER);
    const lv_coord_t gap = 5;
    const lv_coord_t bw = static_cast<lv_coord_t>(LV_MIN(56, (w - 3 * gap - 8) / 4));
    const lv_coord_t total = static_cast<lv_coord_t>(4 * bw + 3 * gap);
    lv_coord_t bx = static_cast<lv_coord_t>(x + (w - total) / 2);
    for (int i = 0; i < 4; ++i) {
        char text[8];
        lv_snprintf(text, sizeof(text), deltas[i] > 0 ? "+%d" : "%d", deltas[i]);
        add_soft_button(s, parent, text, bx, static_cast<lv_coord_t>(y + (value != nullptr ? 66 : 26)), bw, 44, data_of(code, 0, deltas[i]));
        bx = static_cast<lv_coord_t>(bx + bw + gap);
    }
}

void add_sin_chip(State *s, lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, bool on, uint8_t sub, lv_coord_t h = 40)
{
    add_button(s, parent, on ? "[x]  Sin dato" : "[  ]  Sin dato", x, y, w, h,
               on ? 0x475569 : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY),
               on ? 0x334155 : static_cast<uint32_t>(COLOR_BLUE_PALE), data_of(A_SIN, sub));
}

lv_obj_t *add_plain_panel(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, uint32_t border)
{
    lv_obj_t *panel = create_panel(parent, w, h);
    lv_obj_set_pos(panel, x, y);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_set_style_border_width(panel, 2, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(border), 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    return panel;
}

void render_edit(State *s)
{
    lv_obj_t *c = s->content;
    const bool is_new = s->rec_sel < 0;
    add_steps(s, c);
    char head[64];
    lv_snprintf(head, sizeof(head), "%s \xC2\xB7 %s%s", kind_name(s->kind), is_new ? "nuevo \xC2\xB7 " : "", s->draft.label);
    lv_obj_t *name = add_label(c, "", COLOR_TEXT, 24, 104, 360, ui_title_font());
    set_name_label(name, s->src.students[s->student].display_name, 360, 28);
    add_pill(c, head, kind_color(s->kind), 396, 98, 380, 36);

    const uint8_t grade = grade_of(s);
    const lv_coord_t top = 144;
    const lv_coord_t height = static_cast<lv_coord_t>(392 - top);

    if (s->kind == EditDataKind::FLUENCY) {
        const bool sin = s->draft.a < 0;
        const int level = sin ? 0 : fluency_level(grade, s->draft.a);
        const uint32_t color = sin ? static_cast<uint32_t>(COLOR_MUTED) : level_color(level);
        lv_obj_t *left = add_plain_panel(c, 24, top, 368, height, color);
        char value[12];
        if (sin) lv_snprintf(value, sizeof(value), "-");
        else lv_snprintf(value, sizeof(value), "%d", s->draft.a);
        const lv_coord_t mid = static_cast<lv_coord_t>(height / 2);
        add_label(left, value, color, 0, static_cast<lv_coord_t>(mid - 62), 364, &lv_font_montserrat_48, LV_TEXT_ALIGN_CENTER);
        add_label(left, "PPM", COLOR_MUTED, 0, static_cast<lv_coord_t>(mid - 6), 364, nullptr, LV_TEXT_ALIGN_CENTER);
        add_label(left, sin ? "Sin dato" : fluency_word(level), color, 0, static_cast<lv_coord_t>(mid + 22), 364, ui_title_font(), LV_TEXT_ALIGN_CENTER);
        lv_obj_t *right = add_plain_panel(c, 408, top, 368, height, COLOR_BORDER);
        static const int8_t D[4] = {-10, -1, 1, 10};
        const lv_coord_t y0 = static_cast<lv_coord_t>((height - 122) / 2);
        add_stepper_row(s, right, 0, y0, 368, "Palabras por minuto", nullptr, color, A_FLU, D);
        add_sin_chip(s, right, 84, static_cast<lv_coord_t>(y0 + 82), 200, sin, 0);
    } else if (s->kind == EditDataKind::DICTATION) {
        const bool sin = s->draft.a < 0;
        const int errors = sin ? 0 : s->draft.a;
        int pct = 0;
        const int level = dictation_level(grade, errors, s->draft.b, &pct);
        const uint32_t color = sin ? static_cast<uint32_t>(COLOR_MUTED) : level_color(level);
        // Two separate boxes (errors / words) with big buttons, and the result on the side.
        char v1[8], v2[8];
        if (sin) lv_snprintf(v1, sizeof(v1), "-");
        else lv_snprintf(v1, sizeof(v1), "%d", errors);
        lv_snprintf(v2, sizeof(v2), "%d", s->draft.b);
        static const int8_t DELTAS[2][4] = {{-5, -1, 1, 5}, {-10, -1, 1, 10}};
        static const char *const CAPTIONS[2] = {"Errores", "Palabras"};
        const lv_coord_t box = static_cast<lv_coord_t>((height - 10) / 2);
        for (int row = 0; row < 2; ++row) {
            lv_obj_t *panel = add_plain_panel(c, 24, static_cast<lv_coord_t>(top + row * (box + 10)), 560, box, COLOR_BORDER);
            add_label(panel, CAPTIONS[row], COLOR_MUTED, 0, 10, 156, nullptr, LV_TEXT_ALIGN_CENTER);
            add_label(panel, row == 0 ? v1 : v2, COLOR_TEXT, 0, 38, 156, &lv_font_montserrat_48, LV_TEXT_ALIGN_CENTER);
            for (int i = 0; i < 4; ++i) {
                char text[8];
                lv_snprintf(text, sizeof(text), DELTAS[row][i] > 0 ? "+%d" : "%d", DELTAS[row][i]);
                add_soft_button(s, panel, text, static_cast<lv_coord_t>(160 + i * 98),
                                static_cast<lv_coord_t>((box - 4 - 68) / 2), 86, 68,
                                data_of(row == 0 ? A_ERR : A_WORDS, 0, DELTAS[row][i]), ui_title_font());
            }
        }
        lv_obj_t *right = add_plain_panel(c, 596, top, 180, height, color);
        char pct_text[12];
        if (sin) lv_snprintf(pct_text, sizeof(pct_text), "-");
        else lv_snprintf(pct_text, sizeof(pct_text), "%d %%", pct);
        static const char *const WORDS[3] = {"Requiere apoyo", "Cerca del est\xC3\xA1ndar", "Est\xC3\xA1ndar"};
        add_label(right, "Error del dictado", COLOR_MUTED, 0, 20, 176, nullptr, LV_TEXT_ALIGN_CENTER);
        add_label(right, pct_text, color, 0, 58, 176, &lv_font_montserrat_48, LV_TEXT_ALIGN_CENTER);
        add_label(right, sin ? "Sin dato" : WORDS[level], color, 0, 126, 176, nullptr, LV_TEXT_ALIGN_CENTER);
        add_sin_chip(s, right, 12, static_cast<lv_coord_t>(height - 64), 152, sin, 0, 50);
        add_label(c, "Las palabras valen para todo el grupo", COLOR_MUTED, 192, 412, 356, nullptr, LV_TEXT_ALIGN_CENTER);
    } else {
        static const char *const NAMES[3] = {"Literal", "Inferencial", "Cr\xC3\xADtica"};
        static const char *const LEVEL[3] = {"Bajo", "Medio", "Logrado"};
        for (int i = 0; i < 3; ++i) {
            const int16_t v = i == 0 ? s->draft.a : i == 1 ? s->draft.b : s->draft.c;
            const bool sin = s->draft.not_done || v < 0;
            const uint32_t color = sin ? static_cast<uint32_t>(COLOR_MUTED) : level_color(score_level(v));
            lv_obj_t *card = add_plain_panel(c, static_cast<lv_coord_t>(24 + i * 256), top, 240, height, color);
            add_label(card, NAMES[i], COLOR_TEXT, 0, 6, 236, ui_title_font(), LV_TEXT_ALIGN_CENTER);
            char value[8];
            if (sin) lv_snprintf(value, sizeof(value), "-");
            else score_text(value, sizeof(value), v);
            add_label(card, value, color, 0, 30, 236, &lv_font_montserrat_48, LV_TEXT_ALIGN_CENTER);
            add_label(card, sin ? (s->draft.not_done ? "No realizada" : "Sin dato") : LEVEL[score_level(v)], color, 0, 86, 236,
                      nullptr, LV_TEXT_ALIGN_CENTER);
            add_soft_button(s, card, "-0.5", 12, static_cast<lv_coord_t>(height - 88), 102, 40, data_of(A_SCORE, static_cast<uint8_t>(i), -5));
            add_soft_button(s, card, "+0.5", 122, static_cast<lv_coord_t>(height - 88), 102, 40, data_of(A_SCORE, static_cast<uint8_t>(i), 5));
            add_sin_chip(s, card, 12, static_cast<lv_coord_t>(height - 44), 212, v < 0 && !s->draft.not_done, static_cast<uint8_t>(i), 36);
        }
        add_button(s, c, s->draft.not_done ? "[x]  No realizada" : "[  ]  No realizada", 304, 400, 192, 44,
                   s->draft.not_done ? 0x475569 : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY),
                   s->draft.not_done ? 0x334155 : static_cast<uint32_t>(COLOR_BLUE_PALE), data_of(A_NOTDONE));
    }
    add_soft_button(s, c, "Cancelar", 24, 400, 160, 44, data_of(A_CANCEL));
    lv_obj_t *save = add_button(s, c, "Guardar", 556, 396, 220, 52, GREEN_SOLID, GREEN_PRESSED, data_of(A_SAVE), ui_title_font());
    const bool captured = s->kind == EditDataKind::COMPREHENSION
        ? s->draft.not_done || s->draft.a >= 0 || s->draft.b >= 0 || s->draft.c >= 0
        : s->draft.a >= 0;
    if (is_new && !captured) lv_obj_add_state(save, LV_STATE_DISABLED); // a correction may still set "Sin dato"
}

void render(State *s)
{
    if (s == nullptr || s->content == nullptr) return;
    lv_obj_clean(s->content);
    switch (s->step) {
    case S_STUDENT: render_students(s); break;
    case S_KIND: render_kinds(s); break;
    case S_RECORD: render_records(s); break;
    case S_DATE: render_date(s); break;
    case S_EDIT: render_edit(s); break;
    }
    s->toast = false;
    refresh_button_contrast(s->content);
}

// ---- state changes ----
void start_edit(State *s, int8_t index)
{
    s->rec_sel = index;
    s->draft = s->records[index];
    s->step = S_EDIT;
}

// Opens the record with that label, or a new one with default values.
void open_label(State *s, const char *label)
{
    const int found = find_record(s, label);
    if (found >= 0) { start_edit(s, static_cast<int8_t>(found)); return; }
    if (s->rec_count >= EDIT_MAX_RECORDS) return;
    s->rec_sel = -1;
    memset(&s->draft, 0, sizeof(s->draft));
    lv_snprintf(s->draft.label, sizeof(s->draft.label), "%s", label);
    // Nothing is filled in by itself: "Guardar" stays off until a value is captured.
    if (s->kind == EditDataKind::FLUENCY) s->draft.a = EDIT_NO_DATA;
    else if (s->kind == EditDataKind::DICTATION) { s->draft.a = EDIT_NO_DATA; s->draft.b = 50; }
    else s->draft.a = s->draft.b = s->draft.c = EDIT_NO_DATA;
    s->step = S_EDIT;
}

int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// Runs once "Guardando..." is on screen: writing the card takes a few seconds.
void save_now(lv_timer_t *timer)
{
    auto *s = static_cast<State *>(timer->user_data);
    lv_timer_del(timer);
    s->saving = nullptr;
    const bool saved = s->src.save == nullptr ||
        s->src.save(s->src.context, s->student, s->kind, &s->draft, s->rec_sel < 0);
    if (s->busy != nullptr) lv_obj_del(s->busy);
    s->busy = nullptr;
    lv_disp_trig_activity(nullptr); // the wait does not count as inactivity
    if (!saved) return;             // the captured values stay on screen
    load_kind(s);
    s->kind_counts[static_cast<uint8_t>(s->kind)] = s->rec_count;
    s->step = S_RECORD;
    s->page = 0;
    s->toast = true;
    render(s);
}

void start_saving(State *s)
{
    if (s->saving != nullptr) return;
    s->busy = lv_obj_create(lv_obj_get_parent(s->content));
    lv_obj_remove_style_all(s->busy);
    lv_obj_set_size(s->busy, 800, 480);
    lv_obj_set_pos(s->busy, 0, 0);
    lv_obj_set_style_bg_color(s->busy, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s->busy, LV_OPA_60, 0);
    lv_obj_add_flag(s->busy, LV_OBJ_FLAG_CLICKABLE); // swallows taps
    lv_obj_t *label = create_label(s->busy, "Guardando...", 0xFFFFFF);
    lv_obj_set_style_text_font(label, ui_title_font(), 0);
    lv_obj_center(label);
    s->saving = lv_timer_create(save_now, 80, s);
}

void on_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<State *>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const uint32_t data = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    const Code code = static_cast<Code>((data >> 16) & 0xFF);
    const uint8_t sub = static_cast<uint8_t>((data >> 8) & 0xFF);
    const int8_t delta = static_cast<int8_t>(data & 0xFF);
    switch (code) {
    case A_BACK:
        if (s->step == S_STUDENT) {
            if (s->src.action != nullptr) s->src.action(EditDataAction::BACK, s->src.context);
            return;
        }
        s->step = static_cast<Step>(s->step - 1);
        s->page = 0;
        break;
    case A_GRADE: s->grade_sel = static_cast<int8_t>(sub) - 1; s->page = 0; rebuild_filter(s); break;
    case A_PAGE: {
        const int next = static_cast<int>(s->page) + delta;
        const uint16_t total = s->step == S_STUDENT ? s->filtered_count : s->rec_count;
        const int pages = total == 0 ? 1 : (total + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
        if (next >= 0 && next < pages) s->page = static_cast<uint8_t>(next);
        break;
    }
    case A_STUDENT:
        if (sub < s->filtered_count) { s->student = s->filtered[sub]; load_counts(s); s->step = S_KIND; s->page = 0; }
        break;
    case A_KIND: s->kind = static_cast<EditDataKind>(sub); load_kind(s); s->step = S_RECORD; s->page = 0; break;
    case A_RECORD: start_edit(s, static_cast<int8_t>(sub)); break;
    case A_NEW:
        if (s->rec_count >= EDIT_MAX_RECORDS) return;
        s->new_day = s->new_reading = 0;
        s->step = S_DATE;
        break;
    case A_CANCEL: s->step = s->rec_sel < 0 ? S_DATE : S_RECORD; break;
    case A_TERM: s->new_term = sub; s->new_reading = 0; break;
    case A_PICK_DAY: s->new_day = sub; break;
    case A_PICK_READING: s->new_reading = sub; break;
    case A_CONTINUE: {
        char label[16];
        if (s->kind == EditDataKind::COMPREHENSION) {
            if (s->new_reading == 0) return;
            lv_snprintf(label, sizeof(label), "Lectura %u (T%u)", static_cast<unsigned>(s->new_reading), static_cast<unsigned>(s->new_term));
        } else {
            if (s->new_day == 0) return;
            date_label(label, sizeof(label), s->new_day, s->new_month);
        }
        open_label(s, label);
        break;
    }
    case A_SAVE: start_saving(s); return;
    case A_FLU: s->draft.a = static_cast<int16_t>(clampi((s->draft.a < 0 ? 60 : s->draft.a) + delta, 0, 300)); break;
    case A_ERR: // never more errors than words in the dictation
        s->draft.a = static_cast<int16_t>(clampi((s->draft.a < 0 ? 0 : s->draft.a) + delta, 0, s->draft.b));
        break;
    case A_WORDS:
        s->draft.b = static_cast<int16_t>(clampi(s->draft.b + delta, 1, 200));
        if (s->draft.a > s->draft.b) s->draft.a = s->draft.b;
        break;
    case A_SCORE: {
        int16_t *field = sub == 0 ? &s->draft.a : sub == 1 ? &s->draft.b : &s->draft.c;
        if (s->draft.not_done) { s->draft.not_done = false; s->draft.a = s->draft.b = s->draft.c = 0; }
        *field = static_cast<int16_t>(clampi((*field < 0 ? 0 : *field) + delta, 0, 30));
        break;
    }
    case A_SIN:
        if (s->kind == EditDataKind::COMPREHENSION) {
            int16_t *field = sub == 0 ? &s->draft.a : sub == 1 ? &s->draft.b : &s->draft.c;
            if (s->draft.not_done) { s->draft.not_done = false; s->draft.a = s->draft.b = s->draft.c = 0; }
            *field = *field < 0 ? 0 : EDIT_NO_DATA;
        } else {
            s->draft.a = s->draft.a < 0 ? (s->kind == EditDataKind::FLUENCY ? 60 : 0) : EDIT_NO_DATA;
        }
        break;
    case A_NOTDONE:
        s->draft.not_done = !s->draft.not_done;
        if (s->draft.not_done) s->draft.a = s->draft.b = s->draft.c = EDIT_NO_DATA;
        else s->draft.a = s->draft.b = s->draft.c = 0;
        break;
    case A_MONTH:
        s->new_month = static_cast<uint8_t>(((s->new_month - 1 + delta + 12) % 12) + 1);
        s->new_day = 0;
        break;
    }
    request_render(s);
}

void idle_timeout(void *context)
{
    auto *s = static_cast<State *>(context);
    if (s != nullptr && s->src.action != nullptr) s->src.action(EditDataAction::TIMEOUT, s->src.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<State *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    lv_async_call_cancel(render_async, s);
    if (s->saving != nullptr) lv_timer_del(s->saving);
    s->~State();
    lv_mem_free(s);
}

} // namespace

lv_obj_t *create_teacher_edit_data_screen(lv_obj_t *screen, const EditDataSource &source)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    void *memory = lv_mem_alloc(sizeof(State));
    if (memory == nullptr) return screen;
    auto *s = new (memory) State();
    s->src = source;
    if (source.start_month >= 1 && source.start_month <= 12) s->new_month = source.start_month;
    if (source.start_term >= 1 && source.start_term <= 3) s->new_term = source.start_term;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    for (uint16_t i = 0; i < source.student_count; ++i) { // distinct grades for the filter chips
        const char *g = source.students[i].grade_group;
        bool known = false;
        for (uint8_t k = 0; k < s->grade_count; ++k)
            if (strcmp(s->grades[k], g) == 0) known = true;
        if (!known && s->grade_count < MAX_GRADES) snprintf(s->grades[s->grade_count++], sizeof(s->grades[0]), "%s", g);
    }
    rebuild_filter(s);

    s->content = lv_obj_create(screen);
    lv_obj_remove_style_all(s->content);
    lv_obj_set_size(s->content, 800, 452);
    lv_obj_set_pos(s->content, 0, 0);
    lv_obj_clear_flag(s->content, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    render(s);
    lv_obj_t *warning = start_student_idle_guard(screen, 192, 404, 356, idle_timeout, s);
    if (warning != nullptr) {
        lv_obj_set_style_bg_color(warning, lv_obj_get_style_bg_color(screen, LV_PART_MAIN), 0);
        lv_obj_set_style_bg_opa(warning, LV_OPA_COVER, 0);
    }
    return screen;
}

} // namespace banco_ui
