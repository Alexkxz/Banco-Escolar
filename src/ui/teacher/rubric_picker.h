#pragma once

#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"

namespace banco_ui {

// Selector de rubro para vincular una actividad. No conoce el almacenamiento: los rubros
// se consultan por callbacks.
struct RubricSource {
    uint8_t (*count)(uint8_t trimester, void *ctx);                    // rubros del trimestre 1..3 (0 si no hay)
    const char *(*name)(uint8_t trimester, uint8_t index, void *ctx);  // index 0-based
    void *ctx;
};

// "Sin rubro" si rubric == 0; si no "T<trimestre> - <nombre del rubro rubric (1-based)>".
void rubric_link_text(const RubricSource *source, uint8_t trimester, uint8_t rubric,
                      char *out, size_t size);

typedef void (*RubricPicked)(uint8_t trimester, uint8_t rubric, void *user);  // (0,0) = sin vincular

// Ventana modal sobre `screen` para elegir trimestre y rubro. Copia `source`. Devuelve el overlay.
lv_obj_t *open_rubric_picker(lv_obj_t *screen, const RubricSource &source, uint8_t trimester,
                             uint8_t rubric, RubricPicked picked, void *user);

} // namespace banco_ui
