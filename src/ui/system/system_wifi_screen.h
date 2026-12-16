#pragma once

#include "lvgl.h"

namespace banco_ui {

// DISENO VISUAL: los nombres de red y estados son DATOS DE EJEMPLO inventados.
// La clave que se teclea es solo texto de demostracion: se muestra enmascarada, no se
// guarda ni se entrega por ninguna accion, y se borra al salir del paso 2.
// Los punteros de SystemWifiInfo deben sobrevivir a la pantalla.

enum class SystemWifiAction : uint8_t {
    BACK,               // Regresar desde el paso 1 (lista de redes)
    CONNECT_REQUESTED,  // index = red elegida (sin clave)
    FORGET_REQUESTED,   // index = red a olvidar (ya confirmada)
    DONE,               // boton Listo del paso 3
    TIMEOUT
};

struct SystemWifiActions {
    void (*action)(SystemWifiAction action, int32_t index, void *context); // index = -1 if n/a
    void *context;
};

struct SystemWifiNetwork {
    const char *name;
    uint8_t signal;  // 0..4 bars
    bool secure;     // padlock when true, "Abierta" otherwise
    bool connected;  // shows "Conectada" and the Olvidar button
};

struct SystemWifiInfo {
    const SystemWifiNetwork *networks; // must outlive the screen
    uint16_t network_count;
};

// Wi-Fi wizard in one screen: 1 Redes (paged list), 2 Clave (masked field + own keyboard),
// 3 Resultado (progress ring, then Conectado / No se pudo conectar).
lv_obj_t *create_system_wifi_screen(lv_obj_t *screen, const SystemWifiInfo &info,
                                    SystemWifiActions actions);

} // namespace banco_ui
