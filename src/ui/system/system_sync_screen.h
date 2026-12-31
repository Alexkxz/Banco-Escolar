#pragma once

#include "lvgl.h"

namespace banco_ui {

struct SystemSyncActions {
    void (*back)(void *context);
    void *context;
};

// «Sincronizar con el Panel»: abre la sincronizacion por Wi-Fi mientras esta pantalla exista.
// `ip` es nullptr si no hay Wi-Fi. A los 10 minutos regresa sola.
lv_obj_t *create_system_sync_screen(lv_obj_t *screen, const char *ip, bool data_ready, SystemSyncActions actions);

}  // namespace banco_ui
