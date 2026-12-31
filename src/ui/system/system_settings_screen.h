#pragma once

#include "lvgl.h"

namespace banco_ui {

// DISENO VISUAL: todos los textos que recibe esta pantalla son DATOS DE EJEMPLO inventados.
// Los punteros de SystemSettingsInfo deben sobrevivir a la pantalla.

enum class SystemSettingsAction : uint8_t {
    BACK,
    OPEN_WIFI,
    OPEN_TIME,
    TOGGLE_THEME,
    OPEN_STORAGE,
    LINK_CARD,    // "Vincular tarjeta": la tarjeta del maestro
    CHANGE_CODE,  // "Cambiar clave" del maestro
    TIMEOUT,
    OPEN_BACKUPS, // tarjeta "Respaldos" (2.a pagina; se desliza con el dedo)
    OPEN_SYNC     // tarjeta "Sincronizar" (2.a pagina)
};

struct SystemSettingsActions {
    void (*action)(SystemSettingsAction action, void *context);
    void *context;
};

struct SystemSettingsInfo {
    const char *wifi_status;    // for example "Conectado a Red de ejemplo 1"
    const char *time_status;    // for example "10 dic 2026 · 09:15"
    bool dark_theme;            // initial theme; the switch flips it locally
    const char *storage_status; // for example "1,2 GB usados de 8 GB"
};

// Configuracion: pagina 1 = 2x2 menu of large cards (Wi-Fi, Hora y fecha, Tema, Almacenamiento);
// pagina 2 (deslizando a la izquierda) = Respaldos.
lv_obj_t *create_system_settings_screen(lv_obj_t *screen, const SystemSettingsInfo &info,
                                        SystemSettingsActions actions);

} // namespace banco_ui
