/* GPL-3.0-only. PAF-main-thread avatar bindings and bounded surface cache. */
#ifndef VITUBE_PAF_AVATARS_H
#define VITUBE_PAF_AVATARS_H
#include <paf.h>
#include "paf_ui/backend.h"
enum { VT_AVATAR_HOME, VT_AVATAR_WATCH, VT_AVATAR_COMMENTS, VT_AVATAR_REPLIES };
void vt_avatars_init(paf::Plugin *owner);
// keep_current is for a new image URL for the same author.
void vt_avatar_bind(paf::ui::Widget *image, const char *url, const yt_video_t *video, int scope,
                    bool round = false, bool keep_current = false);
void vt_avatar_unbind(paf::ui::Widget *image);
void vt_avatar_clear_watch();
bool vt_avatar_request(PbRequest *request, bool watching, bool comments, bool replies);
bool vt_avatar_request_for(paf::ui::Widget *image, PbRequest *request);
void vt_avatar_complete(const PbResult *result);
// Image worker mode: URL keys are listed here instead of being returned by
// vt_avatar_request*, which then only yield "video:" keys needing a lookup.
enum { VT_AVATAR_KEY_MAX = YT_AVATAR_URL_MAX + 16 };
void vt_avatar_use_image_worker(bool enabled);
// Unloaded URL avatars in request priority order, without duplicates.
int vt_avatar_pending_urls(char (*keys)[VT_AVATAR_KEY_MAX], int max, bool watching, bool comments, bool replies);
#endif
