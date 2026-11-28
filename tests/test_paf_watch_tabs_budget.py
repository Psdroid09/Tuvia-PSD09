"""Keep decorative native widgets below the observed firmware draw limit."""
from pathlib import Path
import unittest
import xml.etree.ElementTree as E

ROOT = Path(__file__).resolve().parents[1]


class WatchTabsBudgetTests(unittest.TestCase):
    def setUp(self):
        self.resource = E.parse(ROOT / 'resource/vitube.xml').getroot()
        self.page = self.resource.find("./pagetable/page[@id='watch']")

    @staticmethod
    def widgets(node):
        return sum(n.tag in {'plane', 'button', 'image_button', 'text'}
                   for n in node.iter())

    def test_active_decorations_reserve_capacity_for_content_and_dialogs(self):
        selected = self.page.find(".//plane[@id='watch_tab_selected']")
        for background, shadow in [('left', 'comments'), ('right', 'suggested')]:
            with self.subTest(selected=shadow):
                base = self.page.find(".//plane[@id='watch_tabs_background_" + background + "']")
                bands = self.page.find(".//plane[@id='watch_tabs_shadow_" + shadow + "']")
                # Native clip viewports and their transparent content carriers.
                count = self.widgets(base) + self.widgets(bands) + self.widgets(selected) + 9
                self.assertLessEqual(count, 128)

    def test_transition_draws_both_exact_masks_within_the_same_budget(self):
        ids = ['watch_tabs_background_left', 'watch_tabs_background_right',
               'watch_tabs_motion_shadow_left', 'watch_tabs_motion_shadow_right',
               'watch_tab_selected']
        count = 9 + sum(self.widgets(self.page.find(".//plane[@id='" + id + "']")) for id in ids)
        self.assertLessEqual(count, 128)

    def test_rendered_shadow_layers_are_bounded_without_a_bitmap(self):
        for side in ['suggested', 'comments']:
            group = self.page.find(".//plane[@id='watch_tabs_shadow_" + side + "']")
            self.assertLessEqual(len(group.findall('plane')), 36)
            for band in group.findall('plane'):
                self.assertEqual(band.get('style'), 'watch_tab_shadow')
                self.assertIsNone(band.get('texture'))
                alpha = float(band.find('layout_hint').get('alpha'))
                self.assertGreaterEqual(alpha, 0)
                self.assertLessEqual(alpha, .28)

    def test_lower_inverse_corner_cutouts_are_retained(self):
        for side in ['left', 'right']:
            group = self.page.find(".//plane[@id='watch_tabs_background_" + side + "']")
            upper = group.find("plane[@id='watch_tabs_gray_" + side + "']/layout_hint")
            self.assertEqual(upper.get('size'), '192, 51')
            for row, expected in [(48, 192), (63, 181)]:
                widths = []
                for plane in group.findall('plane'):
                    id = plane.get('id')
                    if id != 'watch_tabs_gray_' + side and not id.startswith('watch_tabs_bottom_' + side + '_'):
                        continue
                    size = list(map(float, plane.find('layout_hint').get('size').split(',')))
                    pos = list(map(float, plane.find('layout_hint').get('pos').split(',')))
                    top = 32 - pos[1] - size[1] / 2
                    if top <= row < top + size[1]: widths.append(size[0])
                self.assertTrue(widths)
                self.assertTrue(all(width == expected for width in widths))

    def test_native_viewports_clip_the_moving_pages_and_tabs(self):
        for id, size in [('watch_side_viewport', '384, 512'), ('watch_tabs_viewport', '384, 64')]:
            node = self.page.find(".//list_view[@id='" + id + "']/layout_hint")
            self.assertEqual(node.get('size'), size)
