/* Tuvia — demo mode, from the hidden Debug menu (tap the version in About 20
 * times). While it is on, the home feed keeps only videos whose title and
 * channel name are written in Latin script, so a recording or screenshot of
 * the home page reads as English.
 *
 * The filter is a script check, not language detection: Chinese, Japanese,
 * Korean, Cyrillic, Arabic, Thai and other non-Latin text is dropped; Latin
 * text in other languages (Spanish, French...) stays. Emoji and punctuation
 * do not count either way. */
#ifndef VITUBE_DEMO_FILTER_H
#define VITUBE_DEMO_FILTER_H

#include "yt/model.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 1 when the UTF-8 text has no letter from a non-Latin script. */
int vt_demo_text_is_latin(const char *utf8);
/* Drops the videos whose title or channel is not Latin script, keeping order
 * and the continuation. Returns how many it dropped. */
int vt_demo_filter_videos(yt_video_list_t *list);

#ifdef __cplusplus
}
#endif

#endif
