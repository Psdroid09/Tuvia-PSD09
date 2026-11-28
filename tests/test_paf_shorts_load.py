"""Information-first scheduling and the native multiline text contract."""
import ctypes as C
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as E
ROOT=Path(__file__).resolve().parents[1]
DETAILS,AVATAR,COUNTS,OPEN=23,22,18,7
class Load(C.Structure):
    _fields_=[(name,C.c_int) for name in ['pending','details','avatar','counts']]+[('id',C.c_char*12)]
class ShortsLoadTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc=shutil.which('cc')
        if not cc:raise unittest.SkipTest('Host C compiler required')
        cls.work=tempfile.TemporaryDirectory(dir=ROOT/'build/tmp');library=Path(cls.work.name)/'shorts-load.so'
        subprocess.run([cc,'-shared','-fPIC','-Wall','-Wextra','-Werror','-I'+str(ROOT/'src'),str(ROOT/'src/paf_ui/shorts_load.c'),'-o',str(library)],check=True)
        cls.lib=C.CDLL(str(library));cls.lib.vt_shorts_load_begin.argtypes=[C.POINTER(Load),C.c_char_p]
        cls.lib.vt_shorts_load_next.argtypes=[C.POINTER(Load)]
        cls.lib.vt_shorts_load_complete.argtypes=[C.POINTER(Load),C.c_int,C.c_char_p]
    @classmethod
    def tearDownClass(cls):cls.work.cleanup()
    def setUp(self):self.s=Load();self.id=b'aqz-KE-bpKQ';self.lib.vt_shorts_load_begin(C.byref(self.s),self.id)
    def next(self):return self.lib.vt_shorts_load_next(C.byref(self.s))
    def complete(self,kind,id=None):self.lib.vt_shorts_load_complete(C.byref(self.s),kind,id or self.id)
    def test_details_avatar_and_counts_are_ready_before_video_open(self):
        for kind in [DETAILS,AVATAR,COUNTS,OPEN]:
            self.assertTrue(self.s.pending);self.assertEqual(self.next(),kind);self.complete(kind)
        self.assertFalse(self.s.pending);self.assertEqual(self.next(),0)
    def test_old_video_completion_does_not_unblock_new_video(self):
        self.lib.vt_shorts_load_begin(C.byref(self.s),b'M7lc1UVf-VE')
        for kind in [DETAILS,AVATAR,COUNTS,OPEN]:self.complete(kind)
        self.assertEqual(self.next(),DETAILS)
    def test_open_cannot_bypass_missing_information_stages(self):
        self.complete(OPEN);self.assertEqual(self.next(),DETAILS)
        self.complete(DETAILS);self.complete(OPEN);self.assertEqual(self.next(),AVATAR)
    def test_missing_optional_data_or_cached_avatar_can_complete_a_stage(self):
        # Completion is about a finished attempt, not inventing a result value.
        self.complete(DETAILS);self.complete(AVATAR);self.complete(COUNTS)
        self.assertEqual(self.next(),OPEN)
    def test_cancelling_and_reselecting_resets_every_stage(self):
        self.complete(DETAILS);self.s.pending=0;self.assertEqual(self.next(),0)
        self.lib.vt_shorts_load_begin(C.byref(self.s),self.id);self.assertEqual(self.next(),DETAILS)
    def test_native_collapsed_title_uses_the_working_home_multiline_contract(self):
        root=E.parse(ROOT/'resource/vitube.xml').getroot()
        home=root.find("./styletable/style_text[@id='home_card_title']/textobj")
        title=root.find("./styletable/style_text[@id='shorts_title']/textobj")
        for key in ['word_wrap','max_line_count','enlarge_line_pitch','adjust_x','adjust_y']:
            self.assertEqual(title.get(key),home.get(key))
        self.assertEqual(title.get('line_pitch'),'26');self.assertEqual(title.get('visible_size'),'316, 52')
        full=root.find("./styletable/style_text[@id='shorts_title_full']/textobj")
        self.assertEqual(full.get('ellipsis'),'0');self.assertGreater(int(full.get('max_line_count')),2)
        content=root.find("./templatetable/template[@id='shorts_info_template']/list_item[@id='shorts_description_content']")
        self.assertIsNotNone(content.find("button[@id='shorts_title_toggle']/text[@id='shorts_title']"))
        for id in ['shorts_stats','shorts_description']:self.assertIsNotNone(content.find("text[@id='"+id+"']"))
    def test_information_body_is_a_real_native_list_item(self):
        root=E.parse(ROOT/'resource/vitube.xml').getroot()
        side=root.find(".//plane[@id='shorts_page']/plane[@id='shorts_side']")
        self.assertIsNotNone(side.find("list_view[@id='shorts_description_scroll']"))
        self.assertIsNone(side.find("plane[@id='shorts_description_content']"))
        item=root.find("./templatetable/template[@id='shorts_info_template']/list_item")
        self.assertEqual(item.get('id'),'shorts_description_content')
        self.assertEqual(item.find('layout_hint').get('size'),'344, 444')
    def test_count_labels_have_a_visible_native_line_and_logo_has_no_opaque_cover(self):
        root=E.parse(ROOT/'resource/vitube.xml').getroot()
        count=root.find("./styletable/style_text[@id='shorts_count']/textobj")
        self.assertEqual(count.get('enlarge_line_pitch'),'1')
        self.assertGreaterEqual(float(count.get('visible_size').split(',')[1]),float(count.get('line_pitch')))
        cover=root.find(".//button[@id='subscription_brand_cover']")
        self.assertEqual(cover.get('style'),'header_shield')
        self.assertIsNone(cover.find("plane[@style='background']"))
