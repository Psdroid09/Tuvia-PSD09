"""The home scrollbar is placed from its measured position, not assumed."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def body(source, signature):
    text = source[source.index(signature):]
    return text[:text.index("\n}\n")]


class HomeScrollbarTests(unittest.TestCase):
    def setUp(self):
        self.probe = (ROOT / "src/paf_ui/probe.cpp").read_text(encoding="utf8")

    def test_correction_measures_against_the_page_and_keeps_the_shift(self):
        correct = body(self.probe, "void correct_home_scrollbar() {")
        # Measured against the pager page so a swipe in progress does not skew it.
        self.assertIn("vt_widget_center_x(home_scrollbar, page)", correct)
        self.assertIn("vt_widget_center_y(home_scrollbar, page)", correct)
        self.assertIn("957.0f", correct)
        self.assertIn("scrollbar_shift_x += dx;", correct)
        # Bounded: a bad measurement cannot keep moving the bar.
        self.assertIn("scrollbar_corrections >= 3", correct)
        place = body(self.probe, "void place_home_scrollbar() {")
        self.assertIn("953 + scrollbar_shift_x", place)

    def test_every_placement_is_checked(self):
        self.assertIn("place_home_scrollbar();\n        scrollbar_check = 2;", body(self.probe, "void home_footer(bool status) {"))
        self.assertIn("place_home_scrollbar(); scrollbar_check = 2;", body(self.probe, "void set_home_front(int index) {"))
        self.assertIn("if (home_scrollbar && scrollbar_check && !--scrollbar_check) correct_home_scrollbar();",
                      self.probe)


if __name__ == "__main__":
    unittest.main()
