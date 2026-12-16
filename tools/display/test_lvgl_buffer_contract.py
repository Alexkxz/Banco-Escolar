import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ADAPTER_PATH = ROOT / "src/esp_lv_adapter_arduino.cpp"
ADAPTER = ADAPTER_PATH.read_text(encoding="utf-8")
LV_CONF = (ROOT / "lib/lv_conf.h").read_text(encoding="utf-8")
MAIN = (ROOT / "src/main.cpp").read_text(encoding="utf-8")


def body(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1:index]
    raise AssertionError(f"unclosed body: {signature}")


REGISTER = body(ADAPTER, "lv_display_t *esp_lv_adapter_register_display(")


class LvglBufferContractTests(unittest.TestCase):
    def test_candidates_and_rgb565_memory_sizes_are_exact(self):
        match = re.search(
            r"LVGL_BUFFER_LINE_CANDIDATES\[\]\s*=\s*\{([^}]+)\}", ADAPTER
        )
        self.assertIsNotNone(match)
        candidates = [int(value.strip()) for value in match.group(1).split(",")]
        self.assertEqual(candidates, [40, 38, 36, 34, 32, 30])
        self.assertIn("#define LV_COLOR_DEPTH 16", LV_CONF)
        self.assertIn("static_assert(sizeof(lv_color_t) == 2", ADAPTER)

        expected_pair_bytes = [128000, 121600, 115200, 108800, 102400, 96000]
        actual_pair_bytes = [800 * lines * 2 * 2 for lines in candidates]
        self.assertEqual(actual_pair_bytes, expected_pair_bytes)
        self.assertIn("static_cast<size_t>(width) * lines * sizeof(lv_color_t)", REGISTER)

    def test_two_internal_buffers_use_candidate_size_and_release_partial_pairs(self):
        allocation = REGISTER.index("void *candidate_buf1 = heap_caps_malloc(")
        allocation2 = REGISTER.index("candidate_buf2 = heap_caps_malloc(", allocation)
        fail_check = REGISTER.index(
            "if ((candidate_buf1 != nullptr) && (candidate_buf2 != nullptr))", allocation2
        )
        free_first = REGISTER.index("if (candidate_buf1 != nullptr) free(candidate_buf1);", fail_check)
        free_second = REGISTER.index("if (candidate_buf2 != nullptr) free(candidate_buf2);", free_first)
        next_terminal_error = REGISTER.index("if (!pair_selected)", free_second)
        self.assertLess(allocation, allocation2)
        self.assertLess(allocation2, fail_check)
        self.assertLess(free_first, next_terminal_error)
        self.assertLess(free_second, next_terminal_error)
        self.assertIn("MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT", REGISTER)
        self.assertIn("if (candidate_buf1 != nullptr)", REGISTER)
        self.assertIn("candidate_buf2 = heap_caps_malloc", REGISTER)
        self.assertIn("buffer_bytes = static_cast<uint32_t>(selected_buffer_bytes)", REGISTER)
        self.assertIn("buffer_bytes / sizeof(lv_color_t)", REGISTER)

    def test_failure_cancels_registration_and_reports_memory(self):
        self.assertIn("return nullptr;", REGISTER[REGISTER.index("if (!pair_selected)"):])
        self.assertIn("log_lvgl_buffer_memory_snapshot(\"antes del primer intento\")", REGISTER)
        self.assertIn("log_lvgl_buffer_memory_snapshot(\"despues de agotar intentos\")", REGISTER)
        snapshot = body(ADAPTER, "static void log_lvgl_buffer_memory_snapshot(")
        self.assertIn("heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)", snapshot)
        self.assertIn("heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)", snapshot)
        self.assertIn("heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)", snapshot)
        self.assertNotIn("esp_lv_adapter_lock(", REGISTER)

    def test_serial_diagnostics_cover_attempts_selection_and_memory(self):
        for message in (
            "Iniciando seleccion adaptativa",
            "Resolucion: %ux%u",
            "Buffers requeridos: 2",
            "Probando: %u lineas",
            "Buffer 1: %s",
            "Buffer 2: %s",
            "Liberando reservas del intento",
            "CONFIGURACION SELECCIONADA",
            "Lineas por buffer: %u",
            "RAM total reservada: %u bytes",
            "mayor bloque interno=%u bytes",
            "Estado: LISTO",
            "Estado: SIN MEMORIA",
        ):
            with self.subTest(message=message):
                self.assertIn(message, ADAPTER)

    def test_board_resolution_remains_800_by_480(self):
        self.assertIn("constexpr int SCREEN_WIDTH = 800", MAIN)
        self.assertIn("constexpr int SCREEN_HEIGHT = 480", MAIN)
        self.assertIn("s_ctx.disp_drv.hor_res = width", REGISTER)
        self.assertIn("s_ctx.disp_drv.ver_res = height", REGISTER)


if __name__ == "__main__":
    unittest.main(verbosity=2)
