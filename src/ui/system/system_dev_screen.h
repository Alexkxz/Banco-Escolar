#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Desarrollo". SOLO DISENO VISUAL: los valores son DATOS DE EJEMPLO inventados
// que llegan por Info; la pantalla no consulta ningun hardware.

enum class SystemDevAction : uint8_t {
    BACK,
    CAPTURE_REQUESTED, // "Capturar ahora"
    TIMEOUT
};

struct SystemDevActions {
    void (*action)(SystemDevAction action, void *context);
    void *context;
};

enum class SystemDevCaptureState : uint8_t { READY, DISCONNECTED, CAPTURING };

struct SystemDevInfo {
    SystemDevCaptureState capture_state; // Lista / No conectada / Capturando
    const char *last_capture;            // por ejemplo "Ultima captura: 14:02:45"; puede ser nullptr
    const char *build_version;           // por ejemplo "1.4.2"
    const char *build_date;              // por ejemplo "10 dic 2026 13:20"
};

// El boton "Capturar ahora" solo esta activo con capture_state == READY.
// Los punteros de Info deben sobrevivir a la pantalla.
lv_obj_t *create_system_dev_screen(lv_obj_t *screen, const SystemDevInfo &info,
                                   SystemDevActions actions);

} // namespace banco_ui
