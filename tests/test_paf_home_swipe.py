"""Real finger paths and nonlinear settling; networking is outside this policy."""
import ctypes
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
class Swipe(ctypes.Structure):
    _fields_=[(n,ctypes.c_int) for n in ('tracking','blocked','dragging','pointer','category')]+[(n,ctypes.c_float) for n in ('start_x','start_y','last_x','last_y','offset','velocity')]+[('last_us',ctypes.c_uint64)]
class Settle(ctypes.Structure):
    _fields_=[(n,ctypes.c_float) for n in ('from_x','to','offset')]+[('started_us',ctypes.c_uint64)]+[(n,ctypes.c_int) for n in ('duration_us','active','smooth')]
class Flight(ctypes.Structure):
    _fields_=[(n,ctypes.c_int) for n in ('from_category','target','origin_pane','active')]
class FlightFrame(ctypes.Structure):
    _fields_=[('category',ctypes.c_int*2),('x',ctypes.c_float*2)]
class HomeSwipeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc=shutil.which('cc')
        if not cc: raise unittest.SkipTest('Host C compiler required')
        cls.work=tempfile.TemporaryDirectory(dir=ROOT/'build/tmp')
        so=Path(cls.work.name)/'swipe.so'
        subprocess.run([cc,'-shared','-fPIC','-Wall','-Wextra','-Werror','-I'+str(ROOT/'src'),str(ROOT/'src/paf_ui/home_swipe.c'),'-o',str(so)],check=True)
        cls.lib=ctypes.CDLL(str(so))
        cls.lib.vt_home_swipe_update.argtypes=[ctypes.POINTER(Swipe),ctypes.c_int,ctypes.c_int,ctypes.c_int,ctypes.c_float,ctypes.c_float,ctypes.c_uint64,ctypes.c_int,ctypes.c_float]
        cls.lib.vt_home_swipe_reset.argtypes=[ctypes.POINTER(Swipe)]
        cls.lib.vt_home_settle_begin.argtypes=[ctypes.POINTER(Settle),ctypes.c_float,ctypes.c_float,ctypes.c_uint64]
        cls.lib.vt_home_settle_update.argtypes=[ctypes.POINTER(Settle),ctypes.c_uint64]
        cls.lib.vt_home_settle_update.restype=ctypes.c_float
        cls.lib.vt_home_flight_begin.argtypes=[ctypes.POINTER(Flight),ctypes.POINTER(Settle),ctypes.c_int,ctypes.c_int,ctypes.c_int,ctypes.c_float,ctypes.c_uint64]
        cls.lib.vt_home_flight_frame.argtypes=[ctypes.POINTER(Flight),ctypes.c_float,ctypes.c_float,ctypes.POINTER(FlightFrame)]
        cls.lib.vt_home_flight_destination.argtypes=[ctypes.POINTER(Flight)]
    @classmethod
    def tearDownClass(cls): cls.work.cleanup()
    def setUp(self): self.s=Swipe(); self.category=2
    def point(self,x,y=200,ms=0,count=1,press=False,pointer=0):
        return self.lib.vt_home_swipe_update(ctypes.byref(self.s),count,pointer,press,x,y,1000000+ms*1000,self.category,856)
    def start(self,x=500): self.assertEqual(self.point(x,press=True),0)
    def test_drag_follows_finger_and_reverses_without_committing(self):
        self.start()
        for x,ms in [(470,30),(380,100),(450,170),(420,220)]:
            self.assertEqual(self.point(x,ms=ms),0)
            self.assertAlmostEqual(self.s.offset,x-500)
        self.assertTrue(self.s.dragging)
    def test_left_is_next_and_right_is_previous_only_after_release(self):
        for dx,expected in [(-300,1),(300,-1)]:
            self.s=Swipe();self.start()
            self.assertEqual(self.point(500+dx,ms=250),0)
            self.assertEqual(self.point(500+dx,ms=300,count=0),expected)
    def test_short_slow_drag_returns_to_origin(self):
        self.start();self.point(430,ms=500)
        self.assertEqual(self.point(430,ms=800,count=0),0)
        self.assertEqual(self.s.offset,-70)
    def test_fast_short_flick_uses_release_velocity(self):
        self.start();self.point(450,ms=40)
        self.assertEqual(self.point(420,ms=60,count=0),1)
    def test_reversing_velocity_cancels_instead_of_switching_wrong_way(self):
        self.start(600);self.point(280,ms=150);self.point(500,ms=180)
        self.assertEqual(self.point(510,ms=190,count=0),0)
    def test_all_and_live_clamp_only_their_outer_edge(self):
        for category,dx,expected in [(0,200,0),(4,-200,0),(0,-300,-300),(4,300,300)]:
            self.s=Swipe();self.category=category;self.start()
            self.point(500+dx,ms=300)
            self.assertEqual(self.s.offset,expected)
    def test_edge_drag_can_reverse_back_into_a_valid_page(self):
        self.category=0;self.start();self.point(600,ms=100)
        self.assertEqual(self.s.offset,0)
        self.point(200,ms=400)
        self.assertEqual(self.point(200,ms=450,count=0),1)
    def test_vertical_scroll_does_not_turn_into_a_page_drag(self):
        self.start();self.point(505,y=240,ms=50)
        self.point(200,y=250,ms=120)
        self.assertTrue(self.s.blocked)
        self.assertEqual(self.point(200,y=250,ms=160,count=0),0)
    def test_multi_touch_and_touch_id_changes_cancel(self):
        for extra in [dict(count=2),dict(pointer=1)]:
            self.s=Swipe();self.start();self.point(450,ms=50)
            self.point(200,ms=100,**extra)
            self.assertEqual(self.point(200,ms=130,count=0),0)
    def test_sidebar_infobar_and_unpressed_moves_are_ignored(self):
        for x,y in [(50,200),(500,10)]:
            self.s=Swipe();self.point(x,y,press=True);self.point(x-300,y,ms=100)
            self.assertFalse(self.s.dragging)
        self.s=Swipe();self.point(500);self.point(200,ms=100)
        self.assertFalse(self.s.tracking)
    def test_hold_does_not_freeze_finger_tracking(self):
        self.start();self.point(500,ms=2000);self.point(450,ms=2040)
        self.assertEqual(self.s.offset,-50)
        self.assertEqual(self.point(420,ms=2060,count=0),1)
    def test_release_settle_is_continuous_nonlinear_and_monotone(self):
        settle=Settle();self.lib.vt_home_settle_begin(ctypes.byref(settle),-80,-856,1000000)
        values=[self.lib.vt_home_settle_update(ctypes.byref(settle),1000000+t) for t in [0,65000,130000,195000,260000]]
        self.assertEqual(values[0],-80);self.assertEqual(values[-1],-856)
        self.assertGreater((values[2]+80)/(-856+80),0.95)
        self.assertTrue(all(a>=b for a,b in zip(values,values[1:])))
        self.assertFalse(settle.active)
    def test_button_settle_has_soft_start_and_end_in_both_directions(self):
        for end in [-856,856]:
            settle=Settle();self.lib.vt_home_settle_begin(ctypes.byref(settle),0,end,1000000);settle.smooth=1
            fractions=[self.lib.vt_home_settle_update(ctypes.byref(settle),1000000+t)/end for t in [0,26000,65000,130000,195000,234000,260000]]
            self.assertLess(fractions[1],0.02);self.assertAlmostEqual(fractions[3],0.5,places=5)
            self.assertGreater(fractions[-2],0.98);self.assertEqual(fractions[-1],1)
            self.assertTrue(all(a<=b for a,b in zip(fractions,fractions[1:])))
    def flight(self,source,target,origin=0):
        flight=Flight();settle=Settle()
        self.assertTrue(self.lib.vt_home_flight_begin(ctypes.byref(flight),ctypes.byref(settle),source,target,origin,856,1000000))
        return flight,settle
    def frame(self,flight,offset):
        frame=FlightFrame()
        self.lib.vt_home_flight_frame(ctypes.byref(flight),offset,856,ctypes.byref(frame))
        return frame
    def test_button_jump_crosses_each_intervening_category_in_both_directions(self):
        for source,target in [(0,4),(4,0),(0,3),(3,1)]:
            flight,settle=self.flight(source,target)
            step=1 if target>source else -1
            for segment in range(abs(target-source)):
                frame=self.frame(flight,-step*(segment+0.25)*856)
                outgoing=segment%2
                self.assertEqual(frame.category[outgoing],source+step*segment)
                self.assertEqual(frame.category[1-outgoing],source+step*(segment+1))
                self.assertEqual(frame.x[outgoing],-step*214)
                self.assertEqual(frame.x[1-outgoing],step*642)
            self.assertEqual(settle.to,(source-target)*856)
    def test_recycled_pane_keeps_its_position_and_category_at_page_boundaries(self):
        for source,target in [(0,4),(4,0)]:
            flight,_=self.flight(source,target,1)
            step=1 if target>source else -1
            for boundary in range(1,4):
                before=self.frame(flight,-step*(boundary*856-0.125))
                after=self.frame(flight,-step*(boundary*856+0.125))
                category=source+step*boundary
                pane=list(before.category).index(category)
                self.assertEqual(after.category[pane],category)
                self.assertAlmostEqual(after.x[pane]-before.x[pane],-step*0.25)
    def test_final_destination_is_correct_for_every_distance_direction_and_origin_pane(self):
        for source in range(5):
            for target in range(5):
                if source==target: continue
                for origin in range(2):
                    flight,settle=self.flight(source,target,origin)
                    offset=self.lib.vt_home_settle_update(ctypes.byref(settle),1000000+settle.duration_us)
                    frame=self.frame(flight,offset)
                    pane=self.lib.vt_home_flight_destination(ctypes.byref(flight))
                    self.assertEqual(frame.category[pane],target)
                    self.assertEqual(frame.x[pane],0)
                    self.assertFalse(settle.active)
                    self.assertTrue(all(0<=category<=4 for category in frame.category))
    def test_multi_page_flight_has_one_continuous_soft_curve_without_intermediate_stops(self):
        flight,settle=self.flight(0,4)
        self.assertEqual(settle.duration_us,500000)
        offsets=[self.lib.vt_home_settle_update(ctypes.byref(settle),1000000+settle.duration_us*i//100) for i in range(101)]
        self.assertEqual(offsets[0],0);self.assertEqual(offsets[-1],-4*856)
        self.assertTrue(all(a>b for a,b in zip(offsets,offsets[1:])))
        self.assertLess(abs(offsets[10]/offsets[-1]),0.02)
        self.assertAlmostEqual(offsets[50],-2*856,places=3)
        self.assertGreater(abs(offsets[90]/offsets[-1]),0.98)
    def test_flight_rejects_invalid_targets_and_same_category(self):
        for source,target,origin,width in [(0,0,0,856),(-1,3,0,856),(0,5,0,856),(0,3,2,856),(0,3,0,0)]:
            flight=Flight();settle=Settle()
            self.assertFalse(self.lib.vt_home_flight_begin(ctypes.byref(flight),ctypes.byref(settle),source,target,origin,width,0))
            self.assertFalse(flight.active);self.assertFalse(settle.active)
