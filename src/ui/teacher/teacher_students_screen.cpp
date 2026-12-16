#include "teacher_students_screen.h"

#include <new>
#include <string.h>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t ROWS_PER_PAGE = 4;
constexpr uint16_t MAX_ROWS = 64;
constexpr lv_coord_t ROW_HEIGHT = 52;
constexpr lv_coord_t ROW_PITCH = 58;
constexpr lv_coord_t ROWS_Y = 152;
constexpr uint8_t MAX_GRADES = 6;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t GREEN_SOLID = 0x15803D;

struct Tone { ThemeColor pale; ThemeColor vivid; };
constexpr Tone TONES[] = {
    {COLOR_BLUE_PALE, COLOR_BLUE}, {COLOR_GREEN_PALE, COLOR_GREEN},
    {COLOR_GOLD_PALE, COLOR_GOLD}, {COLOR_RED_PALE, COLOR_RED},
};

struct ListState {
    TeacherStudentsInfo info{};
    TeacherStudentsActions actions{nullptr, nullptr};
    uint16_t count = 0;               // all students
    uint16_t shown = 0;               // after the grade filter
    uint16_t order[MAX_ROWS] = {};
    char grades[MAX_GRADES][16] = {};  // distinct grade texts
    uint8_t grade_count = 0;
    uint8_t grade_filter = 0;          // 0 = Todos, n = grades[n - 1]
    bool by_list = false;              // false: alphabetical, true: by list number
    lv_obj_t *grade_chips[MAX_GRADES + 1] = {};
    lv_obj_t *sort_chips[2] = {};
    uint8_t page = 0;
    lv_obj_t *screen = nullptr;
    lv_obj_t *rows = nullptr;
    lv_obj_t *prev = nullptr;
    lv_obj_t *next = nullptr;
    lv_obj_t *page_label = nullptr;
};

const char *name_of(const ListState *s, uint16_t index)
{
    const char *name = s->info.students[index].display_name;
    return name != nullptr ? name : "";
}

// Case-insensitive on ASCII; other bytes compare as they are.
int compare_names(const char *a, const char *b)
{
    for (;;) {
        unsigned char ca = static_cast<unsigned char>(*a);
        unsigned char cb = static_cast<unsigned char>(*b);
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + 32);
        if (ca != cb) return ca < cb ? -1 : 1;
        if (ca == 0) return 0;
        ++a;
        ++b;
    }
}

bool matches_filter(const ListState *s, uint16_t index)
{
    if (s->grade_filter == 0) return true;
    const char *grade = s->info.students[index].grade_group;
    return grade != nullptr && strcmp(grade, s->grades[s->grade_filter - 1]) == 0;
}

// True when `a` goes after `b` with the chosen order (ties by name).
bool goes_after(const ListState *s, uint16_t a, uint16_t b)
{
    if (s->by_list) {
        const uint8_t na = s->info.students[a].list_number, nb = s->info.students[b].list_number;
        if (na != nb) return na > nb;
    }
    return compare_names(name_of(s, a), name_of(s, b)) > 0;
}

void sort_rows(ListState *s)
{
    s->shown = 0;
    for (uint16_t i = 0; i < s->count; ++i)
        if (matches_filter(s, i)) s->order[s->shown++] = i;
    for (uint16_t i = 1; i < s->shown; ++i) {
        const uint16_t value = s->order[i];
        uint16_t j = i;
        while (j > 0 && goes_after(s, s->order[j - 1], value)) {
            s->order[j] = s->order[j - 1];
            --j;
        }
        s->order[j] = value;
    }
}

uint8_t page_count(const ListState *s)
{
    const uint8_t pages = static_cast<uint8_t>((s->shown + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
    return pages == 0 ? 1 : pages;
}

// First character of up to two words, UTF-8 aware, ASCII letters upper-cased.
void make_initials(const char *name, char *out, size_t size)
{
    out[0] = '\0';
    if (name == nullptr || size < 9) return;
    size_t used = 0;
    bool word_start = true;
    uint8_t words = 0;
    for (const char *p = name; *p != '\0' && words < 2;) {
        const uint8_t lead = static_cast<uint8_t>(*p);
        const size_t len = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        if (lead == ' ') { word_start = true; ++p; continue; }
        if (word_start && used + len < size) {
            for (size_t i = 0; i < len && p[i] != '\0'; ++i) out[used++] = p[i];
            if (len == 1 && out[used - 1] >= 'a' && out[used - 1] <= 'z') out[used - 1] -= 32;
            out[used] = '\0';
            ++words;
            word_start = false;
        }
        size_t advance = 0;
        while (advance < len && p[advance] != '\0') ++advance; // never step past the terminator
        p += advance != 0 ? advance : 1;
    }
}

lv_obj_t *make_avatar(lv_obj_t *parent, const char *name, size_t index, lv_coord_t size)
{
    const Tone &tone = TONES[index % (sizeof(TONES) / sizeof(TONES[0]))];
    lv_obj_t *avatar = lv_obj_create(parent);
    lv_obj_remove_style_all(avatar);
    lv_obj_set_size(avatar, size, size);
    lv_obj_set_style_radius(avatar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(avatar, lv_color_hex(tone.pale), 0);
    lv_obj_set_style_bg_opa(avatar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(avatar, lv_color_hex(tone.vivid), 0);
    lv_obj_set_style_border_width(avatar, 2, 0);
    lv_obj_clear_flag(avatar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    char initials[12];
    make_initials(name, initials, sizeof(initials));
    lv_obj_t *label = create_label(avatar, initials, tone.vivid);
    lv_obj_set_style_text_font(label, size >= 60 ? ui_title_font() : ui_body_font(), 0);
    lv_obj_center(label);
    return avatar;
}

void style_solid(lv_obj_t *button, uint32_t color, uint32_t pressed)
{
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
}

void refresh_pager(ListState *s)
{
    const uint8_t pages = page_count(s);
    if (s->page == 0) lv_obj_add_state(s->prev, LV_STATE_DISABLED);
    else lv_obj_clear_state(s->prev, LV_STATE_DISABLED);
    if (s->page + 1 >= pages) lv_obj_add_state(s->next, LV_STATE_DISABLED);
    else lv_obj_clear_state(s->next, LV_STATE_DISABLED);
    lv_label_set_text_fmt(s->page_label, "%u / %u", static_cast<unsigned>(s->page + 1),
                          static_cast<unsigned>(pages));
}

void row_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ListState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->actions.action == nullptr) return;
    const size_t index = static_cast<size_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    s->actions.action(TeacherStudentsAction::EDIT_STUDENT, index, s->actions.context);
}

void fill_rows(ListState *s)
{
    if (s->rows != nullptr) lv_obj_del(s->rows);
    s->rows = lv_obj_create(s->screen);
    lv_obj_remove_style_all(s->rows);
    lv_obj_set_size(s->rows, 752, ROWS_PER_PAGE * ROW_PITCH);
    lv_obj_set_pos(s->rows, 24, ROWS_Y);
    lv_obj_clear_flag(s->rows, LV_OBJ_FLAG_SCROLLABLE);

    if (s->count == 0) {
        lv_obj_t *empty = create_label(s->rows, "Aún no hay alumnos. Toca \"Agregar alumno\".",
                                       COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_set_width(empty, 752);
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(empty, 0, 100);
    }

    const size_t first = static_cast<size_t>(s->page) * ROWS_PER_PAGE;
    for (uint8_t slot = 0; slot < ROWS_PER_PAGE && first + slot < s->shown; ++slot) {
        const uint16_t index = s->order[first + slot];
        const TeacherStudentRow &student = s->info.students[index];
        const char *name = name_of(s, index);

        lv_obj_t *row = create_panel(s->rows, 752, ROW_HEIGHT);
        lv_obj_set_pos(row, 0, slot * ROW_PITCH);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_radius(row, 14, 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(COLOR_BLUE_PALE), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *avatar = make_avatar(row, name, index, 44);
        lv_obj_set_pos(avatar, 8, 4);

        lv_obj_t *name_label = create_label(row, name, COLOR_TEXT);
        lv_obj_set_style_text_font(name_label, ui_title_font(), 0);
        set_name_label(name_label, name, 270, 44);
        lv_obj_align(name_label, LV_ALIGN_LEFT_MID, 64, 0);

        lv_obj_t *grade = create_label(row, student.grade_group != nullptr ? student.grade_group : "",
                                       COLOR_GOLD);
        lv_obj_set_style_text_font(grade, ui_title_font(), 0);
        set_single_line_label(grade, 90);
        lv_obj_align(grade, LV_ALIGN_LEFT_MID, 348, 0);

        char number[16];
        lv_snprintf(number, sizeof(number), "Lista %u", static_cast<unsigned>(student.list_number));
        lv_obj_t *list = create_label(row, number, COLOR_MUTED);
        set_single_line_label(list, 90);
        lv_obj_align(list, LV_ALIGN_LEFT_MID, 450, 0);

        const bool linked = student.card_linked;
        lv_obj_t *chip = lv_obj_create(row);
        lv_obj_remove_style_all(chip);
        lv_obj_set_size(chip, 150, 34);
        lv_obj_align(chip, LV_ALIGN_RIGHT_MID, -12, 0);
        lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(chip, lv_color_hex(linked ? COLOR_GREEN_PALE : COLOR_GOLD_PALE), 0);
        lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(chip, lv_color_hex(linked ? COLOR_GREEN : COLOR_GOLD), 0);
        lv_obj_set_style_border_width(chip, 1, 0);
        lv_obj_clear_flag(chip, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *chip_label = create_label(chip, linked ? "Vinculada" : "Sin vincular",
                                            linked ? COLOR_GREEN : COLOR_GOLD);
        lv_obj_center(chip_label);

        lv_obj_set_user_data(row, s);
        lv_obj_add_event_cb(row, row_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(index)));
    }
    refresh_pager(s);
}

void style_chip(lv_obj_t *chip, bool active)
{
    if (chip == nullptr) return;
    style_solid(chip, active ? BLUE_SOLID : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY),
                active ? 0x1E3A8A : static_cast<uint32_t>(COLOR_BLUE_PALE));
    lv_obj_set_style_border_width(chip, active ? 0 : 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(chip, lv_color_hex(COLOR_BORDER), LV_PART_MAIN);
}

void apply_filters(ListState *s)
{
    for (uint8_t i = 0; i <= s->grade_count; ++i) style_chip(s->grade_chips[i], i == s->grade_filter);
    style_chip(s->sort_chips[0], !s->by_list);
    style_chip(s->sort_chips[1], s->by_list);
    refresh_button_contrast(s->screen);
    sort_rows(s);
    s->page = 0;
    fill_rows(s);
}

void filter_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ListState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t code = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (code >= 100) s->by_list = code == 101;        // order chips: 100 A-Z, 101 Lista
    else s->grade_filter = static_cast<uint8_t>(code); // grade chips: 0 Todos, n = grade n
    apply_filters(s);
}

lv_obj_t *add_chip(ListState *s, const char *text, lv_coord_t x, lv_coord_t w, intptr_t code)
{
    lv_obj_t *chip = create_button(s->screen, text);
    lv_obj_set_size(chip, w, 36);
    lv_obj_set_pos(chip, x, 108);
    lv_obj_set_user_data(chip, s);
    lv_obj_add_event_cb(chip, filter_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(code));
    return chip;
}

void add_filters(ListState *s)
{
    for (uint16_t i = 0; i < s->count; ++i) { // distinct grades
        const char *grade = s->info.students[i].grade_group;
        if (grade == nullptr || grade[0] == '\0') continue;
        bool known = false;
        for (uint8_t g = 0; g < s->grade_count; ++g)
            if (strcmp(s->grades[g], grade) == 0) known = true;
        if (!known && s->grade_count < MAX_GRADES)
            lv_snprintf(s->grades[s->grade_count++], sizeof(s->grades[0]), "%s", grade);
    }
    for (uint8_t i = 1; i < s->grade_count; ++i) // chips in grade order
        for (uint8_t j = i; j > 0 && strcmp(s->grades[j - 1], s->grades[j]) > 0; --j) {
            char swap[16];
            memcpy(swap, s->grades[j], sizeof(swap));
            memcpy(s->grades[j], s->grades[j - 1], sizeof(swap));
            memcpy(s->grades[j - 1], swap, sizeof(swap));
        }
    lv_obj_t *label = create_label(s->screen, "Grado", COLOR_MUTED);
    lv_obj_set_pos(label, 28, 116);
    lv_coord_t x = 84;
    s->grade_chips[0] = add_chip(s, "Todos", x, 76, 0);
    x += 82;
    for (uint8_t g = 0; g < s->grade_count; ++g) {
        s->grade_chips[g + 1] = add_chip(s, s->grades[g], x, 64, g + 1);
        x += 70;
    }
    lv_obj_t *order = create_label(s->screen, "Orden", COLOR_MUTED);
    lv_obj_set_pos(order, 562, 116);
    s->sort_chips[0] = add_chip(s, "A-Z", 628, 66, 100);
    s->sort_chips[1] = add_chip(s, "Lista", 700, 76, 101);
}

void page_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ListState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    const intptr_t target = static_cast<intptr_t>(s->page) + delta;
    if (target < 0 || target >= page_count(s)) return;
    s->page = static_cast<uint8_t>(target);
    fill_rows(s);
}

void simple_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ListState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->actions.action == nullptr) return;
    const auto action = static_cast<TeacherStudentsAction>(
        reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    s->actions.action(action, 0, s->actions.context);
}

void idle_timeout(void *context)
{
    auto *s = static_cast<ListState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherStudentsAction::TIMEOUT, 0, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<ListState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    s->~ListState();
    lv_mem_free(s);
}

lv_obj_t *add_pager_button(ListState *s, lv_obj_t *parent, const char *symbol, lv_coord_t x,
                           intptr_t delta)
{
    lv_obj_t *button = create_button(parent, "");
    style_solid(button, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_set_size(button, 64, 44);
    lv_obj_set_pos(button, x, 0);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    lv_label_set_text(label, symbol);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0);
    lv_obj_center(label);
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, page_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(delta));
    return button;
}

} // namespace

lv_obj_t *create_teacher_students_screen(lv_obj_t *screen, const TeacherStudentsInfo &info,
                                         TeacherStudentsActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(ListState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) ListState();
    s->info = info;
    s->actions = actions;
    s->screen = screen;
    s->count = info.students == nullptr ? 0 : (info.count > MAX_ROWS ? MAX_ROWS : info.count);
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);
    sort_rows(s);
    add_filters(s);

    // Heading: title and counter.
    lv_obj_t *title = create_label(screen, "Alumnos", COLOR_NAVY);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_single_line_label(title, 500);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 28, 52);
    const bool full = info.max_students > 0 && s->count >= info.max_students;
    char text[64];
    if (info.max_students > 0)
        lv_snprintf(text, sizeof(text), "%u alumno%s  ·  %u de %u", static_cast<unsigned>(s->count),
                    s->count == 1 ? "" : "s", static_cast<unsigned>(s->count),
                    static_cast<unsigned>(info.max_students));
    else
        lv_snprintf(text, sizeof(text), "%u alumno%s", static_cast<unsigned>(s->count),
                    s->count == 1 ? "" : "s");
    lv_obj_t *counter = create_label(screen, text, full ? COLOR_GOLD : COLOR_MUTED);
    set_single_line_label(counter, 500);
    lv_obj_align(counter, LV_ALIGN_TOP_LEFT, 30, 84);

    lv_obj_t *add = create_button(screen, "Agregar alumno");
    style_solid(add, GREEN_SOLID, 0x166534);
    lv_obj_set_size(add, 220, 52);
    lv_obj_set_pos(add, 556, 50);
    lv_obj_set_style_text_font(lv_obj_get_child(add, 0), ui_title_font(), 0);
    lv_obj_set_user_data(add, s);
    lv_obj_add_event_cb(add, simple_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(TeacherStudentsAction::ADD_STUDENT)));
    if (full) lv_obj_add_state(add, LV_STATE_DISABLED);

    // Bottom row: back, idle warning, pager.
    lv_obj_t *back = create_button(screen, "Regresar");
    style_solid(back, BLUE_SOLID, 0x1E3A8A);
    lv_obj_set_size(back, 160, 44);
    lv_obj_set_pos(back, 24, 400);
    lv_obj_set_user_data(back, s);
    lv_obj_add_event_cb(back, simple_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(TeacherStudentsAction::BACK)));

    lv_obj_t *pager = lv_obj_create(screen);
    lv_obj_remove_style_all(pager);
    lv_obj_set_size(pager, 260, 44);
    lv_obj_set_pos(pager, 516, 400);
    lv_obj_clear_flag(pager, LV_OBJ_FLAG_SCROLLABLE);
    s->prev = add_pager_button(s, pager, LV_SYMBOL_LEFT, 0, -1);
    style_pager_button(s->prev);
    s->next = add_pager_button(s, pager, LV_SYMBOL_RIGHT, 196, 1);
    style_pager_button(s->next);
    s->page_label = create_label(pager, "", COLOR_MUTED);
    lv_obj_set_width(s->page_label, 100);
    lv_obj_set_style_text_align(s->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s->page_label, LV_ALIGN_TOP_MID, 0, 12);

    apply_filters(s);
    start_student_idle_guard(screen, 196, 404, 316, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
