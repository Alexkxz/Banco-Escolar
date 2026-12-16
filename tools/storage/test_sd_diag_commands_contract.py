import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MANAGER = (ROOT / "src/storage/sd_manager.cpp").read_text(encoding="utf-8")
HEADER = (ROOT / "src/storage/sd_manager.h").read_text(encoding="utf-8")
DIAGNOSTIC = (ROOT / "src/diagnostics/sd_file_test.cpp").read_text(encoding="utf-8")
SERIAL = (ROOT / "src/diagnostics/terminal_capture.cpp").read_text(encoding="utf-8")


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


def diag_file_root_guard_accepts(path):
    if path is None:
        return False
    for prefix in ("Imagenes/", "panel-maestro/"):
        if path.startswith(prefix):
            relative = path[len(prefix):]
            return bool(relative) and "\\" not in relative
    return False


class SdDiagCommandContractTests(unittest.TestCase):
    def test_info_is_manual_read_only_and_reports_available_metadata(self):
        info = body(DIAGNOSTIC, "void sd_file_info_test_run()")
        self.assertIn('strcmp(line, "SD DIAG INFO")', SERIAL)
        self.assertIn("sd_file_info_test_run();", SERIAL)
        for token in ("cardType()", "cardSectorCount()", "cardSectorSizeBytes()",
                      "cardCapacityBytes()", "filesystemTypeCode()",
                      "filesystemStatsAvailable()", "totalBytes()", "freeBytes()"):
            self.assertIn(token, info)
        for forbidden in ("createDirectory(", "createFileExclusive(", "writeFile(",
                          "removeFile(", "rename(", "unlink(", "format("):
            self.assertNotIn(forbidden, info)
        self.assertIn("NO DISPONIBLE", info)

    def test_exclusive_create_cannot_truncate_or_recover_existing_paths(self):
        create = body(MANAGER, "SdFileResult SDManager::createFileExclusive(")
        self.assertIn("SdFileResult createFileExclusive(", HEADER)
        self.assertIn("O_WRONLY | O_CREAT | O_EXCL", create)
        self.assertNotIn("recoverWrite(", create)
        self.assertNotIn("unlink(", create)
        self.assertNotIn("rename(", create)
        self.assertIn("fsync(descriptor)", create)
        self.assertIn("close(descriptor)", create)
        self.assertIn("if (count < 0 && errno == EINTR) continue", create)

    def test_write_command_preserves_created_file_and_checks_exact_data(self):
        write = body(DIAGNOSTIC, "void sd_file_write_test_run()")
        self.assertIn('strcmp(line, "SD DIAG WRITE")', SERIAL)
        self.assertIn("createDirectory(WRITE_TEST_DIRECTORY)", write)
        self.assertIn("createFileExclusive(relative_path", write)
        self.assertIn("esp_random()", write)
        self.assertIn("sd_manager.readFile(relative_path, contents)", write)
        self.assertIn("memcmp(contents.data(), WRITE_TEST_CONTENT", write)
        self.assertIn("diag_capture::crc32", write)
        self.assertIn("RESULTADO: PASS", write)
        self.assertIn("RESULTADO: FALLO", write)
        for forbidden in ("writeFile(", "removeFile(", "rename(", "unlink(", "format("):
            self.assertNotIn(forbidden, write)

    def test_list_is_manual_non_recursive_and_limits_displayed_entries(self):
        listing = body(DIAGNOSTIC, "void sd_file_list_test_run()")
        printer = body(DIAGNOSTIC, "bool print_sd_directory(")
        self.assertIn('strcmp(line, "SD DIAG LIST") == 0', SERIAL)
        self.assertIn("sd_file_list_test_run();", SERIAL)
        self.assertIn('print_sd_directory("Imagenes")', listing)
        self.assertIn('print_sd_directory("panel-maestro")', listing)
        self.assertIn("sd_manager.listDirectory(path, entries)", printer)
        self.assertIn("SD_DIAG_LIST_LIMIT = 10", DIAGNOSTIC)
        self.assertIn("entries.size() < SD_DIAG_LIST_LIMIT", printer)
        self.assertNotIn("streamFile(", printer)
        self.assertNotIn("fopen(", printer)
        for forbidden in ("createDirectory(", "createFileExclusive(", "writeFile(",
                          "removeFile(", "rename(", "unlink(", "format("):
            self.assertNotIn(forbidden, listing + printer)

    def test_file_command_is_restricted_and_streams_without_modifying(self):
        reader = body(DIAGNOSTIC, "void sd_file_read_file_test_run(const char *relative_path)")
        path_guard = body(DIAGNOSTIC, "bool is_allowed_sd_diag_file_path(")
        self.assertIn('constexpr char SD_DIAG_FILE_PREFIX[] = "SD DIAG FILE "', SERIAL)
        self.assertIn("sd_file_read_file_test_run(path);", SERIAL)
        self.assertIn('"Imagenes/"', path_guard)
        self.assertIn('"panel-maestro/"', path_guard)
        self.assertIn("strchr(relative, '\\\\') == nullptr", path_guard)
        self.assertNotIn("strchr(relative, '/')", path_guard)
        stream_file = body(MANAGER, "SdFileResult SDManager::streamFile(")
        self.assertIn("validateAndBuildPath(path, full_path)", stream_file)
        self.assertIn("sd_manager.streamFile(relative_path", reader)
        self.assertIn("read_only_stream_chunk", reader)
        self.assertIn("bytes_streamed == check.expected_size", reader)
        self.assertIn("memory_before", reader)
        self.assertIn("memory_after", reader)
        self.assertIn("SD_DIAG_FILE_TIMEOUT_MS = 15000", DIAGNOSTIC)
        for forbidden in ("readFile(", "fileSize(", "fileExists(", "listDirectory(",
                          "createDirectory(", "createFileExclusive(", "writeFile(",
                          "removeFile(", "rename(", "unlink(", "format(", "Serial.write("):
            self.assertNotIn(forbidden, reader)
        chunk = body(DIAGNOSTIC, "bool read_only_stream_chunk(")
        self.assertIn("return false", chunk)
        self.assertIn("check->timed_out = true", chunk)
        self.assertNotIn("Serial", chunk)

    def test_nested_file_routes_are_allowed_but_roots_and_escape_paths_are_blocked(self):
        valid = (
            "Imagenes/Alumnos/Alumno-3.png",
            "Imagenes/Sistema/Banco_Escolar_Bienvenida_800x480.png",
            "panel-maestro/maestro/assets/logo.png",
            "Imagenes/inmediata.png",
        )
        invalid_by_command_guard = (
            None,
            "",
            "Imagenes/",
            "panel-maestro/",
            "/sdcard/Imagenes/Sistema/image.png",
            "otra-carpeta/image.png",
            "Imagenes\\Sistema\\image.png",
        )
        for path in valid:
            with self.subTest(path=path):
                self.assertTrue(diag_file_root_guard_accepts(path))
        for path in invalid_by_command_guard:
            with self.subTest(path=path):
                self.assertFalse(diag_file_root_guard_accepts(path))

        path_validator = (ROOT / "src/storage/sd_path.h").read_text(encoding="utf-8")
        self.assertIn('validate_sd_path("../outside") == SdPathError::INVALID_COMPONENT', path_validator)
        self.assertIn('validate_sd_path("data/../outside") == SdPathError::INVALID_COMPONENT', path_validator)
        self.assertIn('validate_sd_path("data//file") == SdPathError::INVALID_COMPONENT', path_validator)
        self.assertIn('validate_sd_path("/data/file") == SdPathError::ABSOLUTE', path_validator)
        self.assertIn("validateAndBuildPath(path, full_path)",
                      body(MANAGER, "SdFileResult SDManager::streamFile("))


if __name__ == "__main__":
    unittest.main(verbosity=2)
