#include "teacher_activity_charge_screen.h"

#include <new>
#include <stdio.h>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint16_t MAX_STUDENTS = 255;
constexpr uint8_t ROWS_PER_PAGE = TEACHER_ACTIVITY_ROWS_PER_PAGE;
constexpr lv_coord_t ROW_HEIGHT = 48;
constexpr lv_coord_t ROW_STEP = 54;
constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t GREEN_SOLID = 0x15803D;
constexpr uint32_t GREEN_PRESSED = 0x166534;
constexpr uint32_t ORANGE_SOLID = 0xC2410C;
constexpr uint32_t ORANGE_PRESSED = 0x9A3412;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;
constexpr uint32_t RED_SOLID = 0xB91C1C;
constexpr uint32_t RED_PRESSED = 0x7F1D1D;

struct ChargeState {
    TeacherActivityChargeInfo info{};
    TeacherActivityChargeActions actions{nullptr, nullptr};
    uint16_t total = 0;
    uint16_t page = 0;
    uint16_t pending_index = 0;
    TeacherActivityChargeAction pending_close = TeacherActivityChargeAction::FINISH;
    lv_obj_t *list = nullptr;
    lv_obj_t *summary = nullptr;
    lv_obj_t *page_label = nullptr;
    lv_obj_t *previous = nullptr;
    lv_obj_t *next = nullptr;
    lv_obj_t *overlay = nullptr;
    lv_obj_t *warning = nullptr;
};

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

uint16_t charged_count(const ChargeState *s)
{
    uint16_t count = 0;
    for (uint16_t i = 0; i < s->total; ++i)
        if (s->info.students[i].charged) ++count;
    return count;
}

uint16_t page_count(const ChargeState *s)
{
    return s->total == 0 ? 1 : static_cast<uint16_t>((s->total + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
}

void charge_click_event(lv_event_t *event);
void refresh(ChargeState *s);

void add_row(ChargeState *s, uint16_t index, uint8_t slot)
{
    const TeacherActivityChargeStudent &student = s->info.students[index];
    const bool done = student.charged;
    const bool blocked = !done && student.blocked != nullptr;
    const uint32_t vivid = done ? COLOR_GREEN : (blocked ? COLOR_RED : COLOR_GOLD);

    lv_obj_t *row = create_panel(s->list, 752, ROW_HEIGHT);
    lv_obj_set_pos(row, 0, static_cast<lv_coord_t>(slot) * ROW_STEP);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_radius(row, 14, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(done ? COLOR_GREEN_PALE : COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(row, lv_color_hex(done ? COLOR_GREEN : COLOR_BORDER), 0);

    lv_obj_t *avatar = lv_obj_create(row);
    lv_obj_remove_style_all(avatar);
    lv_obj_set_size(avatar, 32, 32);
    lv_obj_align(avatar, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_set_style_radius(avatar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(avatar, lv_color_hex(COLOR_BLUE_PALE), 0);
    lv_obj_set_style_bg_opa(avatar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(avatar, 2, 0);
    lv_obj_set_style_border_color(avatar, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_clear_flag(avatar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    const char *name_text = student.name != nullptr ? student.name : "";
    char initial[9] = "?"; // first character of the first two words (UTF-8)
    size_t used = 0;
    const char *word = name_text;
    for (uint8_t n = 0; n < 2 && *word != '\0'; ++n) {
        const uint8_t lead = static_cast<uint8_t>(*word);
        const size_t len = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        for (size_t i = 0; i < len && word[i] != '\0'; ++i) initial[used++] = word[i];
        initial[used] = '\0';
        while (*word != '\0' && *word != ' ') ++word;
        while (*word == ' ') ++word;
    }
    lv_obj_t *mark = create_label(avatar, initial, COLOR_TEXT);
    lv_obj_center(mark);

    lv_obj_t *name = create_label(row, name_text, COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_title_font(), 0);
    set_name_label(name, name_text, 330, 22);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 54, 0);

    char text[40];
    lv_snprintf(text, sizeof(text), "%u \xC3\x81" "ureos", static_cast<unsigned>(student.balance));
    lv_obj_t *balance = create_label(row, text, COLOR_MUTED);
    set_single_line_label(balance, 104);
    lv_obj_align(balance, LV_ALIGN_LEFT_MID, 390, 0);

    lv_obj_t *pill = lv_obj_create(row);
    lv_obj_remove_style_all(pill);
    lv_obj_set_size(pill, 124, 30);
    lv_obj_align(pill, LV_ALIGN_RIGHT_MID, -134, 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(pill,
        lv_color_hex(done ? COLOR_GREEN_PALE : (blocked ? COLOR_RED_PALE : COLOR_GOLD_PALE)), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(pill, 1, 0);
    lv_obj_set_style_border_color(pill, lv_color_hex(vivid), 0);
    lv_obj_clear_flag(pill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    const bool reward = s->info.reward;
    const char *state = done ? (reward ? "Pagado" : "Cobrado")
        : blocked ? student.blocked
        : s->info.closed ? (reward ? "Sin pago" : "Sin cobro") : "Pendiente";
    lv_obj_t *pill_text = create_label(pill, state, vivid);
    lv_obj_center(pill_text);

    if (!done) {
        if (blocked || s->info.closed) return;
        const bool enough = reward || student.balance >= s->info.amount;
        lv_obj_t *button = add_button(row, !enough ? "Sin saldo" : (reward ? "Pagar" : "Cobrar"),
                                      622, 5, 120, 38, ORANGE_SOLID, ORANGE_PRESSED);
        if (!enough) lv_obj_add_state(button, LV_STATE_DISABLED);
        lv_obj_set_user_data(button, s);
        lv_obj_add_event_cb(button, charge_click_event, LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(static_cast<intptr_t>(index)));
    } else {
        lv_obj_t *tick = create_label(row, LV_SYMBOL_OK, COLOR_GREEN);
        lv_obj_set_style_text_font(tick, &lv_font_montserrat_26, 0);
        lv_obj_align(tick, LV_ALIGN_RIGHT_MID, -60, 0);
    }
}

void refresh(ChargeState *s)
{
    const uint16_t pages = page_count(s);
    if (s->page >= pages) s->page = static_cast<uint16_t>(pages - 1);

    lv_obj_clean(s->list);
    if (s->total == 0) {
        lv_obj_t *empty = create_label(s->list, "Esta actividad no tiene alumnos", COLOR_MUTED);
        lv_obj_set_style_text_font(empty, ui_title_font(), 0);
        lv_obj_center(empty);
    } else {
        for (uint8_t slot = 0; slot < ROWS_PER_PAGE; ++slot) {
            const uint16_t index = static_cast<uint16_t>(s->page * ROWS_PER_PAGE + slot);
            if (index >= s->total) break;
            add_row(s, index, slot);
        }
    }

    char text[40];
    lv_snprintf(text, sizeof(text), "%s %u de %u", s->info.reward ? "Pagados" : "Cobrados",
                static_cast<unsigned>(charged_count(s)),
                static_cast<unsigned>(s->total));
    lv_label_set_text(s->summary, text);
    lv_snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(s->page + 1),
                static_cast<unsigned>(pages));
    lv_label_set_text(s->page_label, text);
    if (s->page == 0) lv_obj_add_state(s->previous, LV_STATE_DISABLED);
    else lv_obj_clear_state(s->previous, LV_STATE_DISABLED);
    if (s->page + 1 >= pages) lv_obj_add_state(s->next, LV_STATE_DISABLED);
    else lv_obj_clear_state(s->next, LV_STATE_DISABLED);
}

void pager_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->overlay != nullptr) return;
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (delta < 0 && s->page > 0) --s->page;
    else if (delta > 0) ++s->page; // refresh() limita a la ultima pagina
    refresh(s);
}

// ---- Confirmation window ----
void close_overlay(ChargeState *s)
{
    if (s->overlay != nullptr) lv_obj_del(s->overlay);
    s->overlay = nullptr;
}

void cancel_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s != nullptr) close_overlay(s);
}

void confirm_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay == nullptr) return;
    const uint16_t index = s->pending_index;
    close_overlay(s);  // the window is gone before recording: one confirmation, one action
    if (index < s->total && s->actions.action != nullptr)
        s->actions.action(TeacherActivityChargeAction::CHARGED, index, s->actions.context);
}

// Dimmed layer with a centered window of 600 x `height`; nullptr if one is already open.
lv_obj_t *open_window(ChargeState *s, lv_coord_t height, uint32_t border)
{
    if (s->overlay != nullptr) return nullptr;
    lv_obj_t *screen = lv_obj_get_screen(s->list);
    s->overlay = lv_obj_create(screen);
    lv_obj_remove_style_all(s->overlay);
    lv_obj_set_size(s->overlay, 800, 480);
    lv_obj_set_pos(s->overlay, 0, 0);
    lv_obj_set_style_bg_color(s->overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s->overlay, LV_OPA_60, 0);
    lv_obj_clear_flag(s->overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s->overlay, LV_OBJ_FLAG_CLICKABLE); // absorbe toques

    lv_obj_t *window = create_panel(s->overlay, 600, height);
    lv_obj_set_pos(window, 100, 70);
    lv_obj_set_style_border_color(window, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(window, 2, 0);
    lv_obj_set_style_pad_all(window, 0, 0);
    if (s->warning != nullptr) lv_obj_move_foreground(s->warning);
    return window;
}

void open_confirm(ChargeState *s, uint16_t index)
{
    if (index >= s->total) return;
    const TeacherActivityChargeStudent &student = s->info.students[index];
    const uint32_t before = student.balance;
    const bool reward = s->info.reward;
    const bool enough = reward || before >= s->info.amount;
    lv_obj_t *window = open_window(s, 310, COLOR_GOLD);
    if (window == nullptr) return;
    s->pending_index = index;

    char text[128];
    lv_snprintf(text, sizeof(text), "%s %u \xC3\x81" "ureos a %s", reward ? "Pagar" : "Cobrar",
                static_cast<unsigned>(s->info.amount), student.name != nullptr ? student.name : "");
    lv_obj_t *title = create_label(window, text, COLOR_GOLD);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_set_width(title, 540);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 26);

    lv_snprintf(text, sizeof(text), "Saldo antes: %u \xC3\x81" "ureos", static_cast<unsigned>(before));
    lv_obj_t *before_label = create_label(window, text, COLOR_TEXT);
    lv_obj_set_style_text_font(before_label, ui_title_font(), 0);
    lv_obj_align(before_label, LV_ALIGN_TOP_MID, 0, 100);
    if (enough) {
        lv_snprintf(text, sizeof(text), "Saldo despu\xC3\xA9s: %u \xC3\x81" "ureos",
                    static_cast<unsigned>(reward ? before + s->info.amount : before - s->info.amount));
    } else {
        lv_snprintf(text, sizeof(text), "Saldo insuficiente");
    }
    lv_obj_t *after_label = create_label(window, text, enough ? COLOR_GREEN : COLOR_RED);
    lv_obj_set_style_text_font(after_label, ui_title_font(), 0);
    lv_obj_align(after_label, LV_ALIGN_TOP_MID, 0, 148);

    lv_obj_t *yes = add_button(window, "Confirmar", 40, 224, 250, 64, GREEN_SOLID, GREEN_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(yes, 0), ui_title_font(), 0);
    if (!enough) lv_obj_add_state(yes, LV_STATE_DISABLED);
    lv_obj_add_event_cb(yes, confirm_event, LV_EVENT_CLICKED, s);
    lv_obj_t *no = add_button(window, "Cancelar", 310, 224, 250, 64, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_set_style_text_font(lv_obj_get_child(no, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(no, cancel_event, LV_EVENT_CLICKED, s);
}

// ---- Finish / cancel ----
void close_confirm_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay == nullptr) return;
    close_overlay(s);
    if (s->actions.action != nullptr) s->actions.action(s->pending_close, 0, s->actions.context);
}

void open_close_confirm(ChargeState *s, TeacherActivityChargeAction action)
{
    const bool cancel = action == TeacherActivityChargeAction::CANCEL;
    const bool remove = action == TeacherActivityChargeAction::REMOVE;
    const bool red = cancel || remove;
    lv_obj_t *window = open_window(s, 290, red ? COLOR_RED : COLOR_BLUE);
    if (window == nullptr) return;
    s->pending_close = action;

    lv_obj_t *title = create_label(window, remove ? "\xC2\xBF" "Eliminar la actividad?"
                                           : cancel ? "\xC2\xBF" "Cancelar la actividad?"
                                                    : "\xC2\xBF" "Finalizar la actividad?", COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 28);
    lv_obj_t *detail = create_label(window,
        remove ? "Se borra de la lista y no se puede recuperar.\n"
                 "Los movimientos siguen en el historial de cada cuenta."
               : "Ya no se podr\xC3\xA1 pagar ni cobrar.\n"
                 "Los movimientos ya hechos no se devuelven.", COLOR_GOLD);
    lv_obj_set_width(detail, 540);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(detail, LV_ALIGN_TOP_MID, 0, 106);

    const char *confirm = remove ? "S\xC3\xAD, eliminar"
                        : cancel ? "S\xC3\xAD, cancelar" : "S\xC3\xAD, finalizar";
    lv_obj_t *yes = add_button(window, confirm, 40, 200, 250, 64,
                               red ? RED_SOLID : GREEN_SOLID, red ? RED_PRESSED : GREEN_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(yes, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(yes, close_confirm_event, LV_EVENT_CLICKED, s);
    lv_obj_t *no = add_button(window, "Volver", 310, 200, 250, 64, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_set_style_text_font(lv_obj_get_child(no, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(no, cancel_event, LV_EVENT_CLICKED, s);
}

void finish_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s != nullptr) open_close_confirm(s, TeacherActivityChargeAction::FINISH);
}

void remove_activity_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s != nullptr) open_close_confirm(s, TeacherActivityChargeAction::REMOVE);
}

void cancel_activity_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s != nullptr) open_close_confirm(s, TeacherActivityChargeAction::CANCEL);
}

void open_message(ChargeState *s)
{
    lv_obj_t *window = open_window(s, 310, COLOR_RED);
    if (window == nullptr) return;
    lv_obj_t *text = create_label(window, s->info.message, COLOR_TEXT);
    lv_obj_set_style_text_font(text, ui_title_font(), 0);
    lv_obj_set_width(text, 540);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(text, LV_ALIGN_TOP_MID, 0, 28);
    lv_obj_t *ok = add_button(window, "Entendido", 170, 230, 260, 60, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(ok, 0), ui_title_font(), 0);
    lv_obj_add_event_cb(ok, cancel_event, LV_EVENT_CLICKED, s);
}

// ---- Mover tambien las otras actividades ----
void move_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay == nullptr || s->actions.action == nullptr) return;
    const auto action = static_cast<TeacherActivityChargeAction>(
        reinterpret_cast<intptr_t>(lv_obj_get_user_data(static_cast<lv_obj_t *>(lv_event_get_target(event)))));
    close_overlay(s);
    s->actions.action(action, 0, s->actions.context);
}

void open_move(ChargeState *s)
{
    lv_obj_t *window = open_window(s, 300, COLOR_BLUE);
    if (window == nullptr) return;
    char text[160];
    if (s->info.move_count == 1)
        lv_snprintf(text, sizeof(text), "\xC2\xBF" "Mover tambi\xC3\xA9n la otra actividad?");
    else
        lv_snprintf(text, sizeof(text), "\xC2\xBF" "Mover tambi\xC3\xA9n las otras %u?",
                    static_cast<unsigned>(s->info.move_count));
    lv_obj_t *title = create_label(window, text, COLOR_TEXT);
    lv_obj_set_style_text_font(title, ui_title_font(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 24);
    lv_snprintf(text, sizeof(text), "%s al rubro \"%s\".\nTienen el mismo rubro de antes o ninguno.",
                s->info.move_count == 1 ? "Ir\xC3\xA1" : "Ir\xC3\xA1n",
                s->info.move_target != nullptr ? s->info.move_target : "");
    lv_obj_t *detail = create_label(window, text, COLOR_GOLD);
    lv_obj_set_width(detail, 540);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(detail, LV_ALIGN_TOP_MID, 0, 84);

    struct Option { const char *text; lv_coord_t x, y, w; uint32_t color, pressed; TeacherActivityChargeAction action; };
    const Option options[] = {
        {"Solo esta", 40, 164, 250, BLUE_SOLID, BLUE_PRESSED, TeacherActivityChargeAction::MOVE_ONLY},
        {"Todas", 310, 164, 250, GREEN_SOLID, GREEN_PRESSED, TeacherActivityChargeAction::MOVE_ALL},
        {"Cancelar", 175, 234, 250, SLATE_SOLID, SLATE_PRESSED, TeacherActivityChargeAction::MOVE_CANCEL}};
    for (const Option &option : options) {
        lv_obj_t *button = add_button(window, option.text, option.x, option.y, option.w, 54, option.color, option.pressed);
        lv_obj_set_style_text_font(lv_obj_get_child(button, 0), ui_title_font(), 0);
        lv_obj_set_user_data(button, reinterpret_cast<void *>(static_cast<intptr_t>(option.action)));
        lv_obj_add_event_cb(button, move_event, LV_EVENT_CLICKED, s);
    }
}

void charge_click_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr) return;
    open_confirm(s, static_cast<uint16_t>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event))));
}

void back_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s != nullptr && s->overlay == nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherActivityChargeAction::BACK, 0, s->actions.context);
}

void idle_timeout(void *context)
{
    auto *s = static_cast<ChargeState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherActivityChargeAction::TIMEOUT, 0, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s != nullptr) { s->~ChargeState(); lv_mem_free(s); }
}

lv_obj_t *add_pager_button(lv_obj_t *parent, const char *symbol, lv_coord_t x, intptr_t delta,
                           ChargeState *s)
{
    lv_obj_t *button = add_button(parent, "", x, 354, 64, 40, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    lv_label_set_text(label, symbol);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0);
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, pager_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(delta));
    return button;
}

void rubric_picked(uint8_t trimester, uint8_t rubric, void *user)
{
    auto *s = static_cast<ChargeState *>(user);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(TeacherActivityChargeAction::LINK_RUBRIC,
                          static_cast<uint16_t>((static_cast<uint16_t>(trimester) << 8) | rubric),
                          s->actions.context);
}

void rubric_button_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<ChargeState *>(lv_event_get_user_data(event));
    if (s == nullptr || s->overlay != nullptr || s->info.rubric_source == nullptr) return;
    open_rubric_picker(lv_obj_get_screen(s->list), *s->info.rubric_source, s->info.trimester,
                       s->info.rubric, rubric_picked, s);
}

void add_activity_card(lv_obj_t *screen, ChargeState *s)
{
    lv_obj_t *card = create_panel(screen, 752, 76);
    lv_obj_set_pos(card, 24, 52);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_radius(card, 18, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_set_style_border_width(card, 2, 0);

    lv_obj_t *name = create_label(card, s->info.activity_name != nullptr ? s->info.activity_name : "", COLOR_TEXT);
    lv_obj_set_style_text_font(name, ui_title_font(), 0);
    set_single_line_label(name, 330);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 20, 10);
    lv_obj_t *detail = create_label(card, s->info.detail_text != nullptr ? s->info.detail_text : "", COLOR_MUTED);
    set_single_line_label(detail, 330);
    lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 20, -10);

    char text[40];
    lv_snprintf(text, sizeof(text), "%u \xC3\x81" "ureos", static_cast<unsigned>(s->info.amount));
    lv_obj_t *amount = create_label(card, text, COLOR_GOLD);
    lv_obj_set_style_text_font(amount, ui_title_font(), 0);
    set_single_line_label(amount, 200);
    lv_obj_set_style_text_align(amount, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(amount, LV_ALIGN_TOP_RIGHT, -20, 10);
    if (s->info.rubric_source != nullptr) {
        char link[64];
        rubric_link_text(s->info.rubric_source, s->info.trimester, s->info.rubric, link, sizeof(link));
        lv_obj_t *button = add_button(card, link, 372, 18, 200, 40, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
        lv_obj_t *button_label = lv_obj_get_child(button, 0);
        if (button_label != nullptr) set_single_line_label(button_label, 184);
        lv_obj_add_event_cb(button, rubric_button_event, LV_EVENT_CLICKED, s);
    }
    lv_obj_t *caption = create_label(card, s->info.reward ? "premio por alumno" : "cobro por alumno", COLOR_MUTED);
    set_single_line_label(caption, 200);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(caption, LV_ALIGN_BOTTOM_RIGHT, -20, -10);
}

} // namespace

lv_obj_t *create_teacher_activity_charge_screen(lv_obj_t *screen, const TeacherActivityChargeInfo &info,
                                                TeacherActivityChargeActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(ChargeState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) ChargeState();
    s->info = info;
    s->actions = actions;
    s->total = info.students == nullptr ? 0
        : (info.student_count > MAX_STUDENTS ? MAX_STUDENTS : info.student_count);
    s->page = info.page;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    add_activity_card(screen, s);

    s->list = lv_obj_create(screen);
    lv_obj_remove_style_all(s->list);
    lv_obj_set_size(s->list, 752, ROWS_PER_PAGE * ROW_STEP);
    lv_obj_set_pos(s->list, 24, 136);
    lv_obj_clear_flag(s->list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    s->summary = create_label(screen, "", COLOR_GREEN);
    lv_obj_set_style_text_font(s->summary, ui_title_font(), 0);
    set_single_line_label(s->summary, 380);
    lv_obj_set_pos(s->summary, 24, 362);
    s->previous = add_pager_button(screen, LV_SYMBOL_LEFT, 556, -1, s);
    style_pager_button(s->previous);
    s->page_label = create_label(screen, "1 / 1", COLOR_MUTED);
    set_single_line_label(s->page_label, 72);
    lv_obj_set_style_text_align(s->page_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s->page_label, 624, 366);
    s->next = add_pager_button(screen, LV_SYMBOL_RIGHT, 712, 1, s);
    style_pager_button(s->next);

    lv_obj_t *back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, s);

    if (!info.closed) {
        lv_obj_t *finish = add_button(screen, "Finalizar", 552, 400, 108, 44, SLATE_SOLID, SLATE_PRESSED);
        lv_obj_add_event_cb(finish, finish_event, LV_EVENT_CLICKED, s);
        lv_obj_t *cancel = add_button(screen, "Cancelar", 668, 400, 108, 44, RED_SOLID, RED_PRESSED);
        lv_obj_add_event_cb(cancel, cancel_activity_event, LV_EVENT_CLICKED, s);
    } else {
        lv_obj_t *remove = add_button(screen, "Eliminar actividad", 556, 400, 220, 44, RED_SOLID, RED_PRESSED);
        lv_obj_add_event_cb(remove, remove_activity_event, LV_EVENT_CLICKED, s);
    }

    refresh(s);
    s->warning = start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    if (info.move_count != 0) open_move(s);
    else if (info.message != nullptr && info.message[0] != '\0') open_message(s);
    return screen;
}

} // namespace banco_ui
