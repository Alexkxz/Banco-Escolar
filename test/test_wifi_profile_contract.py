"""Source contract checks for WiFi profile persistence and UI flow."""
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
MANAGER = (ROOT / "src/network/wifi_manager.cpp").read_text(encoding="utf-8")
HEADER = (ROOT / "src/network/wifi_manager.h").read_text(encoding="utf-8")
MAIN = (ROOT / "src/main.cpp").read_text(encoding="utf-8")


class WifiProfileContract(unittest.TestCase):
    def test_bounded_multi_profile_storage_and_selected_lookup(self):
        self.assertIn("WIFI_MAX_NETWORKS = 8", MANAGER)
        self.assertIn("bool getSavedPassword(const String &ssid, String &password) const", HEADER)
        self.assertIn("getSavedPassword(network.ssid, stored_password)", MAIN)

    def test_legacy_profile_removed_only_after_new_copy_verified(self):
        migration = MANAGER[MANAGER.index("// One-time migration"):MANAGER.index("if (!fallback_suppressed_")]
        verify = migration.index('preferences_.getString("n0_s", "") == saved_ssid_')
        remove = migration.index("preferences_.remove(WIFI_SSID_KEY)")
        self.assertLess(verify, remove)
        self.assertLess(migration.index('preferences_.putUChar(WIFI_COUNT_KEY, 1)'), remove)

    def test_credentials_commit_only_after_success_and_failed_auth_can_be_corrected(self):
        update = MANAGER[MANAGER.index("void WiFiManager::update()"):]
        self.assertLess(update.index("WiFi.status() == WL_CONNECTED"), update.index("saveCredentialsUnlocked(pending_ssid_, pending_password_)") )
        self.assertIn("Revisa el nombre o la clave", MAIN)  # pantalla nueva: el fallo permite reintentar

    def test_forget_is_profile_scoped_and_clear_all_is_separate(self):
        self.assertIn("bool WiFiManager::forgetNetwork(const String &ssid)", MANAGER)
        self.assertIn("forgetNetwork(String(wifi_view_nets[index].name))", MAIN)
        self.assertNotIn("forgetAll", MAIN)  # la pantalla nueva solo olvida una red a la vez

    def test_secret_values_are_not_logged(self):
        self.assertNotIn("pending_password_.c_str()", MANAGER.replace("WiFi.begin(pending_ssid_.c_str(), pending_password_.c_str())", ""))
        self.assertNotIn("password.c_str()", MAIN)


if __name__ == "__main__":
    unittest.main()
