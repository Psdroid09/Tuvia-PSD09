#include "paf_ui/live_badge.h"
#include "paf_ui/request.h"
#include "media/vita_decoder.h"
#include "media/live_window.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace ui {
struct Handler {};
struct Event {};
struct Widget {
    bool visible = true, active = true;
    float alpha = 1;
    float x = 0, y = 0;
    std::map<std::string, Widget *> children;
    Widget *FindChild(const char *id) { assert(children.count(id)); return children[id]; }
    void SetMetaAlpha(float value) { assert(value >= 0 && value <= 1); alpha = value; }
    void SetSize(float, float, float) {}
    void SetPos(float a, float b, float) { x = a; y = b; }
    void SetTexture(int) {}
    void SetActivate(bool value) { active = value; }
    void Show() { visible = true; }
    void Hide() { visible = false; }
};
struct ProgressBarTouch : Widget {
    enum { CB_PROGRESSBAR_DRAG_BEGIN = 1, CB_PROGRESSBAR_DRAG_END = 2 };
    float value = 0;
    void SetValue(float next) { value = next; }
    float GetValue() { return value; }
};
}
struct Plugin { int GetTexture(const char *) { return 1; } } plugin_value;
Plugin *plugin = &plugin_value;
ui::Widget root, button, on, pulse, behind, time_text;
ui::ProgressBarTouch progress;
ui::Widget *watch = &root;
bool watch_local_itag, video_uploaded = true, seeking;
bool fullscreen, live_controls_dvr;
int job, live_badge_kind, stream_reads;
yt_video_t selected_video;
yt_stream_t stream;
VtLiveBadge live_badge;
VtLiveClock live_clock;
VtLiveWindow live_window;
VtLiveWindow live_drag_window;
bool dvr_available;
PbRequest queued;
bool has_queued, discard_result, cancelled;
bool video_request(int kind) { return kind == PB_OPEN || kind == PB_LIVE_EDGE; }
bool video_pending() { return video_request(job); }
const yt_stream_t *pb_stream_info() { ++stream_reads; return &stream; }
int pb_live_window(VtLiveWindow *out) { if (!dvr_available) return 0; *out = live_window; return 1; }
bool media_busy() { return video_request(job) || job == PB_STOP; }
bool mutation(int kind) { return kind == PB_RATE || kind == PB_SUBSCRIBE || kind == PB_DOWNLOAD; }
VtDecoderPlayer *pb_player() { return nullptr; }
void vt_decoder_get_status(VtDecoderPlayer *, VtDecoderPlayerStatus *status) { *status = {}; status->duration_ms = 10000; }
void pb_cancel() { cancelled = true; }
void label(ui::Widget *, const char *, const char *) {}

// PRODUCTION_PAINT
// PRODUCTION_CONTROLS
// PRODUCTION_SEEK

int main() {
    root.children = {{"player_live", &button}, {"player_time", &time_text}, {"progress", &progress}};
    button.children = {{"player_live_on", &on}, {"player_live_pulse", &pulse}, {"player_live_behind", &behind}};
    strcpy(selected_video.video_id, "live0000001");
    strcpy(stream.video_id, selected_video.video_id);
    VtDecoderPlayerStatus status = {};
    for (int premiere = 0; premiere < 2; ++premiere) {
        stream.is_live = 1; stream.is_premiere = premiere;
        selected_video.broadcast = premiere ? YT_BROADCAST_PREMIERE : YT_BROADCAST_LIVE;
        vt_live_badge_reset(&live_badge);
        for (int frame = 0; frame <= 120; ++frame) {
            status.position_ms = frame * 1000 / 60;
            update_broadcast_controls(&status, 2000000 + frame * 1000000 / 60);
            assert(button.visible && !time_text.visible && !progress.visible);
            assert(button.y == -120); // No DVR: the Live badge occupies the progress row.
            const float visible_on = on.alpha * (1 - pulse.alpha) * (1 - behind.alpha);
            const float visible_pulse = pulse.alpha * (1 - behind.alpha);
            assert(visible_on + visible_pulse + behind.alpha > .99f);
            assert(visible_on + visible_pulse + behind.alpha < 1.01f);
            if (frame == 30) assert(visible_on > .4f && visible_on < .6f && visible_pulse > .4f && visible_pulse < .6f);
        }
    }
    dvr_available = true;
    live_window = {10000, 40000, 20000, 2};
    status.frames_shown = 1;
    status.position_ms = 1000000;
    vt_live_clock_reset(&live_clock);
    update_broadcast_controls(&status, 5000000);
    assert(progress.active && progress.value > 330 && progress.value < 340);
    assert(progress.visible && button.y == -96);
    seeking = true;
    progress.value = 123;
    update_broadcast_controls(&status, 5100000);
    assert(progress.value == 123); // Native dragging owns the thumb until release.
    seeking = false;
    seek_event(ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_BEGIN, nullptr, nullptr, nullptr);
    assert(seeking);
    progress.value = 250;
    live_window.edge_ms = 50000; // A refresh during the drag cannot move the requested target.
    job = PB_THUMB;
    seek_event(ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_END, nullptr, nullptr, nullptr);
    assert(!seeking && has_queued && queued.kind == PB_SEEK && queued.option == PB_SEEK_LIVE);
    assert(queued.position == 17500 && cancelled && discard_result);
    job = 0;
    live_window = {0, 14400000, 14000000, 3};
    seek_event(ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_BEGIN, nullptr, nullptr, nullptr);
    progress.value = 999; // Near the end of a four-hour stream still means rewind.
    seek_event(ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_END, nullptr, nullptr, nullptr);
    assert(queued.kind == PB_SEEK && queued.option == PB_SEEK_LIVE);
    assert(queued.position > 14385000 && queued.position < 14386000);
    seek_event(ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_BEGIN, nullptr, nullptr, nullptr);
    progress.value = 1000;
    seek_event(ui::ProgressBarTouch::CB_PROGRESSBAR_DRAG_END, nullptr, nullptr, nullptr);
    assert(queued.kind == PB_LIVE_EDGE && queued.option == 0);
    dvr_available = false;
    fullscreen = true;
    update_broadcast_controls(&status, 5900000);
    assert(!progress.visible && button.y == -230);
    fullscreen = false;
    stream.is_live = 0; stream.is_upcoming = 1;
    update_broadcast_controls(nullptr, 6000000);
    assert(!progress.visible && behind.alpha == 1 && !button.active);
    job = PB_OPEN;
    selected_video.broadcast = YT_BROADCAST_PREMIERE;
    stream_reads = 0;
    update_broadcast_controls(nullptr, 7000000);
    assert(!stream_reads && button.visible && !progress.visible);
    job = 0;
    stream.is_upcoming = 0; stream.is_premiere = 0;
    selected_video.broadcast = YT_BROADCAST_NONE;
    update_broadcast_controls(&status, 8000000);
    assert(!button.visible && time_text.visible && progress.visible && progress.active);
}
