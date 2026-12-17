#include "student_transfer_screen.h"

#include <new>
#include <string.h>

#include "../art/art_images.h"
#include "../shared/ui_theme.h"
#include "student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint32_t WORKING_MIN_MS = 1600;  // lo que se ve "Transfiriendo..." como mínimo
constexpr uint32_t MAX_AMOUNT = 99999;
constexpr lv_coord_t RIGHT_X = 304;
constexpr lv_coord_t RIGHT_Y = 112;
constexpr lv_coord_t RIGHT_W = 472;
constexpr lv_coord_t RIGHT_H = 274;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;

enum class Mode : uint8_t { OPTIONS, CARD, VERIFYING, LIST };

struct TransferState {
    StudentTransferActions actions{nullptr, nullptr};
    StudentTransferInfo info{};
    Mode mode = Mode::OPTIONS;
    lv_obj_t *screen = nullptr;
    lv_obj_t *options = nullptr;
    lv_obj_t *card_panel = nullptr;
    lv_obj_t *card_title = nullptr;
    lv_obj_t *card_detail = nullptr;
    lv_obj_t *list_panel = nullptr;
    lv_obj_t *list = nullptr;
    lv_obj_t *overlay = nullptr;  // ventana del monto, "Transfiriendo..." o resultado
    lv_obj_t *number_label = nullptr;
    lv_obj_t *summary_label = nullptr;
    lv_obj_t *send_button = nullptr;
    lv_timer_t *timer = nullptr;
    uint32_t amount = 0;
    uint16_t person = 0;
    uint32_t working_since = 0;
    bool working = false;
    bool result_ok = false;
    bool result_pending = false;
    char result_text[112] = "";
};

TransferState *s_open = nullptr;

void show(lv_obj_t *object, bool shown)
{
    if (object == nullptr) return;
    if (shown) lv_obj_clear_flag(object, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t *add_dim_layer(lv_obj_t *screen)
{
    lv_obj_t *layer = lv_obj_create(screen);
    lv_obj_remove_style_all(layer);
    lv_obj_set_size(layer, 800, 480);
    lv_obj_set_pos(layer, 0, 0);
    lv_obj_set_style_bg_color(layer, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(layer, LV_OPA_60, 0);
    lv_obj_clear_flag(layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(layer, LV_OBJ_FLAG_CLICKABLE);  // se traga los toques
    return layer;
}

lv_obj_t *add_window(lv_obj_t *dim, lv_coord_t width, lv_coord_t height, uint32_t border)
{
    lv_obj_t *window = create_panel(dim, width, height);
    lv_obj_set_pos(window, static_cast<lv_coord_t>((800 - width) / 2),
                   static_cast<lv_coord_t>((480 - height) / 2));
    lv_obj_set_style_pad_all(window, 0, 0);
    lv_obj_set_style_radius(window, 24, 0);
    lv_obj_set_style_border_color(window, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    return window;
}

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                     lv_coord_t h, uint32_t fill, uint32_t pressed)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(fill), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_BUTTON_DISABLED), LV_PART_MAIN | LV_STATE_DISABLED);
    return button;
}

void set_enabled(lv_obj_t *button, bool enabled)
{
    if (button == nullptr) return;
    if (enabled) lv_obj_clear_state(button, LV_STATE_DISABLED);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
}

const char *person_name(const TransferState *s, uint16_t index)
{
    return index < s->info.people_count && s->info.people[index].name != nullptr
               ? s->info.people[index].name : "";
}

void close_overlay(TransferState *s)
{
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
    s->number_label = s->summary_label = s->send_button = nullptr;
    s->working = false;
}

// ---- Cómo elegir a quien recibe ----
void person_event(lv_event_t *event);
void open_amount(TransferState *s, uint16_t index);

void build_list(TransferState *s)
{
    lv_obj_clean(s->list);
    for (uint16_t i = 0; i < s->info.people_count; ++i) {
        const StudentTransferPerson &person = s->info.people[i];
        lv_obj_t *row = create_button(s->list, "");
        lv_obj_set_size(row, 440, 52);
        lv_obj_set_style_pad_all(row, 0, 0);
        make_button_solid(row);
        lv_obj_t *name = create_label(row, "", COLOR_TEXT);
        set_name_label(name, person.name, 350, 40);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 14, 0);
        lv_obj_t *grade = create_label(row, person.grade != nullptr ? person.grade : "", COLOR_MUTED);
        set_single_line_label(grade, 52);
        lv_obj_set_style_text_align(grade, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(grade, LV_ALIGN_RIGHT_MID, -14, 0);
        lv_obj_add_event_cb(row, person_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<uintptr_t>(i)));
    }
}

void set_card_texts(TransferState *s, const char *title, const char *detail)
{
    lv_label_set_text(s->card_title, title);
    lv_label_set_text(s->card_detail, detail);
}

void show_mode(TransferState *s, Mode mode)
{
    s->mode = mode;
    show(s->options, mode == Mode::OPTIONS);
    show(s->card_panel, mode == Mode::CARD || mode == Mode::VERIFYING);
    show(s->list_panel, mode == Mode::LIST);
    if (mode == Mode::CARD) set_card_texts(s, "Acerca la tarjeta de tu compañero", "Solo se usa para saber quién es");
    if (mode == Mode::VERIFYING) set_card_texts(s, "Verificando tarjeta...", "Un momento");
    if (mode == Mode::LIST) {
        if (lv_obj_get_child_cnt(s->list) == 0) build_list(s);
        lv_obj_scroll_to_y(s->list, 0, LV_ANIM_OFF);
    } else {
        lv_obj_clean(s->list);  // la lista se vuelve a armar al abrirla
    }
}

void card_option_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED || s_open == nullptr) return;
    show_mode(s_open, Mode::CARD);
}

void list_option_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED || s_open == nullptr) return;
    show_mode(s_open, Mode::LIST);
}

void person_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED || s_open == nullptr) return;
    open_amount(s_open, static_cast<uint16_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event))));
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED || s_open == nullptr) return;
    TransferState *s = s_open;
    if (s->mode != Mode::OPTIONS) {
        show_mode(s, Mode::OPTIONS);
        return;
    }
    if (s->actions.action != nullptr) s->actions.action(StudentTransferAction::BACK, 0, 0, s->actions.context);
}

// ---- Ventana del monto ----
void refresh_amount(TransferState *s)
{
    if (s->number_label == nullptr) return;
    char text[16];
    lv_snprintf(text, sizeof(text), "%u", static_cast<unsigned>(s->amount));
    lv_label_set_text(s->number_label, text);
    lv_obj_set_style_text_color(s->number_label, lv_color_hex(s->amount == 0 ? COLOR_MUTED : COLOR_GOLD), 0);

    char summary[96];
    uint32_t color = COLOR_MUTED;
    if (s->amount == 0) {
        lv_snprintf(summary, sizeof(summary), "Escribe cuántos Áureos quieres enviar");
    } else if (s->amount > s->info.balance) {
        lv_snprintf(summary, sizeof(summary), "No te alcanza: tienes %u Áureos", static_cast<unsigned>(s->info.balance));
        color = COLOR_RED;
    } else {
        lv_snprintf(summary, sizeof(summary), "Te quedarán %u Áureos", static_cast<unsigned>(s->info.balance - s->amount));
        color = COLOR_TEXT;
    }
    lv_label_set_text(s->summary_label, summary);
    lv_obj_set_style_text_color(s->summary_label, lv_color_hex(color), 0);
    set_enabled(s->send_button, s->amount > 0 && s->amount <= s->info.balance);
}

void key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED || s_open == nullptr) return;
    TransferState *s = s_open;
    const uintptr_t key = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
    if (key <= 9) {
        const uint32_t next = s->amount * 10 + static_cast<uint32_t>(key);
        if (next <= MAX_AMOUNT) s->amount = next;
    } else if (key == 10) {
        s->amount = 0;
    } else {
        s->amount /= 10;
    }
    refresh_amount(s);
}

void cancel_amount_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED || s_open == nullptr) return;
    close_overlay(s_open);
}

void open_working(TransferState *s);

void send_timer_cb(lv_timer_t *timer)
{
    auto *s = static_cast<TransferState *>(timer->user_data);
    if (s == nullptr) return;
    s->timer = nullptr;  // un solo disparo: LVGL lo borra al terminar
    lv_disp_trig_activity(nullptr);
    if (s->actions.action != nullptr)
        s->actions.action(StudentTransferAction::SEND, s->person, s->amount, s->actions.context);
    if (!s->result_pending) student_transfer_show_result(false, "No se pudo completar la transferencia");
}

void send_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED || s_open == nullptr) return;
    TransferState *s = s_open;
    if (s->amount == 0 || s->amount > s->info.balance) return;
    close_overlay(s);
    open_working(s);
    s->result_pending = false;
    // El envío escribe en la memoria y detiene la pantalla un momento: primero se dibuja el aviso.
    s->timer = lv_timer_create(send_timer_cb, 250, s);
    lv_timer_set_repeat_count(s->timer, 1);
}

void open_amount(TransferState *s, uint16_t index)
{
    if (s->overlay != nullptr || index >= s->info.people_count) return;
    s->person = index;
    s->amount = 0;
    s->overlay = add_dim_layer(s->screen);
    lv_obj_t *window = add_window(s->overlay, 600, 330, COLOR_BLUE);

    char text[120];
    lv_snprintf(text, sizeof(text), "Enviar a %s", person_name(s, index));
    lv_obj_t *title = create_label(window, "", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    set_name_label(title, text, 552, 64);
    lv_obj_set_pos(title, 24, 12);

    lv_obj_t *box = create_panel(window, 316, 72);
    lv_obj_set_pos(box, 24, 86);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_set_style_radius(box, 16, 0);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(box, 12, 0);
    s->number_label = create_label(box, "0", COLOR_MUTED);
    lv_obj_set_style_text_font(s->number_label, &lv_font_montserrat_48, 0);
    lv_obj_set_width(s->number_label, 150);  // fijo: la palabra no se mueve al crecer el monto
    lv_obj_set_style_text_align(s->number_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_t *unit = create_label(box, "Áureos", COLOR_TEXT);
    lv_obj_set_style_text_font(unit, ui_title_font(), 0);

    s->summary_label = create_label(window, "", COLOR_MUTED);
    lv_obj_set_width(s->summary_label, 316);
    lv_obj_set_pos(s->summary_label, 24, 172);

    lv_obj_t *cancel = add_button(window, "Cancelar", 24, 254, 150, 52, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(cancel, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(cancel, cancel_amount_event, LV_EVENT_CLICKED, nullptr);
    s->send_button = add_button(window, "Enviar", 190, 254, 150, 52, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(s->send_button, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(s->send_button, send_event, LV_EVENT_CLICKED, nullptr);

    static const char *const DIGITS[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9"};
    for (uint8_t i = 0; i < 12; ++i) {
        const lv_coord_t x = static_cast<lv_coord_t>(368 + (i % 3) * 72);
        const lv_coord_t y = static_cast<lv_coord_t>(84 + (i / 3) * 60);
        uintptr_t key;
        const char *label;
        if (i < 9) { key = static_cast<uintptr_t>(i + 1); label = DIGITS[i]; }
        else if (i == 9) { key = 10; label = "C"; }
        else if (i == 10) { key = 0; label = "0"; }
        else { key = 11; label = LV_SYMBOL_BACKSPACE; }
        lv_obj_t *button = add_button(window, label, x, y, 64, 52, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
        lv_obj_set_style_text_font(lv_obj_get_child(button, 0),
                                   i == 11 ? &lv_font_montserrat_26 : ui_title_font(), 0);
        lv_obj_add_event_cb(button, key_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(key));
    }
    refresh_amount(s);
}

// ---- Transfiriendo y resultado ----
void spin_cb(void *obj, int32_t angle) { lv_img_set_angle(static_cast<lv_obj_t *>(obj), static_cast<int16_t>(angle)); }

void open_working(TransferState *s)
{
    s->overlay = add_dim_layer(s->screen);
    s->working = true;
    s->working_since = lv_tick_get();
    lv_obj_t *window = add_window(s->overlay, 440, 260, COLOR_BLUE);

    // Flechas circulares del Lote 4: una vuelta cada 1100 ms alrededor de su centro (48,48).
    lv_obj_t *arrows = lv_img_create(window);
    lv_img_set_src(arrows, &art::icono_transfiriendo);
    lv_obj_clear_flag(arrows, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_align(arrows, LV_ALIGN_TOP_MID, 0, 26);
    lv_img_set_pivot(arrows, 48, 48);
    lv_anim_t spin;
    lv_anim_init(&spin);
    lv_anim_set_var(&spin, arrows);
    lv_anim_set_exec_cb(&spin, spin_cb);
    lv_anim_set_values(&spin, 0, 3600);
    lv_anim_set_time(&spin, 1100);
    lv_anim_set_repeat_count(&spin, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&spin, lv_anim_path_linear);
    lv_anim_start(&spin);

    lv_obj_t *title = create_label(window, "Transfiriendo...", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 148);
    lv_obj_t *detail = create_label(window, "Un momento, no salgas de esta pantalla", COLOR_MUTED);
    lv_obj_set_width(detail, 400);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(detail, LV_ALIGN_TOP_MID, 0, 192);
}

void result_ok_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED || s_open == nullptr) return;
    TransferState *s = s_open;
    const bool ok = s->result_ok;
    close_overlay(s);
    if (s->actions.action != nullptr)
        s->actions.action(StudentTransferAction::FINISHED, ok ? 1 : 0, 0, s->actions.context);
}

void present_result_cb(lv_timer_t *timer)
{
    auto *s = static_cast<TransferState *>(timer->user_data);
    if (s == nullptr) return;
    s->timer = nullptr;
    close_overlay(s);
    s->overlay = add_dim_layer(s->screen);
    const uint32_t color = s->result_ok ? COLOR_GREEN : COLOR_RED;
    lv_obj_t *window = add_window(s->overlay, 520, 290, color);

    lv_obj_t *symbol = add_art_image(window, s->result_ok ? &art::transferencia_listo_96 : &art::transferencia_error_96);
    lv_obj_align(symbol, LV_ALIGN_TOP_MID, 0, 10);

    lv_obj_t *message = create_label(window, s->result_text, COLOR_TEXT);
    lv_obj_set_style_text_font(message, ui_title_font(), 0);
    lv_obj_set_width(message, 470);
    lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(message, LV_ALIGN_TOP_MID, 0, 114);

    lv_obj_t *accept = add_button(window, "Aceptar", 150, 214, 220, 56, color == COLOR_GREEN ? GREEN_SOLID : BLUE_SOLID,
                                  color == COLOR_GREEN ? GREEN_PRESSED : BLUE_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(accept, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(accept, result_ok_event, LV_EVENT_CLICKED, nullptr);
    s->result_pending = false;
    lv_disp_trig_activity(nullptr);
}

// ---- Construcción ----
lv_obj_t *add_avatar(lv_obj_t *parent, const lv_img_dsc_t *photo, lv_coord_t size)
{
    lv_obj_t *avatar = lv_obj_create(parent);
    lv_obj_remove_style_all(avatar);
    lv_obj_set_size(avatar, size, size);
    lv_obj_set_style_radius(avatar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(avatar, lv_color_hex(COLOR_BLUE_PALE), 0);
    lv_obj_set_style_bg_opa(avatar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(avatar, 3, 0);
    lv_obj_set_style_border_color(avatar, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_clear_flag(avatar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *picture = lv_img_create(avatar);
    const lv_img_dsc_t *source = photo != nullptr && photo->header.w > 0 ? photo : &art::avatar_alumno_128;
    lv_img_set_src(picture, source);
    const bool is_photo = source == photo;
    // La foto llena todo el círculo; el avatar del arte conserva su margen.
    lv_img_set_zoom(picture, static_cast<uint16_t>(256 * (size + (is_photo ? 2 : -6)) / source->header.w));
    if (is_photo) {
        lv_obj_set_style_clip_corner(avatar, true, 0);
        lv_obj_set_style_border_post(avatar, true, 0);
    }
    lv_obj_center(picture);
    lv_obj_clear_flag(picture, LV_OBJ_FLAG_CLICKABLE);
    return avatar;
}

lv_obj_t *add_option(lv_obj_t *parent, const char *title, const char *detail, const lv_img_dsc_t *icon,
                     uint32_t pale, uint32_t accent, lv_coord_t y, lv_event_cb_t callback)
{
    lv_obj_t *button = create_button(parent, "");
    lv_obj_set_size(button, RIGHT_W, 126);
    lv_obj_set_pos(button, 0, y);
    lv_obj_set_style_radius(button, 20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);

    lv_obj_t *badge = lv_obj_create(button);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 96, 96);
    lv_obj_align(badge, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(pale), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 24, 0);
    lv_obj_set_style_border_width(badge, 2, 0);
    lv_obj_set_style_border_color(badge, lv_color_hex(accent), 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    add_art_image(badge, icon);

    lv_obj_t *heading = create_label(button, title, COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 330);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 128, 32);
    lv_obj_t *text = create_label(button, detail, COLOR_MUTED);
    set_single_line_label(text, 330);
    lv_obj_align(text, LV_ALIGN_TOP_LEFT, 128, 72);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, nullptr);
    return button;
}

void idle_timeout(void *context)
{
    auto *s = static_cast<TransferState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(StudentTransferAction::TIMEOUT, 0, 0, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<TransferState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    if (s_open == s) s_open = nullptr;
    if (s->timer != nullptr) lv_timer_del(s->timer);
    s->~TransferState();
    lv_mem_free(s);
}

} // namespace

lv_obj_t *create_student_transfer_screen(lv_obj_t *screen, const StudentTransferInfo &info,
                                         StudentTransferActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Transferir", "Envía Áureos a un compañero");

    void *memory = lv_mem_alloc(sizeof(TransferState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) TransferState();
    s->actions = actions;
    s->info = info;
    s->screen = screen;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);
    s_open = s;

    // Izquierda: quién envía.
    lv_obj_t *me = create_panel(screen, 264, RIGHT_H);
    lv_obj_set_pos(me, 24, RIGHT_Y);
    lv_obj_set_style_pad_all(me, 0, 0);
    lv_obj_set_style_radius(me, 20, 0);
    lv_obj_set_style_border_color(me, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(me, 2, 0);
    lv_obj_t *avatar = add_avatar(me, info.photo, 104);
    lv_obj_align(avatar, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_t *name = create_label(me, "", COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_title_font(), 0);
    set_name_label(name, info.name, 236, 64);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 128);
    lv_obj_t *caption = create_label(me, "Mi saldo", COLOR_MUTED);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(caption, 236);
    lv_obj_align(caption, LV_ALIGN_TOP_MID, 0, 198);
    char balance[32];
    lv_snprintf(balance, sizeof(balance), "%u Áureos", static_cast<unsigned>(info.balance));
    lv_obj_t *money = create_label(me, balance, COLOR_GOLD);
    lv_obj_set_style_text_font(money, ui_title_font(), 0);
    set_single_line_label(money, 236);
    lv_obj_set_style_text_align(money, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(money, LV_ALIGN_TOP_MID, 0, 224);

    // Derecha: las dos formas de elegir a quien recibe.
    s->options = lv_obj_create(screen);
    lv_obj_remove_style_all(s->options);
    lv_obj_set_size(s->options, RIGHT_W, RIGHT_H);
    lv_obj_set_pos(s->options, RIGHT_X, RIGHT_Y);
    lv_obj_clear_flag(s->options, LV_OBJ_FLAG_SCROLLABLE);
    add_option(s->options, "Con tarjeta", "Tu compañero acerca su tarjeta", &art::icono_tarjeta_nfc,
               COLOR_BLUE_PALE, COLOR_BLUE, 0, card_option_event);
    add_option(s->options, "Elegir de la lista", "Busca su nombre y tócalo", &art::icono_alumnos,
               COLOR_GREEN_PALE, COLOR_GREEN, 148, list_option_event);

    s->card_panel = create_panel(screen, RIGHT_W, RIGHT_H);
    lv_obj_set_pos(s->card_panel, RIGHT_X, RIGHT_Y);
    lv_obj_set_style_pad_all(s->card_panel, 0, 0);
    lv_obj_set_style_radius(s->card_panel, 20, 0);
    lv_obj_set_style_border_color(s->card_panel, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_set_style_border_width(s->card_panel, 2, 0);
    lv_obj_t *card_icon = lv_img_create(s->card_panel);
    lv_img_set_src(card_icon, &art::icono_tarjeta_nfc);
    lv_obj_align(card_icon, LV_ALIGN_TOP_MID, 0, 30);
    s->card_title = create_label(s->card_panel, "", COLOR_TEXT);
    lv_obj_set_style_text_font(s->card_title, ui_title_font(), 0);
    lv_obj_set_width(s->card_title, 430);
    lv_obj_set_style_text_align(s->card_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s->card_title, LV_ALIGN_TOP_MID, 0, 146);
    s->card_detail = create_label(s->card_panel, "", COLOR_MUTED);
    lv_obj_set_width(s->card_detail, 430);
    lv_obj_set_style_text_align(s->card_detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s->card_detail, LV_ALIGN_TOP_MID, 0, 214);

    s->list_panel = create_panel(screen, RIGHT_W, RIGHT_H);
    lv_obj_set_pos(s->list_panel, RIGHT_X, RIGHT_Y);
    lv_obj_set_style_pad_all(s->list_panel, 0, 0);
    lv_obj_set_style_radius(s->list_panel, 20, 0);
    s->list = lv_obj_create(s->list_panel);
    lv_obj_remove_style_all(s->list);
    lv_obj_set_size(s->list, RIGHT_W - 16, RIGHT_H - 16);
    lv_obj_set_pos(s->list, 8, 8);
    lv_obj_add_flag(s->list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s->list, LV_DIR_VER);
    lv_obj_set_flex_flow(s->list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s->list, 6, 0);
    lv_obj_set_style_pad_right(s->list, 10, 0);

    lv_obj_t *back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, nullptr);

    show_mode(s, Mode::OPTIONS);
    start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    return screen;
}

bool student_transfer_waiting_card()
{
    return s_open != nullptr && s_open->overlay == nullptr &&
           (s_open->mode == Mode::CARD || s_open->mode == Mode::VERIFYING);
}

void student_transfer_card_verifying()
{
    if (!student_transfer_waiting_card() || s_open->mode != Mode::CARD) return;
    show_mode(s_open, Mode::VERIFYING);
    lv_disp_trig_activity(nullptr);
}

void student_transfer_card_found(uint16_t index)
{
    if (!student_transfer_waiting_card()) return;
    show_mode(s_open, Mode::CARD);
    open_amount(s_open, index);
}

void student_transfer_card_rejected(const char *message)
{
    if (!student_transfer_waiting_card()) return;
    show_mode(s_open, Mode::CARD);
    set_card_texts(s_open, message != nullptr ? message : "Esa tarjeta no sirve", "Acerca otra tarjeta");
    lv_disp_trig_activity(nullptr);
}

void student_transfer_show_result(bool ok, const char *message)
{
    if (s_open == nullptr || !s_open->working) return;
    TransferState *s = s_open;
    s->result_ok = ok;
    s->result_pending = true;
    lv_snprintf(s->result_text, sizeof(s->result_text), "%s", message != nullptr ? message : "");
    const uint32_t elapsed = lv_tick_elaps(s->working_since);
    const uint32_t delay = elapsed >= WORKING_MIN_MS ? 20 : WORKING_MIN_MS - elapsed;
    if (s->timer != nullptr) lv_timer_del(s->timer);
    s->timer = lv_timer_create(present_result_cb, delay, s);
    lv_timer_set_repeat_count(s->timer, 1);
}

} // namespace banco_ui
