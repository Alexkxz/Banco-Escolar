#pragma once

#include <stdint.h>

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Hora y fecha". SOLO DISENO VISUAL: los valores son DATOS DE EJEMPLO que llegan por Info.
// Muestra la hora y la fecha actuales, el origen (internet o manual), permite elegir zona horaria
// y formato 12/24 h, "Sincronizar ahora" y "Ajustar manualmente" (editor con botones + y -).
// Aun no cambia el reloj real: la pantalla avisa los cambios por Actions.

enum class SystemTimeAction : uint8_t {
    BACK,
    SYNC_NOW,        // pedir sincronizacion por internet
    SET_MANUAL,      // se guardo una hora manual (valores en SystemTimeValues)
    CHANGE_ZONE,     // se eligio otra zona (zone_index en SystemTimeValues)
    CHANGE_FORMAT,   // se cambio 12/24 h (format24 en SystemTimeValues)
    TIMEOUT
};

enum class SystemTimeSource : uint8_t {
    UNSYNCED, // reloj sin hora valida
    INTERNET, // sincronizada por internet (NTP)
    MANUAL    // ajustada por el maestro
};

struct SystemTimeValues {
    uint16_t year;
    uint8_t month;   // 1..12
    uint8_t day;     // 1..31
    uint8_t hour;    // 0..23
    uint8_t minute;  // 0..59
    uint8_t zone_index;
    bool format24;
    SystemTimeSource source;
};

struct SystemTimeActions {
    void (*action)(SystemTimeAction action, const SystemTimeValues *values, void *context);
    void *context;
};

struct SystemTimeInfo {
    SystemTimeValues values;
    const char *last_sync_text; // for example "Hoy, 09:12"; nullptr = "Nunca"
};

lv_obj_t *create_system_time_screen(lv_obj_t *screen, const SystemTimeInfo &info,
                                    SystemTimeActions actions);

} // namespace banco_ui
