"""Keep native search headers alive across repeated result-filter changes."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]


class SearchHeaderLifetimeTests(unittest.TestCase):
    def test_result_order_spacing_thresholds_and_continuation_identities(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('A host C++ compiler is required')
        with tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp') as directory:
            executable = Path(directory) / 'search-layout'
            subprocess.run([compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror',
                            '-I' + str(ROOT / 'src'),
                            str(ROOT / 'tests/fixtures/paf_settings/search_layout_harness.cpp'),
                            '-o', str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)

    def test_filter_changes_keep_all_native_header_objects_alive(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('A host C++ compiler is required')
        fixture = ROOT / 'tests/fixtures/paf_settings'
        with tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp') as directory:
            executable = Path(directory) / 'search-headers'
            subprocess.run([compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror',
                            '-I' + str(fixture), '-I' + str(ROOT / 'src'),
                            str(ROOT / 'src/paf_ui/search_headers.cpp'),
                            str(fixture / 'search_headers_harness.cpp'), '-o', str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)

    def test_resources_supply_four_independent_segment_headers(self):
        root = ET.parse(ROOT / 'resource/vitube.xml')
        page = root.find(".//template[@id='search_results_template']")
        headers = [page.find(".//plane[@id='" + name + "']") for name in
                   ['search_results_spacer', 'search_results_cards_spacer',
                    'search_results_channels_spacer', 'search_results_more_spacer']]
        self.assertTrue(all(header is not None for header in headers))
        self.assertEqual(len({id(header) for header in headers}), 4)
        self.assertEqual([header.find('layout_hint').get('size') for header in headers],
                         ['856, 84', '856, 0', '856, 0', '856, 0'])

    def test_first_result_starts_below_the_youtube_header(self):
        root = ET.parse(ROOT / 'resource/vitube.xml')

        def geometry(element, attribute):
            return [float(value) for value in element.find('layout_hint').get(attribute, '0, 0').split(',')]

        top_bar = root.find(".//plane[@id='home_header']")
        page = root.find(".//plane[@id='search_results_root']")
        viewport = page.find("list_view[@id='search_results_list']")
        spacer = page.find("plane[@id='search_results_spacer']")
        bar_bottom = geometry(top_bar, 'pos')[1] - geometry(top_bar, 'size')[1] / 2
        viewport_top = geometry(page, 'pos')[1] + geometry(viewport, 'pos')[1] + geometry(viewport, 'size')[1] / 2
        first_result_top = viewport_top - geometry(spacer, 'size')[1]
        # PAF Y increases upward. The first row must be at or below the
        # shared bar's bottom, including its shield and gradient bounds.
        self.assertLessEqual(first_result_top, bar_bottom)

    def test_channel_name_has_room_for_a_full_native_text_line(self):
        root = ET.parse(ROOT / 'resource/vitube.xml')
        name = root.find(".//template[@id='search_channel_template']//text[@id='search_channel_name']")
        style = root.find(".//style_text[@id='" + name.get('style') + "']/textobj")
        height = float(name.find('layout_hint').get('size').split(',')[1])
        self.assertGreaterEqual(height, float(style.get('line_pitch')))
        self.assertGreaterEqual(height, float(style.get('font_size')) * 1.3)


if __name__ == '__main__':
    unittest.main()
