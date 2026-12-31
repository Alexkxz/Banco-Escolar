#pragma once

#include <stdint.h>

class WebServer;

// Sincronizacion por Wi-Fi con el Panel (rutas /api/sync/). Solo responde mientras la pantalla
// «Sincronizar» del maestro la tiene abierta y con el codigo de 6 digitos que esa pantalla muestra.
// Comparte banco_escolar/ (velocidad, dictados, comprension y fotos faltantes). No toca dinero,
// tarjetas, nombres ni asignaturas.
namespace panel_sync {

enum class Status : uint8_t { OFF, WAITING, CONNECTED, SAVED, BLOCKED };

// Abre una sesion con un codigo nuevo y devuelve su numero. Llamar desde la tarea de LVGL.
uint32_t start(char (&code)[7]);
// Cierra la sesion `session`; no hace nada si ya se abrio otra.
void stop(uint32_t session);
Status status();
uint32_t saved_files();  // archivos y fotos recibidos en la sesion

// Atiende la peticion si es de sincronizacion. Llamar desde loop(), sin el candado de LVGL.
bool handle(WebServer &server);

}  // namespace panel_sync
