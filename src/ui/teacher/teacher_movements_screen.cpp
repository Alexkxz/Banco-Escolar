#include "teacher_movements_screen.h"

#include <initializer_list>
#include <new>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint8_t ROWS_PER_PAGE = 4;
constexpr lv_coord_t ROW_Y = 148;
constexpr lv_coord_t ROW_H = 54;
constexpr lv_coord_t ROW_PITCH = 60;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;

enum Code : uint8_t { A_BACK, A_EXPORT, A_FILTER, A_PAGE };

struct MovementsState {
    TeacherMovementsInfo info{};
    TeacherMovementsActions actions{nullptr, nullptr};
    uint8_t filter = 0; // 0 all, 1 entries, 2 exits
    uint16_t page = 0;
    lv_obj_t *content = nullptr;
};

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

lv_obj_t *add_button(MovementsState *s, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                     lv_coord_t h, uint32_t color, uint32_t pressed, void *data)
{
    lv_obj_t *button = create_button(s->content, text);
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

bool matches(const MovementsState *s, const TeacherFinanceMovement &move)
{
    return s->filter == 0 || (s->filter == 1 ? move.amount > 0 : move.amount < 0);
}

uint16_t match_count(const MovementsState *s)
{
    uint16_t total = 0;
    for (uint16_t i = 0; i < s->info.movement_count; ++i)
        if (matches(s, s->info.movements[i])) ++total;
    return total;
}

uint16_t page_count(const MovementsState *s)
{
    const uint16_t total = match_count(s);
    return total == 0 ? 1 : static_cast<uint16_t>((total + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
}

void add_row(MovementsState *s, uint8_t slot, const TeacherFinanceMovement &move)
{
    const bool entry = move.amount > 0;
    lv_obj_t *row = create_panel(s->content, 752, ROW_H);
    lv_obj_set_pos(row, 24, static_cast<lv_coord_t>(ROW_Y + slot * ROW_PITCH));
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_radius(row, 14, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(entry ? COLOR_GREEN_PALE : COLOR_RED_PALE), 0);
    lv_obj_set_style_border_color(row, lv_color_hex(entry ? COLOR_GREEN : COLOR_RED), 0);
    lv_obj_clear_flag(row, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));

    const char *name = move.student < s->info.student_count ? s->info.students[move.student].name : "";
    lv_obj_t *who = add_label(row, "", COLOR_TEXT, 16, 5, 450);
    set_name_label(who, name, 450, 22);
    add_label(row, move.reason, COLOR_MUTED, 16, 28, 450);
    add_label(row, move.date, COLOR_MUTED, 472, 16, 150, LV_TEXT_ALIGN_RIGHT);
    char text[16];
    lv_snprintf(text, sizeof(text), "%s%d", entry ? "+" : "", static_cast<int>(move.amount));
    add_label(row, text, entry ? COLOR_GREEN : COLOR_RED, 630, 12, 106, LV_TEXT_ALIGN_RIGHT, ui_title_font());
}

void render(MovementsState *s)
{
    lv_obj_t *c = s->content;
    lv_obj_clean(c);
    if (s->page >= page_count(s)) s->page = 0;
    add_label(c, "Movimientos", COLOR_TEXT, 28, 52, 300, LV_TEXT_ALIGN_LEFT, ui_title_font());
    static const char *const FILTERS[3] = {"Todos", "Entradas", "Salidas"};
    for (uint8_t i = 0; i < 3; ++i) {
        const bool on = s->filter == i;
        add_button(s, FILTERS[i], static_cast<lv_coord_t>(24 + i * 176), 96, 164, 40,
                   on ? BLUE_SOLID : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY),
                   on ? BLUE_PRESSED : static_cast<uint32_t>(COLOR_BLUE_PALE), data_of(A_FILTER, i));
    }

    uint16_t seen = 0;
    uint8_t slot = 0;
    const uint16_t skip = static_cast<uint16_t>(s->page * ROWS_PER_PAGE);
    for (uint16_t i = 0; i < s->info.movement_count && slot < ROWS_PER_PAGE; ++i) {
        if (!matches(s, s->info.movements[i])) continue;
        if (seen++ < skip) continue;
        add_row(s, slot++, s->info.movements[i]);
    }
    if (slot == 0) add_label(c, "A\xC3\xBAn no hay movimientos", COLOR_MUTED, 24, 250, 752, LV_TEXT_ALIGN_CENTER);

    add_button(s, "Regresar", 24, 400, 150, 44, BLUE_SOLID, BLUE_PRESSED, data_of(A_BACK));
    lv_obj_t *previous = add_button(s, LV_SYMBOL_LEFT, 192, 400, 56, 44, SLATE_SOLID, SLATE_PRESSED, data_of(A_PAGE, 0));
    lv_obj_t *next = add_button(s, LV_SYMBOL_RIGHT, 338, 400, 56, 44, SLATE_SOLID, SLATE_PRESSED, data_of(A_PAGE, 1));
    for (lv_obj_t *button : {previous, next}) {
        style_pager_button(button);
        lv_obj_set_style_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_16, 0);
    }
    if (s->page == 0) lv_obj_add_state(previous, LV_STATE_DISABLED);
    if (s->page + 1 >= page_count(s)) lv_obj_add_state(next, LV_STATE_DISABLED);
    char text[24];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->page + 1), static_cast<unsigned>(page_count(s)));
    add_label(c, text, COLOR_TEXT, 250, 412, 86, LV_TEXT_ALIGN_CENTER);
    add_button(s, "Exportar", 606, 400, 170, 44, 0x15803D, 0x166534, data_of(A_EXPORT));
    refresh_button_contrast(c);
}

void render_later(void *context) { render(static_cast<MovementsState *>(context)); }

void notify(MovementsState *s, TeacherMovementsAction action)
{
    if (s->actions.action != nullptr) s->actions.action(action, s->actions.context);
}

void on_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<MovementsState *>(lv_obj_get_user_data(lv_event_get_current_target(event)));
    if (s == nullptr) return;
    const uint32_t data = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
    const Code code = static_cast<Code>(data >> 8);
    const uint8_t value = static_cast<uint8_t>(data & 0xFF);
    switch (code) {
    case A_BACK: notify(s, TeacherMovementsAction::BACK); return;
    case A_EXPORT: notify(s, TeacherMovementsAction::EXPORT); return;
    case A_FILTER: s->filter = value; s->page = 0; break;
    case A_PAGE:
        if (value != 0 && s->page + 1 < page_count(s)) ++s->page;
        else if (value == 0 && s->page > 0) --s->page;
        break;
    }
    lv_async_call_cancel(render_later, s);
    lv_async_call(render_later, s);
}

void idle_timeout(void *context)
{
    notify(static_cast<MovementsState *>(context), TeacherMovementsAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<MovementsState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    lv_async_call_cancel(render_later, s);
    s->~MovementsState();
    lv_mem_free(s);
}

} // namespace

lv_obj_t *create_teacher_movements_screen(lv_obj_t *screen, const TeacherMovementsInfo &info,
                                          TeacherMovementsActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(MovementsState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) MovementsState();
    s->info = info;
    s->actions = actions;
    if (s->info.movements == nullptr || s->info.students == nullptr) s->info.movement_count = 0;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    s->content = lv_obj_create(screen);
    lv_obj_remove_style_all(s->content);
    lv_obj_set_size(s->content, 800, 480);
    lv_obj_clear_flag(s->content, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    render(s);

    lv_obj_t *warning = start_student_idle_guard(screen, 192, 404, 400, idle_timeout, s);
    if (warning != nullptr) {
        lv_obj_set_style_bg_color(warning, lv_obj_get_style_bg_color(screen, LV_PART_MAIN), 0);
        lv_obj_set_style_bg_opa(warning, LV_OPA_COVER, 0);
    }
    return screen;
}

} // namespace banco_ui
