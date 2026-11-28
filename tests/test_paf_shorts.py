"""Actual reel schemas and authenticated/anonymous API request identities."""
import ctypes as C
import ctypes.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
class Video(C.Structure):
    _fields_=[(name,C.c_char*size) for name,size in [('id',12),('title',160),('channel',80),('channel_id',25),('views',64),('published',64),('duration',64),('thumb',256),('avatar',512)]]+[('age',C.c_int),('is_short',C.c_int),('broadcast',C.c_int)]
class Videos(C.Structure):
    _fields_=[('items',Video*60),('count',C.c_int),('continuation',C.c_char*8192),('source',C.c_int)]
class ShortsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc=shutil.which('cc');jansson=ctypes.util.find_library('jansson')
        if not cc or not jansson:raise unittest.SkipTest('Host C compiler and Jansson required')
        cls.work=tempfile.TemporaryDirectory(dir=ROOT/'build/tmp');work=Path(cls.work.name)
        includes=['-I'+str(ROOT/'src'),'-I'+str(ROOT/'external/jansson')]
        sources=[str(ROOT/'src/yt/parse.c'),str(ROOT/'src/yt/avatar.c')]
        library=work/'reels.so'
        subprocess.run([cc,'-shared','-fPIC','-Wall','-Wextra','-Werror',*includes,*sources,'-l:'+jansson,'-o',str(library)],check=True)
        cls.lib=C.CDLL(str(library));cls.lib.yt_parse_shorts.argtypes=[C.c_char_p,C.c_size_t,C.POINTER(Videos)]
        cls.api=work/'shorts-api'
        subprocess.run([cc,'-Wall','-Wextra','-Werror','-ffunction-sections','-fdata-sections',*includes,
            str(ROOT/'tests/fixtures/shorts_api.c'),str(ROOT/'src/yt/innertube.c'),*sources,'-Wl,--gc-sections','-l:'+jansson,'-o',str(cls.api)],check=True)
    @classmethod
    def tearDownClass(cls):cls.work.cleanup()
    def parse(self,data):
        payload=json.dumps(data).encode();videos=Videos()
        count=self.lib.yt_parse_shorts(payload,len(payload),C.byref(videos));return count,videos
    def entry(self,id):return {'command':{'reelWatchEndpoint':{'videoId':id}}}
    def test_sequence_order_deduplication_and_cursor(self):
        n,v=self.parse({'entries':[self.entry('aqz-KE-bpKQ'),self.entry('M7lc1UVf-VE'),self.entry('aqz-KE-bpKQ')],'sequenceContinuation':'cursor'})
        self.assertEqual(n,2);self.assertEqual(v.items[1].id,b'M7lc1UVf-VE');self.assertEqual(v.continuation,b'cursor')
    def test_seedless_replacement_endpoint_with_empty_entries(self):
        n,v=self.parse({'entries':[],'replacementEndpoint':{'reelWatchEndpoint':{'videoId':'aqz-KE-bpKQ'}}})
        self.assertEqual(n,1);self.assertEqual(v.items[0].title,b'Shorts')
    def test_incidental_watch_ids_and_ad_slots_are_not_recommendations(self):
        n,v=self.parse({'entries':[self.entry('aqz-KE-bpKQ')],'other':self.entry('M7lc1UVf-VE')})
        self.assertEqual(n,1)
        n,v=self.parse({'adPlacements':[self.entry('M7lc1UVf-VE')],'replacementEndpoint':{'reelWatchEndpoint':{'videoId':'aqz-KE-bpKQ'}}})
        self.assertEqual(n,1);self.assertEqual(v.items[0].id,b'aqz-KE-bpKQ')
    def test_invalid_video_ids_are_not_played(self):
        n,_=self.parse({'entries':[self.entry('bad/id+1234'),self.entry('too-short'),self.entry('a'*12)]})
        self.assertEqual(n,0)
    def test_feed_bounds_and_utf8_metadata(self):
        entries=[self.entry(str(i).zfill(11)) for i in range(100)]
        entries[0]['command']['reelWatchEndpoint']['title']={'simpleText':'短片測試'}
        n,v=self.parse({'entries':entries});self.assertEqual(n,60);self.assertEqual(v.items[0].title.decode(),'短片測試')
    def test_malformed_and_nonobject_responses_fail(self):
        for data in [b'{',b'[]',b'null']:
            videos=Videos();self.assertEqual(self.lib.yt_parse_shorts(data,len(data),C.byref(videos)),-1)
    def test_transport_uses_real_production_request_builder(self):
        subprocess.run([str(self.api)],check=True,timeout=10)
    def test_sequence_cursor_does_not_use_nested_comment_continuations(self):
        entry=self.entry('aqz-KE-bpKQ')
        endpoint=entry['command']['reelWatchEndpoint']
        endpoint['unserializedPrefetchData']={'reelItemWatchResponse':{
            'engagementPanels':[{'continuationCommand':{'token':'COMMENTS'}}],
            'related':self.entry('M7lc1UVf-VE')}}
        n,v=self.parse({'entries':[entry],'continuationEndpoint':{'continuationCommand':{'token':'REEL_SEQUENCE'}}})
        self.assertEqual(n,1);self.assertEqual(v.continuation,b'REEL_SEQUENCE')
    def test_current_anonymous_reel_responses_when_captured(self):
        for name in ['shorts-live-web.json','shorts-live-sequence.json']:
            path=ROOT/'build'/name
            if not path.exists():self.skipTest('Optional live API capture unavailable')
            root=json.loads(path.read_text(encoding='utf-8'))
            n,v=self.parse(root)
            self.assertGreater(n,0);self.assertTrue(v.continuation)
            if 'entries' in root:self.assertEqual(n,len(root['entries']))
