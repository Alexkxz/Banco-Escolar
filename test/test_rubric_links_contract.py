"""Borrar y cambiar de rubro: reglas comprobadas al compilar (compilador del ESP32) y contrato del codigo."""
import subprocess
import unittest

from test_rubric_id_contract import ROOT, compiler, read

CASES = r'''
#include "services/rubric_ids.h"
#include "services/rubric_links.h"
using namespace rubric_links;

// Dos actividades de la asignatura 2 en rubros distintos (7 y 8); se borra el 7.
struct Act { uint16_t subject, rubric; };
constexpr Act A{2, 7}, B{2, 8};
constexpr uint16_t after[] = {1, 8};
static_assert(uses(A.subject, A.rubric, 2, 7) && !uses(B.subject, B.rubric, 2, 7), "cuenta solo la del rubro borrado");
static_assert(!listed(after, 2, A.rubric), "la del rubro borrado queda sin rubro");
static_assert(listed(after, 2, B.rubric), "la otra no cambia");
static_assert(!uses(3, 7, 2, 7), "otra asignatura no cuenta");
static_assert(!uses(2, 0, 2, 0), "sin rubro no cuenta");

// La elegida pasa de 7 a 9. "Todas": las de 7 y las sin rubro; nunca las de otro rubro.
static_assert(movable(7, true, 7, 9), "mismo rubro anterior");
static_assert(movable(0, false, 7, 9), "sin rubro");
static_assert(movable(5, false, 7, 9), "rubro borrado");
static_assert(!movable(8, true, 7, 9), "en otro rubro");
static_assert(!movable(9, true, 7, 9), "ya esta en el destino");
static_assert(!movable(8, true, 0, 9), "sin rubro anterior no arrastra a otras con rubro");
static_assert(!movable(0, false, 7, 0), "Sin vincular no arrastra");

static_assert(moves(Choice::ONLY_THIS, true, false) && !moves(Choice::ONLY_THIS, false, true), "solo esta");
static_assert(moves(Choice::ALL, true, false) && moves(Choice::ALL, false, true) && !moves(Choice::ALL, false, false), "todas");
static_assert(!moves(Choice::CANCEL, true, true) && !moves(Choice::CANCEL, false, true), "cerrar no mueve ninguna");
'''


def body(text, signature):
    start = text.index(signature)
    end = text.index("\n}", start)
    return text[start:end]


class RubricLinksContract(unittest.TestCase):
    def test_rules_at_compile_time(self):
        result = subprocess.run([str(compiler()), "-std=gnu++17", "-fsyntax-only", "-x", "c++", "-I", str(ROOT / "src"), "-"],
                                input=CASES, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_deleting_a_rubric_writes_no_activity(self):
        evaluation = read("src/app/teacher_evaluation.cpp")
        self.assertNotIn("set_link", evaluation)
        self.assertNotIn("set_status", evaluation)
        self.assertIn("rubric_links::uses(", evaluation)

    def test_unknown_count_blocks_delete(self):
        screen = read("src/ui/teacher/teacher_eval_basic_screens.cpp")
        self.assertIn("if (used >= 0) {", body(screen, "lv_obj_t *build_rubric_delete("))
        self.assertIn("s->delete_used < 0) return;", body(screen, "void rub_delete_confirmed("))
        evaluation = read("src/app/teacher_evaluation.cpp")
        self.assertIn("activity_store::damaged_count() > 0)\n        return -1;", evaluation)
        self.assertIn("[Rubro] borrar: %s id=%u actividades=%ld", evaluation)

    def test_link_asks_before_moving_others(self):
        activities = read("src/app/teacher_activities.cpp")
        link = body(activities, "void link_rubric(")
        self.assertNotIn("set_link", link)
        self.assertIn("s_move = {s_activity, trimester, position, others};", link)
        self.assertIn("choice == rubric_links::Choice::CANCEL) return;", body(activities, "void apply_link("))

    def test_cancelled_stays_listed(self):
        activities = read("src/app/teacher_activities.cpp")
        self.assertNotIn("Status::CANCELLED) continue", activities)
        self.assertIn("default: return TeacherActivityStatus::CANCELLED;", activities)


if __name__ == "__main__":
    unittest.main()
