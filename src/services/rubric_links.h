#pragma once

#include <stddef.h>
#include <stdint.h>

// Que actividades toca un cambio de rubro. Logica pura que usa el firmware y que se comprueba al
// compilar en test/test_rubric_links_contract.py.
namespace rubric_links {

enum class Choice : uint8_t { CANCEL, ONLY_THIS, ALL };  // ventana "Mover tambien las otras"

// La actividad usa ese rubro de esa asignatura.
constexpr bool uses(uint16_t activity_subject, uint16_t activity_rubric, uint16_t subject, uint16_t rubric)
{
    return rubric != 0 && activity_subject == subject && activity_rubric == rubric;
}

constexpr bool listed(const uint16_t *ids, size_t count, uint16_t id)
{
    for (size_t i = 0; i < count; ++i)
        if (ids[i] == id) return true;
    return false;
}

// Otra actividad de la misma asignatura que "Todas" movera: la que tenia el mismo rubro anterior o
// ninguno (un rubro borrado cuenta como ninguno). Nunca la que ya esta en otro rubro.
constexpr bool movable(uint16_t other_rubric, bool other_exists, uint16_t old_rubric, uint16_t new_rubric)
{
    if (new_rubric == 0 || other_rubric == new_rubric) return false;
    if (!other_exists) return true;
    return old_rubric != 0 && other_rubric == old_rubric;
}

// `selected`: la actividad que eligio el maestro. Cerrar la ventana (CANCEL) no mueve ninguna.
constexpr bool moves(Choice choice, bool selected, bool is_movable)
{
    return choice != Choice::CANCEL && (selected || (choice == Choice::ALL && is_movable));
}

}  // namespace rubric_links
