/* Host checks for src/demo_filter.c: which titles demo mode keeps. */
#include "demo_filter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static void add(yt_video_list_t *list, const char *title, const char *channel) {
    yt_video_t *video = &list->items[list->count++];
    memset(video, 0, sizeof *video);
    snprintf(video->title, sizeof video->title, "%s", title);
    snprintf(video->channel, sizeof video->channel, "%s", channel);
}

int main(void) {
    /* Kept: English, accented Latin, emoji, punctuation, symbols. */
    CHECK(vt_demo_text_is_latin("Building a PS Vita app in 2026!"));
    CHECK(vt_demo_text_is_latin("Pok\xc3\xa9mon caf\xc3\xa9 \xe2\x80\x94 na\xc3\xafve r\xc3\xa9sum\xc3\xa9"));
    CHECK(vt_demo_text_is_latin("Best of 2026 \xf0\x9f\x94\xa5\xf0\x9f\x98\x80 \xe2\x84\xa2 \xe2\x80\x9cquotes\xe2\x80\x9d"));
    CHECK(vt_demo_text_is_latin("Vi\xe1\xbb\x87t Nam"));  /* Latin Extended Additional */
    CHECK(vt_demo_text_is_latin(""));
    CHECK(vt_demo_text_is_latin(NULL));
    /* Dropped: CJK, kana, Hangul, Cyrillic, Arabic, Thai, Greek, full-width forms. */
    CHECK(!vt_demo_text_is_latin("PS Vita \xe9\x96\x8b\xe7\xae\xb1"));          /* 開箱 */
    CHECK(!vt_demo_text_is_latin("\xe3\x81\x82 test"));                        /* あ */
    CHECK(!vt_demo_text_is_latin("\xed\x95\x9c\xea\xb5\xad"));                 /* 한국 */
    CHECK(!vt_demo_text_is_latin("\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82")); /* Привет */
    CHECK(!vt_demo_text_is_latin("\xd9\x85\xd8\xb1\xd8\xad\xd8\xa8\xd8\xa7"));   /* مرحبا */
    CHECK(!vt_demo_text_is_latin("\xe0\xb8\xaa\xe0\xb8\xa7\xe0\xb8\xb1\xe0\xb8\xaa")); /* สวัส */
    CHECK(!vt_demo_text_is_latin("\xce\x9a\xce\xb1\xce\xbb\xce\xb7"));           /* Καλη */
    CHECK(!vt_demo_text_is_latin("Vita\xef\xbd\x9c" "Review"));                 /* full-width ｜ */
    CHECK(!vt_demo_text_is_latin("\xe3\x80\x90" "4K" "\xe3\x80\x91"));          /* 【4K】 */
    CHECK(!vt_demo_text_is_latin("\xf0\xa0\x80\x80"));                         /* CJK Ext. B */

    /* Filtering keeps order and the continuation; channel names count too. */
    yt_video_list_t *list = calloc(1, sizeof *list);
    CHECK(list);
    add(list, "First English video", "Tech Channel");
    add(list, "\xe4\xb8\xad\xe6\x96\x87\xe5\xbd\xb1\xe7\x89\x87", "Some Channel");  /* 中文影片 */
    add(list, "English title", "\xe4\xb8\xad\xe6\x96\x87\xe9\xa0\xbb\xe9\x81\x93");  /* 中文頻道 */
    add(list, "Second English video", "Music");
    snprintf(list->continuation, sizeof list->continuation, "%s", "next-page");
    list->continuation_source = 2;
    CHECK(vt_demo_filter_videos(list) == 2);
    CHECK(list->count == 2);
    CHECK(!strcmp(list->items[0].title, "First English video"));
    CHECK(!strcmp(list->items[1].title, "Second English video"));
    CHECK(!strcmp(list->continuation, "next-page") && list->continuation_source == 2);
    CHECK(vt_demo_filter_videos(list) == 0 && list->count == 2);
    CHECK(vt_demo_filter_videos(NULL) == 0);
    free(list);
    puts("demo filter ok");
    return 0;
}
