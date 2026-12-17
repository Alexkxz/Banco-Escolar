#pragma once

#include "lvgl.h"

namespace banco_ui {

// La clave que se teclea se muestra enmascarada y NUNCA se imprime ni se guarda aqui: solo se
// entrega durante la accion CONNECT_REQUESTED (system_wifi_password()) y se borra enseguida.
// Los punteros de SystemWifiInfo deben sobrevivir a la pantalla (o hasta system_wifi_update()).

enum class SystemWifiAction : uint8_t {
    BACK,               // Regresar desde el paso 1 (lista de redes)
    CONNECT_REQUESTED,  // index = red elegida (sin clave); -2 = red oculta (nombre en system_wifi_manual_name())
    FORGET_REQUESTED,   // index = red a olvidar (ya confirmada)
    DONE,               // boton Listo del paso 3
    CANCEL_REQUESTED,   // se salio de "Conectando..." antes de terminar
    SCAN_REQUESTED,     // boton "Buscar": volver a buscar redes
    SHOW_PASSWORD_REQUESTED, // index = red; la app responde con system_wifi_show_password()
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
    bool saved = false; // guardada y NO conectada: se conecta sin pedir clave; muestra "Guardada" y Olvidar
};

struct SystemWifiInfo {
    const SystemWifiNetwork *networks; // must outlive the screen
    uint16_t network_count;
    bool scanning = false; // sin redes todavia: muestra "Buscando redes..."
};

// Clave escrita, valida SOLO mientras se atiende CONNECT_REQUESTED (nullptr si la red es abierta o
// guardada). No la copies ni la imprimas.
const char *system_wifi_password();
// Nombre escrito a mano para una red oculta (index -2 de CONNECT_REQUESTED).
const char *system_wifi_manual_name();
// Resultado de la conexion pedida: muestra "Conectado" o "No se pudo conectar" con `detail`.
void system_wifi_show_result(bool success, const char *detail);
// Muestra la clave guardada de la red unos segundos y se oculta sola. password == nullptr: no hay clave
// guardada. La pantalla no la copia mas alla de la ventana y la borra al cerrarla.
void system_wifi_show_password(const char *network, const char *password);
// true si la pantalla muestra la lista (paso 1). Fuera de ese paso la lista NO debe cambiar:
// las acciones usan indices de ella.
bool system_wifi_list_visible();
// Cambia la lista de redes de la pantalla abierta (por ejemplo al terminar una busqueda).
void system_wifi_update(const SystemWifiInfo &info);

// Wi-Fi wizard in one screen: 1 Redes (paged list), 2 Clave (masked field + own keyboard),
// 3 Resultado (progress ring, then Conectado / No se pudo conectar).
lv_obj_t *create_system_wifi_screen(lv_obj_t *screen, const SystemWifiInfo &info,
                                    SystemWifiActions actions);

} // namespace banco_ui
