"""Id fijo de rubro: reglas comprobadas al compilar (compilador del ESP32) y contrato del codigo."""
import os
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]

CASES = r'''
#include "services/rubric_ids.h"
using rubric_ids::assign;
using rubric_ids::linkable;

struct Result { uint16_t id[4]; uint32_t next; bool changed; };
constexpr Result run(uint16_t a, uint16_t b, uint16_t c, uint16_t d, uint32_t next, uint16_t used)
{
    Result r{{a, b, c, d}, next, false};
    r.changed = assign(r.id, 4, r.next, used);
    return r;
}
#define IS(r, a, b, c, d, n) static_assert(r.id[0] == a && r.id[1] == b && r.id[2] == c && r.id[3] == d && r.next == n, #r)

// Punto 3: sin ids ni sig_r, los nuevos superan a los que usan las actividades.
constexpr Result fresh = run(0, 0, 0, 0, 0, 7);
IS(fresh, 8, 9, 10, 11, 12);
// Sin sig_r pero con ids: se conservan los validos.
constexpr Result kept = run(2, 5, 0, 3, 0, 9);
IS(kept, 2, 5, 10, 3, 11);
// Repetidos: cambian todos, asi ninguna actividad queda en otro rubro.
constexpr Result repeated = run(4, 4, 2, 0, 3, 4);
IS(repeated, 5, 6, 2, 7, 8);
// Con todo correcto no cambia nada; sig_r se conserva (no se reutiliza el borrado).
constexpr Result same = run(1, 2, 3, 4, 20, 9);
IS(same, 1, 2, 3, 4, 20);
static_assert(!same.changed && fresh.changed, "changed flag");
// Reordenar no mueve ids.
constexpr Result reordered = run(4, 3, 2, 1, 5, 4);
IS(reordered, 4, 3, 2, 1, 5);
// Sin ids libres: quedan en 0, nunca se reutiliza.
constexpr Result full = run(65535, 0, 0, 1, 0, 0);
IS(full, 65535, 0, 0, 1, 65536);

// Punto 2: solo se vincula lo que ya esta guardado.
static_assert(!linkable(0, 10), "sin id");
static_assert(!linkable(3, 0), "nunca se guardo");
static_assert(!linkable(10, 10), "rubro nuevo sin guardar");
static_assert(linkable(9, 10), "guardado");
'''


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def compiler():
    core = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
    found = sorted(core.glob("packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-g++*"))
    return found[0] if found else None


class RubricIdContract(unittest.TestCase):
    def test_rules_at_compile_time(self):
        gxx = compiler()
        self.assertIsNotNone(gxx, "falta el compilador del ESP32")
        result = subprocess.run([str(gxx), "-std=gnu++17", "-fsyntax-only", "-x", "c++", "-I", str(ROOT / "src"), "-"],
                                input=CASES, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_link_needs_saved_id(self):
        evaluation = read("src/app/teacher_evaluation.cpp")
        activities = read("src/app/teacher_activities.cpp")
        self.assertIn("rubric_ids::linkable(rubric.id, s_store->subjects[subject].rubric_saved) ? rubric.id : 0", evaluation)
        saved = evaluation.index("if (!evaluation_store::save_subject(subject,")
        self.assertLess(saved, evaluation.index("subject.rubric_saved = subject.rubric_next;"))
        # al crear, al preguntar por las otras y al guardar el vinculo
        self.assertEqual(activities.count("teacher_evaluation::linkable_rubric_id("), 3)
        self.assertIn("if (activity.rubric_id == 0) {", activities)
        self.assertIn("no se vincul", activities)

    def test_new_ids_beat_activities(self):
        evaluation = read("src/app/teacher_evaluation.cpp")
        self.assertIn("rubric_ids::assign(ids, count, next, used_rubric_max(subject.id))", evaluation)
        self.assertIn("if (!activity_store::load()) return;", evaluation)

    def test_file_formats(self):
        store = read("src/storage/teacher_activity_store.cpp")
        self.assertIn("activity->rubric_id = version == VERSION_3 ? header.rubric_id : 0;", store)
        self.assertIn("sizeof(FileHeader) == 88", store)
        catalog = read("src/services/evaluation_store.cpp")
        for text in ('document["sig_r"] = subject.rubric_next;', 'item["id"] = rubrics[t][i].id;', 'item["id"] | 0UL'):
            self.assertIn(text, catalog)


if __name__ == "__main__":
    unittest.main()
