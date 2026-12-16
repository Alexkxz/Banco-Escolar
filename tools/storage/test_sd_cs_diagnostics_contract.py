import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SD_MANAGER_H = (ROOT / "src/storage/sd_manager.h").read_text(encoding="utf-8")
SD_MANAGER = (ROOT / "src/storage/sd_manager.cpp").read_text(encoding="utf-8")
SD_DIAG = (ROOT / "src/diagnostics/sd_file_test.cpp").read_text(encoding="utf-8")
EXPANDER_H = (ROOT / "lib/ESP32_IO_Expander/src/port/esp_io_expander.h").read_text(encoding="utf-8")
EXPANDER_C = (ROOT / "lib/ESP32_IO_Expander/src/port/esp_io_expander.c").read_text(encoding="utf-8")
CH422G = (ROOT / "lib/ESP32_IO_Expander/src/port/esp_io_expander_ch422g.c").read_text(encoding="utf-8")
BASE_H = (ROOT / "lib/ESP32_IO_Expander/src/chip/esp_expander_base.hpp").read_text(encoding="utf-8")
BASE_CPP = (ROOT / "lib/ESP32_IO_Expander/src/chip/esp_expander_base.cpp").read_text(encoding="utf-8")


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


class SdChipSelectDiagnosticsContractTests(unittest.TestCase):
    def test_expander_reports_mutex_acquisition_and_raw_result(self):
        self.assertIn("esp_io_expander_set_level_with_diagnostics", EXPANDER_H)
        diagnostic = body(EXPANDER_C, "esp_err_t esp_io_expander_set_level_with_diagnostics(")
        self.assertLess(diagnostic.index("esp_io_expander_operation_begin"),
                        diagnostic.index("*mutex_acquired = true"))
        self.assertIn("handle->defer_error_logs = true", diagnostic)
        self.assertLess(diagnostic.index("handle->defer_error_logs = false"),
                        diagnostic.index("esp_io_expander_operation_end"))
        self.assertIn("return ret", diagnostic)
        self.assertIn("digitalWriteWithDiagnostics", BASE_H)
        self.assertIn("esp_io_expander_set_level_with_diagnostics", BASE_CPP)

    def test_i2c_failure_logging_is_deferred_for_the_diagnostic_call(self):
        output_write = body(CH422G, "static esp_err_t write_output_reg_unlocked(")
        self.assertIn("if (!handle->defer_error_logs)", output_write)
        self.assertIn("return ret", output_write)
        self.assertNotIn("ESP_RETURN_ON_ERROR", output_write)

    def test_sd_callback_collects_bounded_metrics_without_logging_under_locks(self):
        callback = body(SD_MANAGER, "bool SDManager::setExternalSdCs(bool selected)")
        self.assertIn("micros()", callback)
        self.assertIn("digitalWriteWithDiagnostics", callback)
        self.assertIn("mutex_acquired", callback)
        self.assertIn("xTaskGetCurrentTaskHandle()", callback)
        self.assertNotIn("Serial", callback)
        self.assertIn("SdChipSelectDiagnostics *chip_select_diagnostics = nullptr", SD_MANAGER_H)
        stream = body(SD_MANAGER, "SdFileResult SDManager::streamFile(")
        self.assertIn("SLICE_BYTES = 1024", stream)
        self.assertIn("FAST_READ_BYTES = 8192", stream)
        self.assertIn("beginChipSelectTrace()", stream)
        self.assertIn("endChipSelectTrace()", stream)

    def test_diagnostic_emits_one_summary_after_stream_returns(self):
        reader = body(SD_DIAG, "void sd_file_read_file_test_run(const char *relative_path)")
        stream_end = reader.index("sd_manager.streamFile(")
        summary = reader.index("[SD-CS] TRACE FIN")
        self.assertLess(stream_end, summary)
        self.assertIn("[SD-CS] TRACE INICIO", reader)
        self.assertIn("mutex_ok=", reader)
        self.assertIn("i2c_resultado=", reader)
        self.assertEqual(reader.count("[SD-CS] TRACE FIN"), 1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
