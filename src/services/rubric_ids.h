#pragma once

#include <stddef.h>
#include <stdint.h>

// Numero fijo de cada rubro dentro de su asignatura. Logica pura (se comprueba al compilar en
// test/test_rubric_id_contract.py): sin almacenamiento ni pantalla.
namespace rubric_ids {

constexpr uint32_t MAX_ID = 65535;  // 16 bits en el archivo de la actividad
constexpr size_t MAX_COUNT = 36;    // 12 rubros x 3 trimestres

// Da un id nuevo a los rubros con id 0 o repetido (TODOS los repetidos: asi una actividad nunca
// queda ligada a otro rubro). `next` entra con el siguiente guardado (0 si no habia) y sale con el
// siguiente a guardar; los ids nuevos son mayores que `used_max` (el mas alto que usan las
// actividades). Sin ids libres el rubro queda en 0 (no se puede vincular): nunca se reutilizan.
// true si cambio algun id.
constexpr bool assign(uint16_t *ids, size_t count, uint32_t &next, uint16_t used_max)
{
    if (count > MAX_COUNT) count = MAX_COUNT;
    uint32_t floor = next > 1 ? next : 1;
    if (used_max + 1U > floor) floor = used_max + 1U;
    bool fresh[MAX_COUNT] = {};
    for (size_t i = 0; i < count; ++i) {
        if (ids[i] != 0 && ids[i] + 1U > floor) floor = ids[i] + 1U;
        fresh[i] = ids[i] == 0;
        for (size_t j = 0; j < count; ++j)
            if (j != i && ids[j] == ids[i]) fresh[i] = true;
    }
    bool changed = false;
    for (size_t i = 0; i < count; ++i) {
        if (!fresh[i]) continue;
        const uint16_t value = floor <= MAX_ID ? static_cast<uint16_t>(floor++) : 0;
        if (value != ids[i]) changed = true;
        ids[i] = value;
    }
    next = floor;
    return changed;
}

// Solo se puede vincular un rubro cuyo id ya esta en la microSD: `saved_next` es el siguiente id
// del ultimo guardado correcto (0 si no se ha podido guardar).
constexpr bool linkable(uint16_t id, uint32_t saved_next) { return id != 0 && id < saved_next; }

}  // namespace rubric_ids
