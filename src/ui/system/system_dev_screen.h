#pragma once

#include <stdint.h>

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Respaldos" (Menú Maestro > Configuración > Desarrollo). La pantalla no consulta
// hardware ni almacenamiento: todos los valores llegan por Info y las acciones salen por Actions.

enum class SystemDevAction : uint8_t {
    BACK,
    BACKUP_DATA_NOW,   // "Respaldar datos ahora"
    BACKUP_CONFIG_NOW, // "Respaldar configuración ahora"
    VERIFY_LAST,       // "Verificar último respaldo"
    SETTINGS_CHANGED,  // el maestro cambió un horario o un interruptor (settings != nullptr)
    TIMEOUT
};

struct SystemBackupSettings {
    bool daily_enabled;
    int8_t daily_hour;     // -1 = Sin definir
    int8_t daily_minute;   // -1 = Sin definir
    bool weekly_enabled;
    int8_t weekly_weekday; // 0 = lunes ... 6 = domingo, -1 = Sin definir
    int8_t weekly_hour;    // -1 = Sin definir
    int8_t weekly_minute;  // -1 = Sin definir
};

struct SystemDevInfo {
    const char *last_daily;   // "Nunca" o "18 dic 2026 · 20:00"
    const char *last_result;  // "OK" o "Falló: microSD no disponible"
    bool last_result_ok;
    uint8_t backup_count;     // 0..14
    const char *last_weekly;  // "Nunca" o fecha
    const char *pending_text; // nullptr = nada pendiente
    bool busy;                // true mientras corre un respaldo o una verificación
    SystemBackupSettings settings;
    const char *build_version; // puede ser nullptr -> "-"
    const char *build_date;
};

struct SystemDevActions {
    // settings != nullptr solo en SETTINGS_CHANGED.
    void (*action)(SystemDevAction action, const SystemBackupSettings *settings, void *context);
    void *context;
};

// Los textos de Info se copian dentro de la pantalla; no hace falta que sobrevivan a la llamada.
lv_obj_t *create_system_dev_screen(lv_obj_t *screen, const SystemDevInfo &info,
                                   SystemDevActions actions);

// Refresca los textos de estado y el estado de los botones sin reconstruir la pantalla (se
// llama cada ~1 s mientras está abierta). NO sobrescribe los horarios que el maestro está
// editando: info.settings solo se usa al crear la pantalla.
void system_dev_update(lv_obj_t *screen, const SystemDevInfo &info);

} // namespace banco_ui
