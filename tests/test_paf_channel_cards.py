"""Channel-page cards get the channel's name and avatar, and always a binding."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ChannelCardTests(unittest.TestCase):
    def test_replaced_feeds_are_filled_and_rebuilt_from_the_start(self):
        channel = (ROOT / "src/paf_ui/channel_page.cpp").read_text(encoding="utf8")
        self.assertIn("const int first = more ? old - dropped : 0;", channel)
        fill = channel[channel.index("const int first = more ? old - dropped : 0;"):]
        fill = fill[:fill.index("update_channel_pane_status(pane);")]
        self.assertIn("video.avatar_url, sizeof video.avatar_url, \"%s\", channel_profile.avatar", fill)
        # A replacement must not insert its cells on top of the old ones.
        self.assertIn("if (!more && old) rebuild_feed_cells(first_channel_group + i, 0);", fill)

    def test_a_full_binding_table_reuses_finished_bindings(self):
        avatars = (ROOT / "src/paf_ui/avatars.cpp").read_text(encoding="utf8")
        bind = avatars[avatars.index("void vt_avatar_bind("):]
        bind = bind[:bind.index("\n}\n")]
        free = bind.index("if (!bindings[i].widget) slot = &bindings[i];")
        reuse = bind.index("if (bindings[i].loaded) slot = &bindings[i];")
        self.assertLess(free, reuse)
        self.assertIn("Avatar bindings full", bind)


if __name__ == "__main__":
    unittest.main()
