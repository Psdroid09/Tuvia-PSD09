"""Typed search parsing, Shorts identification, and subscriber-count ranking."""
import ctypes as C
import ctypes.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Video(C.Structure):
    _fields_ = [(name, C.c_char * size) for name, size in [
        ('id', 12), ('title', 160), ('channel', 80), ('channel_id', 25),
        ('views', 64), ('published', 64), ('duration', 64), ('thumb', 256), ('avatar', 512)
    ]] + [('age', C.c_int), ('is_short', C.c_int), ('broadcast', C.c_int)]


class Videos(C.Structure):
    _fields_ = [('items', Video * 60), ('count', C.c_int),
                ('token', C.c_char * 8192), ('source', C.c_int)]


class Channel(C.Structure):
    _fields_ = [('id', C.c_char * 25), ('title', C.c_char * 80), ('avatar', C.c_char * 256)]


class SearchChannel(C.Structure):
    _fields_ = [('channel', Channel), ('handle', C.c_char * 80),
                ('subscribers', C.c_char * 64), ('videos', C.c_char * 64)]


class Page(C.Structure):
    _fields_ = [('videos', Videos), ('playlists', (C.c_char * 128) * 60),
                ('channels', SearchChannel * 60), ('channel_count', C.c_int)]


class SearchTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc, jansson = shutil.which('cc'), ctypes.util.find_library('jansson')
        if not cc or not jansson:
            raise unittest.SkipTest('Host C compiler and Jansson required')
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp')
        library = Path(cls.work.name) / 'search.so'
        subprocess.run([cc, '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(ROOT / 'src'), '-I' + str(ROOT / 'external/jansson'),
                        str(ROOT / 'src/yt/parse.c'), str(ROOT / 'src/yt/avatar.c'),
                        '-l:' + jansson, '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.lib.yt_parse_search_results.argtypes = [C.c_char_p, C.c_size_t, C.POINTER(Page)]
        cls.lib.yt_search_subscriber_count.argtypes = [C.c_char_p]
        cls.lib.yt_search_subscriber_count.restype = C.c_double
        cls.lib.yt_filter_live_videos.argtypes = [C.POINTER(Videos)]

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def parse(self, contents, continuation=False):
        root = {'onResponseReceivedCommands' if continuation else 'contents': contents}
        payload = json.dumps(root).encode()
        page = Page()
        count = self.lib.yt_parse_search_results(payload, len(payload), C.byref(page))
        return count, page

    def channel(self, index, name, handle, subscribers):
        return {'channelRenderer': {'channelId': 'UC' + str(index).zfill(22),
            'title': {'simpleText': name}, 'subscriberCountText': {'simpleText': handle},
            'videoCountText': {'simpleText': subscribers},
            'thumbnail': {'thumbnails': [{'url': '//yt3.ggpht.com/avatar', 'width': 88}]}}}

    def video(self, index, name='Video', short=False):
        renderer = {'videoId': str(index).zfill(11), 'title': {'simpleText': name},
            'lengthText': {'simpleText': '0:20'}, 'ownerText': {'runs': [{'text': 'Author'}]}}
        if short:
            renderer['navigationEndpoint'] = {'reelWatchEndpoint': {'videoId': renderer['videoId']}}
        return {'videoRenderer': renderer}

    def test_mixed_results_preserve_playlist_identity_and_cover(self):
        playlist = {'playlistRenderer': {'playlistId': 'PLsaved', 'title': {'simpleText': 'Music'},
            'videoCountText': {'simpleText': '12 videos'},
            'thumbnails': [{'thumbnails': [{'url': 'https://i.ytimg.com/vi/00000000002/mqdefault.jpg', 'width': 320}]}],
            'videos': [self.video(2)]}}
        count, page = self.parse([self.video(1), playlist, self.video(3)])
        self.assertEqual(count, 3)
        self.assertEqual(page.playlists[1].value, b'PLsaved')
        self.assertEqual(page.videos.items[1].title, b'Music')
        self.assertTrue(page.videos.items[1].thumb)
        self.assertEqual(page.videos.items[2].id, b'00000000003')

    def test_short_duration_alone_does_not_select_shorts_player(self):
        _, page = self.parse([self.video(1), self.video(2, short=True)])
        self.assertFalse(page.videos.items[0].is_short)
        self.assertTrue(page.videos.items[1].is_short)
        self.assertEqual(page.videos.items[0].channel, b'Author')

    def test_modern_short_and_playlist_lockups(self):
        short = {'shortsLockupViewModel': {'onTap': {'innertubeCommand': {
            'reelWatchEndpoint': {'videoId': '00000000001'}}},
            'overlayMetadata': {'primaryText': {'content': '短片'}, 'secondaryText': {'content': '20 views'}},
            'thumbnail': {'sources': [{'url': 'https://i.ytimg.com/short.jpg', 'width': 320}]}}}
        playlist = {'lockupViewModel': {'contentId': 'PLmodern', 'contentType': 'LOCKUP_CONTENT_TYPE_PLAYLIST',
            'metadata': {'lockupMetadataViewModel': {'title': {'content': '播放清單'}}},
            'contentImage': {'thumbnailViewModel': {'image': {'sources': [{'url': 'https://i.ytimg.com/cover.jpg', 'width': 320}]}}}}}
        _, page = self.parse([short, playlist])
        self.assertTrue(page.videos.items[0].is_short)
        self.assertEqual(page.videos.items[0].title.decode(), '短片')
        self.assertEqual(page.playlists[1].value, b'PLmodern')
        self.assertEqual(page.videos.items[1].thumb, b'https://i.ytimg.com/cover.jpg')

    def test_channel_metadata_and_channel_only_continuation(self):
        _, page = self.parse([self.channel(1, 'Example', '@example', '12K subscribers'),
            {'continuationItemRenderer': {'continuationEndpoint': {'continuationCommand': {'token': 'NEXT'}}}}], True)
        self.assertEqual(page.channel_count, 1)
        self.assertEqual(page.channels[0].handle, b'@example')
        self.assertEqual(page.channels[0].subscribers, b'12K subscribers')
        self.assertEqual(page.videos.token, b'NEXT')
        self.assertEqual(page.videos.count, 0)

    def test_nested_menu_cursors_ads_and_duplicate_results(self):
        first = self.video(1)
        first['videoRenderer']['menu'] = {'continuationCommand': {'token': 'MENU'}}
        _, page = self.parse([first, first, {'adSlotRenderer': self.video(2)},
            {'secondaryContents': self.video(3)}, {'continuationItemRenderer': {
                'continuationEndpoint': {'continuationCommand': {'token': 'RESULTS'}}}}])
        self.assertEqual(page.videos.count, 1)
        self.assertEqual(page.videos.token, b'RESULTS')

    def test_malformed_responses_fail(self):
        for payload in [b'{', b'[]', b'null', b'{"error":{"code":400}}']:
            page = Page()
            self.assertEqual(self.lib.yt_parse_search_results(payload, len(payload), C.byref(page)), -1)

    def test_page_bounds_and_deduplication(self):
        _, page = self.parse([self.video(i) for i in range(90)] +
            [self.channel(i, 'Creator ' + str(i), '@creator', '10 subscribers') for i in range(90)])
        self.assertEqual(page.videos.count, 60)
        self.assertEqual(page.channel_count, 60)
        _, page = self.parse([self.channel(1, 'Creator', '@creator', '10 subscribers')] * 3)
        self.assertEqual(page.channel_count, 1)

    def test_subscriber_counts_support_full_and_abbreviated_numbers(self):
        cases = {'10,001 subscribers': 10001, '100,000 subscribers': 100000,
                 '10K subscribers': 10000, '10.1K subscribers': 10100,
                 '1.49K subscribers': 1490, '1,49K subscribers': 1490,
                 '526M subscribers': 526000000, '1.2B subscribers': 1200000000,
                 '1 234 subscribers': 1234, "12'345 subscribers": 12345,
                 '1\u00a0234 subscribers': 1234, '1\u202f234 subscribers': 1234,
                 '1,2 Mio. Abonnenten': 1200000, '30 Tsd. Abonnenten': 30000,
                 '1.01\u842c subscribers': 10100, '10.1\u4e07 subscribers': 101000,
                 '1.2\u5104 subscribers': 120000000, '1.2\u4ebf subscribers': 120000000}
        for text, expected in cases.items():
            with self.subTest(text=text):
                self.assertAlmostEqual(self.lib.yt_search_subscriber_count(text.encode()), expected)

    def test_absent_or_hidden_subscribers_do_not_invent_a_count(self):
        for text in [None, b'', b'Hidden subscribers', b'@example']:
            self.assertEqual(self.lib.yt_search_subscriber_count(text), 0)

    def test_channel_names_survive_all_supported_title_shapes(self):
        for title in ['Example', {'simpleText': 'Example'}, {'content': 'Example'},
                      {'runs': [{'text': 'Exam'}, {'text': 'ple'}]}]:
            renderer = self.channel(1, 'unused', '@example', '150K subscribers')
            renderer['channelRenderer']['title'] = title
            _, page = self.parse([renderer])
            self.assertEqual(page.channels[0].channel.title, b'Example')
            self.assertEqual(page.channels[0].subscribers, b'150K subscribers')

    def test_current_live_category_when_captured(self):
        path = ROOT / 'build/tmp/live-category-0102.json'
        if not path.exists():
            self.skipTest('Optional current live-category capture unavailable')
        payload = path.read_bytes()
        page = Page()
        self.assertGreater(self.lib.yt_parse_search_results(payload, len(payload), C.byref(page)), 0)
        self.assertGreater(self.lib.yt_filter_live_videos(C.byref(page.videos)), 0)
        self.assertTrue(all(video.broadcast in [1, 2] for video in page.videos.items[:page.videos.count]))

    def test_live_search_shapes_when_captured(self):
        directory = ROOT / 'build/tmp/search-live'
        if not (directory / 'all.json').exists():
            self.skipTest('Optional live search capture unavailable')
        for name in ['all', 'ambiguous', 'videos', 'shorts', 'playlists', 'channels']:
            payload = (directory / (name + '.json')).read_bytes()
            page = Page()
            self.assertGreater(self.lib.yt_parse_search_results(payload, len(payload), C.byref(page)), 0, name)
            if name == 'shorts':
                self.assertTrue(all(v.is_short for v in page.videos.items[:page.videos.count]))
            if name == 'playlists':
                self.assertTrue(all(p.value for p in page.playlists[:page.videos.count]))
                self.assertTrue(all(v.thumb for v in page.videos.items[:page.videos.count]))
            if name == 'channels':
                self.assertGreater(page.channel_count, 0)
            for channel in page.channels[:page.channel_count]:
                self.assertTrue(channel.channel.title, name)
            if name == 'all':
                self.assertEqual(page.channels[0].channel.title, b'MrBeast')
                self.assertGreater(self.lib.yt_search_subscriber_count(page.channels[0].subscribers), 100000)
            if name == 'ambiguous':
                self.assertEqual(page.channels[0].channel.title, b'4096')
                self.assertAlmostEqual(self.lib.yt_search_subscriber_count(page.channels[0].subscribers), 550000)



if __name__ == '__main__':
    unittest.main()
