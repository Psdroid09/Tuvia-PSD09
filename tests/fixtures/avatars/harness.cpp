#include "paf_ui/avatars.h"
#include <cassert>
#include <cstring>
#include <cstdio>
extern "C" void vt_paf_log(const char *) {}
extern "C" int yt_video_id_valid(const char *s) { return s && strlen(s)==11; }
static void complete(const char *key,const char *data,int result=0,const char *url="") {
    PbResult value={};value.kind=PB_AVATAR;value.result=result;
    snprintf(value.avatar_key,sizeof value.avatar_key,"%s",key);
    snprintf(value.avatar_url,sizeof value.avatar_url,"%s",url);
    value.image=(void*)data;value.image_size=strlen(data);
    vt_avatar_complete(&value);
}
int main(int argc,char **argv) {
    assert(argc==2);paf::Plugin plugin;vt_avatars_init(&plugin);
    paf::ui::Widget first,second,watch;
    const char *a="https://yt3.ggpht.com/A=s88",*b="https://yt3.ggpht.com/B=s88";
    PbRequest request={};
    if(!strcmp(argv[1],"lifecycle")) {
        vt_avatar_bind(&first,a,nullptr,VT_AVATAR_HOME);
        assert(vt_avatar_request(&request,false,false,false) && !strcmp(request.text,a));
        vt_avatar_unbind(&first);
        vt_avatar_bind(&first,b,nullptr,VT_AVATAR_HOME); // same widget, a different owner
        complete(a,"A");assert(first.texture->marker==-1);
        vt_avatar_bind(&second,a,nullptr,VT_AVATAR_HOME);assert(second.texture->marker=='A');
        assert(vt_avatar_request(&request,false,false,false) && !strcmp(request.text,b));
        complete(b,"B");assert(first.texture->marker=='B');
        assert(!vt_avatar_request(&request,false,false,false));
        yt_video_t video={};strcpy(video.video_id,"aqz-KE-bpKQ");
        vt_avatar_bind(&watch,"",&video,VT_AVATAR_WATCH);
        assert(vt_avatar_request(&request,true,false,false) && !strcmp(request.text,"video:aqz-KE-bpKQ"));
        assert(!strcmp(request.video.video_id,video.video_id));
        complete(request.text,"W",0,"https://yt3.ggpht.com/W=s88");assert(watch.texture->marker=='W');
        vt_avatar_bind(&first,"https://yt3.ggpht.com/W=s88",nullptr,VT_AVATAR_HOME);
        assert(first.texture->marker=='W'); // resolve result is reusable by its canonical URL
        vt_avatar_clear_watch();complete(request.text,"X");assert(watch.texture->marker=='W');
        vt_avatar_bind(&watch,"",nullptr,VT_AVATAR_COMMENTS);
        assert(!vt_avatar_request(&request,true,true,false));
    } else if(!strcmp(argv[1],"refresh")) {
        vt_avatar_bind(&first,a,nullptr,VT_AVATAR_HOME);
        complete(a,"A");
        vt_avatar_bind(&first,b,nullptr,VT_AVATAR_HOME,false,true);
        assert(first.texture->marker=='A');
        assert(vt_avatar_request_for(&first,&request) && !strcmp(request.text,b));
        complete(b,"bad",-1);
        assert(first.texture->marker=='A');
        const char *c="https://yt3.ggpht.com/C=s88";
        vt_avatar_bind(&first,c,nullptr,VT_AVATAR_HOME,false,true);
        assert(first.texture->marker=='A');
        complete(c,"C");
        assert(first.texture->marker=='C');
        vt_avatar_bind(&first,"",nullptr,VT_AVATAR_HOME);
        assert(first.texture->marker==-1);
    } else if(!strcmp(argv[1],"priority")) {
        vt_avatar_bind(&first,a,nullptr,VT_AVATAR_WATCH); // prefetched neighbour
        vt_avatar_bind(&second,b,nullptr,VT_AVATAR_WATCH); // selected owner
        assert(vt_avatar_request_for(&second,&request) && !strcmp(request.text,b));
        complete(b,"B");assert(!vt_avatar_request_for(&second,&request));
        assert(vt_avatar_request(&request,true,false,false) && !strcmp(request.text,a));
        complete(a,"bad");assert(!vt_avatar_request_for(&first,&request));
        vt_avatar_unbind(&second);assert(!vt_avatar_request_for(&second,&request));
    } else if(!strcmp(argv[1],"worker")) {
        char keys[8][VT_AVATAR_KEY_MAX];
        paf::ui::Widget third,comment;
        const char *c="https://yt3.ggpht.com/C=s88";
        vt_avatar_bind(&first,a,nullptr,VT_AVATAR_HOME);
        vt_avatar_bind(&second,b,nullptr,VT_AVATAR_HOME);
        vt_avatar_bind(&third,a,nullptr,VT_AVATAR_HOME); // same owner twice
        yt_video_t video={};strcpy(video.video_id,"aqz-KE-bpKQ");
        vt_avatar_bind(&watch,"",&video,VT_AVATAR_WATCH);
        // Off by default: the backend keeps serving every key.
        assert(vt_avatar_pending_urls(keys,8,false,false,false)==0);
        assert(vt_avatar_request(&request,false,false,false) && !strcmp(request.text,a));
        vt_avatar_use_image_worker(true);
        // URL keys go to the worker, once each, in binding order.
        assert(vt_avatar_pending_urls(keys,8,false,false,false)==2);
        assert(!strcmp(keys[0],a) && !strcmp(keys[1],b));
        assert(vt_avatar_pending_urls(keys,1,false,false,false)==1 && !strcmp(keys[0],a));
        // The backend now only sees keys that need a lookup first.
        assert(!vt_avatar_request(&request,false,false,false));
        assert(!vt_avatar_request_for(&first,&request));
        assert(vt_avatar_request(&request,true,false,false) && !strcmp(request.text,"video:aqz-KE-bpKQ"));
        assert(vt_avatar_pending_urls(keys,8,true,false,false)==0);
        // A worker result fills every binding of that key and leaves the rest pending.
        complete(a,"A");
        assert(first.texture->marker=='A' && third.texture->marker=='A');
        assert(vt_avatar_pending_urls(keys,8,false,false,false)==1 && !strcmp(keys[0],b));
        complete(b,"bad",-1);
        assert(second.texture->marker==-1 && vt_avatar_pending_urls(keys,8,false,false,false)==0);
        // Watch-scope owners come before comment authors, as in vt_avatar_request.
        vt_avatar_bind(&comment,c,nullptr,VT_AVATAR_COMMENTS);
        vt_avatar_bind(&watch,a,nullptr,VT_AVATAR_WATCH);
        assert(watch.texture->marker=='A'); // already cached
        assert(vt_avatar_pending_urls(keys,8,true,false,false)==0);
        assert(vt_avatar_pending_urls(keys,8,true,true,false)==1 && !strcmp(keys[0],c));
        // A cached key found while listing is assigned instead of requested.
        vt_avatar_bind(&second,a,nullptr,VT_AVATAR_HOME);
        assert(second.texture->marker=='A');
        vt_avatar_use_image_worker(false);
        assert(vt_avatar_pending_urls(keys,8,true,true,false)==0);
        assert(vt_avatar_request(&request,true,true,false) && !strcmp(request.text,c));
    } else if(!strcmp(argv[1],"round")) {
        vt_avatar_bind(&first,a,nullptr,VT_AVATAR_HOME,true);
        vt_avatar_bind(&second,a,nullptr,VT_AVATAR_HOME);
        complete(a,"A");
        assert(first.texture.get()!=second.texture.get());
        assert(first.texture->pixels[3]==0);
        assert(first.texture->pixels[(32*64+32)*4+3]==255);
        assert(second.texture->pixels[3]==255);
        assert(first.texture->pixels[(32*64)*4+3]>0);
        vt_avatar_bind(&watch,a,nullptr,VT_AVATAR_HOME,true);
        assert(watch.texture.get()==first.texture.get());
    } else {
        vt_avatar_bind(&first,a,nullptr,VT_AVATAR_COMMENTS);
        vt_avatar_bind(&second,a,nullptr,VT_AVATAR_COMMENTS);
        assert(!vt_avatar_request(&request,false,false,false));
        assert(vt_avatar_request(&request,true,true,false));
        complete(a,"A");assert(first.texture->marker=='A' && second.texture->marker=='A');
        assert(!vt_avatar_request(&request,true,true,false));
        for(int i=0;i<40;i++) {
            char url[96];snprintf(url,sizeof url,"https://yt3.ggpht.com/evict-%d=s88",i);
            vt_avatar_bind(&watch,url,nullptr,VT_AVATAR_WATCH);complete(url,"E");
        }
        assert(first.texture->marker=='A'); // cache eviction cannot invalidate a live widget
        vt_avatar_bind(&watch,b,nullptr,VT_AVATAR_WATCH);complete(b,"bad");
        assert(watch.texture->marker==-1 && !vt_avatar_request(&request,true,false,false));
    }
    return 0;
}
