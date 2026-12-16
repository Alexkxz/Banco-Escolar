#pragma once

#include "lvgl.h"

namespace banco_ui {

// Pantalla "Almacenamiento". SOLO DISENO VISUAL: los valores son DATOS DE EJEMPLO inventados
// que llegan por Info. Solo informacion y acciones seguras: no hay ningun boton que formatee
// ni que ejecute autopruebas de almacenamiento.

enum class SystemStorageAction : uint8_t {
    BACK,
    REFRESH,  // "Actualizar": vuelve a leer los datos
    CHECK,    // "Revisar": revision de solo lectura
    TIMEOUT
};

struct SystemStorageActions {
    void (*action)(SystemStorageAction action, void *context);
    void *context;
};

struct SystemStorageVolume {
    bool ready;          // true: "Lista"; false: "No detectada" (no se muestran cifras)
    uint32_t total_kb;   // capacidad total en KB
    uint32_t used_kb;    // usado en KB (se limita a total_kb)
};

struct SystemStorageInfo {
    SystemStorageVolume internal_memory; // "Memoria interna"
    SystemStorageVolume sd_card;         // "Tarjeta microSD"
    uint32_t students_saved;
    uint32_t movements_saved;
};

// El color de la barra depende del porcentaje usado: menos de 70 % verde, menos de 90 % ambar,
// desde 90 % rojo. Si Info cambia, se reconstruye la pantalla.
lv_obj_t *create_system_storage_screen(lv_obj_t *screen, const SystemStorageInfo &info,
                                       SystemStorageActions actions);

} // namespace banco_ui
