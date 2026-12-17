#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Actualizaciones". SOLO DISENO VISUAL: todos los valores llegan por Info y,
// mientras no exista el motor OTA, son DATOS DE EJEMPLO inventados.

enum class SystemOtaAction : uint8_t {
    BACK,
    CHECK_REQUESTED,   // "Buscar actualizacion"
    UPDATE_CONFIRMED,  // clave del maestro aceptada en la ventana de confirmacion
    TIMEOUT
};

struct SystemOtaActions {
    void (*action)(SystemOtaAction action, void *context);
    void *context;
    // Opcional. Si es nullptr se acepta cualquier clave de 8 digitos (solo maqueta).
    // Debe devolver true si la clave del maestro es valida; si no, la ventana muestra
    // "Clave incorrecta". La clave nunca se guarda ni se muestra.
    // Inicializar como {accion, contexto, nullptr} (sin inicializador por defecto: C++11).
    bool (*verify_code)(const char *code, void *context);
};

// UNAVAILABLE: el motor de actualizaciones no esta habilitado en este firmware (no hay botones activos).
enum class SystemOtaStatus : uint8_t { UP_TO_DATE, UPDATE_AVAILABLE, OFFLINE, UNAVAILABLE };

struct SystemOtaInfo {
    const char *current_version;   // por ejemplo "1.4.2"
    const char *available_version; // puede ser nullptr si no se sabe
    SystemOtaStatus status;
    bool updating;                 // true: muestra la barra y bloquea los botones
    uint8_t progress_percent;      // 0..100, solo se usa si updating
    const char *progress_text;     // por ejemplo "Descargando... 42 %"; puede ser nullptr
    const char *last_check;        // por ejemplo "Ultima busqueda: 10 dic 09:15"; puede ser nullptr
};

// Todos los punteros de Info deben sobrevivir a la pantalla. Si Info cambia, se reconstruye.
// Con updating=true no se activa el cierre por inactividad.
lv_obj_t *create_system_ota_screen(lv_obj_t *screen, const SystemOtaInfo &info,
                                   SystemOtaActions actions);

} // namespace banco_ui
