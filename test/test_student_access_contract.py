"""Source contract checks for student passwords, first card entry, student settings and boot wait."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


MAIN = read("src/main.cpp")
ACCESS = read("src/services/access_control.cpp")
DATA = read("src/app/teacher_data.cpp")
LOGIN = read("src/ui/auth/user_login_screen.cpp")
PASSWORD = read("src/ui/student/student_password_screen.cpp")


def body(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class StudentPasswordStorage(unittest.TestCase):
    def test_student_codes_are_salted_hashes_per_student_and_never_printed(self):
        self.assertIn('snprintf(key, sizeof(key), "s%u"', ACCESS)
        for name in ("has_student_code", "set_student_code", "verify_student_code", "clear_student_code"):
            self.assertIn(f"bool {name}(", ACCESS)
        self.assertNotRegex(ACCESS, r"Serial\.")
        self.assertNotRegex(PASSWORD, r"Serial\.")

    def test_id_zero_is_the_teacher_and_never_a_student_code(self):
        for name in ("has_student_code", "set_student_code", "verify_student_code", "clear_student_code"):
            self.assertRegex(body(ACCESS, f"bool {name}("), r"id == 0")

    def test_deleting_a_student_clears_the_code_and_reset_needs_teacher_confirmation(self):
        self.assertIn("access_control::clear_student_code(job.id)", DATA)
        self.assertIn("RESET_CODE_CONFIRMED", DATA)


class StudentLoginFlow(unittest.TestCase):
    def test_everyone_needs_a_password_and_each_checks_own_code(self):
        self.assertIn("bool login_needs_password(uint32_t, void *) { return true; }", MAIN)
        verify = body(MAIN, "bool login_verify(")
        self.assertIn("verify_student_code", verify)
        self.assertIn("verify_teacher_code", verify)

    def test_first_card_entry_creates_the_password_before_the_session(self):
        action = body(MAIN, "void card_wait_action_event(")
        self.assertLess(action.index("has_student_code(card_wait_student)"),
                        action.index("session_student_id = card_wait_student"))
        self.assertIn("first_code_student", action)
        self.assertIn("actions.open_user_id = first_code_student", MAIN)
        self.assertIn("open_user_id", LOGIN)


class StudentSettings(unittest.TestCase):
    def test_password_change_verifies_current_and_saves_for_the_session_student(self):
        self.assertIn("verify_student_code(session_student_id, digits)", MAIN)
        self.assertIn("set_student_code(session_student_id, digits)", MAIN)
        self.assertIn("StudentPasswordAction::TIMEOUT", MAIN)

    def test_student_theme_is_restored_when_the_session_ends(self):
        update = body(MAIN, "void update_student_theme_for(")
        self.assertIn("device_theme_saved = current_theme", update)
        self.assertIn("current_theme = device_theme_saved", update)
        self.assertLess(MAIN.index("update_student_theme_for(pantalla);"),
                        MAIN.index("banco_ui::set_light_theme(current_theme == AppTheme::LIGHT);"))

    def test_new_screens_are_inside_the_student_screen_range_and_stats_capacity(self):
        self.assertIn("pantalla <= PANTALLA_ALUMNO_APARIENCIA", MAIN)
        self.assertIn("PerformanceScreenStats performance_stats[64]", MAIN)
        self.assertIn("PANTALLA_ALUMNO_APARIENCIA < 64", MAIN)


class BootWait(unittest.TestCase):
    def test_boot_waits_for_saved_network_and_time_but_does_not_stall_without_network(self):
        loop = body(MAIN, "if (!boot_wifi_resolved) {\n        const WiFiState wifi_state")
        self.assertIn("!wifi_manager.hasSavedCredentials()", loop)
        self.assertIn("BOOT_WIFI_MAX_WAIT_MS", loop)
        self.assertIn("BOOT_NTP_WAIT_MS", loop)
        self.assertNotIn("WiFiState::DISCONNECTED && elapsed", loop)  # the old early exit
        waits = int(re.search(r"BOOT_WIFI_MAX_WAIT_MS = (\d+)", MAIN).group(1))
        self.assertLessEqual(waits, 30000)


if __name__ == "__main__":
    unittest.main()
