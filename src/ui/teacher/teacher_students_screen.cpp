#include "teacher_students_screen.h"

#include <new>
#include <string.h>

#include "../shared/student_avatar.h"
#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t ROWS_PER_PAGE = 8;   // tarjetas por pagina: 4 columnas x 2 filas
constexpr lv_coord_t CARD_W = 182;
constexpr lv_coord_t CARD_H = 126;
constexpr lv_coord_t CARD_PITCH_X = 190;
constexpr lv_coord_t CARD_PITCH_Y = 132;
constexpr lv_coord_t ROWS_Y = 132;
constexpr uint16_t MAX_ROWS = 64;
constexpr uint8_t MAX_GRADES = 6;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t GREEN_SOLID = 0x15803D;

struct ListState {
    TeacherStudentsInfo info{};
    TeacherStudentsActions actions{nullptr, nullptr};
    uint16_t count = 0;               // all students
    uint16_t shown = 0;               // after the grade filter
    uint16_t order[MAX_ROWS] = {};
    char grades[MAX_GRADES][16] = {};  // distinct grade texts
    uint8_t grade_count = 0;
    uint8_t grade_filter = 0;          // 0 = Todos, n = grades[n - 1]
    lv_obj_t *grade_chips[MAX_GRADES + 1] = {};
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

// True when `a` goes after `b` (alphabetical).
bool goes_after(const ListState *s, uint16_t a, uint16_t b)
{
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
    lv_obj_set_size(s->rows, 752, 2 * CARD_PITCH_Y);
    lv_obj_set_pos(s->rows, 24, ROWS_Y);
    lv_obj_clear_flag(s->rows, LV_OBJ_FLAG_SCROLLABLE);

    if (s->count == 0) {
        lv_obj_t *empty = create_label(s->rows, "Aún no hay alumnos. Toca \"+ Agregar\".",
                                       COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_set_width(empty, 752);
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(empty, 0, 110);
    }

    const size_t first = static_cast<size_t>(s->page) * ROWS_PER_PAGE;
    for (uint8_t slot = 0; slot < ROWS_PER_PAGE && first + slot < s->shown; ++slot) {
        const uint16_t index = s->order[first + slot];
        const TeacherStudentRow &student = s->info.students[index];
        const char *name = name_of(s, index);

        const bool linked = student.card_linked;
        lv_obj_t *row = create_panel(s->rows, CARD_W, CARD_H);
        lv_obj_set_pos(row, (slot % 4) * CARD_PITCH_X, (slot / 4) * CARD_PITCH_Y);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_radius(row, 16, 0);
        lv_obj_set_style_border_width(row, 2, 0);
        // Borde verde: con tarjeta vinculada; naranja: sin tarjeta.
        lv_obj_set_style_border_color(row, lv_color_hex(linked ? COLOR_GREEN : COLOR_GOLD), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(COLOR_BLUE_PALE), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *avatar = student_avatar_create(row, 56, student.photo);
        lv_obj_align(avatar, LV_ALIGN_TOP_MID, 0, 3);

        lv_obj_t *name_label = create_label(row, name, COLOR_TEXT);
        set_name_label(name_label, name, 170, 40);
        lv_obj_set_style_text_align(name_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(name_label, LV_ALIGN_TOP_MID, 0, 61);

        char detail[32];
        lv_snprintf(detail, sizeof(detail), "Lista %u  \xC2\xB7  %s", static_cast<unsigned>(student.list_number),
                    student.grade_group != nullptr ? student.grade_group : "");
        lv_obj_t *list = create_label(row, detail, COLOR_MUTED);
        set_single_line_label(list, 170);
        lv_obj_set_style_text_align(list, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, -1);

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
    s->grade_filter = static_cast<uint8_t>(code); // grade chips: 0 Todos, n = grade n
    apply_filters(s);
}

lv_obj_t *add_chip(ListState *s, const char *text, lv_coord_t x, lv_coord_t w, intptr_t code)
{
    lv_obj_t *chip = create_button(s->screen, text);
    lv_obj_set_size(chip, w, 36);
    lv_obj_set_pos(chip, x, 66);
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
    lv_coord_t x = 196;
    s->grade_chips[0] = add_chip(s, "Todos", x, 76, 0);
    x += 82;
    for (uint8_t g = 0; g < s->grade_count; ++g) {
        s->grade_chips[g + 1] = add_chip(s, s->grades[g], x, 52, g + 1);
        x += 56;
    }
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
    set_single_line_label(title, 160);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 28, 52);
    const bool full = info.max_students > 0 && s->count >= info.max_students;
    char text[64];
    lv_snprintf(text, sizeof(text), "%u alumno%s%s  \xC2\xB7  borde naranja: sin tarjeta",
                static_cast<unsigned>(s->count), s->count == 1 ? "" : "s", full ? "  (lista llena)" : "");
    lv_obj_t *counter = create_label(screen, text, full ? COLOR_GOLD : COLOR_MUTED);
    set_single_line_label(counter, 560);
    lv_obj_align(counter, LV_ALIGN_TOP_LEFT, 30, 108);

    lv_obj_t *add = create_button(screen, "+ Agregar");
    style_solid(add, GREEN_SOLID, 0x166534);
    lv_obj_set_size(add, 156, 44);
    lv_obj_set_pos(add, 620, 62);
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
