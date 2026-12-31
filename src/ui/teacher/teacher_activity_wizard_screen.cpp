#include "teacher_activity_wizard_screen.h"

#include <new>
#include <stdio.h>
#include <string.h>

#include "../shared/text_keyboard.h"
#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"
#include "evaluation_model.h"
#include "rubric_picker.h"

namespace banco_ui {
namespace {

constexpr uint16_t MAX_STUDENTS = 255;  // ids de alumno uint8_t 1..255
constexpr uint8_t CELLS_PER_PAGE = 8;
constexpr uint8_t MAX_DIGITS = 4;
constexpr uint16_t MIN_MINUTES = 1;
constexpr uint16_t MAX_MINUTES = 120;
constexpr int MINUTE_JUMP = 5;  // the -5 / +5 buttons
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;

// El nombre cabe en el registro de la actividad (40 bytes con el fin de cadena).
constexpr size_t NAME_MAX_CHARS = 30;
constexpr size_t NAME_MAX_BYTES = 39;
constexpr uint8_t SUBJECTS_PER_PAGE = 3;
constexpr lv_coord_t SUBJECT_PAGE_W = 752;
constexpr uint8_t MAX_GRADES = 6;

enum class Kind : uint8_t { NONE, REWARD, CHARGE };

// Diseno elegido: tarjetas rellenas, barra de progreso arriba; el paso Monto usa el teclado a la izquierda.
constexpr bool g_style = true;

struct WizState {
    TeacherActivityWizardInfo info{};
    TeacherActivityWizardActions actions{nullptr, nullptr};
    uint8_t step = 1; // 1..4
    int16_t subject = -1;     // posicion en info.subjects; -1 = ninguna
    uint8_t subject_page = 0;
    bool by_grade = true;     // paso 3: por grado (true) o personalizado
    uint8_t grades[MAX_GRADES] = {0};  // grados que existen entre los alumnos (1..6), en orden
    uint8_t grade_total = 0;
    uint16_t student_total = 0;
    uint8_t selected[MAX_STUDENTS] = {0};
    bool timed = false;
    uint16_t minutes = 20;
    uint16_t page = 0;
    char digits[MAX_DIGITS + 1] = {0};

    lv_obj_t *indicator = nullptr;
    lv_obj_t *body = nullptr;
    lv_obj_t *back_button = nullptr;
    lv_obj_t *next_button = nullptr;
    lv_obj_t *overlay = nullptr;
    lv_obj_t *warning = nullptr;
    bool saved = false;
    char name[NAME_MAX_BYTES + 1] = {0};  // nombre opcional, escrito con "Cambiar"
    Kind kind = Kind::REWARD;    // todas las actividades nuevas son premio (el alumno gana)

    // paso 1 (asignatura)
    lv_obj_t *subj_scroll = nullptr;
    // paso 2 (detalles)
    lv_obj_t *name_label = nullptr;
    lv_obj_t *name_clear = nullptr;
    lv_obj_t *chip_untimed = nullptr;
    lv_obj_t *chip_timed = nullptr;
    lv_obj_t *minus = nullptr;
    lv_obj_t *plus = nullptr;
    lv_obj_t *minus_jump = nullptr;
    lv_obj_t *plus_jump = nullptr;
    lv_obj_t *minutes_panel = nullptr;
    lv_obj_t *minutes_number = nullptr;
    lv_obj_t *rubric_label = nullptr;
    int16_t link_subject = -1;  // asignatura para la que vale el vinculo de abajo
    uint8_t link_trimester = 0;
    uint8_t link_rubric = 0;
    // paso 3 (alumnos)
    lv_obj_t *mode_grade = nullptr;
    lv_obj_t *mode_custom = nullptr;
    lv_obj_t *grid = nullptr;
    lv_obj_t *counter = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *page_prev = nullptr;
    lv_obj_t *page_next = nullptr;
    lv_obj_t *cell[CELLS_PER_PAGE] = {nullptr};
    lv_obj_t *mark[CELLS_PER_PAGE] = {nullptr};
    // paso 4 (monto)
    lv_obj_t *pad_display = nullptr;
    lv_obj_t *sum_amount = nullptr;
    lv_obj_t *sum_total = nullptr;
};

void show_step(WizState *s);
void refresh_name(WizState *s);

const EvalColor &subject_color(const WizState *s, int index)
{
    const uint8_t color = s->info.subjects[index].color;
    return eval_color(color < EVAL_COLOR_COUNT ? color : 0);
}

// "Espanol 3": asignatura y numero de la actividad.
void title_text(const WizState *s, char *out, size_t size)
{
    if (s->subject < 0 || s->subject >= s->info.subject_count) { snprintf(out, size, "Actividad"); return; }
    const TeacherActivityWizardSubject &subject = s->info.subjects[s->subject];
    snprintf(out, size, "%s %u", subject.name != nullptr ? subject.name : "", static_cast<unsigned>(subject.next_number));
}

uint16_t selected_count(const WizState *s)
{
    uint16_t count = 0;
    for (uint16_t i = 0; i < s->student_total; ++i)
        if (s->selected[i] != 0) ++count;
    return count;
}

uint32_t amount_of(const WizState *s)
{
    uint32_t value = 0;
    for (const char *p = s->digits; *p != '\0'; ++p) value = value * 10 + static_cast<uint32_t>(*p - '0');
    return value;
}

uint16_t page_count(const WizState *s)
{
    return s->student_total == 0 ? 1
        : static_cast<uint16_t>((s->student_total + CELLS_PER_PAGE - 1) / CELLS_PER_PAGE);
}

void set_enabled(lv_obj_t *button, bool enabled)
{
    if (button == nullptr) return;
    if (enabled) lv_obj_clear_state(button, LV_STATE_DISABLED);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
}

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h, uint32_t color, uint32_t pressed)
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

void set_button_text(lv_obj_t *button, const char *text)
{
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != nullptr) lv_label_set_text(label, text);
}

void set_button_font(lv_obj_t *button, const lv_font_t *font)
{
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != nullptr) lv_obj_set_style_text_font(label, font, 0);
}

lv_obj_t *add_circle(lv_obj_t *parent, lv_coord_t size, uint32_t fill, uint32_t border)
{
    lv_obj_t *circle = lv_obj_create(parent);
    lv_obj_remove_style_all(circle);
    lv_obj_set_size(circle, size, size);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(circle, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(circle, 2, 0);
    lv_obj_set_style_border_color(circle, lv_color_hex(border), 0);
    lv_obj_clear_flag(circle, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return circle;
}

// ---- Navigation state ----
void update_nav(WizState *s)
{
    set_button_text(s->back_button, s->step == 1 ? "Regresar" : "Atr\xC3\xA1s");
    set_button_text(s->next_button, s->step == 4 ? "Guardar" : "Siguiente");
    lv_obj_set_style_bg_color(s->next_button,
        lv_color_hex(s->step == 4 ? GREEN_SOLID : BLUE_SOLID), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s->next_button,
        lv_color_hex(s->step == 4 ? GREEN_PRESSED : BLUE_PRESSED), LV_PART_MAIN | LV_STATE_PRESSED);
    bool ok = true;
    if (s->step == 1) ok = s->subject >= 0 && s->subject < s->info.subject_count;
    else if (s->step == 3) ok = selected_count(s) > 0;
    else if (s->step == 4) ok = amount_of(s) > 0;
    set_enabled(s->next_button, ok);
}

void build_indicator(WizState *s)
{
    static const char *const TITLES[4] = {"Asignatura", "Detalles", "Alumnos", "Monto"};
    lv_obj_clean(s->indicator);
    if (g_style) {  // Diseno B: "Paso N de 4", titulo y barra de progreso
        char text[24];
        lv_snprintf(text, sizeof(text), "Paso %u de 4", static_cast<unsigned>(s->step));
        lv_obj_t *step_label = create_label(s->indicator, text, COLOR_MUTED);
        set_single_line_label(step_label, 120);
        lv_obj_set_pos(step_label, 0, 6);
        lv_obj_t *title = create_label(s->indicator, TITLES[s->step - 1], COLOR_TEXT);
        lv_obj_set_style_text_font(title, ui_title_font(), 0);
        set_single_line_label(title, 400);
        lv_obj_set_pos(title, 130, 0);
        lv_obj_t *track = lv_obj_create(s->indicator);
        lv_obj_remove_style_all(track);
        lv_obj_set_size(track, 752, 8);
        lv_obj_set_pos(track, 0, 31);
        lv_obj_set_style_radius(track, 4, 0);
        lv_obj_set_style_bg_color(track, lv_color_hex(COLOR_BUTTON_SECONDARY), 0);
        lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
        lv_obj_clear_flag(track, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *fill = lv_obj_create(track);
        lv_obj_remove_style_all(fill);
        lv_obj_set_size(fill, static_cast<lv_coord_t>(752 * s->step / 4), 8);
        lv_obj_set_pos(fill, 0, 0);
        lv_obj_set_style_radius(fill, 4, 0);
        lv_obj_set_style_bg_color(fill, lv_color_hex(BLUE_SOLID), 0);
        lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
        lv_obj_clear_flag(fill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        return;
    }
    for (uint8_t i = 0; i < 4; ++i) {
        const uint8_t number = static_cast<uint8_t>(i + 1);
        const bool current = number == s->step;
        const bool done = number < s->step;
        const lv_coord_t x = static_cast<lv_coord_t>(i * 188);
        lv_obj_t *circle = add_circle(s->indicator, 36,
            current ? BLUE_SOLID : (done ? COLOR_GREEN_PALE : COLOR_SURFACE),
            current ? COLOR_BLUE : (done ? COLOR_GREEN : COLOR_BORDER));
        lv_obj_set_pos(circle, x, 2);
        if (done) {
            lv_obj_t *check = create_label(circle, LV_SYMBOL_OK, COLOR_GREEN);
            lv_obj_set_style_text_font(check, &lv_font_montserrat_16, 0);
            lv_obj_center(check);
        } else {
            char text[4];
            lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(number));
            lv_obj_t *num = create_label(circle, text, current ? COLOR_TEXT : COLOR_MUTED);
            lv_obj_set_style_text_font(num, ui_title_font(), 0);
            lv_obj_center(num);
        }
        lv_obj_t *label = create_label(s->indicator, TITLES[i],
                                       current ? COLOR_TEXT : COLOR_MUTED);
        set_single_line_label(label, 136);
        lv_obj_set_pos(label, static_cast<lv_coord_t>(x + 44), 11);
    }
}

// ---- Step 1 ----
void refresh_time(WizState *s)
{
    const bool timed = s->timed;
    lv_obj_set_style_bg_color(s->chip_untimed, lv_color_hex(!timed ? BLUE_SOLID : COLOR_BUTTON_SECONDARY),
                              LV_PART_MAIN);
    lv_obj_set_style_border_color(s->chip_untimed, lv_color_hex(!timed ? COLOR_BLUE : COLOR_BORDER),
                                  LV_PART_MAIN);
    lv_obj_set_style_bg_color(s->chip_timed, lv_color_hex(timed ? BLUE_SOLID : COLOR_BUTTON_SECONDARY),
                              LV_PART_MAIN);
    lv_obj_set_style_border_color(s->chip_timed, lv_color_hex(timed ? COLOR_BLUE : COLOR_BORDER),
                                  LV_PART_MAIN);
    char text[12];
    lv_snprintf(text, sizeof(text), "%u min", static_cast<unsigned>(s->minutes));
    lv_label_set_text(s->minutes_number, text);
    lv_obj_set_style_text_color(s->minutes_number, lv_color_hex(timed ? COLOR_GOLD : COLOR_MUTED), 0);
    set_enabled(s->minus, timed && s->minutes > MIN_MINUTES);
    set_enabled(s->minus_jump, timed && s->minutes > MIN_MINUTES);
    set_enabled(s->plus, timed && s->minutes < MAX_MINUTES);
    set_enabled(s->plus_jump, timed && s->minutes < MAX_MINUTES);
}

void timed_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    s->timed = reinterpret_cast<intptr_t>(lv_event_get_user_data(event)) != 0;
    refresh_time(s);
}

void minutes_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || !s->timed) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    int minutes = static_cast<int>(s->minutes) + static_cast<int>(delta);
    if (minutes < MIN_MINUTES) minutes = MIN_MINUTES;
    if (minutes > MAX_MINUTES) minutes = MAX_MINUTES;
    s->minutes = static_cast<uint16_t>(minutes);
    refresh_time(s);
}

// ---- Name and kind ----
void close_overlay(WizState *s)
{
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
}

void name_accepted(const char *text, void *context)
{
    auto *s = static_cast<WizState *>(context);
    lv_snprintf(s->name, sizeof(s->name), "%s", text);
    s->overlay = nullptr;  // the keyboard deletes itself
    refresh_name(s);
}

void name_cancelled(void *context) { static_cast<WizState *>(context)->overlay = nullptr; }

void change_name_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    // Empieza vacio si todavia tiene el nombre sugerido, para escribir directo.
    const TextKeyboardConfig config = {s->name, NAME_MAX_CHARS, NAME_MAX_BYTES, false,
                                       name_accepted, name_cancelled, s};
    s->overlay = open_text_keyboard(lv_obj_get_screen(s->body), config);
    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
}

void refresh_name(WizState *s)
{
    if (s->name_label == nullptr) return;
    const bool has = s->name[0] != '\0';
    lv_label_set_text(s->name_label, has ? s->name : "Sin nombre");
    lv_obj_set_style_text_color(s->name_label, lv_color_hex(has ? COLOR_TEXT : COLOR_MUTED), 0);
    set_enabled(s->name_clear, has);
}

void clear_name_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    s->name[0] = '\0';
    refresh_name(s);
}

// ---- Rubro (paso 2) ----
uint8_t picker_count(uint8_t trimester, void *ctx)
{
    auto *s = static_cast<WizState *>(ctx);
    if (s->info.rubric_count == nullptr || s->subject < 0) return 0;
    return s->info.rubric_count(static_cast<uint8_t>(s->subject), trimester, s->info.rubric_ctx);
}

const char *picker_name(uint8_t trimester, uint8_t index, void *ctx)
{
    auto *s = static_cast<WizState *>(ctx);
    if (s->info.rubric_name == nullptr || s->subject < 0) return nullptr;
    return s->info.rubric_name(static_cast<uint8_t>(s->subject), trimester, index, s->info.rubric_ctx);
}

void refresh_rubric(WizState *s)
{
    if (s->rubric_label == nullptr) return;
    const RubricSource source = {picker_count, picker_name, s};
    char text[96];
    rubric_link_text(&source, s->link_trimester, s->link_rubric, text, sizeof(text));
    lv_label_set_text(s->rubric_label, text);
}

void rubric_picked(uint8_t trimester, uint8_t rubric, void *user)
{
    auto *s = static_cast<WizState *>(user);
    s->link_trimester = trimester;
    s->link_rubric = rubric;
    refresh_rubric(s);
}

void rubric_open_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr || s->info.rubric_count == nullptr) return;
    const RubricSource source = {picker_count, picker_name, s};
    // La ventana cubre toda la pantalla: no se guarda en s->overlay (al cancelar nadie avisaria para soltarlo).
    open_rubric_picker(lv_obj_get_screen(s->body), source, s->link_trimester, s->link_rubric, rubric_picked, s);
}

void build_step_details(WizState *s)
{
    const EvalColor &color = subject_color(s, s->subject);
    lv_obj_t *caption = create_label(s->body, "Actividad (n\xC3\xBAmero autom\xC3\xA1tico)", COLOR_MUTED);
    lv_obj_set_pos(caption, 0, 0);
    lv_obj_t *panel = create_panel(s->body, 752, 52);
    lv_obj_set_pos(panel, 0, 20);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_set_style_radius(panel, 16, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(color.vivid), 0);
    lv_obj_set_style_border_width(panel, 2, 0);
    if (g_style) {  // Diseno B: panel relleno con el color de la asignatura
        lv_obj_set_style_bg_color(panel, lv_color_hex(color.vivid), 0);
        lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    }
    lv_obj_t *bar = lv_obj_create(panel);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 10, 30);
    lv_obj_set_pos(bar, 16, 11);
    lv_obj_set_style_radius(bar, 5, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(g_style ? color.on_vivid : color.vivid), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    char title[64];
    title_text(s, title, sizeof(title));
    lv_obj_t *title_label = create_label(panel, title, g_style ? color.on_vivid : COLOR_TEXT);
    lv_obj_set_style_text_font(title_label, ui_large_font(), 0);
    set_single_line_label(title_label, 690);
    lv_obj_align(title_label, LV_ALIGN_LEFT_MID, 40, 0);

    lv_obj_t *name_caption = create_label(s->body, "Nombre (opcional)", COLOR_MUTED);
    lv_obj_set_pos(name_caption, 0, 78);
    lv_obj_t *field = create_panel(s->body, 752, 44);
    lv_obj_set_pos(field, 0, 98);
    lv_obj_set_style_pad_all(field, 0, 0);
    lv_obj_set_style_radius(field, 14, 0);
    lv_obj_set_style_border_color(field, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(field, 2, 0);
    s->name_label = create_label(field, "", COLOR_TEXT);
    lv_obj_set_style_text_font(s->name_label, ui_title_font(), 0);
    set_single_line_label(s->name_label, 470);
    lv_obj_align(s->name_label, LV_ALIGN_LEFT_MID, 18, 0);
    s->name_clear = add_button(field, "Quitar", 508, 3, 100, 38, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(s->name_clear, clear_name_event, LV_EVENT_CLICKED, s);
    lv_obj_t *change = add_button(field, "Cambiar", 616, 3, 124, 38, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_add_event_cb(change, change_name_event, LV_EVENT_CLICKED, s);
    refresh_name(s);

    lv_obj_t *time_caption = create_label(s->body, "Tiempo (al terminar recibes un aviso; t\xC3\xBA decides cu\xC3\xA1ndo finalizarla)", COLOR_MUTED);
    lv_obj_set_pos(time_caption, 0, 150);
    s->chip_untimed = add_button(s->body, "Sin tiempo", 0, 172, 160, 46,
                                 COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    s->chip_timed = add_button(s->body, "Con tiempo", 168, 172, 160, 46,
                               COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_set_style_border_width(s->chip_untimed, 2, LV_PART_MAIN);
    lv_obj_set_style_border_width(s->chip_timed, 2, LV_PART_MAIN);
    set_button_font(s->chip_untimed, ui_title_font());
    set_button_font(s->chip_timed, ui_title_font());
    lv_obj_set_user_data(s->chip_untimed, s);
    lv_obj_set_user_data(s->chip_timed, s);
    lv_obj_add_event_cb(s->chip_untimed, timed_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(0));
    lv_obj_add_event_cb(s->chip_timed, timed_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(1));

    // -5  -1  [ N min ]  +1  +5
    struct Step { lv_obj_t **button; const char *text; lv_coord_t x; int delta; };
    const Step steps[] = {{&s->minus_jump, "-5", 344, -MINUTE_JUMP}, {&s->minus, "-1", 414, -1},
                          {&s->plus, "+1", 614, 1}, {&s->plus_jump, "+5", 684, MINUTE_JUMP}};
    for (const Step &step : steps) {
        lv_obj_t *button = add_button(s->body, step.text, step.x, 172, 64, 46,
                                      COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        set_button_font(button, ui_title_font());
        lv_obj_set_style_border_width(button, 1, LV_PART_MAIN);
        lv_obj_set_user_data(button, s);
        lv_obj_add_event_cb(button, minutes_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(step.delta)));
        *step.button = button;
    }

    s->minutes_panel = create_panel(s->body, 124, 46);
    lv_obj_set_pos(s->minutes_panel, 484, 172);
    lv_obj_set_style_pad_all(s->minutes_panel, 0, 0);
    lv_obj_set_style_radius(s->minutes_panel, 14, 0);
    s->minutes_number = create_label(s->minutes_panel, "20 min", COLOR_GOLD);
    lv_obj_set_style_text_font(s->minutes_number, ui_title_font(), 0);
    lv_obj_center(s->minutes_number);
    lv_obj_t *rubric_caption = create_label(s->body, "Rubro al que cuenta (se recuerda para esta asignatura)", COLOR_MUTED);
    lv_obj_set_pos(rubric_caption, 0, 228);
    lv_obj_t *rubric_button = add_button(s->body, "", 0, 248, 752, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_set_style_border_width(rubric_button, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(rubric_button, lv_color_hex(COLOR_BLUE), LV_PART_MAIN);
    s->rubric_label = lv_obj_get_child(rubric_button, 0);
    lv_obj_set_style_text_font(s->rubric_label, ui_title_font(), 0);
    lv_obj_add_event_cb(rubric_button, rubric_open_event, LV_EVENT_CLICKED, s);
    if (s->link_subject != s->subject) {  // otra asignatura: el vinculo anterior ya no vale
        s->link_subject = s->subject;
        s->link_trimester = 0;
        s->link_rubric = 0;
        if (s->info.rubric_default != nullptr && s->subject >= 0)
            s->info.rubric_default(static_cast<uint8_t>(s->subject), &s->link_trimester, &s->link_rubric,
                                   s->info.rubric_ctx);
    }
    refresh_rubric(s);

    refresh_time(s);
}

// ---- Paso 1: asignatura (3 por pagina; se desliza o se usan las flechas) ----
uint8_t subject_pages(const WizState *s)
{
    const uint8_t pages = static_cast<uint8_t>((s->info.subject_count + SUBJECTS_PER_PAGE - 1) / SUBJECTS_PER_PAGE);
    return pages == 0 ? 1 : pages;
}

void refresh_subject_pager(WizState *s)
{
    const uint8_t pages = subject_pages(s);
    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->subject_page + 1), static_cast<unsigned>(pages));
    lv_label_set_text(s->page_label, text);
    set_enabled(s->page_prev, s->subject_page > 0);
    set_enabled(s->page_next, s->subject_page + 1 < pages);
}

void subject_scroll_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_SCROLL_END) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->subj_scroll == nullptr || s->page_label == nullptr) return;
    int page = (lv_obj_get_scroll_x(s->subj_scroll) + SUBJECT_PAGE_W / 2) / SUBJECT_PAGE_W;
    if (page < 0) page = 0;
    if (page >= subject_pages(s)) page = subject_pages(s) - 1;
    s->subject_page = static_cast<uint8_t>(page);
    refresh_subject_pager(s);
}

void subject_arrow_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->subj_scroll == nullptr) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    int page = static_cast<int>(s->subject_page) + static_cast<int>(delta);
    if (page < 0 || page >= subject_pages(s)) return;
    s->subject_page = static_cast<uint8_t>(page);
    lv_obj_scroll_to_x(s->subj_scroll, static_cast<lv_coord_t>(page * SUBJECT_PAGE_W), LV_ANIM_ON);
    refresh_subject_pager(s);
}

void subject_card_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->overlay != nullptr) return;
    const intptr_t index = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (index < 0 || index >= s->info.subject_count) return;
    // Solo se marca (o se desmarca al tocarla otra vez); se avanza con "Siguiente".
    s->subject = s->subject == static_cast<int16_t>(index) ? static_cast<int16_t>(-1) : static_cast<int16_t>(index);
    show_step(s);  // vuelve a dibujar con la marca y conserva la pagina
}

void first_letter(const char *name, char (&out)[5])
{
    out[0] = '\0';
    if (name == nullptr || name[0] == '\0') return;
    const unsigned char c = static_cast<unsigned char>(name[0]);
    size_t length = c < 0x80 ? 1 : ((c >> 5) == 6 ? 2 : ((c >> 4) == 14 ? 3 : 4));
    size_t i = 0;
    for (; i < length && name[i] != '\0'; ++i) out[i] = name[i];
    out[i] = '\0';
    if (out[0] >= 'a' && out[0] <= 'z') out[0] = static_cast<char>(out[0] - 'a' + 'A');
}

void build_step_subject(WizState *s)
{
    if (s->info.subject_count == 0) {
        lv_obj_t *empty = create_label(s->body, "A\xC3\xBAn no hay asignaturas. Cr\xC3\xA9" "alas primero en Evaluaci\xC3\xB3n.",
                                       COLOR_MUTED);
        lv_obj_set_width(empty, 740);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_set_pos(empty, 0, 90);
        return;
    }
    const uint8_t pages = subject_pages(s);
    s->subj_scroll = lv_obj_create(s->body);
    lv_obj_remove_style_all(s->subj_scroll);
    lv_obj_set_size(s->subj_scroll, SUBJECT_PAGE_W, 226);
    lv_obj_set_pos(s->subj_scroll, 0, 0);
    lv_obj_set_scroll_dir(s->subj_scroll, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(s->subj_scroll, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_x(s->subj_scroll, LV_SCROLL_SNAP_START);
    for (uint8_t p = 0; p < pages; ++p) {
        lv_obj_t *page = lv_obj_create(s->subj_scroll);
        lv_obj_remove_style_all(page);
        lv_obj_set_size(page, SUBJECT_PAGE_W, 226);
        lv_obj_set_pos(page, static_cast<lv_coord_t>(p * SUBJECT_PAGE_W), 0);
        lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(page, LV_OBJ_FLAG_SNAPPABLE);
        for (uint8_t slot = 0; slot < SUBJECTS_PER_PAGE; ++slot) {
            const uint16_t index = static_cast<uint16_t>(p * SUBJECTS_PER_PAGE + slot);
            if (index >= s->info.subject_count) break;
            const TeacherActivityWizardSubject &subject = s->info.subjects[index];
            const EvalColor &color = subject_color(s, index);
            const bool on = s->subject == static_cast<int16_t>(index);
            lv_obj_t *card = create_panel(page, 240, 214);
            lv_obj_set_pos(card, static_cast<lv_coord_t>(slot * 256), 6);
            lv_obj_set_style_pad_all(card, 0, 0);
            lv_obj_set_style_radius(card, 20, 0);
            const bool filled = g_style;  // Diseno B: tarjeta rellena con el color de la asignatura
            lv_obj_set_style_border_width(card, on ? 4 : (filled ? 0 : 1), 0);
            lv_obj_set_style_border_color(card, lv_color_hex(filled ? (on ? 0xFFFFFFU : color.vivid)
                                                                   : (on ? color.vivid : static_cast<uint32_t>(COLOR_BORDER))), 0);
            if (filled) {
                lv_obj_set_style_bg_color(card, lv_color_hex(color.vivid), 0);
                lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
            }
            lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(card, s);
            lv_obj_add_event_cb(card, subject_card_event, LV_EVENT_CLICKED,
                                reinterpret_cast<void *>(static_cast<intptr_t>(index)));
            const lv_img_dsc_t *icon_image = eval_icon_image(subject.icon);
            if (icon_image != nullptr) {  // icono de la asignatura (blanco) teñido con el color de texto de la tarjeta
                lv_obj_t *holder = lv_obj_create(card);
                lv_obj_remove_style_all(holder);
                lv_obj_set_size(holder, 68, 68);
                lv_obj_align(holder, LV_ALIGN_TOP_MID, 0, 18);
                lv_obj_clear_flag(holder, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
                lv_obj_t *img = add_art_image(holder, icon_image);
                lv_img_set_zoom(img, 272);  // 64 -> 68 px
                lv_obj_set_style_img_recolor(img, lv_color_hex(filled ? color.on_vivid : color.vivid), 0);
                lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
            } else {
                lv_obj_t *badge = add_circle(card, 68, filled ? color.on_vivid : color.vivid, filled ? color.on_vivid : color.vivid);
                lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 18);
                char letter[5];
                first_letter(subject.name, letter);
                lv_obj_t *mark = create_label(badge, letter, filled ? color.vivid : color.on_vivid);
                lv_obj_set_style_text_font(mark, ui_large_font(), 0);
                lv_obj_center(mark);
            }
            lv_obj_t *name = create_label(card, subject.name != nullptr ? subject.name : "", filled ? color.on_vivid : COLOR_TEXT);
            lv_obj_set_style_text_font(name, ui_title_font(), 0);
            lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
            lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
            lv_obj_set_size(name, 208, 64);
            lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 96);
            char next[40];
            lv_snprintf(next, sizeof(next), "Siguiente: actividad %u", static_cast<unsigned>(subject.next_number));
            lv_obj_t *sub = create_label(card, next, filled ? color.on_vivid : COLOR_MUTED);
            set_single_line_label(sub, 216);
            lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_align(sub, LV_ALIGN_BOTTOM_MID, 0, -14);
            if (on) {
                lv_obj_t *tick = create_label(card, LV_SYMBOL_OK, filled ? color.on_vivid : color.vivid);
                lv_obj_set_style_text_font(tick, &lv_font_montserrat_26, 0);
                lv_obj_align(tick, LV_ALIGN_TOP_RIGHT, -12, 8);
            }
        }
    }
    lv_obj_add_event_cb(s->subj_scroll, subject_scroll_event, LV_EVENT_SCROLL_END, s);

    s->page_prev = add_button(s->body, LV_SYMBOL_LEFT, 296, 240, 56, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    style_pager_button(s->page_prev);
    set_button_font(s->page_prev, &lv_font_montserrat_26);
    s->page_label = create_label(s->body, "1 / 1", COLOR_MUTED);
    set_single_line_label(s->page_label, 64);
    lv_obj_set_style_text_align(s->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->page_label, 360, 250);
    s->page_next = add_button(s->body, LV_SYMBOL_RIGHT, 432, 240, 56, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    style_pager_button(s->page_next);
    set_button_font(s->page_next, &lv_font_montserrat_26);
    lv_obj_set_user_data(s->page_prev, s);
    lv_obj_set_user_data(s->page_next, s);
    lv_obj_add_event_cb(s->page_prev, subject_arrow_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(-1));
    lv_obj_add_event_cb(s->page_next, subject_arrow_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(1));
    if (s->subject_page >= pages) s->subject_page = static_cast<uint8_t>(pages - 1);
    lv_obj_update_layout(s->subj_scroll);
    lv_obj_scroll_to_x(s->subj_scroll, static_cast<lv_coord_t>(s->subject_page * SUBJECT_PAGE_W), LV_ANIM_OFF);
    refresh_subject_pager(s);
}

// ---- Paso 3: alumnos (por grado o personalizado) ----
void style_cell(WizState *s, uint8_t slot, bool on)
{
    lv_obj_set_style_bg_color(s->cell[slot], lv_color_hex(on ? COLOR_GREEN_PALE : COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(s->cell[slot], lv_color_hex(on ? COLOR_GREEN : COLOR_BORDER), 0);
    lv_obj_set_style_border_width(s->cell[slot], on ? 2 : 1, 0);
    lv_obj_set_style_opa(s->mark[slot], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

void refresh_counter(WizState *s)
{
    char text[40];
    lv_snprintf(text, sizeof(text), "Seleccionados: %u de %u",
                static_cast<unsigned>(selected_count(s)), static_cast<unsigned>(s->student_total));
    lv_label_set_text(s->counter, text);
    update_nav(s);
}

void cell_event(lv_event_t *event);

void build_grid(WizState *s)
{
    lv_obj_clean(s->grid);
    for (uint8_t i = 0; i < CELLS_PER_PAGE; ++i) { s->cell[i] = nullptr; s->mark[i] = nullptr; }
    const uint16_t pages = page_count(s);
    if (s->page >= pages) s->page = static_cast<uint16_t>(pages - 1);

    for (uint8_t slot = 0; slot < CELLS_PER_PAGE; ++slot) {
        const uint16_t index = static_cast<uint16_t>(s->page * CELLS_PER_PAGE + slot);
        if (index >= s->student_total) break;
        const TeacherActivityWizardStudent &student = s->info.students[index];

        lv_obj_t *cell = create_panel(s->grid, 176, 100);
        lv_obj_set_pos(cell, static_cast<lv_coord_t>((slot % 4) * 192),
                       static_cast<lv_coord_t>((slot / 4) * 112));
        lv_obj_set_style_pad_all(cell, 0, 0);
        lv_obj_set_style_radius(cell, 16, 0);
        lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(cell, s);
        lv_obj_add_event_cb(cell, cell_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(slot)));
        s->cell[slot] = cell;

        lv_obj_t *avatar = add_circle(cell, 44, COLOR_BLUE_PALE, COLOR_BLUE);
        lv_obj_align(avatar, LV_ALIGN_TOP_MID, 0, 6);
        lv_obj_t *initials = create_label(avatar, student.initials != nullptr ? student.initials : "", COLOR_TEXT);
        lv_obj_set_style_text_font(initials, ui_body_font(), 0);
        lv_obj_center(initials);

        lv_obj_t *name = create_label(cell, student.name != nullptr ? student.name : "", COLOR_TEXT);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        set_name_label(name, student.name, 160, 40);
        lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, -4);

        // Casilla en la esquina superior derecha.
        lv_obj_t *box = lv_obj_create(cell);
        lv_obj_remove_style_all(box);
        lv_obj_set_size(box, 26, 26);
        lv_obj_align(box, LV_ALIGN_TOP_RIGHT, -8, 6);
        lv_obj_set_style_radius(box, 8, 0);
        lv_obj_set_style_bg_color(box, lv_color_hex(COLOR_BACKGROUND), 0);
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(box, 2, 0);
        lv_obj_set_style_border_color(box, lv_color_hex(COLOR_MUTED), 0);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *tick = create_label(box, LV_SYMBOL_OK, COLOR_GREEN);
        lv_obj_set_style_text_font(tick, &lv_font_montserrat_16, 0);
        lv_obj_center(tick);
        s->mark[slot] = tick;

        style_cell(s, slot, s->selected[index] != 0);
    }

    char text[16];
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->page + 1),
                static_cast<unsigned>(pages));
    lv_label_set_text(s->page_label, text);
    set_enabled(s->page_prev, s->page > 0);
    set_enabled(s->page_next, s->page + 1 < pages);
}

void cell_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const uint8_t slot = static_cast<uint8_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    if (slot >= CELLS_PER_PAGE) return;
    const uint16_t index = static_cast<uint16_t>(s->page * CELLS_PER_PAGE + slot);
    if (index >= s->student_total) return;
    s->selected[index] = s->selected[index] != 0 ? 0 : 1;
    style_cell(s, slot, s->selected[index] != 0);
    refresh_counter(s);
}

void select_all_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const uint8_t value = reinterpret_cast<intptr_t>(lv_event_get_user_data(event)) != 0 ? 1 : 0;
    for (uint16_t i = 0; i < s->student_total; ++i) s->selected[i] = value;
    build_grid(s);
    refresh_counter(s);
}

void wizard_page_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (delta < 0 && s->page > 0) --s->page;
    else if (delta > 0 && s->page + 1 < page_count(s)) ++s->page;
    build_grid(s);
}

// Por grado: una tarjeta por grado que selecciona o quita a todo el grupo.
void count_grade(const WizState *s, uint8_t grade, uint16_t &total, uint16_t &chosen)
{
    total = chosen = 0;
    for (uint16_t i = 0; i < s->student_total; ++i) {
        if (s->info.students[i].grade != grade) continue;
        ++total;
        if (s->selected[i] != 0) ++chosen;
    }
}

void grade_card_event(lv_event_t *event);

void build_grade_cards(WizState *s)
{
    lv_obj_clean(s->grid);
    for (uint8_t i = 0; i < s->grade_total; ++i) {
        uint16_t total = 0, chosen = 0;
        count_grade(s, s->grades[i], total, chosen);
        const bool all = total > 0 && chosen == total;
        const bool part = chosen > 0 && !all;
        lv_obj_t *card = create_panel(s->grid, 240, 100);
        lv_obj_set_pos(card, static_cast<lv_coord_t>((i % 3) * 256), static_cast<lv_coord_t>((i / 3) * 112));
        lv_obj_set_style_pad_all(card, 0, 0);
        lv_obj_set_style_radius(card, 18, 0);
        const bool solid = g_style && all;  // Diseno B: el grado completo se rellena de verde
        lv_obj_set_style_bg_color(card, lv_color_hex(solid ? 0x15803DU : (all ? COLOR_GREEN_PALE : COLOR_SURFACE)), 0);
        lv_obj_set_style_border_width(card, all || part ? 3 : 1, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(all ? COLOR_GREEN : (part ? COLOR_GOLD : COLOR_BORDER)), 0);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(card, s);
        lv_obj_add_event_cb(card, grade_card_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(i)));
        char text[48];
        lv_snprintf(text, sizeof(text), "%u.\xC2\xBA grado", static_cast<unsigned>(s->grades[i]));
        lv_obj_t *title = create_label(card, text, solid ? 0xFFFFFFU : COLOR_TEXT);
        lv_obj_set_style_text_font(title, ui_title_font(), 0);
        set_single_line_label(title, 170);
        lv_obj_set_pos(title, 18, 14);
        if (part) lv_snprintf(text, sizeof(text), "%u de %u alumnos", static_cast<unsigned>(chosen), static_cast<unsigned>(total));
        else lv_snprintf(text, sizeof(text), "%u alumnos", static_cast<unsigned>(total));
        lv_obj_t *detail = create_label(card, text, solid ? 0xFFFFFFU : (part ? COLOR_GOLD : COLOR_MUTED));
        set_single_line_label(detail, 210);
        lv_obj_set_pos(detail, 18, 58);
        if (all) {
            lv_obj_t *tick = create_label(card, LV_SYMBOL_OK, solid ? 0xFFFFFFU : COLOR_GREEN);
            lv_obj_set_style_text_font(tick, &lv_font_montserrat_26, 0);
            lv_obj_align(tick, LV_ALIGN_TOP_RIGHT, -14, 12);
        }
    }
}

void grade_card_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t index = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (index < 0 || index >= s->grade_total) return;
    const uint8_t grade = s->grades[index];
    uint16_t total = 0, chosen = 0;
    count_grade(s, grade, total, chosen);
    const uint8_t value = (total > 0 && chosen == total) ? 0 : 1;  // completo: quitar; si no: seleccionar todo el grado
    for (uint16_t i = 0; i < s->student_total; ++i)
        if (s->info.students[i].grade == grade) s->selected[i] = value;
    build_grade_cards(s);
    refresh_counter(s);
}

void refresh_mode(WizState *s)
{
    lv_obj_t *const chips[] = {s->mode_grade, s->mode_custom};
    for (uint8_t i = 0; i < 2; ++i) {
        const bool active = (i == 0) == s->by_grade;
        lv_obj_set_style_bg_color(chips[i], lv_color_hex(active ? BLUE_SOLID : COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
        lv_obj_set_style_border_color(chips[i], lv_color_hex(active ? COLOR_BLUE : COLOR_BORDER), LV_PART_MAIN);
    }
}

void mode_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const bool by_grade = reinterpret_cast<intptr_t>(lv_event_get_user_data(event)) != 0;
    if (by_grade == s->by_grade || (by_grade && s->grade_total == 0)) return;
    s->by_grade = by_grade;
    show_step(s);
}

void build_step_students(WizState *s)
{
    if (s->grade_total == 0) s->by_grade = false;  // sin grados en los datos solo se puede personalizar
    s->mode_grade = add_button(s->body, "Por grado", 0, 0, 130, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    s->mode_custom = add_button(s->body, "Personalizado", 138, 0, 172, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_t *const chips[] = {s->mode_grade, s->mode_custom};
    for (uint8_t i = 0; i < 2; ++i) {
        lv_obj_set_style_border_width(chips[i], 2, LV_PART_MAIN);
        lv_obj_set_user_data(chips[i], s);
        lv_obj_add_event_cb(chips[i], mode_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(i == 0)));
    }
    set_enabled(s->mode_grade, s->grade_total > 0);
    refresh_mode(s);

    s->grid = lv_obj_create(s->body);
    lv_obj_remove_style_all(s->grid);
    lv_obj_set_size(s->grid, 752, 212);
    lv_obj_set_pos(s->grid, 0, 52);
    lv_obj_clear_flag(s->grid, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    s->counter = create_label(s->body, "", COLOR_TEXT);
    set_single_line_label(s->counter, 500);
    lv_obj_set_pos(s->counter, 0, 270);

    if (s->by_grade) {
        build_grade_cards(s);
    } else {
        s->page_prev = add_button(s->body, LV_SYMBOL_LEFT, 320, 0, 56, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        style_pager_button(s->page_prev);
        set_button_font(s->page_prev, &lv_font_montserrat_26);
        s->page_label = create_label(s->body, "1 / 1", COLOR_MUTED);
        set_single_line_label(s->page_label, 64);
        lv_obj_set_style_text_align(s->page_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s->page_label, 380, 10);
        s->page_next = add_button(s->body, LV_SYMBOL_RIGHT, 448, 0, 56, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        style_pager_button(s->page_next);
        set_button_font(s->page_next, &lv_font_montserrat_26);
        lv_obj_set_user_data(s->page_prev, s);
        lv_obj_set_user_data(s->page_next, s);
        lv_obj_add_event_cb(s->page_prev, wizard_page_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(-1));
        lv_obj_add_event_cb(s->page_next, wizard_page_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(1));
        lv_obj_t *all = add_button(s->body, "Todos", 516, 0, 112, 40, BLUE_SOLID, BLUE_PRESSED);
        lv_obj_t *none = add_button(s->body, "Ninguno", 636, 0, 116, 40, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
        lv_obj_set_user_data(all, s);
        lv_obj_set_user_data(none, s);
        lv_obj_add_event_cb(all, select_all_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(1));
        lv_obj_add_event_cb(none, select_all_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(0));
        build_grid(s);
    }
    refresh_counter(s);
}

// ---- Step 4: monto ----
void refresh_amount(WizState *s)
{
    const uint32_t amount = amount_of(s);
    const uint32_t count = selected_count(s);
    lv_label_set_text(s->pad_display, s->digits[0] == '\0' ? "0" : s->digits);
    lv_obj_set_style_text_color(s->pad_display,
        lv_color_hex(s->digits[0] == '\0' ? COLOR_MUTED : COLOR_TEXT), 0);
    char text[96];
    lv_snprintf(text, sizeof(text), "%u \xC3\x81" "ureos", static_cast<unsigned>(amount));
    if (s->sum_amount != nullptr) lv_label_set_text(s->sum_amount, text);
    lv_snprintf(text, sizeof(text), "%u \xC3\x81" "ureos", static_cast<unsigned>(amount * count));
    if (s->sum_total != nullptr) lv_label_set_text(s->sum_total, text);
    update_nav(s);
}

void pad_key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    const intptr_t key = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    size_t length = strlen(s->digits);
    if (key == 10) { if (length > 0) s->digits[length - 1] = '\0'; }
    else if (key == 11) s->digits[0] = '\0';
    else if (length < MAX_DIGITS && !(length == 0 && key == 0)) {
        s->digits[length] = static_cast<char>('0' + key);
        s->digits[length + 1] = '\0';
    }
    refresh_amount(s);
}

lv_obj_t *add_summary_row(lv_obj_t *panel, const char *caption, const char *value,
                          uint8_t row, uint32_t value_color)
{
    lv_obj_update_layout(panel);  // el ancho aun no esta calculado al crear el panel
    const lv_coord_t width = lv_obj_get_width(panel) > 130 ? lv_obj_get_width(panel) : 272;
    lv_obj_t *left = create_label(panel, caption, COLOR_MUTED);
    set_single_line_label(left, 100);
    lv_obj_set_pos(left, 12, static_cast<lv_coord_t>(8 + row * 25));
    lv_obj_t *right = create_label(panel, value, value_color);
    set_single_line_label(right, static_cast<lv_coord_t>(width - 124));
    lv_obj_set_style_text_align(right, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(right, 112, static_cast<lv_coord_t>(8 + row * 25));
    return right;
}

void build_step_amount(WizState *s)
{
    static const char *const KEY_TEXT[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9",
                                             "Borrar", "0", "Limpiar"};
    static const intptr_t KEY_CODE[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 11};
    for (int i = 0; i < 12; ++i) {
        lv_obj_t *key = add_button(s->body, KEY_TEXT[i],
                                   static_cast<lv_coord_t>((i % 3) * 156),
                                   static_cast<lv_coord_t>((i / 3) * 70), 148, 64,
                                   COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        set_button_font(key, ui_title_font());
        lv_obj_set_user_data(key, s);
        lv_obj_add_event_cb(key, pad_key_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(KEY_CODE[i]));
    }
    lv_obj_t *caption = create_label(s->body, "Cada alumno gana", COLOR_MUTED);
    set_single_line_label(caption, 272);
    lv_obj_set_pos(caption, 484, 0);
    lv_obj_t *display = create_panel(s->body, 272, 80);
    lv_obj_set_pos(display, 480, 22);
    lv_obj_set_style_pad_all(display, 0, 0);
    lv_obj_set_style_radius(display, 14, 0);
    lv_obj_set_style_border_color(display, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(display, 2, 0);
    s->pad_display = create_label(display, "0", COLOR_MUTED);
    lv_obj_set_style_text_font(s->pad_display, &lv_font_montserrat_48, 0);
    lv_obj_center(s->pad_display);

    lv_obj_t *summary = create_panel(s->body, 272, 150);
    lv_obj_set_pos(summary, 480, 112);
    lv_obj_set_style_pad_all(summary, 0, 0);
    lv_obj_set_style_radius(summary, 14, 0);
    char text[64];
    title_text(s, text, sizeof(text));
    add_summary_row(summary, "Actividad", text, 0, COLOR_TEXT);
    lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(selected_count(s)));
    add_summary_row(summary, "Alumnos", text, 1, COLOR_TEXT);
    if (s->timed) lv_snprintf(text, sizeof(text), "%u min", static_cast<unsigned>(s->minutes));
    else lv_snprintf(text, sizeof(text), "Sin tiempo");
    add_summary_row(summary, "Tiempo", text, 2, COLOR_TEXT);
    s->sum_amount = add_summary_row(summary, "Por alumno", "0", 3, COLOR_GOLD);
    s->sum_total = add_summary_row(summary, "Total", "0", 4, COLOR_GREEN);
    refresh_amount(s);
}

// ---- Steps ----
void show_step(WizState *s)
{
    lv_obj_clean(s->body);
    s->subj_scroll = nullptr;
    s->chip_untimed = s->chip_timed = s->minus = s->plus = nullptr;
    s->minus_jump = s->plus_jump = nullptr;
    s->name_label = s->name_clear = nullptr;
    s->minutes_panel = s->minutes_number = nullptr;
    s->mode_grade = s->mode_custom = nullptr;
    s->grid = s->counter = s->page_label = s->page_prev = s->page_next = nullptr;
    s->pad_display = s->sum_amount = s->sum_total = nullptr;
    for (uint8_t i = 0; i < CELLS_PER_PAGE; ++i) { s->cell[i] = nullptr; s->mark[i] = nullptr; }
    build_indicator(s);
    if (s->step == 1) build_step_subject(s);
    else if (s->step == 2) build_step_details(s);
    else if (s->step == 3) build_step_students(s);
    else build_step_amount(s);
    update_nav(s);
}

void saved_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->saved) return;
    s->saved = true;
    if (s->actions.action != nullptr)
        s->actions.action(TeacherActivityWizardAction::SAVED, selected_count(s), amount_of(s),
                          s->actions.context);
}

void open_saved_window(WizState *s, lv_obj_t *screen)
{
    if (s->overlay != nullptr) return;
    s->overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(s->overlay);
    lv_obj_set_size(s->overlay, 800, 480);
    lv_obj_set_pos(s->overlay, 0, 0);
    lv_obj_set_style_bg_color(s->overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s->overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(s->overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->overlay, LV_OBJ_FLAG_CLICKABLE); // absorbe toques

    lv_obj_t *window = create_panel(s->overlay, 580, 290);
    lv_obj_set_pos(window, 110, 90);
    lv_obj_set_style_border_color(window, lv_color_hex(COLOR_GREEN), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_set_style_pad_all(window, 0, 0);

    lv_obj_t *badge = add_circle(window, 72, COLOR_GREEN_PALE, COLOR_GREEN);
    lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_t *check = create_label(badge, LV_SYMBOL_OK, COLOR_GREEN);
    lv_obj_set_style_text_font(check, &lv_font_montserrat_26, 0);
    lv_obj_center(check);

    lv_obj_t *title = create_label(window, "Actividad guardada", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 108);
    lv_obj_t *note = create_label(window, s->kind == Kind::REWARD
        ? "Activa. Ning\xC3\xBAn saldo cambia hasta que pagues a cada alumno."
        : "Activa. Ning\xC3\xBAn saldo cambia hasta que cobres a cada alumno.", COLOR_GOLD);
    lv_obj_set_width(note, 520);
    lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(note, LV_ALIGN_TOP_MID, 0, 152);

    lv_obj_t *view = add_button(window, "Ver actividades", 160, 208, 260, 56, BLUE_SOLID, BLUE_PRESSED);
    set_button_font(view, ui_title_font());
    lv_obj_add_event_cb(view, saved_event, LV_EVENT_CLICKED, s);
    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
}

void next_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    if (s->step < 4) {
        if (s->step == 1 && (s->subject < 0 || s->subject >= s->info.subject_count)) return;
        ++s->step;
        show_step(s);
    } else if (amount_of(s) > 0 && selected_count(s) > 0 && s->kind != Kind::NONE
               && s->subject >= 0 && s->subject < s->info.subject_count) {
        if (s->actions.save != nullptr) {
            const TeacherActivityWizardSubject &subject = s->info.subjects[s->subject];
            TeacherActivityWizardDraft draft = {};
            draft.name = s->name;
            draft.subject = static_cast<uint8_t>(s->subject);
            draft.number = subject.next_number;
            draft.reward = s->kind == Kind::REWARD;
            draft.minutes = static_cast<uint16_t>(s->timed ? s->minutes : 0);
            draft.amount = amount_of(s);
            draft.field = subject.field;
            if (s->link_subject == s->subject) {
                draft.trimester = s->link_trimester;
                draft.rubric = s->link_rubric;
            }
            draft.selected_flags = s->selected;
            draft.selected_total = s->student_total;
            if (!s->actions.save(draft, s->actions.context)) return;
        }
        open_saved_window(s, lv_obj_get_screen(s->next_button));
    }
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr) return;
    if (s->step > 1) {
        --s->step;
        show_step(s);
    } else if (s->actions.action != nullptr) {
        s->actions.action(TeacherActivityWizardAction::BACK, 0, 0, s->actions.context);
    }
}

void idle_timeout(void *context)
{
    auto *s = static_cast<WizState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherActivityWizardAction::TIMEOUT, 0, 0, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<WizState *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~WizState(); lv_mem_free(s); }
}

} // namespace

lv_obj_t *create_teacher_activity_wizard_screen(lv_obj_t *screen,
                                                const TeacherActivityWizardInfo &info,
                                                TeacherActivityWizardActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(WizState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) WizState();
    s->info = info;
    if (s->info.subjects == nullptr) s->info.subject_count = 0;
    s->actions = actions;
    s->student_total = info.students == nullptr ? 0
        : (info.student_count > MAX_STUDENTS ? MAX_STUDENTS : info.student_count);
    bool present[MAX_GRADES + 1] = {false};
    for (uint16_t i = 0; i < s->student_total; ++i)
        if (info.students[i].grade >= 1 && info.students[i].grade <= MAX_GRADES) present[info.students[i].grade] = true;
    for (uint8_t g = 1; g <= MAX_GRADES; ++g)
        if (present[g]) s->grades[s->grade_total++] = g;
    s->by_grade = s->grade_total > 0;
    s->minutes = info.default_minutes < MIN_MINUTES ? 20
        : (info.default_minutes > MAX_MINUTES ? MAX_MINUTES : info.default_minutes);
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    s->indicator = lv_obj_create(screen);
    lv_obj_remove_style_all(s->indicator);
    lv_obj_set_size(s->indicator, 752, 40);
    lv_obj_set_pos(s->indicator, 24, 52);
    lv_obj_clear_flag(s->indicator, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    s->body = lv_obj_create(screen);
    lv_obj_remove_style_all(s->body);
    lv_obj_set_size(s->body, 752, 290);
    lv_obj_set_pos(s->body, 24, 102);
    lv_obj_clear_flag(s->body, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    s->back_button = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_add_event_cb(s->back_button, back_event, LV_EVENT_CLICKED, s);
    s->next_button = add_button(screen, "Siguiente", 556, 396, 220, 52, BLUE_SOLID, BLUE_PRESSED);
    set_button_font(s->next_button, ui_title_font());
    lv_obj_add_event_cb(s->next_button, next_event, LV_EVENT_CLICKED, s);

    show_step(s);
    s->warning = start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
