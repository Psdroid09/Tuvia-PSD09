"""The app ships as Tuvia: package identity, data folder and visible text."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class AppIdentityTests(unittest.TestCase):
    def test_package_identity(self):
        cmake = (ROOT / 'CMakeLists.txt').read_text(encoding='utf8')
        self.assertIn('vita_create_vpk(Tuvia.vpk "TUVI00001"', cmake)
        self.assertRegex(cmake, r'VERSION "\d\d\.\d\d" NAME "Tuvia"')

    def test_data_folder(self):
        app = (ROOT / 'src/app.h').read_text(encoding='utf8')
        self.assertIn('#define VITUBE_APP_NAME "Tuvia"', app)
        self.assertIn('#define VITUBE_DATA_DIR "ux0:data/Tuvia"', app)
        log = (ROOT / 'src/log.c').read_text(encoding='utf8')
        self.assertIn('#define VT_BOOT_DIR "ux0:data/Tuvia"', log)
        self.assertIn('#define VT_BOOT_FALLBACK_DIR "ur0:data/Tuvia"', log)

    def test_no_old_name_in_visible_text(self):
        # Every language catalogue, the exit menu title and the console log.
        for path in sorted((ROOT / 'resource/locale').glob('*.xml')):
            self.assertNotIn('ViTube', path.read_text(encoding='utf8'), path.name)
        probe = (ROOT / 'src/paf_ui/probe.cpp').read_text(encoding='utf8')
        self.assertIn('else menu(VITUBE_APP_NAME, vt_str(S_APP_HINT),', probe)
        self.assertNotIn('"ViTube', (ROOT / 'src/paf_ui/runtime.c').read_text(encoding='utf8'))


if __name__ == '__main__':
    unittest.main()
