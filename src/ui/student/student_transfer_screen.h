#pragma once

#include "lvgl.h"

namespace banco_ui {

enum class StudentTransferAction : uint8_t {
    BACK,      // Regresar al menú
    TIMEOUT,   // sin tocar: cerrar la sesión
    SEND,      // confirmó enviar `amount` a la persona `index` (de Info.people)
    FINISHED   // cerró el resultado de un envío; index = 1 si salió bien, 0 si no
};

struct StudentTransferActions {
    void (*action)(StudentTransferAction action, uint16_t index, uint32_t amount, void *context);
    void *context;
};

struct StudentTransferPerson {
    const char *name;
    const char *grade;  // "3.º"
};

struct StudentTransferInfo {
    const char *name;
    const char *grade;
    uint32_t balance;                        // Áureos que puede enviar
    const lv_img_dsc_t *photo = nullptr;     // foto cuadrada; sin ella se usa el avatar del arte
    const StudentTransferPerson *people = nullptr;  // compañeros a quienes se puede enviar (debe vivir tanto como la pantalla)
    uint16_t people_count = 0;
};

// "Transferir": a la izquierda la foto y el saldo; a la derecha dos formas de elegir a quien
// recibe: acercando su tarjeta o eligiéndolo de una lista. Después una ventana pide el monto y
// confirma, sigue "Transfiriendo..." y el resultado. Incluye el cierre por inactividad.
lv_obj_t *create_student_transfer_screen(lv_obj_t *screen, const StudentTransferInfo &info,
                                         StudentTransferActions actions);

// La opción «Con tarjeta»: el programa lee el lector NFC y avisa con estas funciones.
bool student_transfer_waiting_card();          // la ventana de la tarjeta está esperando
void student_transfer_card_verifying();        // se leyó una tarjeta: "Verificando..."
void student_transfer_card_found(uint16_t index);        // era el compañero `index`: pide el monto
void student_transfer_card_rejected(const char *message);  // tarjeta no válida; sigue esperando
// Resultado de un SEND. Siempre se debe llamar tras recibir SEND.
void student_transfer_show_result(bool ok, const char *message);

} // namespace banco_ui
