/* GPL-3.0-only. No PAF objects are constructed before the runtime is loaded. */
#include "paf_ui/avatars.h"
#include "paf_ui/runtime.h"
#include "yt/avatar.h"
#include <stdio.h>
#include <string.h>
namespace {
using namespace paf;
constexpr int cache_size = 32, binding_size = 160;
constexpr size_t key_size = YT_AVATAR_URL_MAX + 16;
struct Entry {
    char key[key_size], url[YT_AVATAR_URL_MAX];
    intrusive_ptr<graph::Surface> texture;
    intrusive_ptr<graph::Surface> round_texture;
    unsigned stamp;
    bool valid;
};
struct Binding { ui::Widget *widget; char key[key_size]; int scope; bool loaded, round; };
Plugin *plugin;
Entry *avatar_entries;
Binding *bindings;
unsigned avatar_clock;
Entry *find(const char *key) {
    for (int i = 0; i < cache_size; ++i)
        if (avatar_entries[i].valid && (!strcmp(avatar_entries[i].key, key) || (avatar_entries[i].url[0] && !strcmp(avatar_entries[i].url, key)))) {
            avatar_entries[i].stamp = ++avatar_clock; return &avatar_entries[i];
        }
    return nullptr;
}
void assign(Binding &binding, Entry &entry) {
    if (entry.texture.get()) {
        if (binding.round && !entry.round_texture.get() &&
            entry.texture->GetRawTextureFormat()==SCE_GXM_TEXTURE_FORMAT_A8B8G8R8) {
            auto &source=entry.texture;
            const int width=source->GetWidth(),height=source->GetHeight();
            const int side=width<height?width:height;
            if (side>0) {
                intrusive_ptr<graph::Surface> rounded;
                rounded=new graph::Surface(gutil::GetDefaultSurfacePool(),64,64,ImageMode_RGBA8888,ImageOrder_Linear,1,1,false);
                const auto *input=static_cast<const uint8_t *>(source->Lock());
                auto *output=rounded.get()?static_cast<uint8_t *>(rounded->Lock()):nullptr;
                if (input && output) {
                    int source_stride=source->GetStride(0),stride=rounded->GetStride(0);
                    for (int y=0;y<64;++y) for (int x=0;x<64;++x) {
                        const auto *pixel=input+((height-side)/2+y*side/64)*source_stride+((width-side)/2+x*side/64)*4;
                        auto *dest=output+y*stride+x*4;
                        for (int c=0;c<4;++c) dest[c]=pixel[c];
                        int dx=x*2-63,dy=y*2-63,distance=dx*dx+dy*dy;
                        int alpha=(4096-distance)*255/256;
                        if (alpha<0) alpha=0;
                        if (alpha>255) alpha=255;
                        dest[3]=dest[3]*alpha/255;
                    }
                    entry.round_texture=rounded;
                }
                if (input) source->Unlock();
                if (output) { rounded->Unlock(); rounded->TexFlush(); }
            }
        }
        binding.widget->SetTexture(binding.round && entry.round_texture.get()?entry.round_texture:entry.texture);
    }
    binding.loaded = true; // An absent/failed avatar retains the placeholder.
}
}
void vt_avatars_init(paf::Plugin *owner) {
    plugin = owner;
    if (!avatar_entries) avatar_entries = new Entry[cache_size]();
    if (!bindings) bindings = new Binding[binding_size]();
}
void vt_avatar_unbind(paf::ui::Widget *image) {
    if (!bindings || !image) return;
    for (int i = 0; i < binding_size; ++i) if (bindings[i].widget == image) bindings[i].widget = nullptr;
}
void vt_avatar_clear_watch() {
    if (!bindings) return;
    for (int i = 0; i < binding_size; ++i)
        if (bindings[i].scope != VT_AVATAR_HOME) bindings[i].widget = nullptr;
}
void vt_avatar_bind(paf::ui::Widget *image, const char *url, const yt_video_t *video, int scope,
                    bool round, bool keep_current) {
    if (!image || !bindings) return;
    vt_avatar_unbind(image);
    if (!keep_current) image->SetTexture(plugin->GetTexture("icon_account"));
    char key[key_size] = "";
    if (!yt_avatar_url(key, sizeof key, url) && video && yt_video_id_valid(video->video_id))
        snprintf(key, sizeof key, "video:%s", video->video_id);
    if (!key[0]) return;
    // Cards of every open list keep their bindings, so a full table used to
    // drop new ones silently: channel-page cards opened after the home feed
    // kept the placeholder. When full, reuse a binding that has finished
    // loading; its widget already shows its final image.
    Binding *slot = nullptr;
    for (int i = 0; i < binding_size && !slot; ++i) if (!bindings[i].widget) slot = &bindings[i];
    for (int i = 0; i < binding_size && !slot; ++i) if (bindings[i].loaded) slot = &bindings[i];
    if (!slot) {
        static bool reported;
        if (!reported) { reported = true; vt_paf_log("Avatar bindings full; leaving a placeholder"); }
        return;
    }
    slot->widget = image; slot->scope = scope; slot->loaded = false; slot->round = round;
    snprintf(slot->key, sizeof slot->key, "%s", key);
    Entry *entry = find(key); if (entry) assign(*slot, *entry);
}
namespace {
bool image_worker_urls;
// With the image worker, URL avatars are fetched there; only "video:" keys,
// which need a backend lookup first, still go through PbRequest.
bool backend_key(const char *key) { return !image_worker_urls || !strncmp(key, "video:", 6); }
int scope_for(int pass, bool watching, bool comments, bool replies) {
    return !watching ? VT_AVATAR_HOME : pass == 0 ? VT_AVATAR_WATCH :
        comments ? (replies ? VT_AVATAR_REPLIES : VT_AVATAR_COMMENTS) : VT_AVATAR_WATCH;
}
}
void vt_avatar_use_image_worker(bool enabled) { image_worker_urls = enabled; }
int vt_avatar_pending_urls(char (*keys)[VT_AVATAR_KEY_MAX], int max, bool watching, bool comments, bool replies) {
    if (!bindings || !image_worker_urls) return 0;
    int count = 0;
    for (int pass = 0; pass < 2 && count < max; ++pass) for (int i = 0; i < binding_size && count < max; ++i) {
        Binding &binding = bindings[i];
        if (!binding.widget || binding.loaded || binding.scope != scope_for(pass, watching, comments, replies) ||
            !strncmp(binding.key, "video:", 6)) continue;
        Entry *entry = find(binding.key);
        if (entry) { assign(binding, *entry); continue; }
        bool seen = false;
        for (int j = 0; j < count && !seen; ++j) seen = !strcmp(keys[j], binding.key);
        if (!seen) snprintf(keys[count++], VT_AVATAR_KEY_MAX, "%s", binding.key);
    }
    return count;
}
bool vt_avatar_request(PbRequest *request, bool watching, bool comments, bool replies) {
    if (!bindings) return false;
    for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < binding_size; ++i) {
        Binding &binding = bindings[i];
        int scope = scope_for(pass, watching, comments, replies);
        if (!binding.widget || binding.loaded || binding.scope != scope || !backend_key(binding.key)) continue;
        Entry *entry = find(binding.key);
        if (entry) { assign(binding, *entry); continue; }
        *request = {}; request->kind = PB_AVATAR;
        snprintf(request->text, sizeof request->text, "%s", binding.key);
        if (!strncmp(binding.key, "video:", 6))
            snprintf(request->video.video_id, sizeof request->video.video_id, "%s", binding.key + 6);
        return true;
    }
    return false;
}
bool vt_avatar_request_for(paf::ui::Widget *image,PbRequest *request) {
    if (!bindings || !image) return false;
    for (int i=0;i<binding_size;++i) {
        Binding &binding=bindings[i];
        if (binding.widget!=image || binding.loaded || !backend_key(binding.key)) continue;
        Entry *entry=find(binding.key);
        if (entry) { assign(binding,*entry);return false; }
        *request={};request->kind=PB_AVATAR;
        snprintf(request->text,sizeof request->text,"%s",binding.key);
        if (!strncmp(binding.key,"video:",6)) snprintf(request->video.video_id,sizeof request->video.video_id,"%s",binding.key+6);
        return true;
    }
    return false;
}
void vt_avatar_complete(const PbResult *result) {
    if (!avatar_entries || !result->avatar_key[0]) return;
    Entry *entry = find(result->avatar_key);
    if (!entry) {
        entry = &avatar_entries[0];
        for (int i = 0; i < cache_size; ++i) {
            if (!avatar_entries[i].valid) { entry = &avatar_entries[i]; break; }
            if (avatar_entries[i].stamp < entry->stamp) entry = &avatar_entries[i];
        }
    }
    entry->texture.clear(); entry->round_texture.clear(); entry->valid = true; entry->stamp = ++avatar_clock;
    snprintf(entry->key, sizeof entry->key, "%s", result->avatar_key);
    snprintf(entry->url, sizeof entry->url, "%s", result->avatar_url);
    if (!result->result && result->image && result->image_size) {
        int32_t error = 0;
        auto file = MemFile::Open(result->image, result->image_size, &error);
        if (!error) {
            auto &image_file = reinterpret_cast<common::SharedPtr<File>&>(file);
            graph::Surface::LoadOption option; option.image_order=ImageOrder_Linear;
            entry->texture = graph::Surface::Load(gutil::GetDefaultSurfacePool(), image_file, &option);
        }
    }
    for (int i = 0; i < binding_size; ++i) {
        Binding &binding = bindings[i];
        if (binding.widget && (!strcmp(binding.key, entry->key) ||
            (entry->url[0] && !strcmp(binding.key, entry->url)))) assign(binding, *entry);
    }
    if (!entry->texture.get()) vt_paf_log("Avatar unavailable; keeping the current profile image");
}
