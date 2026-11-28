#include "paf_ui/shorts_load.h"
#include <string.h>
void vt_shorts_load_begin(VtShortsLoad *state,const char *id) {
    memset(state,0,sizeof *state);
    if (!id || strlen(id)!=11) return;
    memcpy(state->video_id,id,12);state->pending=1;
}
int vt_shorts_load_next(const VtShortsLoad *state) {
    if (!state->pending) return 0;
    if (!state->details) return PB_DETAILS;
    if (!state->avatar) return PB_AVATAR;
    if (!state->counts) return PB_VIDEO_INFO;
    return PB_OPEN;
}
void vt_shorts_load_complete(VtShortsLoad *state,int kind,const char *id) {
    if (!state->pending || !id || strcmp(id,state->video_id)) return;
    if (kind==PB_DETAILS) state->details=1;
    else if (kind==PB_AVATAR) state->avatar=1;
    else if (kind==PB_VIDEO_INFO) state->counts=1;
    else if (kind==PB_OPEN && state->details && state->avatar && state->counts) state->pending=0;
}
