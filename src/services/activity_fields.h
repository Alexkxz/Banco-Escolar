#pragma once

#include <stddef.h>
#include <stdint.h>

// Campos formativos de las actividades ("Lenguajes", ...). Los configura el maestro al crear una
// actividad; se guardan en NVS (`banco_fld`) y la lista empieza vacia. Una actividad guarda el
// numero 1-based del campo (0 = sin campo). La lista solo crece: un numero nunca cambia de lugar.
// Independiente de LVGL; llamar desde la tarea de LVGL.
namespace activity_fields {

constexpr uint8_t MAX_FIELDS = 40;
constexpr size_t NAME_BYTES = 40;  // con el fin de cadena (24 caracteres UTF-8 como maximo en pantalla)

uint8_t count();
// Arreglo estable de `count()` nombres (se actualiza con add()).
const char *const *names();
// Agrega un campo; si ya existe uno igual (sin distinguir mayusculas ASCII) no lo duplica.
// Devuelve el numero de campos tras la operacion, o 0 si el nombre es invalido o no cabe/guarda.
int add(const char *name);
// Numero 1-based de un nombre, o 0.
uint8_t find(const char *name);
// Nombre del campo n (1-based), o nullptr.
const char *name_of(uint8_t number);

}  // namespace activity_fields
