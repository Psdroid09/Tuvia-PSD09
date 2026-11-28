#define _DEFAULT_SOURCE
#include "net/download.h"
#include <vita_https.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <dirent.h>
#include <psp2/io/dirent.h>
static pthread_mutex_t io_lock=PTHREAD_MUTEX_INITIALIZER;
static int mode,write_calls;
static const char payload[]="abcdefghijklmnopqrstuvwxyz";
static const char cover[]="downloaded image bytes";
static DIR *downloads;
int sceIoDopen(const char *p) { downloads = opendir(p); return downloads ? 1 : -1; }
int sceIoDread(int fd, SceIoDirent *entry) {
    assert(fd == 1);
    struct dirent *row = readdir(downloads);
    if (!row) return 0;
    snprintf(entry->d_name, sizeof entry->d_name, "%s", row->d_name);
    char path[512];
    snprintf(path, sizeof path, "ux0:data/Tuvia/downloads/%s", entry->d_name);
    assert(!stat(path, &entry->d_stat));
    return 1;
}
int sceIoDclose(int fd) { assert(fd == 1); return closedir(downloads); }
void vt_io_lock(void) { pthread_mutex_lock(&io_lock); }
void vt_io_unlock(void) { pthread_mutex_unlock(&io_lock); }
void vt_log(const char *fmt,...) { (void)fmt; }
int yt_video_id_valid(const char *id) {
    if (strlen(id)!=11) return 0;
    for(int i=0;i<11;i++) if (!strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-",id[i])) return 0;
    return 1;
}
int sceIoMkdir(const char *p,int mode_) { return mkdir(p,mode_); }
int sceIoGetstat(const char *p,struct stat *st) { return stat(p,st); }
int sceIoOpen(const char *p,int flags,int perms) {
    if (mode == 10 && strstr(p, ".json.part")) return -1;
    return open(p,flags,perms);
}
int sceIoWrite(int fd,const void *p,size_t n) {
    if (mode==4 && write_calls++) return -1;
    return write(fd,p,n>3?3:n); /* exercise short successful writes */
}
int sceIoSyncByFd(int fd,int flag) { (void)flag;return fsync(fd); }
int sceIoRead(int fd,void *p,size_t n) { return read(fd,p,n); }
int sceIoClose(int fd) { return close(fd); }
int sceIoRename(const char *a,const char *b) {
    const char *extension = strrchr(b, '.');
    return mode == 7 && extension && !strcmp(extension, ".mp4") ? -1 : rename(a,b);
}
int sceIoRemove(const char *p) { return unlink(p); }
struct VitaHttpsClient { int unused; };
VitaHttpsClient *vita_https_client_create(const VitaHttpsClientConfig *config) {
    assert(config->request_timeout_ms > 60000 || (mode == 11 && config->request_timeout_ms == 5000));
    assert(!config->allow_untrusted_ca_with_pin);
    return calloc(1,sizeof(VitaHttpsClient));
}
void vita_https_client_destroy(VitaHttpsClient *c) { free(c); }
int vita_https_perform(VitaHttpsClient *client,const VitaHttpsRequest *r,VitaHttpsResponse *out) {
    (void)client;
    assert(!r->headers && !strncmp(r->url,"https://",8));
    if (!strcmp(r->method, "HEAD")) {
        assert(mode == 11 && !r->write);
        out->status_code = 200;
        out->content_length = 26;
        return 0;
    }
    assert(!strcmp(r->method, "GET"));
    out->status_code=mode==1?403:200;out->content_length=26;
    usleep(10000);
    size_t n=r->write(payload,13,r->write_opaque);
    if (mode == 11) {
        VtDownloadStatus progress;
        yt_video_t video;
        vt_download_snapshot(&progress, &video);
        assert(progress.state == VT_DOWNLOAD_RUNNING && progress.generation);
        assert(progress.received == 13 && progress.total == 26 && !strcmp(video.title, "test video"));
        void *preview = NULL;
        size_t size = 0;
        assert(!vt_download_copy_cover(progress.generation, &preview, &size));
        assert(size == sizeof cover && !memcmp(preview, cover, size));
        free(preview);
        vt_download_cancel_generation(progress.generation + 1);
        assert(!*r->cancel_flag);
        vt_download_cancel_generation(progress.generation);
    }
    if(mode==5) vt_download_cancel();
    if(n!=13 || *r->cancel_flag) return -1;
    if(mode==3) return -1;
    return r->write(payload+13,13,r->write_opaque)==13?0:-1;
}
int main(int argc,char **argv) {
    assert(argc==2);mode=atoi(argv[1]);
    mkdir("ux0:data",0777);
    yt_video_t video={0};yt_format_t format={0};
    strcpy(video.video_id,"dQw4w9WgXcQ");strcpy(video.title,"test video");
    strcpy(format.url,"https://example.test/video");format.itag=18;format.content_length=mode==11?0:mode==2?30:26;
    yt_watch_details_t details = {0};
    strcpy(details.title, "Saved title");
    strcpy(details.channel, "Saved author");
    strcpy(details.description, "Saved description\nSecond line");
    static yt_comments_page_t comments;
    comments.count = YT_COMMENT_PAGE_MAX;
    for (int i = 0; i < comments.count; ++i) {
        snprintf(comments.items[i].text, sizeof comments.items[i].text, "Comment %d", i + 1);
        strcpy(comments.items[i].avatar_url, "https://example.test/comment-avatar");
        strcpy(comments.items[i].reply_token, "online-only-replies");
        strcpy(comments.items[i].likes, "200");
    }
    if (mode==8) {
        mkdir("ux0:data/Tuvia",0777);mkdir("ux0:data/Tuvia/downloads",0777);
        FILE *file=fopen("ux0:data/Tuvia/downloads/dQw4w9WgXcQ-18.mp4","wb");
        assert(file);fwrite("original",1,8,file);fclose(file);
    }
    assert(vt_download_start(&video,&format,&details,&comments,cover,sizeof cover)==0);
    assert(vt_download_start(&video,&format,&details,&comments,cover,sizeof cover)==-1);
    if(mode==6) vt_download_shutdown();
    VtDownloadStatus state={0};
    for(int i=0;i<2000;i++) {
        vt_download_status(&state);
        if(state.state!=VT_DOWNLOAD_RUNNING) break;
        usleep(1000);
    }
    assert(state.state!=VT_DOWNLOAD_RUNNING);
    vt_download_shutdown();
    char part[208];snprintf(part,sizeof part,"%s.part",state.path);
    assert(access(part,F_OK)!=0);
    char sidecar[216];
    snprintf(sidecar, sizeof sidecar, "%s.json", state.path);
    if (mode==0 || mode==9) {
        assert(state.state==VT_DOWNLOAD_DONE && state.received==26);
        FILE *file=fopen(state.path,"rb");assert(file);char readback[32]={0};
        assert(fread(readback,1,sizeof readback,file)==26);fclose(file);
        assert(!memcmp(readback,payload,26));
        void *saved_cover = NULL;
        size_t cover_size = 0;
        assert(!vt_saved_video_read_cover(state.path, &saved_cover, &cover_size));
        assert(cover_size == sizeof cover && !memcmp(cover, saved_cover, cover_size));
        free(saved_cover);
        yt_video_t restored = {0};
        static yt_comments_page_t saved;
        yt_watch_details_t restored_details = {0};
        vt_saved_video_read(state.path, &restored, &restored_details, &saved);
        assert(!strcmp(restored.title, details.title));
        assert(!strcmp(restored.channel, details.channel));
        assert(!strcmp(restored_details.description, details.description));
        assert(saved.count == YT_COMMENT_PAGE_MAX);
        assert(!strcmp(saved.items[19].text, "Comment 20"));
        for (int i = 0; i < saved.count; ++i) {
            assert(!saved.items[i].avatar_url[0]);
            assert(!saved.items[i].reply_token[0]);
            assert(!saved.items[i].likes[0]);
        }
        file = fopen(sidecar, "rb"); assert(file);
        char json[4096] = {0};
        assert(fread(json, 1, sizeof json - 1, file) > 0); fclose(file);
        assert(!strstr(json, "comment-avatar") && !strstr(json, "online-only-replies"));
        if (mode == 9) {
            for (int i = 0; i < YT_LIST_MAX; ++i) {
                char legacy[192];
                snprintf(legacy, sizeof legacy, "ux0:data/Tuvia/downloads/%011d-18.mp4", i);
                file = fopen(legacy, "wb"); assert(file); fputc('x', file); fclose(file);
            }
            file = fopen("ux0:data/Tuvia/downloads/abcdefghijk-18.mp4.part", "wb");
            assert(file); fputc('x', file); fclose(file);
            static yt_video_list_t list;
            int tags[YT_LIST_MAX];
            assert(!vt_saved_video_list(0, &list, tags));
            assert(list.count == YT_LIST_MAX && atoi(list.continuation) == YT_LIST_MAX);
            int found = 0;
            for (int i = 0; i < list.count; ++i) {
                assert(tags[i] == 18);
                found += !strcmp(list.items[i].title, details.title);
            }
            memset(&list, 0, sizeof list);
            assert(!vt_saved_video_list(YT_LIST_MAX, &list, tags));
            assert(list.count == 1 && !list.continuation[0]);
            found += !strcmp(list.items[0].title, details.title);
            assert(found == 1);
        }
    } else if (mode == 11) {
        assert(state.state == VT_DOWNLOAD_CANCELLED && state.received == 13);
        assert(access(state.path, F_OK) != 0 && access(sidecar, F_OK) != 0);
    } else if(mode==8) {
        assert(state.state==VT_DOWNLOAD_FAILED);
        FILE *file=fopen(state.path,"rb");assert(file);char readback[16]={0};
        assert(fread(readback,1,sizeof readback,file)==8);fclose(file);
        assert(!strcmp(readback,"original"));
    } else {
        assert(state.state==((mode==5 || mode==6)?VT_DOWNLOAD_CANCELLED:VT_DOWNLOAD_FAILED));
        assert(access(state.path,F_OK)!=0);
        assert(access(sidecar,F_OK)!=0);
        void *saved_cover = NULL;
        size_t cover_size = 0;
        assert(vt_saved_video_read_cover(state.path, &saved_cover, &cover_size) < 0);
    }
    puts("download scenario passed");
    return 0;
}
