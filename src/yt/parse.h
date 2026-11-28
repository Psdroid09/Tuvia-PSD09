/* ViTube — InnerTube response parsing (pure C + jansson, host-testable). */
#ifndef VITUBE_YT_PARSE_H
#define VITUBE_YT_PARSE_H

#include "model.h"
#include "channel.h"

/* Parse any list-shaped InnerTube response (search, next/related, browse):
 * collects compactVideoRenderer / videoWithContextRenderer / videoRenderer /
 * tileRenderer items and the first continuation token. Returns number of
 * items, or -1 on malformed JSON. */
int yt_parse_video_list(const char *json, size_t len, yt_video_list_t *out);
int yt_parse_shorts(const char *json, size_t len, yt_video_list_t *out);
int yt_parse_account_profile(const char *json, size_t len, yt_account_profile_t *out);
int yt_parse_watch_history(const char *json, size_t len, yt_video_list_t *out);
int yt_parse_channel_tab(const char *json, size_t len, int tab, int continuation,
                         yt_video_list_t *videos, yt_channel_page_t *page);
int yt_parse_saved_playlists(const char *json, size_t len, int continuation,
                             yt_video_list_t *cursor, yt_channel_page_t *page);

/* Parse a search response into BOTH lists in a single pass over a single
 * parsed tree. out_channels (optional, may be NULL) receives the channel
 * results the same response already carries — the ANDROID client ships them
 * as Elements "compactChannelData" items, typically 1-2 per query. Returns
 * the VIDEO count (or -1 on malformed JSON); check out_channels->count
 * separately, a query can legitimately return channels and no videos. */
int yt_parse_search(const char *json, size_t len, yt_video_list_t *out,
                    yt_channel_list_t *out_channels);

/* Parse a channel's Videos-tab browse response: same video collection as
 * yt_parse_video_list, plus (optionally) the channel's display name. */
int yt_parse_channel_page(const char *json, size_t len, yt_video_list_t *out,
                          char *out_title, size_t title_cap);

/* Parse a subscribed-channels list (browse "FEchannels") response. */
int yt_parse_channel_list(const char *json, size_t len, yt_channel_list_t *out);
int yt_parse_subscription_state(const char *json, size_t len, const char *channel_id);
int yt_parse_subscription_details(const char *json, size_t len, const char *channel_id, int *notification);
int yt_parse_subscription_page(const char *json, size_t len, const char *channel_id,
                               char continuation[YT_CONTINUATION_MAX]);

/* Reorder a parsed list newest-first by each item's age_min. Stable: items
 * sharing a coarse age ("vor 1 Monat") or having none keep the order YouTube
 * returned them in. */
void yt_sort_newest_first(yt_video_list_t *list);
int yt_filter_live_videos(yt_video_list_t *list);
void yt_set_thumbnail_width(int width);

/* Parse a /player response: playability, metadata and every usable
 * progressive stream format (sorted best-first). Returns 0 on success
 * (even when playability is not OK — check out->playability), -1 on
 * malformed JSON. */
int yt_parse_player(const char *json, size_t len, yt_stream_t *out);

#endif
