#include "yt/parse.h"
#include "yt/search.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *video = "{\"videoRenderer\":{\"videoId\":\"normal00001\",\"title\":{\"simpleText\":\"Ordinary video about LIVE Premiere\"}}}";

static void check_ads_and_short_routes(void) {
    const char *ads[] = {"adSlotRenderer", "adSlotViewModel", "adPlacements", "adSlots", "playerAds",
        "adPlacementRenderer", "adRenderer", "displayAdRenderer", "promotedVideoRenderer",
        "promotedSparklesWebRenderer", "promotedSparklesTextSearchRenderer", "inFeedAdLayoutRenderer",
        "inFeedAdLayoutViewModel", "adLayoutRenderer", "compactPromotedVideoRenderer", "searchPyvRenderer",
        "carouselAdRenderer", "promotedVideo", "promotedSparklesWeb"};
    yt_video_list_t list;
    yt_channel_page_t channel;
    yt_search_page_t *search = calloc(1, sizeof *search);
    assert(search);
    char response[4096];
    for (size_t i = 0; i < sizeof ads / sizeof *ads; ++i) {
        snprintf(response, sizeof response,
            "{\"contents\":[{\"%s\":{\"contents\":[%s],\"continuationCommand\":{\"token\":\"AD_TOKEN\"}}},%s,"
            "{\"continuationItemRenderer\":{\"continuationEndpoint\":{\"continuationCommand\":{\"token\":\"NEXT\"}}}}]}", ads[i], video, video);
        assert(yt_parse_video_list(response, strlen(response), &list) == 1);
        assert(!strcmp(list.continuation, "NEXT"));
        assert(list.items[0].broadcast == YT_BROADCAST_NONE);
        assert(yt_parse_search_results(response, strlen(response), search) == 1);
        assert(!strcmp(search->videos.continuation, "NEXT"));
        assert(yt_parse_channel_tab(response, strlen(response), YT_CHANNEL_VIDEOS, 1, &list, &channel) == 0);
        assert(list.count == 1 && !strcmp(list.continuation, "NEXT"));
        snprintf(response, sizeof response,
            "{\"entries\":[{\"%s\":{\"reelWatchEndpoint\":{\"videoId\":\"ads00000001\"}}},"
            "{\"reelWatchEndpoint\":{\"videoId\":\"short000001\"}}]}", ads[i]);
        assert(yt_parse_shorts(response, strlen(response), &list) == 1);
        assert(!strcmp(list.items[0].video_id, "short000001") && list.items[0].is_short);
    }
    const char *context_ad = "{\"contents\":[{\"videoRenderer\":{\"adInfo\":{},\"videoId\":\"ads00000001\",\"title\":{\"simpleText\":\"Advertisement\"}}}]}";
    assert(yt_parse_video_list(context_ad, strlen(context_ad), &list) == 0);
    assert(yt_parse_search_results(context_ad, strlen(context_ad), search) == 0);
    const char *sponsored = "{\"contents\":[{\"videoRenderer\":{\"badges\":[{\"metadataBadgeRenderer\":{\"style\":\"BADGE_STYLE_TYPE_AD\",\"label\":\"Sponsored\"}}],"
        "\"videoId\":\"ads00000001\",\"title\":{\"simpleText\":\"Ad\"}}}]}";
    assert(yt_parse_video_list(sponsored, strlen(sponsored), &list) == 0);
    const char *shorts = "{\"contents\":[{\"reelItemRenderer\":{\"videoId\":\"short000001\",\"headline\":{\"simpleText\":\"Short\"}}},"
        "{\"shortsLockupViewModel\":{\"onTap\":{\"innertubeCommand\":{\"reelWatchEndpoint\":{\"videoId\":\"short000002\"}}},"
        "\"overlayMetadata\":{\"primaryText\":{\"content\":\"Modern short\"}}}}]}";
    assert(yt_parse_video_list(shorts, strlen(shorts), &list) == 2);
    assert(list.items[0].is_short && list.items[1].is_short);
    const char *tile = "{\"tileRenderer\":{\"contentType\":\"TILE_CONTENT_TYPE_SHORTS\",\"onSelectCommand\":{\"reelWatchEndpoint\":{\"videoId\":\"short000003\"}},"
        "\"metadata\":{\"tileMetadataRenderer\":{\"title\":{\"simpleText\":\"TV Short\"}}}}}";
    assert(yt_parse_video_list(tile, strlen(tile), &list) == 1);
    assert(list.items[0].is_short && !strcmp(list.items[0].video_id, "short000003"));
    free(search);
}

static void check_broadcast_metadata(void) {
    yt_video_list_t list;
    const char *markers[] = {"LIVE", "PREMIERE", "PREMIERE", "LIVE"};
    const int expected[] = {YT_BROADCAST_LIVE, YT_BROADCAST_PREMIERE,
        YT_BROADCAST_UPCOMING_PREMIERE, YT_BROADCAST_UPCOMING};
    char response[2048];
    for (int i = 0; i < 4; ++i) {
        snprintf(response, sizeof response, "{\"contents\":{\"videoRenderer\":{\"videoId\":\"normal00001\","
            "\"title\":{\"simpleText\":\"Broadcast\"},\"thumbnailOverlays\":[{\"thumbnailOverlayTimeStatusRenderer\":{\"style\":\"%s\"}}]%s}}}",
            markers[i], i >= 2 ? ",\"upcomingEventData\":{\"startTime\":\"1800000000\"}" : "");
        assert(yt_parse_video_list(response, strlen(response), &list) == 1);
        assert(list.items[0].broadcast == expected[i]);
        assert(!list.items[0].is_short);
    }
    yt_stream_t stream;
    const char *scheduled_premiere = "{\"videoRenderer\":{\"videoId\":\"normal00001\",\"title\":{\"simpleText\":\"Event\"},"
        "\"upcomingEventData\":{\"startTime\":\"1800000000\"},\"publishedTimeText\":{\"simpleText\":\"Premieres in 3 hours\"}}}";
    assert(yt_parse_video_list(scheduled_premiere, strlen(scheduled_premiere), &list) == 1);
    assert(list.items[0].broadcast == YT_BROADCAST_UPCOMING_PREMIERE);
    const char *live = "{\"playabilityStatus\":{\"status\":\"OK\"},\"videoDetails\":{\"isLiveContent\":true,\"isLive\":false,\"isLiveDvrEnabled\":true},"
        "\"microformat\":{\"playerMicroformatRenderer\":{\"liveBroadcastDetails\":{\"isLiveNow\":true,\"isPremiere\":true}}},"
        "\"streamingData\":{\"hlsManifestUrl\":\"https://example.test/live.m3u8\",\"dashManifestUrl\":\"https://example.test/dvr.mpd\"}}";
    assert(!yt_parse_player(live, strlen(live), &stream));
    assert(stream.is_live && stream.is_premiere && !stream.is_upcoming && stream.hls_manifest[0]);
    assert(stream.is_dvr && !strcmp(stream.dash_manifest, "https://example.test/dvr.mpd"));
    const char *no_dvr = "{\"videoDetails\":{\"isLive\":true,\"isLiveDvrEnabled\":false},"
        "\"streamingData\":{\"hlsManifestUrl\":\"https://example.test/live.m3u8\",\"dashManifestUrl\":\"https://example.test/dvr.mpd\"}}";
    assert(!yt_parse_player(no_dvr, strlen(no_dvr), &stream));
    assert(stream.is_live && !stream.is_dvr && !stream.dash_manifest[0]);
    const char *upcoming = "{\"playabilityStatus\":{\"status\":\"LIVE_STREAM_OFFLINE\",\"reason\":\"Starts soon\","
        "\"liveStreamability\":{\"liveStreamabilityRenderer\":{}}},\"videoDetails\":{\"isUpcoming\":true,\"isPremiere\":true}}";
    assert(!yt_parse_player(upcoming, strlen(upcoming), &stream));
    assert(stream.is_upcoming && stream.is_premiere && !stream.is_live);
    assert(!strcmp(stream.reason, "Starts soon"));
    const char *archive = "{\"videoDetails\":{\"isLiveContent\":true,\"isLive\":false},"
        "\"microformat\":{\"playerMicroformatRenderer\":{\"liveBroadcastDetails\":{\"isLiveNow\":false,\"endTimestamp\":\"2026-11-17\"}}}}";
    assert(!yt_parse_player(archive, strlen(archive), &stream));
    assert(!stream.is_live && !stream.is_upcoming);
}

static void check_post_preview_and_full_image(void) {
    const char *response = "{\"contents\":{\"backstagePostRenderer\":{\"contentText\":{\"runs\":[{\"text\":\"A photo\"}]},"
        "\"backstageAttachment\":{\"backstageImageRenderer\":{\"image\":{\"thumbnails\":["
        "{\"width\":320,\"url\":\"https://example.test/preview.jpg\"},{\"width\":1280,\"url\":\"https://example.test/full.jpg\"}]}}}}}}";
    yt_video_list_t list;
    yt_channel_page_t page;
    assert(!yt_parse_channel_tab(response, strlen(response), YT_CHANNEL_POSTS, 1, &list, &page));
    assert(page.count == 1);
    assert(!strcmp(page.rows[0].image, "https://example.test/preview.jpg"));
    assert(!strcmp(page.rows[0].image_full, "https://example.test/full.jpg"));
}

int main(void) {
    check_ads_and_short_routes();
    check_broadcast_metadata();
    check_post_preview_and_full_image();
    puts("Browse, advertising, broadcast and post image regressions passed");
    return 0;
}
