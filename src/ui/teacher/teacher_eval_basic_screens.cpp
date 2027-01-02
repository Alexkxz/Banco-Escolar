#include "teacher_eval_basic_screens.h"

#include <new>
#include <stdio.h>
#include <string.h>

#include "../../services/activity_fields.h"
#include "../art/art_images.h"
#include "../shared/text_keyboard.h"
#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t RED_SOLID = 0xB91C1C;
constexpr uint32_t RED_PRESSED = 0x991B1B;

constexpr lv_coord_t ROW_H = 52;
constexpr lv_coord_t ROW_PITCH = 58;
constexpr size_t NAME_MAX_CHARS = 30;
constexpr size_t NAME_MAX_BYTES = EVAL_NAME_BYTES - 1;
constexpr size_t FIELD_MAX_CHARS = 36;  // campo formativo (activity_fields::NAME_BYTES = 40): "Saberes y pensamiento científico"
constexpr size_t FIELD_MAX_BYTES = 39;
// Nombres largos de campo formativo (hasta 36 caracteres) usan la letra normal para que quepan en una linea.
const lv_font_t *field_font(const char *text) { return text != nullptr && strlen(text) > 24 ? ui_body_font() : ui_title_font(); }

// ---------- Ayudas comunes ----------
lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                     uint32_t color, uint32_t pressed)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    return button;
}

void set_button_font(lv_obj_t *button, const lv_font_t *font)
{
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != nullptr) lv_obj_set_style_text_font(label, font, 0);
}

void set_enabled(lv_obj_t *button, bool enabled)
{
    if (button == nullptr) return;
    if (enabled) lv_obj_clear_state(button, LV_STATE_DISABLED);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
}

lv_obj_t *plain(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_pos(obj, x, y);
    lv_obj_clear_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return obj;
}

lv_obj_t *make_overlay(lv_obj_t *screen)
{
    lv_obj_t *overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(overlay);
    lv_obj_set_size(overlay, 800, 480);
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);  // absorbe toques
    return overlay;
}

// Ventana de confirmacion: devuelve el overlay (el llamador lo guarda y lo borra al cerrar).
lv_obj_t *build_confirm(lv_obj_t *screen, const char *title, const char *note, const char *yes_text,
                        lv_event_cb_t cancel_cb, lv_event_cb_t yes_cb, void *context)
{
    lv_obj_t *overlay = make_overlay(screen);
    lv_obj_t *window = create_panel(overlay, 560, 230);
    lv_obj_set_pos(window, 120, 120);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_RED), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_t *heading = create_label(window, title, COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    lv_obj_set_width(heading, 500);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_t *text = create_label(window, note, COLOR_MUTED);
    lv_obj_set_width(text, 500);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(text, LV_ALIGN_TOP_MID, 0, 86);
    lv_obj_t *cancel = add_button(window, "Cancelar", 30, 158, 240, 52, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_add_event_cb(cancel, cancel_cb, LV_EVENT_CLICKED, context);
    lv_obj_t *yes = add_button(window, yes_text, 290, 158, 240, 52, RED_SOLID, RED_PRESSED);
    lv_obj_add_event_cb(yes, yes_cb, LV_EVENT_CLICKED, context);
    return overlay;
}


// ====================================================================================================
// 2) Formulario de asignatura
// ====================================================================================================
struct FormState {
    EvalBasicFormActions actions{nullptr, nullptr};
    bool editing = false;
    bool acted = false;
    char name[EVAL_NAME_BYTES] = {};
    uint8_t color = 0;
    uint8_t icon = 0;
    lv_obj_t *icon_button = nullptr;  // muestra el icono elegido
    lv_obj_t *name_label = nullptr;
    lv_obj_t *swatch[EVAL_COLOR_COUNT] = {};
    lv_obj_t *tick[EVAL_COLOR_COUNT] = {};
    lv_obj_t *save = nullptr;
    lv_obj_t *overlay = nullptr;
    lv_obj_t *screen = nullptr;
    lv_obj_t *field_label = nullptr;
    const char *const *fields = nullptr;  // campos formativos disponibles (1-based al elegir)
    uint8_t field_count = 0;
    uint8_t sel[EVAL_MAX_SUBJECT_FIELDS] = {};
    uint8_t sel_count = 0;
    uint8_t edit_number = 0;          // campo formativo que se esta editando (1-based)
    char edit_name[EVAL_NAME_BYTES] = {};
    int32_t activities = -1;
    uint16_t rubrics = 0;
    void (*delete_report)(bool confirmed, int32_t activities, uint16_t rubrics, void *context) = nullptr;
};

void form_open_picker(FormState *s);
void form_open_edit(FormState *s);

void form_send(FormState *s, EvalBasicFormAction action, bool with_data)
{
    if (s == nullptr || s->actions.action == nullptr) return;
    s->actions.action(action, with_data ? s->name : nullptr, with_data ? s->color : 0, with_data ? s->icon : 0,
                      with_data ? s->sel : nullptr,
                      with_data ? s->sel_count : static_cast<uint8_t>(0), s->actions.context);
}

void form_paint_icon_button(FormState *s);

void form_refresh(FormState *s)
{
    const bool has_name = s->name[0] != '\0';
    lv_label_set_text(s->name_label, has_name ? s->name : "Toca \"Cambiar\" para escribir");
    lv_obj_set_style_text_color(s->name_label, lv_color_hex(has_name ? COLOR_TEXT : COLOR_MUTED), 0);
    set_enabled(s->save, has_name);
    if (s->icon_button != nullptr) form_paint_icon_button(s);
    for (uint8_t i = 0; i < EVAL_COLOR_COUNT; ++i) {
        const bool on = s->color == i;
        lv_obj_set_style_border_width(s->swatch[i], on ? 4 : 1, 0);
        lv_obj_set_style_border_color(s->swatch[i], lv_color_hex(on ? COLOR_TEXT : COLOR_BORDER), 0);
        lv_obj_set_style_opa(s->tick[i], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    char summary[192];
    summary[0] = '\0';
    size_t used = 0;
    for (uint8_t i = 0; i < s->sel_count; ++i) {
        if (s->sel[i] < 1 || s->sel[i] > s->field_count || s->fields == nullptr) continue;
        const int written = snprintf(summary + used, sizeof(summary) - used, "%s%s", used > 0 ? ", " : "", s->fields[s->sel[i] - 1]);
        if (written < 0 || static_cast<size_t>(written) >= sizeof(summary) - used) break;
        used += static_cast<size_t>(written);
    }
    const bool any = summary[0] != '\0';
    lv_label_set_text(s->field_label, any ? summary : "Sin campo asignado: toca Campos");
    lv_obj_set_style_text_color(s->field_label, lv_color_hex(any ? COLOR_TEXT : COLOR_MUTED), 0);
}

bool form_has_field(const FormState *s, uint8_t number)
{
    for (uint8_t i = 0; i < s->sel_count; ++i) if (s->sel[i] == number) return true;
    return false;
}

void form_paint_field_row(lv_obj_t *row, bool on)
{
    lv_obj_set_style_border_width(row, on ? 3 : 1, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(on ? COLOR_BLUE : COLOR_BORDER), 0);
    lv_obj_set_style_opa(lv_obj_get_child(row, 0), on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

void form_field_toggle_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    lv_obj_t *row = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || row == nullptr) return;
    const uint8_t number = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(row)));
    if (form_has_field(s, number)) {
        uint8_t kept = 0;
        for (uint8_t i = 0; i < s->sel_count; ++i) if (s->sel[i] != number) s->sel[kept++] = s->sel[i];
        s->sel_count = kept;
    } else if (s->sel_count < EVAL_MAX_SUBJECT_FIELDS) {
        s->sel[s->sel_count++] = number;
    }
    form_paint_field_row(row, form_has_field(s, number));
}

void form_field_close_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
    form_refresh(s);
}

// Quita de la seleccion los campos que ya no existen y refresca la lista que ve la pantalla.
void form_sync_fields(FormState *s)
{
    s->field_count = activity_fields::count();
    uint8_t kept = 0;
    for (uint8_t i = 0; i < s->sel_count; ++i) if (activity_fields::is_active(s->sel[i])) s->sel[kept++] = s->sel[i];
    s->sel_count = kept;
}

void form_close_overlay(FormState *s)
{
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
}

void form_field_new_accepted(const char *text, void *context)
{
    auto *s = static_cast<FormState *>(context);
    s->overlay = nullptr;  // el teclado se borra solo
    if (text != nullptr) {
        const int number = activity_fields::add(text);
        form_sync_fields(s);
        if (number > 0 && !form_has_field(s, static_cast<uint8_t>(number)) && s->sel_count < EVAL_MAX_SUBJECT_FIELDS)
            s->sel[s->sel_count++] = static_cast<uint8_t>(number);  // el campo nuevo queda elegido
    }
    form_open_picker(s);
}

void form_field_new_cancelled(void *context)
{
    auto *s = static_cast<FormState *>(context);
    s->overlay = nullptr;
    form_open_picker(s);
}

void form_field_new_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    form_close_overlay(s);
    const TextKeyboardConfig config = {"", FIELD_MAX_CHARS, FIELD_MAX_BYTES, false,
                                       form_field_new_accepted, form_field_new_cancelled, s};
    s->overlay = open_text_keyboard(s->screen, config);
}

void form_field_edit_open_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    lv_obj_t *button = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || button == nullptr) return;
    s->edit_number = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(button)));
    const char *name = activity_fields::name_of(s->edit_number);
    if (name == nullptr) return;
    snprintf(s->edit_name, sizeof(s->edit_name), "%s", name);
    form_open_edit(s);
}

void form_field_edit_back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    s->edit_number = 0;
    form_open_picker(s);
}

void form_field_edit_accept_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    const char *current = activity_fields::name_of(s->edit_number);
    if (current != nullptr && strcmp(current, s->edit_name) != 0) {
        if (activity_fields::rename(s->edit_number, s->edit_name)) {
            if (s->actions.fields_changed != nullptr) s->actions.fields_changed(s->actions.context);
        }
    }
    s->edit_number = 0;
    form_refresh(s);
    form_open_picker(s);
}

void form_field_edit_name_accepted(const char *text, void *context)
{
    auto *s = static_cast<FormState *>(context);
    s->overlay = nullptr;
    if (text != nullptr) snprintf(s->edit_name, sizeof(s->edit_name), "%s", text);
    form_open_edit(s);
}

void form_field_edit_name_cancelled(void *context)
{
    auto *s = static_cast<FormState *>(context);
    s->overlay = nullptr;
    form_open_edit(s);
}

void form_field_edit_change_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    form_close_overlay(s);
    const TextKeyboardConfig config = {s->edit_name, FIELD_MAX_CHARS, FIELD_MAX_BYTES, false,
                                       form_field_edit_name_accepted, form_field_edit_name_cancelled, s};
    s->overlay = open_text_keyboard(s->screen, config);
}

void form_field_delete_yes_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    if (activity_fields::remove(s->edit_number)) {
        form_sync_fields(s);
        if (s->actions.fields_changed != nullptr) s->actions.fields_changed(s->actions.context);
    }
    s->edit_number = 0;
    form_refresh(s);
    form_open_picker(s);
}

void form_field_delete_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    form_close_overlay(s);
    s->overlay = build_confirm(s->screen, "¿Eliminar este campo formativo?",
                               "Se quitará de todas las asignaturas que lo usan.", "Sí, eliminar",
                               form_field_edit_back_event, form_field_delete_yes_event, s);
}

// Ventana para renombrar o eliminar un campo formativo.
void form_open_edit(FormState *s)
{
    form_close_overlay(s);
    s->overlay = make_overlay(s->screen);
    lv_obj_t *window = create_panel(s->overlay, 560, 250);
    lv_obj_set_pos(window, 120, 115);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_t *title = create_label(window, "Editar campo formativo", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 24, 16);
    lv_obj_t *box = create_panel(window, 512, 52);
    lv_obj_set_pos(box, 24, 66);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_set_style_radius(box, 12, 0);
    lv_obj_t *name = create_label(box, s->edit_name, COLOR_TEXT);
    lv_obj_set_style_text_font(name, field_font(s->edit_name), 0);
    set_single_line_label(name, 360);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 16, 0);
    lv_obj_t *change = add_button(box, "Cambiar", 380, 6, 120, 40, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(change, form_field_edit_change_event, LV_EVENT_CLICKED, s);
    lv_obj_t *back = add_button(window, "Cancelar", 24, 170, 150, 52, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_add_event_cb(back, form_field_edit_back_event, LV_EVENT_CLICKED, s);
    lv_obj_t *remove = add_button(window, "Eliminar", 192, 170, 170, 52, RED_SOLID, RED_PRESSED);
    lv_obj_add_event_cb(remove, form_field_delete_event, LV_EVENT_CLICKED, s);
    lv_obj_t *accept = add_button(window, "Aceptar", 380, 170, 156, 52, GREEN_SOLID, GREEN_PRESSED);
    set_button_font(accept, ui_title_font());
    lv_obj_add_event_cb(accept, form_field_edit_accept_event, LV_EVENT_CLICKED, s);
}

// Ventana para elegir los campos formativos de la asignatura, crear nuevos y editar o eliminar los existentes.
void form_open_picker(FormState *s)
{
    form_close_overlay(s);
    form_sync_fields(s);
    s->overlay = make_overlay(s->screen);
    lv_obj_t *window = create_panel(s->overlay, 680, 370);
    lv_obj_set_pos(window, 60, 55);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_t *title = create_label(window, "Campos formativos", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 24, 14);
    lv_obj_t *hint = create_label(window, "Elige uno o varios (máximo 8)", COLOR_MUTED);
    set_single_line_label(hint, 400);
    lv_obj_set_pos(hint, 24, 52);
    lv_obj_t *add = add_button(window, "+ Nuevo campo", 464, 14, 192, 44, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_add_event_cb(add, form_field_new_event, LV_EVENT_CLICKED, s);
    set_enabled(add, s->field_count < activity_fields::MAX_FIELDS);
    lv_obj_t *list = lv_obj_create(window);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 632, 210);
    lv_obj_set_pos(list, 24, 84);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    uint8_t shown = 0;
    for (uint8_t i = 0; i < s->field_count; ++i) {
        if (s->fields[i] == nullptr || s->fields[i][0] == '\0') continue;  // campo borrado
        lv_obj_t *row = create_panel(list, 632, 46);
        lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(shown * 52));
        ++shown;
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(row, reinterpret_cast<void *>(static_cast<intptr_t>(i + 1)));
        lv_obj_add_event_cb(row, form_field_toggle_event, LV_EVENT_CLICKED, s);
        lv_obj_t *tick = create_label(row, LV_SYMBOL_OK, COLOR_BLUE);
        lv_obj_set_style_text_font(tick, &lv_font_montserrat_26, 0);
        lv_obj_align(tick, LV_ALIGN_LEFT_MID, 14, 0);
        lv_obj_t *name = create_label(row, s->fields[i], COLOR_TEXT);
        lv_obj_set_style_text_font(name, field_font(s->fields[i]), 0);
        set_single_line_label(name, 450);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 56, 0);
        lv_obj_t *edit = add_button(row, "Editar", 524, 5, 96, 36, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
        lv_obj_set_user_data(edit, reinterpret_cast<void *>(static_cast<intptr_t>(i + 1)));
        lv_obj_add_event_cb(edit, form_field_edit_open_event, LV_EVENT_CLICKED, s);
        form_paint_field_row(row, form_has_field(s, static_cast<uint8_t>(i + 1)));
    }
    if (shown == 0) {
        lv_obj_t *empty = create_label(list, "Aún no hay campos formativos. Toca + Nuevo campo para crear el primero.", COLOR_MUTED);
        lv_obj_set_width(empty, 600);
        lv_obj_set_pos(empty, 4, 8);
    }
    lv_obj_t *done = add_button(window, "Listo", 456, 306, 200, 52, GREEN_SOLID, GREEN_PRESSED);
    set_button_font(done, ui_title_font());
    lv_obj_add_event_cb(done, form_field_close_event, LV_EVENT_CLICKED, s);
}

void form_field_open_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    form_open_picker(s);
}

// ---- Icono de la asignatura: boton junto al nombre y cuadricula para elegir ----
void form_paint_icon_button(FormState *s)
{
    lv_obj_clean(s->icon_button);
    const EvalColor &color = eval_color(s->color < EVAL_COLOR_COUNT ? s->color : 0);
    lv_obj_set_style_bg_color(s->icon_button, lv_color_hex(color.vivid), 0);
    lv_obj_set_style_bg_opa(s->icon_button, LV_OPA_COVER, 0);
    const lv_img_dsc_t *image = eval_icon_image(s->icon);
    if (image != nullptr) {
        lv_obj_t *img = add_art_image(s->icon_button, image);
        lv_obj_set_style_img_recolor(img, lv_color_hex(color.on_vivid), 0);
        lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
    } else {
        lv_obj_t *text = create_label(s->icon_button, "Icono", color.on_vivid);
        lv_obj_center(text);
    }
}

void form_icon_close_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
}

void form_icon_pick_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    lv_obj_t *cell = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || cell == nullptr) return;
    s->icon = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(cell)));
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
    form_refresh(s);
}

void form_icon_open_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    s->overlay = make_overlay(s->screen);
    lv_obj_t *window = create_panel(s->overlay, 680, 400);
    lv_obj_set_pos(window, 60, 40);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_t *title = create_label(window, "Icono de la asignatura", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 24, 14);
    const EvalColor &color = eval_color(s->color < EVAL_COLOR_COUNT ? s->color : 0);
    for (uint8_t i = 0; i < EVAL_ICON_COUNT; ++i) {
        lv_obj_t *cell = lv_obj_create(window);
        lv_obj_remove_style_all(cell);
        lv_obj_set_size(cell, 72, 72);
        lv_obj_set_pos(cell, static_cast<lv_coord_t>(24 + (i % 8) * 80), static_cast<lv_coord_t>(58 + (i / 8) * 80));
        lv_obj_set_style_radius(cell, 16, 0);
        lv_obj_set_style_bg_color(cell, lv_color_hex(color.vivid), 0);
        lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, 0);
        const bool on = s->icon == i + 1;
        lv_obj_set_style_border_width(cell, on ? 4 : 0, 0);
        lv_obj_set_style_border_color(cell, lv_color_hex(COLOR_TEXT), 0);
        lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(cell, reinterpret_cast<void *>(static_cast<intptr_t>(i + 1)));
        lv_obj_add_event_cb(cell, form_icon_pick_event, LV_EVENT_CLICKED, s);
        lv_obj_t *img = add_art_image(cell, eval_icon_image(static_cast<uint8_t>(i + 1)));
        lv_obj_set_style_img_recolor(img, lv_color_hex(color.on_vivid), 0);
        lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
    }
    lv_obj_t *none = add_button(window, "Sin icono", 24, 336, 200, 48, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_set_user_data(none, reinterpret_cast<void *>(static_cast<intptr_t>(0)));
    lv_obj_add_event_cb(none, form_icon_pick_event, LV_EVENT_CLICKED, s);
    lv_obj_t *back = add_button(window, "Cancelar", 456, 336, 200, 48, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_add_event_cb(back, form_icon_close_event, LV_EVENT_CLICKED, s);
}

void form_name_accepted(const char *text, void *context)
{
    auto *s = static_cast<FormState *>(context);
    s->overlay = nullptr;  // el teclado se borra solo
    if (text == nullptr) return;
    snprintf(s->name, sizeof(s->name), "%s", text);
    form_refresh(s);
}

void form_name_cancelled(void *context) { static_cast<FormState *>(context)->overlay = nullptr; }

void form_change_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    const TextKeyboardConfig config = {s->name, NAME_MAX_CHARS, NAME_MAX_BYTES, false,
                                       form_name_accepted, form_name_cancelled, s};
    s->overlay = open_text_keyboard(s->screen, config);
}

void form_color_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    lv_obj_t *swatch = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || swatch == nullptr || s->overlay != nullptr) return;
    const intptr_t index = reinterpret_cast<intptr_t>(lv_obj_get_user_data(swatch));
    if (index < 0 || index >= EVAL_COLOR_COUNT) return;
    s->color = static_cast<uint8_t>(index);
    form_refresh(s);
}

void form_save_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr || s->acted || s->name[0] == '\0') return;
    s->acted = true;
    form_send(s, EvalBasicFormAction::SAVE, true);
}

void form_back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->overlay == nullptr) form_send(s, EvalBasicFormAction::BACK, false);
}

void form_cancel_confirm(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
}

void form_delete_confirmed(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->acted || s->activities != 0) return;
    s->acted = true;
    if (s->delete_report != nullptr) s->delete_report(true, s->activities, s->rubrics, s->actions.context);
    form_send(s, EvalBasicFormAction::DELETE_SUBJECT, false);
}

void form_delete_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    static char text[160];
    const long activities = static_cast<long>(s->activities);
    const unsigned rubrics = s->rubrics;
    if (activities < 0)
        snprintf(text, sizeof(text), "No se pudo comprobar. No se puede borrar.");
    else if (activities > 0)
        snprintf(text, sizeof(text), "No se puede eliminar: tiene %ld %s y %u %s. Elimina primero sus actividades.",
                 activities, activities == 1 ? "actividad" : "actividades", rubrics, rubrics == 1 ? "rubro" : "rubros");
    else if (rubrics == 0)
        snprintf(text, sizeof(text), "Sin actividades ni rubros.");
    else if (rubrics == 1)
        snprintf(text, sizeof(text), "Sin actividades. Se borrar\xC3\xA1 tambi\xC3\xA9n su rubro.");
    else
        snprintf(text, sizeof(text), "Sin actividades. Se borrar\xC3\xA1n tambi\xC3\xA9n sus %u rubros.", rubrics);

    s->overlay = make_overlay(s->screen);
    lv_obj_t *window = create_panel(s->overlay, 600, 290);
    lv_obj_set_pos(window, 100, 95);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_RED), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_t *heading = create_label(window, "\xC2\xBF" "Eliminar esta asignatura?", COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_t *count = create_label(window, text, activities == 0 ? COLOR_TEXT : COLOR_GOLD);
    lv_obj_set_style_text_font(count, ui_title_font(), 0);
    lv_obj_set_width(count, 540);
    lv_obj_set_style_text_align(count, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(count, LV_ALIGN_TOP_MID, 0, 72);
    const bool allowed = activities == 0;
    lv_obj_t *cancel = add_button(window, allowed ? "Cancelar" : "Cerrar", allowed ? 40 : 180, 212, 240, 56,
                                  COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_add_event_cb(cancel, form_cancel_confirm, LV_EVENT_CLICKED, s);
    if (allowed) {
        lv_obj_t *yes = add_button(window, "S\xC3\xAD, eliminar", 320, 212, 240, 56, RED_SOLID, RED_PRESSED);
        lv_obj_add_event_cb(yes, form_delete_confirmed, LV_EVENT_CLICKED, s);
    }
    if (s->delete_report != nullptr) s->delete_report(false, s->activities, s->rubrics, s->actions.context);
}

void form_idle(void *context) { form_send(static_cast<FormState *>(context), EvalBasicFormAction::TIMEOUT, false); }

void form_free(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<FormState *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~FormState(); lv_mem_free(s); }
}

// ====================================================================================================
// 3) Rubros de una asignatura (lista fija de asignaturas, barra apilada del total y rubros)
// ====================================================================================================
constexpr uint8_t RUBRIC_ROWS = 3;
enum : intptr_t { R_PCT_M5 = 1, R_PCT_M1, R_PCT_P1, R_PCT_P5 };

lv_coord_t g_chip_x = 0;       // desplazamiento de la lista de asignaturas, para que no salte al elegir una

struct RubricsState {
    EvalBasicRubricsActions actions{nullptr, nullptr};
    int32_t (*usage)(uint16_t rubric_id, void *context) = nullptr;
    void (*delete_report)(uint16_t rubric_id, int32_t used, bool confirmed, void *context) = nullptr;
    uint16_t delete_id = 0;   // rubro de la ventana de borrar
    int32_t delete_used = -1;
    uint8_t subject_count = 0;
    uint8_t selected = 0;
    EvalRubric list[EVAL_MAX_RUBRICS] = {};
    uint8_t count = 0;
    uint8_t page = 0;
    uint8_t trimester = 0;
    lv_obj_t *screen = nullptr;
    lv_obj_t *rows = nullptr;
    lv_obj_t *chips = nullptr;
    lv_obj_t *sum_label = nullptr;
    lv_obj_t *stack = nullptr;        // vista C: barra apilada
    lv_obj_t *add = nullptr;
    lv_obj_t *prev = nullptr;
    lv_obj_t *next = nullptr;
    lv_obj_t *page_label = nullptr;
    // editor
    lv_obj_t *overlay = nullptr;      // editor o confirmacion
    lv_obj_t *keyboard = nullptr;
    lv_obj_t *ed_name = nullptr;
    lv_obj_t *ed_pct = nullptr;
    lv_obj_t *ed_slider = nullptr;
    lv_obj_t *ed_avail = nullptr;
    lv_obj_t *ed_swatch[EVAL_COLOR_COUNT] = {};
    lv_obj_t *ed_accept = nullptr;
    lv_obj_t *ed_kind = nullptr;      // boton "Vinculado a"
    lv_obj_t *kind_picker = nullptr;  // lista de tipos (dentro del overlay del editor)
    int edit_index = -1;              // -1 = rubro nuevo
    EvalRubric draft = {};
};

uint8_t rub_pages(const RubricsState *s)
{
    const uint8_t pages = static_cast<uint8_t>((s->count + RUBRIC_ROWS - 1) / RUBRIC_ROWS);
    return pages == 0 ? 1 : pages;
}

void rub_notify(RubricsState *s, EvalBasicRubricsAction action, uint8_t index = 0)
{
    if (s == nullptr || s->actions.action == nullptr) return;
    if (action == EvalBasicRubricsAction::SELECT_SUBJECT || action == EvalBasicRubricsAction::SELECT_TRIMESTER)
        s->actions.action(action, nullptr, index, s->actions.context);
    else if (action == EvalBasicRubricsAction::CHANGED)
        s->actions.action(action, s->list, s->count, s->actions.context);
    else
        s->actions.action(action, nullptr, 0, s->actions.context);
}

void rub_row_event(lv_event_t *event);

void style_slider(lv_obj_t *slider)
{
    lv_obj_set_style_bg_color(slider, lv_color_hex(COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0xEAB308), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0xF8FAFC), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 10, LV_PART_KNOB);
}

uint16_t rub_sum(const RubricsState *s)
{
    uint16_t sum = 0;
    for (uint8_t i = 0; i < s->count; ++i) sum = static_cast<uint16_t>(sum + s->list[i].percent);
    return sum;
}

// Texto y barra del total (100 % = verde, mas de 100 = rojo)
void rub_update_sum(RubricsState *s)
{
    const uint16_t sum = rub_sum(s);
    char text[32];
    snprintf(text, sizeof(text), "Total: %u %%", static_cast<unsigned>(sum));
    lv_label_set_text(s->sum_label, text);
    const uint32_t color = sum == 100 ? 0x22C55E : (sum > 100 ? 0xEF4444 : static_cast<uint32_t>(COLOR_GOLD));
    lv_obj_set_style_text_color(s->sum_label, lv_color_hex(color), 0);
}

void rub_fill(RubricsState *s)
{
    rub_update_sum(s);
    set_enabled(s->add, s->subject_count > 0 && s->count < EVAL_MAX_RUBRICS);

    lv_obj_clean(s->rows);
    if (s->stack != nullptr) {  // vista C: barra apilada, un tramo por rubro
        lv_obj_clean(s->stack);
        lv_coord_t x = 0;
        uint16_t acc = 0;
        for (uint8_t i = 0; i < s->count && acc < 100; ++i) {
            uint16_t part = s->list[i].percent;
            if (acc + part > 100) part = static_cast<uint16_t>(100 - acc);
            if (part == 0) continue;
            const lv_coord_t w = static_cast<lv_coord_t>((part * 526 + 50) / 100);
            lv_obj_t *seg = plain(s->stack, x, 0, w, 22);
            lv_obj_set_style_bg_color(seg, lv_color_hex(eval_color(s->list[i].color).vivid), 0);
            lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, 0);
            x = static_cast<lv_coord_t>(x + w);
            acc = static_cast<uint16_t>(acc + part);
        }
    }
    const uint8_t pages = rub_pages(s);
    if (s->page >= pages) s->page = static_cast<uint8_t>(pages - 1);
    if (s->count == 0) {
        lv_obj_t *empty = create_label(s->rows, s->subject_count == 0
                                           ? "Aún no tienes asignaturas. Toca + Asignatura para agregar la primera."
                                           : "Esta asignatura aún no tiene rubros. Toca + Rubro.", COLOR_MUTED);
        lv_obj_set_width(empty, 500);
        lv_obj_set_pos(empty, 8, 12);
    }
    char text[32];
    for (uint8_t slot = 0; slot < RUBRIC_ROWS; ++slot) {
        const uint8_t index = static_cast<uint8_t>(s->page * RUBRIC_ROWS + slot);
        if (index >= s->count) break;
        const intptr_t tag = static_cast<intptr_t>(index);
        snprintf(text, sizeof(text), "%u %%", static_cast<unsigned>(s->list[index].percent));
        const lv_coord_t width = 526;
        const lv_coord_t pitch = 58;
        lv_obj_t *row = create_panel(s->rows, width, 52);
        lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(slot * pitch));
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_radius(row, 14, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(row, reinterpret_cast<void *>(tag));
        lv_obj_add_event_cb(row, rub_row_event, LV_EVENT_CLICKED, s);
        lv_obj_t *name = create_label(row, s->list[index].name, COLOR_TEXT);
        lv_obj_set_style_text_font(name, ui_title_font(), 0);
        // punto de color (igual al tramo de la barra), nombre y porcentaje
        lv_obj_t *dot = plain(row, 16, 19, 14, 14);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(eval_color(s->list[index].color).vivid), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        set_single_line_label(name, 340);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 44, 0);
        lv_obj_t *pct = create_label(row, text, COLOR_GOLD);
        lv_obj_set_style_text_font(pct, ui_title_font(), 0);
        set_single_line_label(pct, 110);
        lv_obj_set_style_text_align(pct, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(pct, LV_ALIGN_RIGHT_MID, -20, 0);
    }
    snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->page + 1), static_cast<unsigned>(pages));
    lv_label_set_text(s->page_label, text);
    set_enabled(s->prev, s->page > 0);
    set_enabled(s->next, s->page + 1 < pages);
}

void rub_close_overlay(RubricsState *s)
{
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
    s->ed_name = s->ed_pct = s->ed_slider = s->ed_accept = s->ed_avail = s->ed_kind = s->kind_picker = nullptr;
    for (auto &w : s->ed_swatch) w = nullptr;
}

// Porcentaje que aun se puede repartir: 100 menos lo que suman los demas rubros.
uint8_t rub_available(const RubricsState *s)
{
    int others = rub_sum(s);
    if (s->edit_index >= 0 && s->edit_index < s->count) others -= s->list[s->edit_index].percent;
    return others >= 100 ? static_cast<uint8_t>(0) : static_cast<uint8_t>(100 - others);
}

void rub_refresh_editor(RubricsState *s)
{
    if (s->ed_name == nullptr) return;
    const uint8_t avail = rub_available(s);
    if (s->draft.percent > avail) s->draft.percent = avail;
    lv_slider_set_range(s->ed_slider, 0, avail > 0 ? avail : 1);
    char note[32];
    snprintf(note, sizeof(note), "Disponible: %u %%", static_cast<unsigned>(avail));
    lv_label_set_text(s->ed_avail, note);
    for (uint8_t i = 0; i < EVAL_COLOR_COUNT; ++i) {
        const bool on = s->draft.color == i;
        lv_obj_set_style_border_width(s->ed_swatch[i], on ? 4 : 1, 0);
        lv_obj_set_style_border_color(s->ed_swatch[i], lv_color_hex(on ? COLOR_TEXT : COLOR_BORDER), 0);
        lv_obj_set_style_opa(lv_obj_get_child(s->ed_swatch[i], 0), on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    const bool has_name = s->draft.name[0] != '\0';
    lv_label_set_text(s->ed_name, has_name ? s->draft.name : "Toca \"Cambiar\" para escribir");
    lv_obj_set_style_text_color(s->ed_name, lv_color_hex(has_name ? COLOR_TEXT : COLOR_MUTED), 0);
    char text[16];
    snprintf(text, sizeof(text), "%u %%", static_cast<unsigned>(s->draft.percent));
    lv_label_set_text(s->ed_pct, text);
    lv_slider_set_value(s->ed_slider, s->draft.percent, LV_ANIM_OFF);
    if (s->ed_kind != nullptr) lv_label_set_text(lv_obj_get_child(s->ed_kind, 0), eval_kind_name(s->draft.kind));
    set_enabled(s->ed_accept, has_name);
}

// ---- Tipo de rubro ("Vinculado a"): lista para elegir a que dato corresponde ----
bool rub_kind_used(const RubricsState *s, uint8_t kind)
{
    if (kind == 0) return false;
    for (uint8_t i = 0; i < s->count; ++i)
        if (static_cast<int>(i) != s->edit_index && s->list[i].kind == kind) return true;
    return false;
}

void rub_kind_pick_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    lv_obj_t *row = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || row == nullptr || s->kind_picker == nullptr) return;
    const uint8_t kind = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(row)));
    if (rub_kind_used(s, kind)) return;
    // Si el nombre estaba vacio o era el del tipo anterior, el nombre pasa a ser el del tipo nuevo.
    const bool follow = s->draft.name[0] == '\0' || strcmp(s->draft.name, eval_kind_name(s->draft.kind)) == 0;
    s->draft.kind = kind;
    if (follow && kind != 0) snprintf(s->draft.name, sizeof(s->draft.name), "%s", eval_kind_name(kind));
    lv_obj_del(s->kind_picker);
    s->kind_picker = nullptr;
    rub_refresh_editor(s);
}

void rub_kind_cancel_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->kind_picker == nullptr) return;
    lv_obj_del(s->kind_picker);
    s->kind_picker = nullptr;
}

void rub_kind_open_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay == nullptr || s->kind_picker != nullptr) return;
    s->kind_picker = make_overlay(s->overlay);
    lv_obj_t *window = create_panel(s->kind_picker, 600, 400);
    lv_obj_set_pos(window, 100, 40);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_t *title = create_label(window, "Vinculado a", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 24, 12);
    lv_obj_t *hint = create_label(window, "Sigue siendo el mismo rubro aunque cambie de nombre.", COLOR_MUTED);
    set_single_line_label(hint, 552);
    lv_obj_set_pos(hint, 24, 48);
    for (uint8_t kind = 0; kind < EVAL_KIND_COUNT; ++kind) {
        const bool used = rub_kind_used(s, kind);
        const bool current = s->draft.kind == kind;
        lv_obj_t *row = create_panel(window, 552, 36);
        lv_obj_set_pos(row, 24, static_cast<lv_coord_t>(80 + kind * 40));
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_border_width(row, current ? 3 : 1, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(current ? COLOR_BLUE : COLOR_BORDER), 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(row, reinterpret_cast<void *>(static_cast<intptr_t>(kind)));
        lv_obj_add_event_cb(row, rub_kind_pick_event, LV_EVENT_CLICKED, s);
        lv_obj_t *name = create_label(row, eval_kind_name(kind), used ? COLOR_MUTED : COLOR_TEXT);
        set_single_line_label(name, 360);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 16, 0);
        if (used) {
            lv_obj_t *note = create_label(row, "ya en uso", COLOR_MUTED);
            lv_obj_align(note, LV_ALIGN_RIGHT_MID, -16, 0);
        } else if (current) {
            lv_obj_t *tick = create_label(row, LV_SYMBOL_OK, COLOR_BLUE);
            lv_obj_align(tick, LV_ALIGN_RIGHT_MID, -16, 0);
        }
    }
    lv_obj_t *back = add_button(window, "Cancelar", 404, 342, 172, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_add_event_cb(back, rub_kind_cancel_event, LV_EVENT_CLICKED, s);
}

void rub_name_accepted(const char *text, void *context)
{
    auto *s = static_cast<RubricsState *>(context);
    s->keyboard = nullptr;
    if (text == nullptr) return;
    snprintf(s->draft.name, sizeof(s->draft.name), "%s", text);
    rub_refresh_editor(s);
}

void rub_name_cancelled(void *context) { static_cast<RubricsState *>(context)->keyboard = nullptr; }

void rub_change_name_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->keyboard != nullptr) return;
    const TextKeyboardConfig config = {s->draft.name, NAME_MAX_CHARS, NAME_MAX_BYTES, false,
                                       rub_name_accepted, rub_name_cancelled, s};
    s->keyboard = open_text_keyboard(s->screen, config);
}

void rub_pct_event(lv_event_t *event)
{
    if (event == nullptr) return;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_LONG_PRESSED_REPEAT) return;
    auto *s = static_cast<RubricsState *>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->keyboard != nullptr) return;
    int value = s->draft.percent;
    switch (reinterpret_cast<intptr_t>(lv_event_get_user_data(event))) {
    case R_PCT_M5: value -= 5; break;
    case R_PCT_M1: value -= 1; break;
    case R_PCT_P1: value += 1; break;
    case R_PCT_P5: value += 5; break;
    default: break;
    }
    if (value < 0) value = 0;
    if (value > rub_available(s)) value = rub_available(s);
    s->draft.percent = static_cast<uint8_t>(value);
    rub_refresh_editor(s);
}

void rub_ed_slider_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    lv_obj_t *slider = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || slider == nullptr || s->ed_pct == nullptr) return;
    s->draft.percent = static_cast<uint8_t>(lv_slider_get_value(slider));
    rub_refresh_editor(s);
}

void rub_ed_color_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    lv_obj_t *swatch = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || swatch == nullptr || s->keyboard != nullptr) return;
    const intptr_t index = reinterpret_cast<intptr_t>(lv_obj_get_user_data(swatch));
    if (index < 0 || index >= EVAL_COLOR_COUNT) return;
    s->draft.color = static_cast<uint8_t>(index);
    rub_refresh_editor(s);
}

void rub_cancel_overlay_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->keyboard == nullptr) rub_close_overlay(s);
}

void rub_accept_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->keyboard != nullptr || s->draft.name[0] == '\0') return;
    if (s->edit_index >= 0 && s->edit_index < s->count) {
        s->list[s->edit_index].percent = s->draft.percent;
        s->list[s->edit_index].color = s->draft.color;
        s->list[s->edit_index].kind = s->draft.kind;
        memcpy(s->list[s->edit_index].name, s->draft.name, sizeof(s->draft.name));
    } else if (s->count < EVAL_MAX_RUBRICS) {
        s->draft.scale = EvalScale::COUNT;
        s->list[s->count++] = s->draft;
        s->page = static_cast<uint8_t>((s->count - 1) / RUBRIC_ROWS);
    }
    rub_close_overlay(s);
    rub_fill(s);
    rub_notify(s, EvalBasicRubricsAction::CHANGED);
}

void rub_delete_confirmed(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->delete_used < 0) return;
    if (s->delete_report != nullptr) s->delete_report(s->delete_id, s->delete_used, true, s->actions.context);
    if (s->edit_index >= 0 && s->edit_index < s->count) {
        for (uint8_t i = static_cast<uint8_t>(s->edit_index); i + 1 < s->count; ++i) s->list[i] = s->list[i + 1];
        memset(&s->list[--s->count], 0, sizeof(EvalRubric));
    }
    rub_close_overlay(s);
    rub_fill(s);
    rub_notify(s, EvalBasicRubricsAction::CHANGED);
}

void rub_cancel_confirm_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s != nullptr) rub_close_overlay(s);
}

// Ventana de borrar rubro: la cantidad va destacada; sin poder contarla no se ofrece borrar.
lv_obj_t *build_rubric_delete(RubricsState *s)
{
    static char warning[128];
    const long used = static_cast<long>(s->delete_used);
    if (used < 0)
        snprintf(warning, sizeof(warning), "No se pudo comprobar cu\xC3\xA1ntas actividades usan este rubro. No se puede borrar.");
    else if (used == 0)
        snprintf(warning, sizeof(warning), "Ninguna actividad usa este rubro");
    else if (used == 1)
        snprintf(warning, sizeof(warning), "1 actividad usa este rubro y quedar\xC3\xA1 Sin rubro");
    else
        snprintf(warning, sizeof(warning), "%ld actividades usan este rubro y quedar\xC3\xA1n Sin rubro", used);

    lv_obj_t *overlay = make_overlay(s->screen);
    lv_obj_t *window = create_panel(overlay, 600, 290);
    lv_obj_set_pos(window, 100, 95);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_RED), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_t *heading = create_label(window, "\xC2\xBF" "Eliminar este rubro?", COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_t *count = create_label(window, warning, used == 0 ? COLOR_TEXT : COLOR_GOLD);
    lv_obj_set_style_text_font(count, ui_title_font(), 0);
    lv_obj_set_width(count, 540);
    lv_obj_set_style_text_align(count, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(count, LV_ALIGN_TOP_MID, 0, 88);
    lv_obj_t *cancel = add_button(window, used < 0 ? "Cerrar" : "Cancelar", used < 0 ? 180 : 40, 204, 240, 56,
                                  COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_add_event_cb(cancel, rub_cancel_confirm_event, LV_EVENT_CLICKED, s);
    if (used >= 0) {
        lv_obj_t *yes = add_button(window, "S\xC3\xAD, eliminar", 320, 204, 240, 56, RED_SOLID, RED_PRESSED);
        lv_obj_add_event_cb(yes, rub_delete_confirmed, LV_EVENT_CLICKED, s);
    }
    return overlay;
}

void rub_delete_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->keyboard != nullptr) return;
    const bool valid = s->edit_index >= 0 && s->edit_index < s->count;
    s->delete_id = valid ? s->list[s->edit_index].id : 0;
    s->delete_used = valid && s->usage != nullptr ? s->usage(s->delete_id, s->actions.context) : -1;
    lv_obj_del(s->overlay);  // cierra el editor y abre la confirmacion
    s->overlay = nullptr;
    s->ed_name = s->ed_pct = s->ed_slider = s->ed_accept = s->ed_avail = s->ed_kind = s->kind_picker = nullptr;
    for (auto &w : s->ed_swatch) w = nullptr;
    s->overlay = build_rubric_delete(s);
    if (s->delete_report != nullptr) s->delete_report(s->delete_id, s->delete_used, false, s->actions.context);
}

lv_obj_t *code_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w, intptr_t id,
                      RubricsState *s)
{
    lv_obj_t *button = add_button(parent, text, x, y, w, 52, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    set_button_font(button, ui_title_font());
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, rub_pct_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(id));
    lv_obj_add_event_cb(button, rub_pct_event, LV_EVENT_LONG_PRESSED_REPEAT, reinterpret_cast<void *>(id));
    return button;
}

void rub_open_editor(RubricsState *s, int index)
{
    if (s->overlay != nullptr || s->keyboard != nullptr) return;
    s->edit_index = index;
    memset(&s->draft, 0, sizeof(s->draft));
    if (index >= 0 && index < s->count) s->draft = s->list[index];
    else {
        s->draft.percent = 10;
        s->draft.color = static_cast<uint8_t>(s->count % EVAL_COLOR_COUNT);
    }

    s->overlay = make_overlay(s->screen);
    lv_obj_t *window = create_panel(s->overlay, 680, 428);
    lv_obj_set_pos(window, 60, 26);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(window, 2, 0);

    lv_obj_t *title = create_label(window, index >= 0 ? "Editar rubro" : "Rubro nuevo", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 24, 14);

    lv_obj_t *field = create_panel(window, 632, 56);
    lv_obj_set_pos(field, 24, 56);
    lv_obj_set_style_pad_all(field, 0, 0);
    lv_obj_set_style_radius(field, 14, 0);
    lv_obj_set_style_border_color(field, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(field, 2, 0);
    s->ed_name = create_label(field, "", COLOR_TEXT);
    lv_obj_set_style_text_font(s->ed_name, ui_title_font(), 0);
    set_single_line_label(s->ed_name, 440);
    lv_obj_align(s->ed_name, LV_ALIGN_LEFT_MID, 16, 0);
    lv_obj_t *change = add_button(field, "Cambiar", 476, 6, 140, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(change, rub_change_name_event, LV_EVENT_CLICKED, s);

    lv_obj_t *kind_caption = create_label(window, "Vinculado a", COLOR_MUTED);
    set_single_line_label(kind_caption, 160);
    lv_obj_set_pos(kind_caption, 28, 134);
    s->ed_kind = add_button(window, "", 196, 124, 460, 40, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(s->ed_kind, rub_kind_open_event, LV_EVENT_CLICKED, s);

    s->ed_pct = create_label(window, "", COLOR_GOLD);
    lv_obj_set_style_text_font(s->ed_pct, ui_large_font(), 0);
    lv_obj_set_width(s->ed_pct, 632);
    lv_obj_set_style_text_align(s->ed_pct, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->ed_pct, 24, 174);
    s->ed_avail = create_label(window, "", COLOR_MUTED);
    lv_obj_set_width(s->ed_avail, 200);
    lv_obj_set_style_text_align(s->ed_avail, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(s->ed_avail, 456, 186);
    code_button(window, "-", 24, 218, 80, R_PCT_M1, s);
    s->ed_slider = lv_slider_create(window);
    lv_obj_set_size(s->ed_slider, 420, 16);
    lv_obj_set_pos(s->ed_slider, 130, 236);
    lv_slider_set_range(s->ed_slider, 0, 100);
    style_slider(s->ed_slider);
    lv_obj_add_event_cb(s->ed_slider, rub_ed_slider_event, LV_EVENT_VALUE_CHANGED, s);
    code_button(window, "+", 576, 218, 80, R_PCT_P1, s);
    for (uint8_t i = 0; i < EVAL_COLOR_COUNT; ++i) {  // color del rubro en la barra
        lv_obj_t *swatch = lv_obj_create(window);
        lv_obj_remove_style_all(swatch);
        lv_obj_set_size(swatch, 70, 40);
        lv_obj_set_pos(swatch, static_cast<lv_coord_t>(24 + i * 80), 282);
        lv_obj_set_style_radius(swatch, 12, 0);
        lv_obj_set_style_bg_color(swatch, lv_color_hex(eval_color(i).vivid), 0);
        lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, 0);
        lv_obj_clear_flag(swatch, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(swatch, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(swatch, reinterpret_cast<void *>(static_cast<intptr_t>(i)));
        lv_obj_add_event_cb(swatch, rub_ed_color_event, LV_EVENT_CLICKED, s);
        lv_obj_t *tick = create_label(swatch, LV_SYMBOL_OK, eval_color(i).on_vivid);
        lv_obj_set_style_text_font(tick, &lv_font_montserrat_26, 0);
        lv_obj_center(tick);
        s->ed_swatch[i] = swatch;
    }

    lv_obj_t *cancel = add_button(window, "Cancelar", 24, 352, 170, 52, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_add_event_cb(cancel, rub_cancel_overlay_event, LV_EVENT_CLICKED, s);
    if (index >= 0) {
        lv_obj_t *del = add_button(window, "Eliminar rubro", 214, 352, 220, 52, RED_SOLID, RED_PRESSED);
        lv_obj_add_event_cb(del, rub_delete_event, LV_EVENT_CLICKED, s);
    }
    s->ed_accept = add_button(window, "Aceptar", 456, 352, 200, 52, GREEN_SOLID, GREEN_PRESSED);
    set_button_font(s->ed_accept, ui_title_font());
    lv_obj_add_event_cb(s->ed_accept, rub_accept_event, LV_EVENT_CLICKED, s);
    rub_refresh_editor(s);
}

void rub_row_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    lv_obj_t *row = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || row == nullptr) return;
    rub_open_editor(s, static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(row))));
}

void rub_add_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->count < EVAL_MAX_RUBRICS) rub_open_editor(s, -1);
}

void rub_page_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    lv_obj_t *button = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || s->overlay != nullptr) return;
    if (button == s->prev && s->page > 0) --s->page;
    else if (button == s->next && s->page + 1 < rub_pages(s)) ++s->page;
    rub_fill(s);
}

void rub_back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->overlay == nullptr && s->keyboard == nullptr) rub_notify(s, EvalBasicRubricsAction::BACK);
}

void rub_edit_subject_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->overlay == nullptr && s->keyboard == nullptr) rub_notify(s, EvalBasicRubricsAction::EDIT_SUBJECT);
}

void rub_chip_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    lv_obj_t *chip = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || chip == nullptr || s->overlay != nullptr || s->keyboard != nullptr) return;
    const uint8_t index = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(chip)));
    if (s->chips != nullptr) g_chip_x = lv_obj_get_scroll_y(s->chips);
    if (index != s->selected) rub_notify(s, EvalBasicRubricsAction::SELECT_SUBJECT, index);
}

void rub_trimester_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    lv_obj_t *button = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || button == nullptr || s->overlay != nullptr || s->keyboard != nullptr) return;
    const uint8_t index = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(button)));
    if (s->chips != nullptr) g_chip_x = lv_obj_get_scroll_y(s->chips);
    if (index != s->trimester) rub_notify(s, EvalBasicRubricsAction::SELECT_TRIMESTER, index);
}

void rub_add_subject_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->overlay == nullptr && s->keyboard == nullptr) rub_notify(s, EvalBasicRubricsAction::ADD_SUBJECT);
}

void rub_idle(void *context) { rub_notify(static_cast<RubricsState *>(context), EvalBasicRubricsAction::TIMEOUT); }

void rub_free(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<RubricsState *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~RubricsState(); lv_mem_free(s); }
}

lv_obj_t *add_back_button(lv_obj_t *screen, lv_event_cb_t cb, void *context)
{
    lv_obj_t *back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_add_event_cb(back, cb, LV_EVENT_CLICKED, context);
    return back;
}

} // namespace

// ----------------------------------------------------------------------------------------------------
lv_obj_t *create_teacher_eval_basic_form_screen(lv_obj_t *screen, const EvalBasicFormInfo &info,
                                                EvalBasicFormActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    void *memory = lv_mem_alloc(sizeof(FormState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) FormState();
    s->actions = actions;
    s->editing = info.editing;
    s->screen = screen;
    s->color = info.color < EVAL_COLOR_COUNT ? info.color : 0;
    s->icon = info.icon <= EVAL_ICON_COUNT ? info.icon : 0;
    if (info.editing && info.name != nullptr) snprintf(s->name, sizeof(s->name), "%s", info.name);
    s->activities = info.activities;
    s->rubrics = info.rubrics;
    s->delete_report = info.delete_report;
    s->fields = info.fields;
    s->field_count = info.fields == nullptr ? 0 : info.field_count;
    if (info.selected != nullptr) {
        for (uint8_t i = 0; i < info.selected_count && s->sel_count < EVAL_MAX_SUBJECT_FIELDS; ++i)
            if (info.selected[i] >= 1 && info.selected[i] <= s->field_count) s->sel[s->sel_count++] = info.selected[i];
    }
    lv_obj_add_event_cb(screen, form_free, LV_EVENT_DELETE, s);

    create_page_heading(screen, info.editing ? "Editar asignatura" : "Nueva asignatura");
    if (info.editing) {
        lv_obj_t *del = add_button(screen, "Eliminar asignatura", 556, 48, 220, 40, RED_SOLID, RED_PRESSED);
        lv_obj_add_event_cb(del, form_delete_event, LV_EVENT_CLICKED, s);
    }
    lv_obj_t *caption = create_label(screen, "Nombre de la asignatura", COLOR_MUTED);
    set_single_line_label(caption, 400);
    lv_obj_set_pos(caption, 24, 96);
    lv_obj_t *field = create_panel(screen, 590, 64);
    lv_obj_set_pos(field, 24, 124);
    lv_obj_set_style_pad_all(field, 0, 0);
    lv_obj_set_style_radius(field, 16, 0);
    lv_obj_set_style_border_color(field, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(field, 2, 0);
    s->name_label = create_label(field, "", COLOR_TEXT);
    lv_obj_set_style_text_font(s->name_label, ui_title_font(), 0);
    set_single_line_label(s->name_label, 400);
    lv_obj_align(s->name_label, LV_ALIGN_LEFT_MID, 18, 0);
    lv_obj_t *change = add_button(field, "Cambiar", 428, 8, 144, 46, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(change, form_change_event, LV_EVENT_CLICKED, s);

    lv_obj_t *icon_caption = create_label(screen, "Icono", COLOR_MUTED);
    set_single_line_label(icon_caption, 140);
    lv_obj_set_pos(icon_caption, 636, 96);
    s->icon_button = lv_obj_create(screen);
    lv_obj_remove_style_all(s->icon_button);
    lv_obj_set_size(s->icon_button, 140, 64);
    lv_obj_set_pos(s->icon_button, 636, 124);
    lv_obj_set_style_radius(s->icon_button, 16, 0);
    lv_obj_set_style_border_color(s->icon_button, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(s->icon_button, 2, 0);
    lv_obj_clear_flag(s->icon_button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->icon_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s->icon_button, form_icon_open_event, LV_EVENT_CLICKED, s);

    lv_obj_t *color_caption = create_label(screen, "Color", COLOR_MUTED);
    set_single_line_label(color_caption, 200);
    lv_obj_set_pos(color_caption, 24, 212);
    for (uint8_t i = 0; i < EVAL_COLOR_COUNT; ++i) {
        const EvalColor &color = eval_color(i);
        lv_obj_t *swatch = lv_obj_create(screen);
        lv_obj_remove_style_all(swatch);
        lv_obj_set_size(swatch, 84, 52);
        lv_obj_set_pos(swatch, static_cast<lv_coord_t>(24 + i * 95), 238);
        lv_obj_set_style_radius(swatch, 16, 0);
        lv_obj_set_style_bg_color(swatch, lv_color_hex(color.vivid), 0);
        lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, 0);
        lv_obj_clear_flag(swatch, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(swatch, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(swatch, reinterpret_cast<void *>(static_cast<intptr_t>(i)));
        lv_obj_add_event_cb(swatch, form_color_event, LV_EVENT_CLICKED, s);
        lv_obj_t *tick = create_label(swatch, LV_SYMBOL_OK, color.on_vivid);
        lv_obj_set_style_text_font(tick, &lv_font_montserrat_26, 0);
        lv_obj_center(tick);
        s->swatch[i] = swatch;
        s->tick[i] = tick;
    }
    lv_obj_t *field_caption = create_label(screen, "Campos formativos", COLOR_MUTED);
    set_single_line_label(field_caption, 300);
    lv_obj_set_pos(field_caption, 24, 300);
    lv_obj_t *field_box = create_panel(screen, 752, 56);
    lv_obj_set_pos(field_box, 24, 326);
    lv_obj_set_style_pad_all(field_box, 0, 0);
    lv_obj_set_style_radius(field_box, 14, 0);
    s->field_label = create_label(field_box, "", COLOR_TEXT);
    set_single_line_label(s->field_label, 560);
    lv_obj_align(s->field_label, LV_ALIGN_LEFT_MID, 18, 0);
    lv_obj_t *choose = add_button(field_box, "Campos", 596, 6, 140, 44, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(choose, form_field_open_event, LV_EVENT_CLICKED, s);
    add_back_button(screen, form_back_event, s);
    s->save = add_button(screen, "Guardar", 556, 396, 220, 52, GREEN_SOLID, GREEN_PRESSED);
    set_button_font(s->save, ui_title_font());
    lv_obj_add_event_cb(s->save, form_save_event, LV_EVENT_CLICKED, s);
    form_refresh(s);
    start_idle_guard_with_limit(screen, 196, 404, 350, form_idle, s, CAPTURE_IDLE_LIMIT_MS, CAPTURE_IDLE_WARNING_MS);
    return screen;
}

lv_obj_t *create_teacher_eval_basic_rubrics_screen(lv_obj_t *screen, const EvalBasicRubricsInfo &info,
                                                   EvalBasicRubricsActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    void *memory = lv_mem_alloc(sizeof(RubricsState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) RubricsState();
    s->actions = actions;
    s->screen = screen;
    s->subject_count = info.subjects == nullptr ? 0 : (info.subject_count > EVAL_MAX_SUBJECTS ? EVAL_MAX_SUBJECTS : info.subject_count);
    s->selected = info.selected < s->subject_count ? info.selected : 0;
    s->usage = info.usage;
    s->delete_report = info.delete_report;
    s->count = info.rubrics == nullptr ? 0 : (info.count > EVAL_MAX_RUBRICS ? EVAL_MAX_RUBRICS : info.count);
    for (uint8_t i = 0; i < s->count; ++i) s->list[i] = info.rubrics[i];
    lv_obj_add_event_cb(screen, rub_free, LV_EVENT_DELETE, s);

    create_page_heading(screen, "Evaluación");
    s->trimester = info.trimester < EVAL_TRIMESTERS ? info.trimester : 0;
    for (uint8_t t = 0; t < EVAL_TRIMESTERS; ++t) {  // selector de trimestre
        static const char *const TRIM_TEXT[EVAL_TRIMESTERS] = {"Trimestre 1", "Trimestre 2", "Trimestre 3"};
        const bool on = t == s->trimester;
        lv_obj_t *tab = add_button(screen, TRIM_TEXT[t], static_cast<lv_coord_t>(176 + t * 124), 48, 118, 40,
                                   on ? BLUE_SOLID : COLOR_BUTTON_SECONDARY, on ? BLUE_PRESSED : COLOR_BUTTON_PRESSED);
        lv_obj_set_user_data(tab, reinterpret_cast<void *>(static_cast<intptr_t>(t)));
        lv_obj_add_event_cb(tab, rub_trimester_event, LV_EVENT_CLICKED, s);
    }
    lv_obj_t *add_subject = add_button(screen, "+ Asignatura", 556, 48, 220, 40, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_add_event_cb(add_subject, rub_add_subject_event, LV_EVENT_CLICKED, s);
    set_enabled(add_subject, s->subject_count < EVAL_MAX_SUBJECTS);

    auto subject_color = [&](uint8_t i) -> const EvalColor & {
        return eval_color(info.subjects[i].color < EVAL_COLOR_COUNT ? info.subjects[i].color : 0);
    };
    {
        // Lista fija de asignaturas a la izquierda; a la derecha, la asignatura elegida.
        s->chips = lv_obj_create(screen);
        lv_obj_remove_style_all(s->chips);
        lv_obj_set_size(s->chips, 210, 290);
        lv_obj_set_pos(s->chips, 24, 96);
        lv_obj_set_scroll_dir(s->chips, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(s->chips, LV_SCROLLBAR_MODE_OFF);
        for (uint8_t i = 0; i < s->subject_count; ++i) {
            const EvalColor &chip_color = subject_color(i);
            const bool active = i == s->selected;
            lv_obj_t *chip = lv_obj_create(s->chips);
            lv_obj_remove_style_all(chip);
            lv_obj_set_size(chip, 210, 50);
            lv_obj_set_pos(chip, 0, static_cast<lv_coord_t>(i * 56));
            lv_obj_set_style_radius(chip, 16, 0);
            lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(chip, lv_color_hex(active ? chip_color.vivid : static_cast<uint32_t>(COLOR_BUTTON_SECONDARY)), 0);
            lv_obj_set_style_border_width(chip, active ? 0 : 1, 0);
            lv_obj_set_style_border_color(chip, lv_color_hex(COLOR_BORDER), 0);
            lv_obj_clear_flag(chip, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SNAPPABLE));
            lv_obj_add_flag(chip, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(chip, reinterpret_cast<void *>(static_cast<intptr_t>(i)));
            lv_obj_add_event_cb(chip, rub_chip_event, LV_EVENT_CLICKED, s);
            const lv_img_dsc_t *chip_icon = eval_icon_image(info.subjects[i].icon);
            if (chip_icon != nullptr) {  // icono de la asignatura (blanco) teñido segun el estado de la ficha
                lv_obj_t *img = lv_img_create(chip);
                lv_img_set_src(img, chip_icon);
                lv_img_set_zoom(img, 128);  // 32 px
                lv_obj_set_pos(img, -12, -7);  // el zoom escala desde el centro del 64x64: el centro queda en (20, 25) de la ficha
                lv_obj_set_style_img_recolor(img, lv_color_hex(active ? chip_color.on_vivid : chip_color.vivid), 0);
                lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
                lv_obj_clear_flag(img, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
            } else if (!active) {
                lv_obj_t *dot = plain(chip, 14, 19, 12, 12);
                lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
                lv_obj_set_style_bg_color(dot, lv_color_hex(chip_color.vivid), 0);
                lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
            }
            lv_obj_t *label = create_label(chip, info.subjects[i].name != nullptr ? info.subjects[i].name : "",
                                           active ? chip_color.on_vivid : static_cast<uint32_t>(COLOR_TEXT));
            set_single_line_label(label, 160);
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_align(label, LV_ALIGN_CENTER, 12, 0);
        }
        if (s->subject_count > 0) {
            lv_obj_update_layout(s->chips);
            lv_coord_t y = g_chip_x;
            const lv_coord_t top = static_cast<lv_coord_t>(s->selected * 56);
            if (top < y) y = top;
            if (top + 50 > y + 290) y = static_cast<lv_coord_t>(top + 50 - 290);
            const lv_coord_t total = static_cast<lv_coord_t>(s->subject_count * 56 - 6);
            if (y > total - 290) y = static_cast<lv_coord_t>(total - 290);
            if (y < 0) y = 0;
            lv_obj_scroll_to_y(s->chips, y, LV_ANIM_OFF);
            g_chip_x = y;
        }
        if (s->subject_count > 0) {
            const EvalColor &chosen = subject_color(s->selected);
            lv_obj_t *title = create_label(screen, info.subjects[s->selected].name != nullptr ? info.subjects[s->selected].name : "",
                                           chosen.vivid);
            lv_obj_set_style_text_font(title, ui_large_font(), 0);
            set_single_line_label(title, 350);
            lv_obj_set_pos(title, 250, 94);
        }
        lv_obj_t *edit = add_button(screen, "Editar asignatura", 616, 96, 160, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        lv_obj_add_event_cb(edit, rub_edit_subject_event, LV_EVENT_CLICKED, s);
        set_enabled(edit, s->subject_count > 0);
        s->stack = plain(screen, 250, 144, 526, 22);
        lv_obj_set_style_radius(s->stack, 11, 0);
        lv_obj_set_style_clip_corner(s->stack, true, 0);
        lv_obj_set_style_bg_color(s->stack, lv_color_hex(COLOR_BUTTON_SECONDARY), 0);
        lv_obj_set_style_bg_opa(s->stack, LV_OPA_COVER, 0);
        s->sum_label = create_label(screen, "", COLOR_MUTED);
        set_single_line_label(s->sum_label, 300);
        lv_obj_set_pos(s->sum_label, 250, 176);
        s->add = add_button(screen, "+ Rubro", 616, 170, 160, 38, GREEN_SOLID, GREEN_PRESSED);
        s->rows = plain(screen, 250, 218, 526, 174);
    }
    lv_obj_add_event_cb(s->add, rub_add_event, LV_EVENT_CLICKED, s);

    add_back_button(screen, rub_back_event, s);
    s->prev = add_button(screen, LV_SYMBOL_LEFT, 552, 400, 72, 44, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    style_pager_button(s->prev);
    set_button_font(s->prev, &lv_font_montserrat_26);
    s->page_label = create_label(screen, "1 / 1", COLOR_MUTED);
    set_single_line_label(s->page_label, 72);
    lv_obj_set_style_text_align(s->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->page_label, 628, 412);
    s->next = add_button(screen, LV_SYMBOL_RIGHT, 704, 400, 72, 44, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    style_pager_button(s->next);
    set_button_font(s->next, &lv_font_montserrat_26);
    lv_obj_add_event_cb(s->prev, rub_page_event, LV_EVENT_CLICKED, s);
    lv_obj_add_event_cb(s->next, rub_page_event, LV_EVENT_CLICKED, s);
    rub_fill(s);
    start_idle_guard_with_limit(screen, 196, 404, 350, rub_idle, s, CAPTURE_IDLE_LIMIT_MS, CAPTURE_IDLE_WARNING_MS);
    return screen;
}

// ====================================================================================================
// 4) Inicio de Evaluacion (dos opciones) y 5) pantalla de campos formativos
namespace {

struct HubState {
    EvalHubActions actions{nullptr, nullptr};
    bool acted = false;
};

void hub_notify(HubState *s, EvalHubAction action)
{
    if (s == nullptr || s->actions.action == nullptr || s->acted) return;
    s->acted = true;
    s->actions.action(action, s->actions.context);
}

void hub_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<HubState *>(lv_event_get_user_data(event));
    lv_obj_t *card = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || card == nullptr) return;
    hub_notify(s, static_cast<EvalHubAction>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(card))));
}

void hub_back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    hub_notify(static_cast<HubState *>(lv_event_get_user_data(event)), EvalHubAction::BACK);
}

void hub_idle(void *context) { hub_notify(static_cast<HubState *>(context), EvalHubAction::TIMEOUT); }

void hub_free(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<HubState *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~HubState(); lv_mem_free(s); }
}

void hub_card(lv_obj_t *screen, HubState *s, lv_coord_t x, const lv_img_dsc_t *image, const char *title, const char *detail,
              uint32_t color, EvalHubAction action)
{
    lv_obj_t *card = create_panel(screen, 360, 250);
    lv_obj_set_pos(card, x, 110);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 22, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(color), 0);
    lv_obj_set_style_border_width(card, 3, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(card, reinterpret_cast<void *>(static_cast<intptr_t>(action)));
    lv_obj_add_event_cb(card, hub_event, LV_EVENT_CLICKED, s);
    lv_obj_t *badge = lv_obj_create(card);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 96, 96);
    lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 28);
    lv_obj_clear_flag(badge, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_t *img = add_art_image(badge, image);
    if (img != nullptr) lv_img_set_zoom(img, 384);  // 64 px -> 96 px
    lv_obj_t *name = create_label(card, title, COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_large_font(), 0);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    set_single_line_label(name, 330);
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 140);
    lv_obj_t *sub = create_label(card, detail, COLOR_MUTED);
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);
    set_single_line_label(sub, 330);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 192);
}

struct FieldsState {
    EvalFieldsActions actions{nullptr, nullptr, nullptr};
    bool acted = false;
    lv_obj_t *screen = nullptr;
    lv_obj_t *list = nullptr;
    lv_obj_t *add = nullptr;
    lv_obj_t *overlay = nullptr;
    uint8_t edit_number = 0;
    char edit_name[EVAL_NAME_BYTES] = {};
};

void fields_rebuild(FieldsState *s);
void fields_open_edit(FieldsState *s);

void fields_close_overlay(FieldsState *s)
{
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
}

void fields_new_accepted(const char *text, void *context)
{
    auto *s = static_cast<FieldsState *>(context);
    s->overlay = nullptr;  // el teclado se borra solo
    if (text != nullptr) activity_fields::add(text);
    fields_rebuild(s);
}

void fields_new_cancelled(void *context) { static_cast<FieldsState *>(context)->overlay = nullptr; }

void fields_new_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    const TextKeyboardConfig config = {"", FIELD_MAX_CHARS, FIELD_MAX_BYTES, false, fields_new_accepted,
                                       fields_new_cancelled, s};
    s->overlay = open_text_keyboard(s->screen, config);
}

void fields_edit_open_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    lv_obj_t *button = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (s == nullptr || button == nullptr || s->overlay != nullptr) return;
    s->edit_number = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(button)));
    const char *name = activity_fields::name_of(s->edit_number);
    if (name == nullptr) return;
    snprintf(s->edit_name, sizeof(s->edit_name), "%s", name);
    fields_open_edit(s);
}

void fields_edit_close_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    s->edit_number = 0;
    fields_close_overlay(s);
}

void fields_edit_accept_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    const char *current = activity_fields::name_of(s->edit_number);
    if (current != nullptr && strcmp(current, s->edit_name) != 0 && activity_fields::rename(s->edit_number, s->edit_name) &&
        s->actions.fields_changed != nullptr)
        s->actions.fields_changed(s->actions.context);
    s->edit_number = 0;
    fields_close_overlay(s);
    fields_rebuild(s);
}

void fields_edit_name_accepted(const char *text, void *context)
{
    auto *s = static_cast<FieldsState *>(context);
    s->overlay = nullptr;
    if (text != nullptr) snprintf(s->edit_name, sizeof(s->edit_name), "%s", text);
    fields_open_edit(s);
}

void fields_edit_name_cancelled(void *context)
{
    auto *s = static_cast<FieldsState *>(context);
    s->overlay = nullptr;
    fields_open_edit(s);
}

void fields_edit_change_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    fields_close_overlay(s);
    const TextKeyboardConfig config = {s->edit_name, FIELD_MAX_CHARS, FIELD_MAX_BYTES, false,
                                       fields_edit_name_accepted, fields_edit_name_cancelled, s};
    s->overlay = open_text_keyboard(s->screen, config);
}

void fields_delete_yes_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    if (activity_fields::remove(s->edit_number) && s->actions.fields_changed != nullptr)
        s->actions.fields_changed(s->actions.context);
    s->edit_number = 0;
    fields_close_overlay(s);
    fields_rebuild(s);
}

void fields_delete_cancel_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    fields_close_overlay(s);
    fields_open_edit(s);
}

void fields_delete_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    fields_close_overlay(s);
    s->overlay = build_confirm(s->screen, "¿Eliminar este campo formativo?",
                               "Las asignaturas que lo usan se quedan sin él (sin campo asignado).", "Sí, eliminar",
                               fields_delete_cancel_event, fields_delete_yes_event, s);
}

void fields_open_edit(FieldsState *s)
{
    fields_close_overlay(s);
    s->overlay = make_overlay(s->screen);
    lv_obj_t *window = create_panel(s->overlay, 560, 250);
    lv_obj_set_pos(window, 120, 115);
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_t *title = create_label(window, "Editar campo formativo", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_pos(title, 24, 16);
    lv_obj_t *box = create_panel(window, 512, 52);
    lv_obj_set_pos(box, 24, 66);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_set_style_radius(box, 12, 0);
    lv_obj_t *name = create_label(box, s->edit_name, COLOR_TEXT);
    lv_obj_set_style_text_font(name, field_font(s->edit_name), 0);
    set_single_line_label(name, 360);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 16, 0);
    lv_obj_t *change = add_button(box, "Cambiar", 380, 6, 120, 40, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(change, fields_edit_change_event, LV_EVENT_CLICKED, s);
    lv_obj_t *back = add_button(window, "Cancelar", 24, 170, 150, 52, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_add_event_cb(back, fields_edit_close_event, LV_EVENT_CLICKED, s);
    lv_obj_t *remove = add_button(window, "Eliminar", 192, 170, 170, 52, RED_SOLID, RED_PRESSED);
    lv_obj_add_event_cb(remove, fields_delete_event, LV_EVENT_CLICKED, s);
    lv_obj_t *accept = add_button(window, "Aceptar", 380, 170, 156, 52, GREEN_SOLID, GREEN_PRESSED);
    set_button_font(accept, ui_title_font());
    lv_obj_add_event_cb(accept, fields_edit_accept_event, LV_EVENT_CLICKED, s);
}

void fields_rebuild(FieldsState *s)
{
    lv_obj_clean(s->list);
    const uint8_t total = activity_fields::count();
    uint8_t shown = 0;
    for (uint8_t i = 0; i < total; ++i) {
        const char *text = activity_fields::name_of(static_cast<uint8_t>(i + 1));
        if (text == nullptr) continue;  // campo borrado
        lv_obj_t *row = create_panel(s->list, 752, 46);
        lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(shown * 52));
        ++shown;
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *name = create_label(row, text, COLOR_TEXT);
        lv_obj_set_style_text_font(name, field_font(text), 0);
        set_single_line_label(name, 600);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 18, 0);
        lv_obj_t *edit = add_button(row, "Editar", 636, 5, 100, 36, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
        lv_obj_set_user_data(edit, reinterpret_cast<void *>(static_cast<intptr_t>(i + 1)));
        lv_obj_add_event_cb(edit, fields_edit_open_event, LV_EVENT_CLICKED, s);
    }
    if (shown == 0) {
        lv_obj_t *empty = create_label(s->list, "Aún no hay campos formativos. Toca + Nuevo campo para crear el primero.", COLOR_MUTED);
        lv_obj_set_width(empty, 700);
        lv_obj_set_pos(empty, 4, 8);
    }
    set_enabled(s->add, total < activity_fields::MAX_FIELDS);
    lv_obj_scroll_to_y(s->list, 0, LV_ANIM_OFF);
}

void fields_back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr || s->acted || s->actions.action == nullptr) return;
    s->acted = true;
    s->actions.action(EvalFieldsAction::BACK, s->actions.context);
}

void fields_idle(void *context)
{
    auto *s = static_cast<FieldsState *>(context);
    if (s == nullptr || s->acted || s->actions.action == nullptr) return;
    s->acted = true;
    s->actions.action(EvalFieldsAction::TIMEOUT, s->actions.context);
}

void fields_free(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<FieldsState *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~FieldsState(); lv_mem_free(s); }
}

}  // namespace

lv_obj_t *create_teacher_eval_hub_screen(lv_obj_t *screen, const EvalHubInfo &info, EvalHubActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    void *memory = lv_mem_alloc(sizeof(HubState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) HubState();
    s->actions = actions;
    lv_obj_add_event_cb(screen, hub_free, LV_EVENT_DELETE, s);
    create_page_heading(screen, "Evaluación");
    char detail[48];
    lv_snprintf(detail, sizeof(detail), info.field_count == 1 ? "%u campo" : "%u campos", static_cast<unsigned>(info.field_count));
    hub_card(screen, s, 24, &art::icono_campos_formativos, "Campos formativos", detail, 0x7C3AED, EvalHubAction::OPEN_FIELDS);
    lv_snprintf(detail, sizeof(detail), info.subject_count == 1 ? "%u asignatura" : "%u asignaturas",
                static_cast<unsigned>(info.subject_count));
    hub_card(screen, s, 416, &art::icono_asignaturas, "Asignaturas", detail, 0x1D4ED8, EvalHubAction::OPEN_SUBJECTS);
    add_back_button(screen, hub_back_event, s);
    start_idle_guard_with_limit(screen, 196, 404, 350, hub_idle, s, CAPTURE_IDLE_LIMIT_MS, CAPTURE_IDLE_WARNING_MS);
    return screen;
}

lv_obj_t *create_teacher_eval_blocked_screen(lv_obj_t *screen, const char *message, EvalHubActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    void *memory = lv_mem_alloc(sizeof(HubState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) HubState();
    s->actions = actions;
    lv_obj_add_event_cb(screen, hub_free, LV_EVENT_DELETE, s);
    create_page_heading(screen, "Evaluación");
    lv_obj_t *text = create_label(screen, message, COLOR_GOLD);
    lv_obj_set_style_text_font(text, ui_title_font(), 0);
    lv_obj_set_width(text, 680);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(text, LV_ALIGN_CENTER, 0, -10);
    add_back_button(screen, hub_back_event, s);
    start_idle_guard_with_limit(screen, 196, 404, 350, hub_idle, s, CAPTURE_IDLE_LIMIT_MS, CAPTURE_IDLE_WARNING_MS);
    return screen;
}

lv_obj_t *create_teacher_eval_fields_screen(lv_obj_t *screen, EvalFieldsActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    void *memory = lv_mem_alloc(sizeof(FieldsState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) FieldsState();
    s->actions = actions;
    s->screen = screen;
    lv_obj_add_event_cb(screen, fields_free, LV_EVENT_DELETE, s);
    create_page_heading(screen, "Campos formativos");
    s->add = add_button(screen, "+ Nuevo campo", 556, 48, 220, 40, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_add_event_cb(s->add, fields_new_event, LV_EVENT_CLICKED, s);
    s->list = lv_obj_create(screen);
    lv_obj_remove_style_all(s->list);
    lv_obj_set_size(s->list, 752, 290);
    lv_obj_set_pos(s->list, 24, 96);
    lv_obj_set_scroll_dir(s->list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s->list, LV_SCROLLBAR_MODE_OFF);
    add_back_button(screen, fields_back_event, s);
    fields_rebuild(s);
    start_idle_guard_with_limit(screen, 196, 404, 350, fields_idle, s, CAPTURE_IDLE_LIMIT_MS, CAPTURE_IDLE_WARNING_MS);
    return screen;
}

} // namespace banco_ui
