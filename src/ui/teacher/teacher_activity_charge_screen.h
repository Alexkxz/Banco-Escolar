#pragma once

#include "lvgl.h"

#include "rubric_picker.h"

namespace banco_ui {

// Alumnos de una actividad: pagar (premio) o cobrar, finalizar y cancelar. La pantalla no
// cambia saldos ni estados: avisa al coordinador, que registra y vuelve a dibujarla. Los
// punteros de Info deben sobrevivir a la pantalla (maximo 255 alumnos).

constexpr uint8_t TEACHER_ACTIVITY_ROWS_PER_PAGE = 4;

enum class TeacherActivityChargeAction : uint8_t {
    BACK,     // Regresar
    TIMEOUT,  // inactividad (15 s)
    CHARGED,  // confirmo el pago o cobro del alumno `index` (posicion en Info.students)
    FINISH,   // confirmo "Finalizar"
    CANCEL,   // confirmo "Cancelar"
    REMOVE,   // confirmo "Eliminar actividad" (solo cerradas)
    LINK_RUBRIC, // eligio rubro: index = (trimestre<<8)|rubro (0 = sin vincular)
    MOVE_ONLY,   // "Solo esta"
    MOVE_ALL,    // "Todas"
    MOVE_CANCEL  // cerro la ventana sin elegir: no se mueve ninguna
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
    const RubricSource *rubric_source = nullptr;  // si no es nullptr: boton para vincular a un rubro
    uint8_t trimester = 0;  // vinculo actual (0 = ninguno)
    uint8_t rubric = 0;     // 1-based dentro del trimestre; 0 = sin rubro
    uint16_t move_count = 0;            // > 0: preguntar si se mueven tambien esas otras actividades
    const char *move_target = nullptr;  // rubro de destino, p. ej. "T1 - Tareas"
};

lv_obj_t *create_teacher_activity_charge_screen(lv_obj_t *screen,
                                                const TeacherActivityChargeInfo &info,
                                                TeacherActivityChargeActions actions);

} // namespace banco_ui
