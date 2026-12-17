#include "teacher_finance_screen.h"

#include <initializer_list>
#include <new>
#include <string.h>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t ROWS_PER_PAGE = 4;
constexpr uint8_t MAX_STUDENTS = 64;
constexpr uint8_t MAX_GRADES = 4; // grade chips besides "Todos"
constexpr lv_coord_t ROW_Y = 140;
constexpr lv_coord_t ROW_H = 56;
constexpr lv_coord_t ROW_PITCH = 62;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;

enum Code : uint8_t {
    A_BACK, A_MOVEMENTS, A_GIVE, A_CANCEL_PICK, A_CONTINUE, A_ALL, A_GRADE, A_SORT, A_PAGE,
    A_ROW, A_ENTRY, A_EXIT, A_CLOSE
};

struct FinanceState {
    TeacherFinanceInfo info{};
    TeacherFinanceActions actions{nullptr, nullptr};
    uint8_t count = 0;              // students in the list
    uint8_t order[MAX_STUDENTS] = {0}; // filtered and sorted
    uint8_t shown = 0;
    const char *grades[MAX_GRADES] = {nullptr};
    uint8_t grade_count = 0;
    uint8_t selected = 0; // student of the open card
    lv_obj_t *content = nullptr;
    lv_obj_t *overlay = nullptr;
};

// Remembered between visits.
uint8_t g_page = 0;
int8_t g_grade = -1; // -1 = all
bool g_by_balance = false;
bool g_picking = false;
uint64_t g_picked = 0;

void on_event(lv_event_t *event);

void *data_of(Code code, uint8_t value = 0)
{
    return reinterpret_cast<void *>(static_cast<uintptr_t>((static_cast<uint32_t>(code) << 8) | value));
}

lv_obj_t *add_label(lv_obj_t *parent, const char *text, uint32_t color, lv_coord_t x, lv_coord_t y,
                    lv_coord_t w, lv_text_align_t align = LV_TEXT_ALIGN_LEFT, const lv_font_t *font = nullptr)
{
    lv_obj_t *label = create_label(parent, text, color);
    if (font != nullptr) lv_obj_set_style_text_font(label, font, 0);
    set_single_line_label(label, w);
    lv_obj_set_style_text_align(label, align, 0);
    lv_obj_set_pos(label, x, y);
    return label;
}

lv_obj_t *add_button(FinanceState *s, lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h, uint32_t color, uint32_t pressed, void *data)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, on_event, LV_EVENT_CLICKED, data);
    return button;
}

lv_obj_t *add_chip(FinanceState *s, const char *text, lv_coord_t x, lv_coord_t w, bool on, void *data)
{
    return add_button(s, s->content, text, x, 92, w, 38,
                      on ? BLUE_SOLID : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY),
                      on ? BLUE_PRESSED : static_cast<uint32_t>(COLOR_BLUE_PALE), data);
}

bool picked(uint8_t student) { return (g_picked >> student) & 1; }

uint8_t picked_count(const FinanceState *s)
{
    uint8_t total = 0;
    for (uint8_t i = 0; i < s->count; ++i)
        if (picked(i)) ++total;
    return total;
}

uint8_t page_count(const FinanceState *s)
{
    return s->shown == 0 ? 1 : static_cast<uint8_t>((s->shown + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
}

bool goes_before(const FinanceState *s, uint8_t a, uint8_t b)
{
    const TeacherFinanceStudent &x = s->info.students[a];
    const TeacherFinanceStudent &y = s->info.students[b];
    if (g_by_balance && x.balance != y.balance) return x.balance > y.balance;
    return strcmp(x.name != nullptr ? x.name : "", y.name != nullptr ? y.name : "") < 0;
}

void collect_grades(FinanceState *s)
{
    for (uint8_t i = 0; i < s->count; ++i) {
        const char *grade = s->info.students[i].grade;
        if (grade == nullptr) continue;
        uint8_t at = 0;
        while (at < s->grade_count && strcmp(s->grades[at], grade) != 0) ++at;
        if (at < s->grade_count || s->grade_count >= MAX_GRADES) continue;
        // keep the chips in order
        at = 0;
        while (at < s->grade_count && strcmp(s->grades[at], grade) < 0) ++at;
        for (uint8_t j = s->grade_count; j > at; --j) s->grades[j] = s->grades[j - 1];
        s->grades[at] = grade;
        ++s->grade_count;
    }
}

void filter_and_sort(FinanceState *s)
{
    if (g_grade >= static_cast<int8_t>(s->grade_count)) g_grade = -1;
    s->shown = 0;
    for (uint8_t i = 0; i < s->count; ++i) {
        const char *grade = s->info.students[i].grade;
        if (g_grade >= 0 && (grade == nullptr || strcmp(grade, s->grades[g_grade]) != 0)) continue;
        int j = static_cast<int>(s->shown) - 1;
        while (j >= 0 && goes_before(s, i, s->order[j])) {
            s->order[j + 1] = s->order[j];
            --j;
        }
        s->order[j + 1] = i;
        ++s->shown;
    }
    if (g_page >= page_count(s)) g_page = 0;
}

const TeacherFinanceMovement *last_movement(const FinanceState *s, uint8_t student)
{
    for (uint16_t i = 0; i < s->info.movement_count; ++i)
        if (s->info.movements[i].student == student) return &s->info.movements[i];
    return nullptr;
}

void add_avatar(lv_obj_t *parent, lv_coord_t cx, lv_coord_t cy, int percent)
{
    lv_obj_t *image = lv_img_create(parent); // art avatar until the SD photo / gender field exists
    lv_img_set_src(image, &art::avatar_alumno_128);
    lv_img_set_zoom(image, static_cast<uint16_t>(256 * percent / 100));
    lv_obj_set_pos(image, static_cast<lv_coord_t>(cx - 64), static_cast<lv_coord_t>(cy - 64));
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
}

void add_row(FinanceState *s, uint8_t slot, uint8_t index)
{
    const TeacherFinanceStudent &student = s->info.students[index];
    const bool on = g_picking && picked(index);
    lv_obj_t *row = create_panel(s->content, 752, ROW_H);
    lv_obj_set_pos(row, 24, static_cast<lv_coord_t>(ROW_Y + slot * ROW_PITCH));
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_radius(row, 14, 0);
    lv_obj_set_style_border_width(row, on ? 3 : 1, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(on ? COLOR_GREEN : COLOR_BORDER), 0);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(row, lv_color_hex(COLOR_BUTTON_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_user_data(row, s);
    lv_obj_add_event_cb(row, on_event, LV_EVENT_CLICKED, data_of(A_ROW, index));

    add_avatar(row, 34, static_cast<lv_coord_t>(ROW_H / 2 - 1), 37);
    lv_obj_t *name = add_label(row, "", COLOR_TEXT, 68, 17, 304);
    set_name_label(name, student.name, 304, 22);
    add_label(row, student.grade != nullptr ? student.grade : "", COLOR_MUTED, 374, 17, 40, LV_TEXT_ALIGN_CENTER);
    char text[32];
    lv_snprintf(text, sizeof(text), "%u \xC3\x81ureos", static_cast<unsigned>(student.balance));
    add_label(row, text, COLOR_GOLD, 416, 13, 170, LV_TEXT_ALIGN_RIGHT, ui_title_font());

    const TeacherFinanceMovement *move = last_movement(s, index);
    if (move == nullptr) {
        add_label(row, "Sin registro", COLOR_MUTED, 590, 17, 132, LV_TEXT_ALIGN_CENTER);
    } else {
        lv_snprintf(text, sizeof(text), "%s%d  %s", move->amount > 0 ? "+" : "", static_cast<int>(move->amount),
                    move->today ? "hoy" : "antes");
        add_label(row, text, move->amount > 0 ? COLOR_GREEN : COLOR_RED, 590, 17, 132, LV_TEXT_ALIGN_CENTER);
    }
    if (g_picking) {
        lv_obj_t *box = lv_obj_create(row);
        lv_obj_remove_style_all(box);
        lv_obj_set_size(box, 26, 26);
        lv_obj_set_pos(box, 718, 14);
        lv_obj_set_style_radius(box, 6, 0);
        lv_obj_set_style_border_width(box, 2, 0);
        lv_obj_set_style_border_color(box, lv_color_hex(on ? COLOR_GREEN : COLOR_MUTED), 0);
        lv_obj_set_style_bg_color(box, lv_color_hex(GREEN_SOLID), 0);
        lv_obj_set_style_bg_opa(box, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_clear_flag(box, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        if (on) {
            lv_obj_t *check = create_label(box, LV_SYMBOL_OK, 0xFFFFFF);
            lv_obj_set_style_text_font(check, &lv_font_montserrat_16, 0);
            lv_obj_center(check);
        }
    } else {
        add_label(row, LV_SYMBOL_RIGHT, COLOR_MUTED, 724, 17, 20, LV_TEXT_ALIGN_CENTER, &lv_font_montserrat_16);
    }
}

// Title on the left; totals in one line on the right.
void add_header(FinanceState *s)
{
    lv_obj_t *c = s->content;
    add_label(c, g_picking ? "Dar a varios" : "Finanzas", COLOR_TEXT, 28, 52, 220, LV_TEXT_ALIGN_LEFT, ui_title_font());
    if (g_picking) {
        add_label(c, "Toca a quienes van a recibir", COLOR_GOLD, 330, 58, 444, LV_TEXT_ALIGN_RIGHT);
        return;
    }
    uint32_t circulation = 0;
    for (uint8_t i = 0; i < s->count; ++i) circulation += s->info.students[i].balance;
    uint32_t today = 0;
    for (uint16_t i = 0; i < s->info.movement_count; ++i)
        if (s->info.movements[i].today) ++today;
    char text[96];
    if (s->info.pending_sync > 0)
        lv_snprintf(text, sizeof(text), "En circulaci\xC3\xB3n: %u   |   Hoy: %u   |   Sin enviar: %u",
                    static_cast<unsigned>(circulation), static_cast<unsigned>(today),
                    static_cast<unsigned>(s->info.pending_sync));
    else
        lv_snprintf(text, sizeof(text), "En circulaci\xC3\xB3n: %u   |   Movimientos hoy: %u",
                    static_cast<unsigned>(circulation), static_cast<unsigned>(today));
    add_label(c, text, COLOR_GOLD, 250, 58, 524, LV_TEXT_ALIGN_RIGHT);
}

void render(FinanceState *s)
{
    lv_obj_t *c = s->content;
    lv_obj_clean(c);
    filter_and_sort(s);
    add_header(s);

    // Grade chips (left) and order (right).
    add_label(c, "Grado", COLOR_MUTED, 28, 101, 60);
    add_chip(s, "Todos", 92, 92, g_grade < 0, data_of(A_GRADE, 0));
    for (uint8_t i = 0; i < s->grade_count; ++i)
        add_chip(s, s->grades[i], static_cast<lv_coord_t>(192 + i * 72), 64, g_grade == i,
                 data_of(A_GRADE, static_cast<uint8_t>(i + 1)));
    add_label(c, "Orden", COLOR_MUTED, 520, 101, 60, LV_TEXT_ALIGN_RIGHT);
    add_chip(s, "A-Z", 590, 76, !g_by_balance, data_of(A_SORT, 0));
    add_chip(s, "Saldo", 674, 102, g_by_balance, data_of(A_SORT, 1));

    for (uint8_t slot = 0; slot < ROWS_PER_PAGE; ++slot) {
        const uint16_t position = static_cast<uint16_t>(g_page * ROWS_PER_PAGE + slot);
        if (position >= s->shown) break;
        add_row(s, slot, s->order[position]);
    }
    if (s->shown == 0) add_label(c, "Sin alumnos para mostrar", COLOR_MUTED, 24, 250, 752, LV_TEXT_ALIGN_CENTER);

    // Bottom row: back / cancel, pages, actions.
    add_button(s, c, g_picking ? "Cancelar" : "Regresar", 24, 400, 150, 44, BLUE_SOLID, BLUE_PRESSED,
               data_of(g_picking ? A_CANCEL_PICK : A_BACK));
    lv_obj_t *previous = add_button(s, c, LV_SYMBOL_LEFT, 192, 400, 56, 44, SLATE_SOLID, SLATE_PRESSED, data_of(A_PAGE, 0));
    lv_obj_t *next = add_button(s, c, LV_SYMBOL_RIGHT, 338, 400, 56, 44, SLATE_SOLID, SLATE_PRESSED, data_of(A_PAGE, 1));
    for (lv_obj_t *button : {previous, next}) {
        style_pager_button(button);
        lv_obj_set_style_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_16, 0);
    }
    if (g_page == 0) lv_obj_add_state(previous, LV_STATE_DISABLED);
    if (g_page + 1 >= page_count(s)) lv_obj_add_state(next, LV_STATE_DISABLED);
    char text[24];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(g_page + 1), static_cast<unsigned>(page_count(s)));
    add_label(c, text, COLOR_TEXT, 250, 412, 86, LV_TEXT_ALIGN_CENTER);

    if (g_picking) {
        const uint8_t total = picked_count(s);
        add_button(s, c, "Elegir todos", 420, 400, 170, 44, SLATE_SOLID, SLATE_PRESSED, data_of(A_ALL));
        lv_snprintf(text, sizeof(text), "Continuar (%u)", static_cast<unsigned>(total));
        lv_obj_t *go = add_button(s, c, text, 606, 400, 170, 44, GREEN_SOLID, GREEN_PRESSED, data_of(A_CONTINUE));
        if (total == 0) lv_obj_add_state(go, LV_STATE_DISABLED);
    } else {
        add_button(s, c, "Dar a varios", 420, 400, 170, 44, GREEN_SOLID, GREEN_PRESSED, data_of(A_GIVE));
        add_button(s, c, "Movimientos", 606, 400, 170, 44, BLUE_SOLID, BLUE_PRESSED, data_of(A_MOVEMENTS));
    }
    refresh_button_contrast(c);
}

// Student card: balance, latest movements and the two actions.
void open_card(FinanceState *s, uint8_t index)
{
    if (s->overlay != nullptr) return;
    s->selected = index;
    const TeacherFinanceStudent &student = s->info.students[index];

    s->overlay = lv_obj_create(lv_obj_get_parent(s->content));
    lv_obj_remove_style_all(s->overlay);
    lv_obj_set_size(s->overlay, 800, 480);
    lv_obj_set_style_bg_color(s->overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s->overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(s->overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->overlay, LV_OBJ_FLAG_CLICKABLE); // swallows taps, does not close

    lv_obj_t *window = create_panel(s->overlay, 640, 364);
    lv_obj_set_pos(window, 80, 58);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_clear_flag(window, LV_OBJ_FLAG_SCROLLABLE);

    add_avatar(window, 52, 50, 58);
    lv_obj_t *name = add_label(window, "", COLOR_TEXT, 100, 18, 516);
    set_name_label(name, student.name, 516, 26);
    char text[64];
    lv_snprintf(text, sizeof(text), "%s grado", student.grade != nullptr ? student.grade : "");
    add_label(window, text, COLOR_MUTED, 100, 50, 130);
    lv_snprintf(text, sizeof(text), "%u \xC3\x81ureos", static_cast<unsigned>(student.balance));
    add_label(window, text, COLOR_GOLD, 240, 46, 376, LV_TEXT_ALIGN_RIGHT, ui_title_font());

    add_label(window, "\xC3\x9Altimos movimientos", COLOR_MUTED, 24, 98, 592);
    uint8_t listed = 0;
    for (uint16_t i = 0; i < s->info.movement_count && listed < 3; ++i) {
        const TeacherFinanceMovement &move = s->info.movements[i];
        if (move.student != index) continue;
        const lv_coord_t y = static_cast<lv_coord_t>(128 + listed * 40);
        lv_snprintf(text, sizeof(text), "%s%d", move.amount > 0 ? "+" : "", static_cast<int>(move.amount));
        add_label(window, text, move.amount > 0 ? COLOR_GREEN : COLOR_RED, 24, static_cast<lv_coord_t>(y - 4), 80,
                  LV_TEXT_ALIGN_LEFT, ui_title_font());
        add_label(window, move.reason, COLOR_TEXT, 120, y, 320);
        add_label(window, move.date, COLOR_MUTED, 446, y, 170, LV_TEXT_ALIGN_RIGHT);
        ++listed;
    }
    if (listed == 0) add_label(window, "Sin movimientos todav\xC3\xAD" "a", COLOR_MUTED, 24, 164, 592, LV_TEXT_ALIGN_CENTER);

    add_button(s, window, "Registrar entrada", 24, 262, 232, 76, GREEN_SOLID, GREEN_PRESSED, data_of(A_ENTRY));
    lv_obj_t *exit = add_button(s, window, "Registrar salida", 268, 262, 232, 76, 0xC2410C, 0x9A3412, data_of(A_EXIT));
    if (student.balance == 0) lv_obj_add_state(exit, LV_STATE_DISABLED);
    add_button(s, window, "Cerrar", 512, 262, 104, 76, SLATE_SOLID, SLATE_PRESSED, data_of(A_CLOSE));
    refresh_button_contrast(window);
}

void render_later(void *context) { render(static_cast<FinanceState *>(context)); }

void notify(FinanceState *s, TeacherFinanceAction action, uint8_t value = 0)
{
    if (s->actions.action != nullptr) s->actions.action(action, value, s->actions.context);
}

void on_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FinanceState *>(lv_obj_get_user_data(lv_event_get_current_target(event)));
    if (s == nullptr) return;
    const uint32_t data = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    const Code code = static_cast<Code>(data >> 8);
    const uint8_t value = static_cast<uint8_t>(data & 0xFF);
    switch (code) {
    case A_BACK: notify(s, TeacherFinanceAction::BACK); return;
    case A_MOVEMENTS: notify(s, TeacherFinanceAction::OPEN_MOVEMENTS); return;
    case A_CONTINUE: notify(s, TeacherFinanceAction::GIVE_MANY, picked_count(s)); return;
    case A_ENTRY: notify(s, TeacherFinanceAction::ENTRY, s->selected); return;
    case A_EXIT: notify(s, TeacherFinanceAction::EXIT, s->selected); return;
    case A_CLOSE:
        if (s->overlay != nullptr) lv_obj_del_async(s->overlay);
        s->overlay = nullptr;
        return;
    case A_ROW:
        if (!g_picking) { open_card(s, value); return; }
        g_picked ^= static_cast<uint64_t>(1) << value;
        break;
    case A_GIVE: g_picking = true; g_picked = 0; break;
    case A_CANCEL_PICK: g_picking = false; g_picked = 0; break;
    case A_ALL: // everyone in the grade that is showing
        for (uint8_t i = 0; i < s->shown; ++i) g_picked |= static_cast<uint64_t>(1) << s->order[i];
        break;
    case A_GRADE: g_grade = static_cast<int8_t>(value) - 1; g_page = 0; break;
    case A_SORT: g_by_balance = value != 0; g_page = 0; break;
    case A_PAGE:
        if (value != 0 && g_page + 1 < page_count(s)) ++g_page;
        else if (value == 0 && g_page > 0) --g_page;
        break;
    }
    // Redraw after the click finishes: the tapped object is part of what gets rebuilt.
    lv_async_call_cancel(render_later, s);
    lv_async_call(render_later, s);
}

void idle_timeout(void *context)
{
    notify(static_cast<FinanceState *>(context), TeacherFinanceAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<FinanceState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    lv_async_call_cancel(render_later, s);
    s->~FinanceState();
    lv_mem_free(s);
}

} // namespace

void reset_teacher_finance_view()
{
    g_page = 0;
    g_grade = -1;
    g_by_balance = false;
    g_picking = false;
    g_picked = 0;
}

uint64_t teacher_finance_selection() { return g_picked; }

lv_obj_t *create_teacher_finance_screen(lv_obj_t *screen, const TeacherFinanceInfo &info,
                                        TeacherFinanceActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(FinanceState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) FinanceState();
    s->info = info;
    s->actions = actions;
    s->count = info.students == nullptr ? 0
               : (info.student_count > MAX_STUDENTS ? MAX_STUDENTS : info.student_count);
    if (s->info.movements == nullptr) s->info.movement_count = 0;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    s->content = lv_obj_create(screen);
    lv_obj_remove_style_all(s->content);
    lv_obj_set_size(s->content, 800, 480);
    lv_obj_clear_flag(s->content, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    collect_grades(s);
    render(s);

    lv_obj_t *warning = start_student_idle_guard(screen, 192, 404, 400, idle_timeout, s);
    if (warning != nullptr) { // covers the pager while the session is closing
        lv_obj_set_style_bg_color(warning, lv_obj_get_style_bg_color(screen, LV_PART_MAIN), 0);
        lv_obj_set_style_bg_opa(warning, LV_OPA_COVER, 0);
    }
    return screen;
}

} // namespace banco_ui
