#include "teacher_students_menu_screen.h"

#include <new>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

struct MenuState {
    TeacherStudentsMenuActions actions{};
};

void emit(MenuState *state, TeacherStudentsMenuAction action)
{
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(action, state->actions.context);
}

template <TeacherStudentsMenuAction ACTION>
void click_event(lv_event_t *event)
{
    emit(static_cast<MenuState *>(lv_event_get_user_data(event)), ACTION);
}

void idle_timeout(void *context)
{
    emit(static_cast<MenuState *>(context), TeacherStudentsMenuAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    auto *state = static_cast<MenuState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~MenuState(); lv_mem_free(state); }
}

void add_option(lv_obj_t *screen, lv_coord_t x, const char *icon, const char *title, const char *detail,
                uint32_t color, uint32_t pale, lv_event_cb_t callback, MenuState *state)
{
    lv_obj_t *card = create_panel(screen, 368, 220);
    lv_obj_set_pos(card, x, 136);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(color), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_BLUE_PALE), LV_STATE_PRESSED);
    lv_obj_add_event_cb(card, callback, LV_EVENT_CLICKED, state);

    lv_obj_t *badge = lv_obj_create(card);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 88, 88);
    lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_set_style_bg_color(badge, lv_color_hex(pale), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 24, 0);
    lv_obj_set_style_border_width(badge, 2, 0);
    lv_obj_set_style_border_color(badge, lv_color_hex(color), 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    add_badge_mark(badge, icon, color);

    lv_obj_t *heading = create_label(card, title, COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 344);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 134);
    lv_obj_t *text = create_label(card, detail, COLOR_MUTED);
    set_single_line_label(text, 344);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(text, LV_ALIGN_TOP_MID, 0, 174);
}

} // namespace

lv_obj_t *create_teacher_students_menu_screen(lv_obj_t *screen, TeacherStudentsMenuActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Alumnos", "Elige una herramienta");

    void *memory = lv_mem_alloc(sizeof(MenuState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) MenuState();
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    add_option(screen, 24, "ALU", "Gesti\xC3\xB3n de alumnos", "Altas, claves y avatares",
               COLOR_GREEN, COLOR_GREEN_PALE, click_event<TeacherStudentsMenuAction::MANAGE>, state);
    add_option(screen, 408, "NFC", "Vincular tarjetas NFC", "Una tarjeta por alumno",
               COLOR_BLUE, COLOR_BLUE_PALE, click_event<TeacherStudentsMenuAction::CARDS>, state);

    lv_obj_t *back = create_button(screen, "Regresar");
    lv_obj_set_size(back, 160, 44);
    lv_obj_set_pos(back, 24, 404);
    make_button_solid(back);
    lv_obj_add_event_cb(back, click_event<TeacherStudentsMenuAction::BACK>, LV_EVENT_CLICKED, state);

    start_student_idle_guard(screen, 196, 404, 316, idle_timeout, state);
    return screen;
}

} // namespace banco_ui
