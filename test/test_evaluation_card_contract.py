"""Borrar asignaturas y Evaluacion sin microSD: reglas comprobadas al compilar y contrato del codigo."""
import subprocess
import unittest

from test_rubric_id_contract import ROOT, compiler, read
from test_rubric_links_contract import body

CASES = r'''
#include "services/evaluation_rules.h"
using namespace evaluation_rules;

// Tres casos distintos, cada uno con su mensaje.
static_assert(view_for(false, false, 0, 0) == View::NO_CARD, "sin tarjeta");
static_assert(view_for(false, true, 3, 0) == View::NO_CARD, "retirada aunque hubiera datos");
static_assert(view_for(true, false, 0, 0) == View::UNREADABLE, "indice ilegible");
static_assert(view_for(true, true, 0, 2) == View::UNREADABLE, "ninguna asignatura legible");
static_assert(view_for(true, true, 0, 0) == View::EMPTY, "sin asignaturas");
static_assert(view_for(true, true, 2, 1) == View::SUBJECTS, "con asignaturas");
static_assert(!can_edit(View::NO_CARD) && !can_edit(View::UNREADABLE) && can_edit(View::EMPTY), "editar");
static_assert(!can_create_activity(View::NO_CARD) && !can_create_activity(View::UNREADABLE) &&
              !can_create_activity(View::EMPTY) && can_create_activity(View::SUBJECTS), "crear actividad");
static_assert(view_message(View::NO_CARD)[0] != view_message(View::UNREADABLE)[1] && view_message(View::EMPTY)[0] == 'A', "mensajes");

// Borrar asignatura: solo sin actividades y habiendolas podido contar.
static_assert(can_delete_subject(0) && !can_delete_subject(1) && !can_delete_subject(-1), "borrar");

// Una tarjeta vacia no reutiliza ids que usan las actividades.
static_assert(next_subject_id(0, 0, 0) == 1, "primera");
static_assert(next_subject_id(1, 0, 4) == 5, "supera a las actividades");
static_assert(next_subject_id(2, 9, 4) == 9, "recordado en la terminal");
'''


class EvaluationCardContract(unittest.TestCase):
    def test_rules_at_compile_time(self):
        result = subprocess.run([str(compiler()), "-std=gnu++17", "-fsyntax-only", "-x", "c++", "-I", str(ROOT / "src"), "-"],
                                input=CASES, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_no_example_subject_nor_changes_without_card(self):
        app = read("src/app/teacher_evaluation.cpp")
        for gone in ("seed(", "flush_all", "s_dirty", "Fluidez lectora"):
            self.assertNotIn(gone, app)
        self.assertIn("create_teacher_eval_blocked_screen(screen, evaluation_rules::view_message(view)", app)
        self.assertIn("if (!sd_manager.isReady()) return false;", body(app, "bool write_subject("))

    def test_failed_save_is_not_left_on_screen(self):
        app = read("src/app/teacher_evaluation.cpp")
        fail = body(app, "void fail_save()")
        self.assertIn("s_tried = false;", fail)
        self.assertIn("No se guard", body(app, "void after_failed_save("))
        self.assertGreaterEqual(app.count("fail_save();"), 6)

    def test_unreadable_card_gets_no_new_index(self):
        store = read("src/services/evaluation_store.cpp")
        self.assertIn('strncmp(entry.name.c_str(), "asig_", 5) == 0) return LoadResult::UNAVAILABLE;', store)
        self.assertIn('if (!index["asig"].is<JsonArrayConst>()) return LoadResult::UNAVAILABLE;', store)
        sync = body(read("src/app/teacher_evaluation.cpp"), "void sync_with_card()")
        self.assertNotIn("save_index", sync)
        self.assertNotIn("persist_index", sync)

    def test_subject_delete_is_blocked_twice(self):
        app = read("src/app/teacher_evaluation.cpp")
        self.assertIn("if (!evaluation_rules::can_delete_subject(activities)) {", app)
        screen = read("src/ui/teacher/teacher_eval_basic_screens.cpp")
        self.assertIn("s->activities != 0) return;", body(screen, "void form_delete_confirmed("))

    def test_only_new_activities_need_the_card(self):
        activities = read("src/app/teacher_activities.cpp")
        self.assertEqual(activities.count("evaluation_rules::can_create_activity("), 2)
        self.assertNotIn("card_view", body(activities, "void move_money("))


if __name__ == "__main__":
    unittest.main()
