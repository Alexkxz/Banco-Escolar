#include "system_sync_screen.h"

#include <new>
#include <stdio.h>

#include "../../network/panel_sync.h"
#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

constexpr uint32_t LIMIT_MS = 10UL * 60UL * 1000UL;

struct SyncState {
    SystemSyncActions actions{nullptr, nullptr};
    lv_obj_t *status = nullptr;
    lv_timer_t *timer = nullptr;
    uint32_t session = 0;
    uint32_t started_ms = 0;
};

void leave(SyncState *state)
{
    if (state->actions.back != nullptr) state->actions.back(state->actions.context);
}

void tick(lv_timer_t *timer)
{
    auto *state = static_cast<SyncState *>(timer->user_data);
    if (lv_tick_elaps(state->started_ms) >= LIMIT_MS) {
        leave(state);
        return;
    }
    // El maestro esta en la computadora: la sesion no se cierra por inactividad mientras tanto.
    lv_disp_trig_activity(nullptr);
    char text[96];
    switch (panel_sync::status()) {
    case panel_sync::Status::CONNECTED: snprintf(text, sizeof(text), "Panel conectado"); break;
    case panel_sync::Status::SAVED:
        snprintf(text, sizeof(text), "Datos recibidos (%lu archivos)", static_cast<unsigned long>(panel_sync::saved_files()));
        break;
    case panel_sync::Status::BLOCKED:
        snprintf(text, sizeof(text), "Muchos c\xC3\xB3" "digos incorrectos: regresa y vuelve a entrar");
        break;
    default: snprintf(text, sizeof(text), "Esperando al Panel..."); break;
    }
    lv_label_set_text(state->status, text);
}

void back_event(lv_event_t *event)
{
    leave(static_cast<SyncState *>(lv_event_get_user_data(event)));
}

void delete_event(lv_event_t *event)
{
    auto *state = static_cast<SyncState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    if (state->timer != nullptr) lv_timer_del(state->timer);
    panel_sync::stop(state->session);
    state->~SyncState();
    lv_mem_free(state);
}

lv_obj_t *centered(lv_obj_t *screen, const char *text, uint32_t color, const lv_font_t *font, lv_coord_t y)
{
    lv_obj_t *label = create_label(screen, text, color);
    if (font != nullptr) lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_width(label, 752);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(label, 24, y);
    return label;
}

}  // namespace

lv_obj_t *create_system_sync_screen(lv_obj_t *screen, const char *ip, bool data_ready, SystemSyncActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    create_page_heading(screen, "Sincronizar", "Con el Panel Maestro, por Wi-Fi");

    void *memory = lv_mem_alloc(sizeof(SyncState));
    if (memory == nullptr) return screen;
    auto *state = new (memory) SyncState();
    state->actions = actions;
    lv_obj_add_event_cb(screen, delete_event, LV_EVENT_DELETE, state);

    if (ip == nullptr || !data_ready) {
        centered(screen, ip == nullptr ? "Conecta el Wi-Fi en Configuraci\xC3\xB3n" : "No hay datos de alumnos en la microSD",
                 COLOR_TEXT, ui_title_font(), 210);
    } else {
        char code[7];
        state->session = panel_sync::start(code);
        state->started_ms = lv_tick_get();
        char text[64];
        centered(screen, "En el Panel: Evaluaci\xC3\xB3n > Comparar > Conectar por Wi-Fi", COLOR_MUTED, nullptr, 132);
        snprintf(text, sizeof(text), "Direcci\xC3\xB3n: %s", ip);
        centered(screen, text, COLOR_TEXT, ui_title_font(), 184);
        snprintf(text, sizeof(text), "C\xC3\xB3" "digo: %.3s %.3s", code, code + 3);
        centered(screen, text, COLOR_BLUE, ui_title_font(), 240);
        state->status = centered(screen, "Esperando al Panel...", COLOR_MUTED, nullptr, 304);
        centered(screen, "Modo sincronizaci\xC3\xB3n: no apagues la terminal ni retires la microSD", COLOR_MUTED, nullptr, 346);
        state->timer = lv_timer_create(tick, 1000, state);
    }

    lv_obj_t *back = create_button(screen, "Regresar");
    lv_obj_set_size(back, 160, 52);
    lv_obj_set_pos(back, 24, 396);
    make_button_solid(back);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, state);
    return screen;
}

}  // namespace banco_ui
