#pragma once

#include <stdint.h>

// Reglas de Evaluacion sin pantalla ni almacenamiento; se comprueban al compilar en
// test/test_evaluation_card_contract.py.
namespace evaluation_rules {

// Lo que se puede mostrar segun la microSD.
enum class View : uint8_t {
    NO_CARD,     // no hay tarjeta
    UNREADABLE,  // hay tarjeta pero sus archivos no se pueden leer: no se edita ni se escribe encima
    EMPTY,       // hay tarjeta y aun no tiene asignaturas
    SUBJECTS
};

// `readable`: el indice se leyo (o la tarjeta no tiene datos de Evaluacion). `skipped`: archivos de
// asignatura ilegibles; si no se pudo leer ninguna, la tarjeta cuenta como ilegible.
constexpr View view_for(bool card, bool readable, uint8_t count, uint8_t skipped)
{
    if (!card) return View::NO_CARD;
    if (!readable || (count == 0 && skipped != 0)) return View::UNREADABLE;
    return count == 0 ? View::EMPTY : View::SUBJECTS;
}

constexpr bool can_edit(View view) { return view == View::EMPTY || view == View::SUBJECTS; }
constexpr bool can_create_activity(View view) { return view == View::SUBJECTS; }

// `activities` < 0: no se pudieron contar.
constexpr bool can_delete_subject(int32_t activities) { return activities == 0; }

// El id de una asignatura nueva supera al guardado, al recordado en la terminal y a los que usan las
// actividades: una tarjeta vacia o distinta no hereda actividades de otra asignatura.
constexpr uint32_t next_subject_id(uint32_t stored, uint32_t mark, uint32_t used_max)
{
    uint32_t next = stored > 1 ? stored : 1;
    if (mark > next) next = mark;
    if (used_max + 1U > next) next = used_max + 1U;
    return next;
}

constexpr const char *view_message(View view)
{
    return view == View::NO_CARD ? "Inserta la microSD para ver tus asignaturas"
           : view == View::UNREADABLE ? "No se pueden leer los archivos de Evaluaci\xC3\xB3n en la microSD. No se cambiar\xC3\xA1 nada."
           : view == View::EMPTY ? "A\xC3\xBAn no tienes asignaturas" : "";
}

}  // namespace evaluation_rules
