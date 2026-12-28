#pragma once

// Espejo del historial de movimientos en la microSD (etapa 2 de docs/PLAN_ALMACENAMIENTO.md).
// La memoria interna sigue siendo la fuente de verdad; cada movimiento confirmado se copia a
// historial/AAAA-MM.ndjson (solo agrega, misma línea JSON que la flash). Nunca bloquea ni hace fallar
// un movimiento: si la SD no está, reintenta después. Idempotente por id.
namespace history_mirror {

// Avisa que hay movimientos nuevos (llamar tras confirmarlos en la flash). Solo marca un indicador.
void notify_changed();

// Llamar desde loop(): copia un poco por vez cuando hay tarjeta y trabajo pendiente.
void service();

// Revisa que la copia de cada mes en la SD sea IDÉNTICA a lo que dice la flash; si no, la reconstruye
// (archivo nuevo, se verifica y se reemplaza). La flash manda: la SD nunca cambia la flash.
bool verify_all(bool verbose);
// Solo pruebas: deja cortada la última línea del archivo del mes actual.
bool damage_current_month_for_test();

// Para diagnóstico: movimientos de la flash ya procesados y si queda trabajo.
unsigned processed_count();
bool pending();

}  // namespace history_mirror
