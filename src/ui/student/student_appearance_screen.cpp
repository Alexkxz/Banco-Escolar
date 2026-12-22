#include "student_appearance_screen.h"

#include <new>

#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

struct AppearanceState {
    StudentAppearanceActions actions{nullptr, nullptr};
};

struct ActionContext {
    AppearanceState *state;
    StudentAppearanceAction action;
};

void fill_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
}

void send(AppearanceState *state, StudentAppearanceAction action)
{
    if (state != nullptr && state->actions.action != nullptr)
        state->actions.action(action, state->actions.context);
}

void action_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *context = static_cast<ActionContext *>(lv_event_get_user_data(event));
    if (context != nullptr) send(context->state, context->action);
}

void free_action_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *context = static_cast<ActionContext *>(lv_event_get_user_data(event));
    if (context != nullptr) { context->~ActionContext(); lv_mem_free(context); }
}

void attach_action(lv_obj_t *object, AppearanceState *state, StudentAppearanceAction action)
{
    void *memory = lv_mem_alloc(sizeof(ActionContext));
    if (memory == nullptr) return;
    auto *context = new (memory) ActionContext{state, action};
    lv_obj_add_event_cb(object, action_event, LV_EVENT_CLICKED, context);
    lv_obj_add_event_cb(object, free_action_event, LV_EVENT_DELETE, context);
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    send(static_cast<AppearanceState *>(lv_event_get_user_data(event)), StudentAppearanceAction::BACK);
}

void idle_timeout(void *context)
{
    send(static_cast<AppearanceState *>(context), StudentAppearanceAction::TIMEOUT);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<AppearanceState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~AppearanceState(); lv_mem_free(state); }
}

lv_obj_t *plain_box(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                    uint32_t color, lv_coord_t radius)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, w, h);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_style_bg_color(box, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(box, radius, 0);
    lv_obj_clear_flag(box, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return box;
}

// Miniatura de 96x72 con colores fijos del tema que representa (no los del tema activo).
void add_thumbnail(lv_obj_t *card, bool dark)
{
    const uint32_t background = dark ? 0x0F172A : 0xF4F7FB;
    const uint32_t surface = dark ? 0x1E293B : 0xFFFFFF;
    const uint32_t line = dark ? 0x64748B : 0xCBD5E1;
    lv_obj_t *frame = plain_box(card, 0, 0, 96, 72, background, 10);
    lv_obj_align(frame, LV_ALIGN_LEFT_MID, 16, 0);
    lv_obj_set_style_border_width(frame, 2, 0);
    lv_obj_set_style_border_color(frame, lv_color_hex(line), 0);
    plain_box(frame, 8, 8, 76, 10, 0x2563EB, 4);     // barra de título
    plain_box(frame, 8, 24, 76, 16, surface, 4);     // tarjeta
    plain_box(frame, 8, 46, 36, 12, 0xF59E0B, 4);    // botón dorado
    plain_box(frame, 48, 46, 36, 12, line, 4);       // botón neutro
}

void add_theme_card(lv_obj_t *screen, AppearanceState *state, bool dark, bool active, lv_coord_t x)
{
    lv_obj_t *card = create_button(screen, "");
    lv_obj_set_size(card, 368, 112);
    lv_obj_set_pos(card, x, 112);
    lv_obj_set_style_radius(card, 20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 0, LV_PART_MAIN);
    fill_button(card);
    lv_obj_set_style_border_width(card, active ? 4 : 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(active ? COLOR_GOLD : COLOR_BORDER), LV_PART_MAIN);
    add_thumbnail(card, dark);

    lv_obj_t *heading = create_label(card, dark ? "Oscuro" : "Claro", COLOR_NAVY);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 170);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 128, 28);
    lv_obj_t *detail = create_label(card, dark ? "Fondo oscuro" : "Fondo claro", COLOR_MUTED);
    set_single_line_label(detail, 170);
    lv_obj_align(detail, LV_ALIGN_TOP_LEFT, 128, 64);

    if (active) {
        lv_obj_t *badge = plain_box(card, 0, 0, 40, 40, COLOR_GOLD, LV_RADIUS_CIRCLE);
        lv_obj_align(badge, LV_ALIGN_RIGHT_MID, -14, 0);
        lv_obj_t *check = create_label(badge, LV_SYMBOL_OK, COLOR_BACKGROUND);
        lv_obj_set_style_text_font(check, &lv_font_montserrat_26, 0);
        lv_obj_center(check);
    }
    attach_action(card, state, dark ? StudentAppearanceAction::SET_DARK : StudentAppearanceAction::SET_LIGHT);
}

void add_look_button(lv_obj_t *screen, AppearanceState *state, const char *name, uint8_t look,
                     StudentAppearanceAction action, lv_coord_t x)
{
    lv_obj_t *button = create_button(screen, "");
    lv_obj_set_size(button, 240, 92);
    lv_obj_set_pos(button, x, 284);
    lv_obj_set_style_radius(button, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    fill_button(button);

    lv_obj_t *heading = create_label(button, name, COLOR_NAVY);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 216);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 12);

    const uint8_t shown = look >= 1 && look <= 5 ? look : 1;
    char text[32];
    lv_snprintf(text, sizeof(text), "Visualización %u / 5", static_cast<unsigned>(shown));
    lv_obj_t *detail = create_label(button, text, COLOR_MUTED);
    set_single_line_label(detail, 216);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(detail, LV_ALIGN_BOTTOM_MID, 0, -12);
    attach_action(button, state, action);
}

} // namespace

lv_obj_t *create_student_appearance_screen(lv_obj_t *screen, const StudentAppearanceInfo &info,
                                           StudentAppearanceActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Apariencia", "Toca para elegir cómo se ve");

    void *memory = lv_mem_alloc(sizeof(AppearanceState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) AppearanceState();
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    add_theme_card(screen, state, false, !info.dark, 24);
    add_theme_card(screen, state, true, info.dark, 408);

    lv_obj_t *graphs = create_label(screen, "Gráficas", COLOR_NAVY);
    lv_obj_set_style_text_font(graphs, ui_title_font(), 0);
    set_single_line_label(graphs, 400);
    lv_obj_align(graphs, LV_ALIGN_TOP_LEFT, 28, 242);

    add_look_button(screen, state, "Fluidez", info.look[0],
                    StudentAppearanceAction::NEXT_LOOK_FLUENCY, 24);
    add_look_button(screen, state, "Dictado", info.look[1],
                    StudentAppearanceAction::NEXT_LOOK_DICTATION, 280);
    add_look_button(screen, state, "Comprensión", info.look[2],
                    StudentAppearanceAction::NEXT_LOOK_COMPREHENSION, 536);

    lv_obj_t *back = create_button(screen, "Regresar");
    lv_obj_set_size(back, 160, 44);
    lv_obj_set_pos(back, 24, 400);
    lv_obj_set_style_pad_all(back, 0, LV_PART_MAIN);
    fill_button(back);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, state);

    start_student_idle_guard(screen, 196, 406, 330, idle_timeout, state);
    return screen;
}

} // namespace banco_ui
