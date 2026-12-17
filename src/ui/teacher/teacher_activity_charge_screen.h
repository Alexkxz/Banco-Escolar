#pragma once

#include "lvgl.h"

namespace banco_ui {

// Alumnos de una actividad: pagar (premio) o cobrar, finalizar y cancelar. La pantalla no
// cambia saldos ni estados: avisa al coordinador, que registra y vuelve a dibujarla. Los
// punteros de Info deben sobrevivir a la pantalla (maximo 64 alumnos).

constexpr uint8_t TEACHER_ACTIVITY_ROWS_PER_PAGE = 4;

enum class TeacherActivityChargeAction : uint8_t {
    BACK,     // Regresar
    TIMEOUT,  // inactividad (15 s)
    CHARGED,  // confirmo el pago o cobro del alumno `index` (posicion en Info.students)
    FINISH,   // confirmo "Finalizar"
    CANCEL,   // confirmo "Cancelar"
    REMOVE    // confirmo "Eliminar actividad" (solo cerradas)
};

struct TeacherActivityChargeActions {
    void (*action)(TeacherActivityChargeAction action, uint16_t index, void *context);
    void *context;
};

struct TeacherActivityChargeStudent {
    const char *name;   // p. ej. "Alumno A"
    uint32_t balance;   // saldo actual de ejemplo, en Aureos
    bool charged;       // true: ya aparece como Pagado/Cobrado
    const char *blocked = nullptr;  // si no es nullptr: estado sin boton (p. ej. "Por confirmar")
};

struct TeacherActivityChargeInfo {
    const char *activity_name;    // p. ej. "Venta de galletas"
    const char *detail_text;      // p. ej. "Activa - 20 min"
    uint32_t amount;              // monto por alumno, en Aureos
    const TeacherActivityChargeStudent *students;
    uint16_t student_count;
    bool reward = false;   // true: el alumno gana Aureos (Pagar); false: paga (Cobrar)
    bool closed = false;   // finalizada o cancelada: solo consulta
    uint16_t page = 0;     // pagina inicial
    const char *message = nullptr;  // aviso que el maestro debe cerrar
};

lv_obj_t *create_teacher_activity_charge_screen(lv_obj_t *screen,
                                                const TeacherActivityChargeInfo &info,
                                                TeacherActivityChargeActions actions);

} // namespace banco_ui
