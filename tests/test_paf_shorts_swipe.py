"""Production vertical drag/release policy and asymmetric native rail geometry."""
import ctypes as C
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as E
ROOT=Path(__file__).resolve().parents[1]
class Swipe(C.Structure):
    _fields_=[(name,C.c_int) for name in ['tracking','blocked','dragging','pointer']]+[(name,C.c_float) for name in ['start_x','start_y','last_x','last_y','offset','velocity']]+[('last_us',C.c_uint64)]
class ShortsSwipeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc=shutil.which('cc')
        if not cc:raise unittest.SkipTest('Host C compiler required')
        cls.work=tempfile.TemporaryDirectory(dir=ROOT/'build/tmp');library=Path(cls.work.name)/'shorts-motion.so'
        subprocess.run([cc,'-shared','-fPIC','-Wall','-Wextra','-Werror','-I'+str(ROOT/'src'),str(ROOT/'src/paf_ui/shorts_swipe.c'),'-o',str(library)],check=True)
        cls.lib=C.CDLL(str(library));cls.lib.vt_shorts_swipe_update.argtypes=[C.POINTER(Swipe),C.c_int,C.c_int,C.c_int,C.c_float,C.c_float,C.c_uint64,C.c_int,C.c_int,C.c_int,C.c_int]
        cls.lib.vt_shorts_portrait_point.argtypes=[C.POINTER(C.c_float),C.POINTER(C.c_float)]
        cls.lib.vt_shorts_portrait_point.restype=None
    @classmethod
    def tearDownClass(cls):cls.work.cleanup()
    def setUp(self):self.s=Swipe();self.index=2;self.count=8;self.more=1
    def point(self,y,x=450,ms=0,count=1,press=False,pointer=0,portrait=False):
        return self.lib.vt_shorts_swipe_update(C.byref(self.s),count,pointer,press,x,y,1000000+ms*1000,self.index,self.count,self.more,portrait)
    def portrait_point(self,screen_x,screen_y,**sample):
        x,y=C.c_float(screen_x),C.c_float(screen_y)
        self.lib.vt_shorts_portrait_point(C.byref(x),C.byref(y))
        return self.point(y.value,x=x.value,portrait=True,**sample)
    def test_portrait_follows_the_rotated_screen_axis_in_both_directions(self):
        for dx,step in [(-230,1),(230,-1)]:
            self.s=Swipe()
            self.portrait_point(450,300,press=True)
            self.assertEqual((self.s.start_x,self.s.start_y),(244,450))
            self.portrait_point(450+dx,300,ms=500)
            self.assertEqual(self.s.offset,dx)
            self.assertEqual(self.portrait_point(450+dx,300,ms=600,count=0),step)
    def test_portrait_reserves_controls_and_requires_twenty_percent_for_slow_drag(self):
        for x,y in [(434,68),(839,300),(928,20)]:
            self.portrait_point(x,y,press=True)
            self.assertFalse(self.s.tracking)
        self.portrait_point(500,300,press=True)
        self.portrait_point(350,300,ms=500)
        self.assertEqual(self.portrait_point(350,300,ms=800,count=0),0)
    def test_every_move_follows_finger_without_waiting_for_release(self):
        self.point(300,press=True)
        for y,ms in [(270,30),(220,100),(280,180),(180,250)]:
            self.assertEqual(self.point(y,ms=ms),0);self.assertEqual(self.s.offset,y-300)
        self.assertTrue(self.s.dragging)
    def test_up_advances_and_down_returns_only_on_release(self):
        for dy,step in [(-180,1),(180,-1)]:
            self.s=Swipe();self.point(300,press=True)
            self.assertEqual(self.point(300+dy,ms=300),0)
            self.assertEqual(self.point(300+dy,ms=340,count=0),step)
    def test_short_slow_drag_bounces_back(self):
        self.point(300,press=True);self.point(240,ms=500)
        self.assertEqual(self.point(240,ms=800,count=0),0);self.assertEqual(self.s.offset,-60)
    def test_fast_flick_commits_with_continuous_release_offset(self):
        self.point(300,press=True);self.point(270,ms=25)
        self.assertEqual(self.point(240,ms=45,count=0),1);self.assertEqual(self.s.offset,-60)
    def test_reversing_before_release_cancels(self):
        self.point(400,press=True);self.point(180,ms=150);self.point(300,ms=170)
        self.assertEqual(self.point(340,ms=180,count=0),0)
    def test_first_last_and_loading_edges(self):
        for index,more,dy,offset in [(0,1,180,0),(7,0,-180,0),(7,1,-180,-180),(0,1,-180,-180)]:
            self.s=Swipe();self.index=index;self.more=more;self.point(300,press=True);self.point(300+dy,ms=300)
            self.assertEqual(self.s.offset,offset)
    def test_information_comments_actions_and_sidebar_keep_native_gestures(self):
        for x in [50,276,700,900]:
            self.s=Swipe();self.point(300,x=x,press=True);self.point(150,x=x,ms=200)
            self.assertFalse(self.s.tracking);self.assertEqual(self.s.offset,0)
    def test_horizontal_gesture_never_becomes_vertical_paging(self):
        self.point(300,press=True);self.point(305,x=500,ms=30);self.point(100,x=500,ms=200)
        self.assertTrue(self.s.blocked);self.assertEqual(self.point(100,x=500,ms=250,count=0),0)
    def test_multitouch_and_pointer_replacement_cancel(self):
        for kwargs in [dict(count=2),dict(pointer=1)]:
            self.s=Swipe();self.point(300,press=True);self.point(250,ms=50)
            self.point(100,ms=100,**kwargs);self.assertEqual(self.point(100,ms=130,count=0),0)
    def test_long_hold_still_follows_and_large_moves_clamp_one_page(self):
        self.point(500,press=True);self.point(500,ms=2000);self.point(450,ms=2040)
        self.assertEqual(self.s.offset,-50)
        self.point(-100,ms=2200);self.assertEqual(self.s.offset,-512)
    def test_native_action_background_rounds_left_corners_and_keeps_right_edge_square(self):
        root=E.parse(ROOT/'resource/vitube.xml').getroot()
        actions=root.find(".//plane[@id='shorts_actions']")
        self.assertEqual(actions.get('style'),'_common_style_plane_transparent')
        for side in ['top','bottom']:
            caps=[node for node in actions.findall('plane') if node.get('id','').startswith('shorts_actions_'+side+'_')]
            self.assertEqual(len(caps),24)
            for node in caps:
                hint=node.find('layout_hint');width,height=map(float,hint.get('size').split(','));x,y=map(float,hint.get('pos').split(','))
                self.assertAlmostEqual(x+width/2,52,places=3)
                self.assertGreater(x-width/2,-52);self.assertEqual(height,1)
        page=root.find(".//plane[@id='shorts_page']")
        for id in ['shorts_video','shorts_actions','shorts_side']:
            self.assertIsNotNone(page.find("plane[@id='"+id+"']"))
