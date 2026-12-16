#pragma once
#include <lvgl.h>
#include <stddef.h>

// Decodifica una miniatura JPEG de la microSD a un lv_img_dsc_t RGB565 en PSRAM.
// `sd_path` es relativo a la SD (p. ej. "Imagenes/alumnos_miniaturas/alumno-3_128.jpg").
struct AvatarImage {
    lv_img_dsc_t dsc{};
    uint8_t *pixels = nullptr;  // PSRAM; lo libera avatar_free()
};

struct AvatarTiming {
    unsigned read_ms = 0;
    unsigned decode_ms = 0;
    unsigned jpeg_bytes = 0;
};

bool avatar_load(const char *sd_path, AvatarImage &out, AvatarTiming *timing = nullptr);
void avatar_free(AvatarImage &img);

// Diagnóstico: muestra el avatar centrado sobre la capa superior (reemplaza el anterior).
// Con path nulo o vacío lo quita. Imprime tiempos por Serial.
void avatar_debug_show(const char *sd_path);
