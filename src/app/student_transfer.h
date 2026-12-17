#pragma once

#include <stdint.h>

#include "lvgl.h"

// Transferencias de Áureos entre alumnos (menú del alumno -> Transferir). Todo se llama desde
// la tarea de LVGL. El dinero se mueve en dos movimientos (sale de una cuenta y entra en la
// otra): antes de empezar se guarda un registro en /data/xfer.bin y, si un corte de luz o un
// error de escritura deja la transferencia a medias, recover() la termina sin duplicarla.
namespace student_transfer {

struct Hooks {
    void (*home)();    // volver al menú del alumno
    void (*redraw)();  // volver a dibujar la pantalla de Transferir (saldo nuevo)
    void (*logout)();  // cerrar la sesión
};

// Dibuja Transferir para el alumno en sesión. false si no se pudo leer su cuenta.
bool create(lv_obj_t *screen, uint8_t student_id, const Hooks &hooks);

// Opción «Con tarjeta»: main.cpp lee el lector y avisa.
bool waiting_for_card();
void show_verifying();
void on_card(const uint8_t *uid, uint8_t length);

// Termina una transferencia que quedó a medias. Es seguro llamarla varias veces.
void recover();

}  // namespace student_transfer
