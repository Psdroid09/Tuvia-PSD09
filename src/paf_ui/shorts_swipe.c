/* GPL-3.0-only. Preserve native scrolling in the information/comment column. */
#include "paf_ui/shorts_swipe.h"
#include <string.h>
static float absolute(float value) { return value<0?-value:value; }
void vt_shorts_swipe_reset(VtShortsSwipe *s) { memset(s,0,sizeof *s); }
void vt_shorts_portrait_point(float *x, float *y) {
    float landscape_x=*x;
    *x=VT_SHORTS_PORTRAIT_WIDTH-*y;
    *y=landscape_x;
}
static void move(VtShortsSwipe *s,float x,float y,uint64_t now,int index,int count,int more,float height) {
    float dx=x-s->start_x,dy=y-s->start_y;
    if (!s->dragging) {
        if (absolute(dx)>12 && absolute(dx)>absolute(dy)) { s->blocked=1; return; }
        if (absolute(dy)<12 || absolute(dy)<absolute(dx)*1.35f) {
            s->last_x=x;s->last_y=y;s->last_us=now;return;
        }
        s->dragging=1;
    }
    float dt=(now-s->last_us)/1000000.0f;
    if (dt>0.001f) {
        float speed=(y-s->last_y)/dt;
        if (speed>6000) speed=6000;
        if (speed< -6000) speed= -6000;
        s->velocity=s->velocity*0.45f+speed*0.55f;
    }
    s->last_x=x;s->last_y=y;s->last_us=now;
    if (dy>height) dy=height;
    if (dy< -height) dy= -height;
    if ((index<=0 && dy>0) || (index>=count-1 && !more && dy<0)) dy=0;
    s->offset=dy;
}
int vt_shorts_swipe_update(VtShortsSwipe *s,int contacts,int pointer,int pressed,
    float x,float y,uint64_t now,int index,int count,int more,int portrait) {
    const float height=portrait?VT_SHORTS_PORTRAIT_HEIGHT:VT_SHORTS_HEIGHT;
    if (!contacts) {
        int step=0;
        if (s->tracking && !s->blocked) {
            move(s,x,y,now,index,count,more,height);
            float distance=absolute(s->offset);
            int reversing=s->offset*s->velocity<0 && absolute(s->velocity)>700;
            if (s->dragging && !reversing && (distance>=height*0.2f ||
                (distance>=32 && s->offset*s->velocity>0 && absolute(s->velocity)>=700)))
                step=s->offset<0?1:-1;
        }
        s->tracking=s->dragging=s->blocked=0;
        return step;
    }
    if (contacts!=1 || (s->tracking && pointer!=s->pointer)) { s->blocked=1;return 0; }
    if (s->blocked) return 0;
    if (!s->tracking) {
        const int in_video=portrait ? x>=0 && x<435 && y>=0 && y<808 :
            x>=328 && x<616 && y>=32 && y<544;
        if (!pressed || !in_video || index<0) return 0;
        vt_shorts_swipe_reset(s);s->tracking=1;s->pointer=pointer;
        s->start_x=s->last_x=x;s->start_y=s->last_y=y;s->last_us=now;
        return 0;
    }
    move(s,x,y,now,index,count,more,height);
    return 0;
}
