/* GPL-3.0-only. The Shorts player: vertical pager and previews, the info
 * panel and its comments, controls, portrait rotation and opening a Short
 * from search results. */
#include "paf_ui/probe_internal.h"

namespace vt_probe {

void leave_shorts() {
    if (shorts_portrait) set_shorts_portrait(false, false);
    else reset_short_pager(false);
    shorts_rotate_pending = false;
    shorts_visible=false; shorts_stop_pending=true; shorts_stop_started=false;
    shorts_load.pending=0;
    shorts_has_deferred=false; shorts_pending=-1; shorts_fetching=shorts_more_needed=false;
    ++comment_generation; comment_requested=comment_loading=false;
    // Stop/texture ownership changes are executed by the main tick.
}

// The comment sheet. Portrait: the video keeps the top 275 px and the sheet
// fills the rest at full width. Landscape: the sheet is the side panel. Both
// slide up from the bottom and can be dragged down to dismiss.
VtCommentSheet comment_sheet;
constexpr float sheet_portrait_top = 275;
constexpr float sheet_portrait_height = VT_SHORTS_PORTRAIT_HEIGHT - sheet_portrait_top;
constexpr float sheet_landscape_top = 100, sheet_landscape_height = 444, sheet_landscape_left = 616;
// Portrait: centre in the Shorts page. Landscape: offset in the side panel.
constexpr float sheet_portrait_y = VT_SHORTS_PORTRAIT_HEIGHT / 2.0f - sheet_portrait_top - sheet_portrait_height / 2;
constexpr float sheet_landscape_y = -34;
bool sheet_covers_controls;
constexpr float sheet_grab_strip = 48;
struct SheetTouch { bool tracking, candidate; int pointer; float start_x, start_y; };
SheetTouch sheet_touch;

float sheet_travel() { return shorts_portrait ? sheet_portrait_height : sheet_landscape_height; }

float short_video_height() {
    return shorts_portrait ? VT_SHORTS_PORTRAIT_HEIGHT - comment_sheet.progress * sheet_portrait_height
                           : VT_SHORTS_HEIGHT;
}

// The sheet's top edge in touch coordinates (rotated in portrait).
float sheet_top() {
    return (shorts_portrait ? sheet_portrait_top : sheet_landscape_top) +
        (1 - comment_sheet.progress) * sheet_travel();
}

bool comment_sheet_blocks(float x, float y) {
    return comments && y >= sheet_top() && (shorts_portrait || x >= sheet_landscape_left);
}

void layout_comment_sheet(bool portrait) {
    const float width = portrait ? VT_SHORTS_PORTRAIT_WIDTH : 344;
    const float height = portrait ? sheet_portrait_height : sheet_landscape_height;
    auto *viewport = home->FindChild("comments_viewport");
    auto *page = home->FindChild("shorts_page");
    auto *video = page->FindChild("shorts_video");
    // The comment list does not clip its rows on the device. In portrait the
    // sheet sits behind the video, whose opaque area ends exactly at the
    // sheet's top edge, so rows scrolled above it are covered. In landscape
    // it goes back to the side panel, whose byline bar covers them.
    if (portrait) {
        viewport->SetParent(page, nullptr, 0);
        viewport->SetBehind(video);
    } else viewport->SetParent(home->FindChild("shorts_side"), nullptr, 0);
    if (portrait) {
        int sheet_at = -1, video_at = -1;
        for (int i = 0; i < page->GetChildrenNum(); ++i) {
            if (page->GetChild(i) == viewport) sheet_at = i;
            if (page->GetChild(i) == video) video_at = i;
        }
        char trace[96];
        snprintf(trace, sizeof trace, "Portrait comment sheet order: sheet %d, video %d", sheet_at, video_at);
        vt_paf_log(trace);
    }
    viewport->SetSize(width, height, 0);
    viewport->SetPos(0, portrait ? sheet_portrait_y : sheet_landscape_y, 0);
    home->FindChild("comments_clip")->SetSize(width, height, 0);
    home->FindChild("comments_panel")->SetSize(width, height, 0);
    home->FindChild("comment_sort")->SetSize(width, 40, 0);
    home->FindChild("comment_back")->SetSize(width - 16, 34, 0);
    home->FindChild("comment_list")->SetSize(width, height - 2, 0);
    home->FindChild("reply_list")->SetSize(width, height - 42, 0);
    home->FindChild("comment_retry_button")->SetSize(width - 16, 38, 0);
    home->FindChild("comments_empty")->SetSize(width - 14, 180, 0);
    home->FindChild("comments_more_busy")->SetPos(0, 26 - height / 2, 0);
}

void refit_short_video() {
    const auto *frame = video_uploaded && frame_textures ? &frame_textures[(frame_slot - 1) % 2] : nullptr;
    if (frame && frame->width && frame->height)
        fit_video_frame(home->FindChild("video_frame"), frame->width, frame->height,
            shorts_portrait ? VT_SHORTS_PORTRAIT_WIDTH : 288, short_video_height());
}

void draw_comment_sheet() {
    if (!home) return;
    const float hidden = (1 - comment_sheet.progress) * sheet_travel();
    // Inside the clipping viewport, which stays at the open position.
    home->FindChild("comments_panel")->SetPos(0, -hidden, 0);
    // In portrait the controls draw above the sheet, so they fade out and stop
    // taking taps while it is up.
    const char *controls[] = {"shorts_actions", "shorts_side", "player_time", "shorts_portrait_more"};
    const float shown = shorts_portrait ? 1 - comment_sheet.progress : 1;
    for (const char *id : controls) home->FindChild(id)->SetMetaAlpha(shown);
    const bool covered = shorts_portrait && comment_sheet.progress > 0;
    if (covered != sheet_covers_controls) {
        sheet_covers_controls = covered;
        for (const char *id : {"shorts_actions", "shorts_side"}) home->FindChild(id)->SetActivate(!covered);
        home->FindChild("shorts_portrait_more")->SetActivate(!covered && shorts_portrait);
        // Reactivating the side panel re-enabled its hidden description list.
        if (!covered) show_short_details();
    }
    if (!shorts_portrait) return;
    // The video shrinks into the space above the sheet.
    const float height = short_video_height();
    auto *video = home->FindChild("shorts_page")->FindChild("shorts_video");
    video->SetSize(VT_SHORTS_PORTRAIT_WIDTH, height, 0);
    video->SetPos(0, (VT_SHORTS_PORTRAIT_HEIGHT - height) / 2, 0);
    home->FindChild("shorts_tap")->SetSize(VT_SHORTS_PORTRAIT_WIDTH, height, 0);
    refit_short_video();
}

void open_comment_sheet() {
    draw_comment_sheet();
    vt_sheet_animate(&comment_sheet, 1, sceKernelGetProcessTimeWide());
}

void close_comment_sheet() {
    if (comments) vt_sheet_animate(&comment_sheet, 0, sceKernelGetProcessTimeWide());
}

void reset_comment_sheet() {
    if (comment_sheet.dragging)
        for (int i = 0; i < 2; ++i) home->FindChild(i ? "reply_list" : "comment_list")->SetActivate(true);
    vt_sheet_reset(&comment_sheet);
    sheet_touch = SheetTouch();
    draw_comment_sheet();
}

void poll_comment_sheet(uint64_t now) {
    if (!shorts_visible || !home) return;
    if (comment_sheet.animating) {
        vt_sheet_update(&comment_sheet, now);
        draw_comment_sheet();
        // Closing finishes by hiding the panel the usual way.
        if (!comment_sheet.animating && comment_sheet.progress <= 0 && comments) {
            comments = false;
            update_comment_panel();
        }
        return;
    }
    if (!comments || fullscreen) { sheet_touch = SheetTouch(); return; }
    namespace touch = inputdevice::touchscreen;
    int contacts = 0, pointer = -1;
    bool pressed = false;
    for (int i = 0; i < touch::MAX_REGION_NUM; ++i) {
        const touch::Data *point = nullptr; touch::GetData(touch::PORT_FRONT, i, &point);
        if (point && (point->state == touch::Data::STATE_PRESS || point->state == touch::Data::STATE_MOVE)) {
            if (!contacts) { pointer = i; pressed = point->state == touch::Data::STATE_PRESS; }
            ++contacts;
        }
    }
    float x = 0, y = 0;
    if (contacts) {
        float px, py;
        if (touch::GetPointFromTopleft(touch::PORT_FRONT, pointer, px, py) < 0) contacts = 0;
        else {
            if (shorts_portrait) vt_shorts_portrait_point(&px, &py);
            x = px; y = py;
        }
    }
    auto *list = home->FindChild(comment_replies ? "reply_list" : "comment_list");
    if (!contacts) {
        if (comment_sheet.dragging) {
            list->SetActivate(true);
            vt_sheet_drag_end(&comment_sheet, now);
        }
        sheet_touch = SheetTouch();
        return;
    }
    if (comment_sheet.dragging) {
        vt_sheet_drag_move(&comment_sheet, y, sheet_travel(), now);
        draw_comment_sheet();
        return;
    }
    if (!sheet_touch.tracking) {
        if (!pressed || !comment_sheet_blocks(x, y)) return;
        sheet_touch.tracking = true;
        sheet_touch.pointer = pointer;
        sheet_touch.start_x = x; sheet_touch.start_y = y;
        // Pull down from the top strip, or anywhere once the list is at its top.
        sheet_touch.candidate = y - sheet_top() < sheet_grab_strip ||
            (!comment_replies && list_at_top(static_cast<ui::ListView *>(list), home->FindChild("comment_sort")));
        return;
    }
    if (!sheet_touch.candidate) return;
    if (contacts != 1 || pointer != sheet_touch.pointer) { sheet_touch.candidate = false; return; }
    const float dx = x - sheet_touch.start_x, dy = y - sheet_touch.start_y;
    const float across = dx < 0 ? -dx : dx;
    if (dy < -12 || (across > 12 && across > dy)) { sheet_touch.candidate = false; return; }
    if (dy > 14 && dy > across * 1.2f) {
        list->SetActivate(false);
        vt_sheet_drag_begin(&comment_sheet, sheet_touch.start_y, now);
        vt_sheet_drag_move(&comment_sheet, y, sheet_travel(), now);
        draw_comment_sheet();
    }
}

void reset_short_comments() {
    for (int i=0;i<2;++i) {
        auto *list=static_cast<ui::ListView *>(home->FindChild(i?"reply_list":"comment_list"));
        if (shorts_comment_rows[i]) list->DeleteCell(0,0,shorts_comment_rows[i]);
        shorts_comment_rows[i]=comment_count[i]=0; comment_loaded[i]=false; comment_tokens[i][0]=0;
    }
    ++comment_generation;
    comment_requested=comment_loading=comment_error=comment_replies=comments_newest=false;
    show_comment_loading(home, false);
}

void short_info_drag(int32_t,ui::Handler *,ui::Event *,void *) { shorts_info_touched=true; }

void measure_short_title() {
    if (!shorts_info_widget) { shorts_description_measure=2;return; }
    shorts_title_measuring=true;
    auto *full=static_cast<ui::Text *>(shorts_info_widget->FindChild("shorts_title_full"));
    full->Show();full->SetMetaAlpha(0);full->SetSize(316,416,0);
    shorts_info_widget->FindChild("shorts_title")->Show();
    shorts_description_measure=2;
}

void set_short_title(const char *title) {
    if (title!=shorts_full_title) snprintf(shorts_full_title,sizeof shorts_full_title,"%s",title);
    label(home, "shorts_portrait_title", title);
    shorts_description_measure=12;
    if (!shorts_info_widget) return;
    label(shorts_info_widget,"shorts_title",title);
    label(shorts_info_widget,"shorts_title_full",title);
    const char *ids[]={"shorts_title","shorts_title_full"};
    for (int i=0;i<2;++i) {
        auto *text=static_cast<ui::Text *>(shorts_info_widget->FindChild(ids[i]));
        text->SetLayoutAttribute(graph::TextLayoutAttribute_WordWrap,true);
        text->SetLayoutAttribute(graph::TextLayoutAttribute_LinePitch,26.0f);
        text->SetLayoutAttribute(graph::TextLayoutAttribute_Ellipsis,i==0);
    }
    shorts_description_measure=12;
    if (shorts_title_expanded) measure_short_title();
}

void layout_short_info(bool restore_top) {
    if (!shorts_info_widget) { shorts_description_measure=12;return; }
    auto *collapsed=static_cast<ui::Text *>(shorts_info_widget->FindChild("shorts_title"));
    auto *expanded=static_cast<ui::Text *>(shorts_info_widget->FindChild("shorts_title_full"));
    auto *active=shorts_title_expanded?expanded:collapsed;
    uint32_t title_lines=0,stats_lines=0,description_lines=0;
    active->GetLineCount(title_lines);
    if (shorts_title_expanded && shorts_title_measuring && !title_lines && shorts_full_title[0]) {
        shorts_description_measure=2;return;
    }
    shorts_title_measuring=false;expanded->SetMetaAlpha(1);
    if (!title_lines) title_lines=2;
    unsigned limit=shorts_title_expanded?16:2;
    if (title_lines>limit) title_lines=limit;
    float title_height=title_lines*26.0f;
    if (shorts_title_expanded) { collapsed->Hide();expanded->Show(); }
    else { expanded->Hide();collapsed->Show(); }
    active->SetSize(316,title_height,0);
    shorts_info_widget->FindChild("shorts_title_toggle")->SetSize(344,title_height+4,0);
    auto *stats=static_cast<ui::Text *>(shorts_info_widget->FindChild("shorts_stats"));
    auto *description=static_cast<ui::Text *>(shorts_info_widget->FindChild("shorts_description"));
    stats->GetLineCount(stats_lines);description->GetLineCount(description_lines);
    if (!selected_video.views[0] && !selected_video.published[0]) stats_lines=0;
    // Native layout may still describe the previous empty string. A nonempty
    // replacement must retain a full measurement box instead of a 1px loop.
    else if (!stats_lines) stats_lines=2;
    if (stats_lines>2) stats_lines=2;
    if (description_lines>512) description_lines=512;
    float stats_top=title_height+10,stats_height=stats_lines?stats_lines*24.0f+4:0;
    float description_top=stats_top+stats_height+(stats_height?8:0);
    float description_height=description_lines*24.0f+4;
    stats->SetPos(14,-stats_top,0);stats->SetSize(316,stats_height?stats_height:1,0);
    description->SetPos(14,-description_top,0);description->SetSize(316,description_height,0);
    float content_height=description_top+description_height+16;
    if (content_height<444) content_height=444;
    shorts_info_height=content_height;
    shorts_info_widget->SetSize(344,content_height,0);
    auto *list=static_cast<ui::ListView *>(home->FindChild("shorts_description_scroll"));
    list->SetCellSize(0,0,math::v4(344,content_height));
    list->SyncViewSize();
    if (restore_top) list->SetFocus(0,0,ui::ListView::FOCUS_ALIGN_TYPE_HEAD,nullptr);
}

void populate_short_info() {
    if (!shorts_info_widget) return;
    auto *toggle=shorts_info_widget->FindChild("shorts_title_toggle");
    toggle->SetActivate(shorts_index>=0);
    if (shorts_index<0) {
        label(shorts_info_widget,"shorts_title","");label(shorts_info_widget,"shorts_title_full","");
        label(shorts_info_widget,"shorts_stats","");label(shorts_info_widget,"shorts_description","");
        return;
    }
    set_short_title(shorts_full_title[0]?shorts_full_title:selected_video.title);
    char stats[160];snprintf(stats,sizeof stats,"%s%s%s",selected_video.views,
        selected_video.views[0] && selected_video.published[0]?"  ":"",selected_video.published);
    // Use the same native layout as the visible description. Its text window
    // follows widget geometry instead of retaining a separate visible_size.
    auto *stats_text=static_cast<ui::Text *>(shorts_info_widget->FindChild("shorts_stats"));
    stats_text->SetSize(316,52,0);
    stats_text->SetLayoutAttribute(graph::TextLayoutAttribute_WordWrap,true);
    stats_text->SetLayoutAttribute(graph::TextLayoutAttribute_LinePitch,24.0f);
    stats_text->SetLayoutAttribute(graph::TextLayoutAttribute_Ellipsis,false);
    paf::wstring stats_string;
    common::Utf8ToUtf16(stats,&stats_string);
    stats_text->SetString(stats_string);
    paf::wstring description;
    common::Utf8ToUtf16(shorts_description_text,&description);
    shorts_info_widget->FindChild("shorts_description")->SetString(description);
    shorts_info_widget->FindChild("shorts_description")->SetSize(316,12288,0);
    if (!shorts_title_expanded) shorts_info_widget->FindChild("shorts_title_full")->Hide();
    shorts_description_measure=12;
}

class ShortsInfoFactory : public ui::listview::ItemFactory {
public:
    ui::ListItem *Create(CreateParam &param) override {
        int before=param.parent->GetChildrenNum();Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(param.parent,"shorts_info_template",params);
        if (param.parent->GetChildrenNum()==before) return nullptr;
        auto *item=static_cast<ui::ListItem *>(param.parent->GetChild(before));
        shorts_info_widget=item;
        item->SetSize(344,shorts_info_height,0);
        bind(item,"shorts_title_toggle",253);
        item->FindChild("shorts_title_full")->Hide();
        populate_short_info();
        vt_paf_log("Shorts information native cell created");
        return item;
    }
    void Dispose(DisposeParam &param) override {
        if (shorts_info_widget==param.list_item) { shorts_info_widget=nullptr; }
        ui::listview::ItemFactory::Dispose(param);
    }
};

void select_short(int index, PlaybackBookmark bookmark) {
    if (!shorts_visible || shorts_stop_pending || index<0) return;
    for (int i=0;i<2;++i) if (!comment_items[i]) comment_items[i]=new yt_comment_t[comment_limit];
    if (index>=shorts_feed.count) {
        if (shorts_fetching || shorts_feed.continuation[0]) shorts_more_needed=true;
        if (!shorts_fetching && shorts_feed.continuation[0]) {
            shorts_fetching=shorts_more_needed=true;
            fetch(PB_SHORTS,shorts_feed.continuation,1);
        }
        return;
    }
    if (!media_busy() && pb_player()) pb_pause(1);
    detach_video();
    reset_short_pager(false);
    reset_short_comments();
    shorts_index=index; selected_video=shorts_feed.items[index];
    shorts_open_bookmark = bookmark;
    vt_shorts_load_begin(&shorts_load,selected_video.video_id);
    shorts_title_expanded=shorts_title_measuring=shorts_info_touched=false;
    shorts_description_measure=0;shorts_description_text[0]=0;
    memset(&video_actions,0,sizeof video_actions); video_rating_written=false;
    comments=false; watch_details_needed=watch_info_needed=true;
    vt_avatar_clear_watch();
    vt_avatar_bind(home->FindChild("watch_avatar"),selected_video.avatar_url,&selected_video,VT_AVATAR_WATCH,true);
    set_short_title(selected_video.title);
    label(home,"watch_channel",selected_video.channel);
    update_subscription_channel(media_subscription, selected_video.channel_id);
    paint_subscription(home, media_subscription, false);
    label(home,"shorts_stats",selected_video.views);
    label(home,"shorts_description",""); label(home,"shorts_comment_count","");
    label(home,"player_status",""); label(home,"player_time","");
    static_cast<ui::ListView *>(home->FindChild("shorts_description_scroll"))->SetFocus(0,0,ui::ListView::FOCUS_ALIGN_TYPE_HEAD,nullptr);
    update_video_actions(); update_comment_panel();
    populate_short_info();
    layout_short_info(true);
    video_uploaded=video_failed=video_logged=false; video_pts=0; status_next=0;
    fetch(PB_DETAILS,selected_video.video_id);
    loading(home,"video_busy",video_busy_visible,false);
    loading(home,"video_busy",video_busy_visible,true);
}

void open_short_result_now() {
    shorts_result_pending = false;
    const yt_video_t video = shorts_result_video;
    PreviousPageEntry previous = {};
    previous.page = channel_visible ? PreviousPage::Channel : search_results_active() ? PreviousPage::Search : PreviousPage::Feed;
    previous.destination = home_destination;
    if (channel_visible) previous.channel = current_channel_location();
    shorts_feed = {};
    int index = -1;
    if (channel_visible) {
        const auto &feed = channel_tabs[active_channel_tab()].videos;
        for (int i = 0; i < feed.count && shorts_feed.count < YT_LIST_MAX; ++i) {
            if (!feed.items[i].is_short && active_channel_tab() != YT_CHANNEL_SHORTS) continue;
            if (!strcmp(feed.items[i].video_id, video.video_id)) index = shorts_feed.count;
            shorts_feed.items[shorts_feed.count++] = feed.items[i];
        }
    } else if (search_results_active()) {
        for (const auto &row : search_view->cards) {
            if (shorts_feed.count == YT_LIST_MAX) break;
            if (!row.video.is_short || row.playlist_id[0]) continue;
            if (!strcmp(row.video.video_id, video.video_id)) index = shorts_feed.count;
            shorts_feed.items[shorts_feed.count++] = row.video;
        }
    } else {
        const auto &feed = home_videos();
        for (int i = 0; i < feed.count && shorts_feed.count < YT_LIST_MAX; ++i) {
            if (!feed.items[i].is_short) continue;
            if (!strcmp(feed.items[i].video_id, video.video_id)) index = shorts_feed.count;
            shorts_feed.items[shorts_feed.count++] = feed.items[i];
        }
    }
    if (index < 0) { shorts_feed.items[0] = video; shorts_feed.count = 1; index = 0; }
    remember_previous_page(previous);
    select_navigation(2, false);
    shorts_index = -1;
    shorts_sequence[0] = 0;
    shorts_fetching = shorts_more_needed = false;
    select_short(index);
}

void init_short_controls() {
    const char *ids[]={"shorts_tap","control_like","control_dislike","control_share","control_subscribe",
        "shorts_comments","comment_sort","comment_retry_button","comment_back"};
    const int commands[]={202,210,211,212,208,252,220,221,222};
    for (unsigned i=0;i<sizeof commands/sizeof *commands;++i) bind(home,ids[i],commands[i]);
    bind(home,"open_channel",channel_open_author);
    bind(home,"control_subscription_status",subscription_status_action);
    bind(home,"control_notification",notification_action);
    bind(home, "shorts_rotate", shorts_rotate_action);
    bind_corner(home, "shorts_portrait_more", 5);
    bind(home, "shorts_portrait_title_toggle", 253);
    set_shorts_portrait(false);
    label(home,"comment_back",vt_str(S_BACK_TO_COMMENTS));
    label(home,"comment_retry_button",vt_str(S_RETRY));
    indicator(home, "comments_busy", false);
    indicator(home, "comments_more_busy", false);
    for (int i=0;i<2;++i) {
        auto *list=static_cast<ui::ListView *>(home->FindChild(i?"reply_list":"comment_list"));
        list->InsertSegment(0,1); list->SetSegmentLayoutType(0,ui::ListView::LAYOUT_TYPE_LIST_VARIABLE);
        list->SetCellSizeDefault(0,math::v4(344,156)); list->SetScrollType(ui::ListView::SCROLL_TYPE_VERTICAL);
        list->SetItemFactory(new_comment_factory(i));
        if (!i) list->SetSegmentHeader(0,home->FindChild("comment_sort"),false,false);
    }
    auto *viewport=static_cast<ui::ListView *>(home->FindChild("comments_viewport"));
    viewport->InsertSegment(0,1);
    viewport->SetSegmentLayoutType(0,ui::ListView::LAYOUT_TYPE_LIST);
    viewport->SetScrollType(ui::ListView::SCROLL_TYPE_HORIZONTAL);
    viewport->SetSegmentHeader(0,home->FindChild("comments_clip"),false,false);
    viewport->SetActivate(false); viewport->Hide();
    auto *description=static_cast<ui::ListView *>(home->FindChild("shorts_description_scroll"));
    description->InsertSegment(0,1); description->SetSegmentLayoutType(0,ui::ListView::LAYOUT_TYPE_LIST_VARIABLE);
    description->SetScrollType(ui::ListView::SCROLL_TYPE_VERTICAL);
    description->SetCellSizeDefault(0,math::v4(344,444));
    description->SetItemFactory(new ShortsInfoFactory());
    description->InsertCell(0,0,1);
    description->SetEventCallback(ui::ListView::CB_LIST_VIEW_DRAG_START,short_info_drag);
    for (const char *id:{"like_count","dislike_count","shorts_comment_count"}) {
        auto *text=static_cast<ui::Text *>(home->FindChild(id));
        text->SetLayoutAttribute(graph::TextLayoutAttribute_LinePitch,22.0f);
        text->SetLayoutAttribute(graph::TextLayoutAttribute_WordWrap,false);
    }
    indicator(home,"video_busy",false); indicator(home,"comments_busy",false);
    home->FindChild("comments_panel")->Hide(); home->FindChild("shorts_root")->Hide();
    home->FindChild("comments_viewport")->SetActivate(false); home->FindChild("comments_viewport")->Hide();
    home->FindChild("shorts_root")->SetActivate(false);
    home->FindChild("shorts_preview")->Hide(); home->FindChild("shorts_preview")->SetActivate(false);
    home->FindChild("shorts_preview_video_frame")->Hide();
    loading(home,"shorts_preview_video_busy",shorts_preview_busy,false);
}

void reset_short_pager(bool resume) {
    bool was_playing=shorts_wait_was_playing;
    shorts_wait_was_playing=shorts_waiting=false;
    shorts_more_needed=false;
    shorts_motion.active=0; shorts_motion_target=-1; shorts_page_offset=0;
    shorts_preview_index=-2; shorts_preview_video_id[0]=0;
    vt_shorts_swipe_reset(&shorts_swipe);
    auto *page=home->FindChild("shorts_page");
    page->SetPos(0,0,0); page->Show(); page->SetActivate(true);
    home->FindChild("shorts_preview")->Hide();
    vt_avatar_unbind(home->FindChild("shorts_preview_watch_avatar"));
    loading(home,"shorts_preview_video_busy",shorts_preview_busy,false);
    if (resume && was_playing && !media_busy() && pb_player()) pb_pause(0);
}

void show_short_details() {
    const bool description = !comments && (!shorts_portrait || shorts_title_expanded);
    const bool title = shorts_portrait;
    auto *scroll = home->FindChild("shorts_description_scroll");
    auto *toggle = home->FindChild("shorts_portrait_title_toggle");
    scroll->SetActivate(description);
    toggle->SetActivate(title);
    if (description) scroll->Show(); else scroll->Hide();
    if (title) toggle->Show(); else toggle->Hide();
    auto *background = home->FindChild("shorts_portrait_description_background");
    if (shorts_portrait && description) background->Show(); else background->Hide();
}

void layout_short_panel(ui::Widget *page, bool portrait, bool preview) {
    const char *prefix = preview ? "shorts_preview_" : "";
    auto child = [&](const char *id) {
        char name[64];
        snprintf(name, sizeof name, "%s%s", prefix, id);
        return page->FindChild(name);
    };
    const float width = portrait ? VT_SHORTS_PORTRAIT_WIDTH : 288;
    const float height = portrait ? VT_SHORTS_PORTRAIT_HEIGHT : VT_SHORTS_HEIGHT;
    page->SetSize(portrait ? VT_SHORTS_PORTRAIT_WIDTH : 856, height, 0);
    child("shorts_video")->SetSize(width, height, 0);
    child("shorts_video")->SetPos(portrait ? 0 : -60, 0, 0);
    child("shorts_tap")->SetSize(width, height, 0);
    child("player_time")->SetPos(0, portrait ? -291 : -235, 0);

    auto *actions = child("shorts_actions");
    actions->SetSize(104, portrait ? 448 : 356, 0);
    actions->SetPos(portrait ? 210 : -256, portrait ? -110 : 12, 0);
    for (const char *edge : {"top", "bottom"}) {
        for (int i = 0; i < 24; ++i) {
            char id[40];
            snprintf(id, sizeof id, "shorts_actions_%s_%d", edge, i);
            auto *strip = child(id);
            if (portrait) strip->Hide(); else strip->Show();
        }
    }
    auto *middle = child("shorts_actions_middle");
    if (portrait) middle->Hide(); else middle->Show();
    const char *controls[] = {"control_like", "control_dislike", "shorts_comments", "control_share"};
    for (int i = 0; i < 4; ++i) {
        auto *control = child(controls[i]);
        control->SetSize(96, portrait ? 104 : 84, 0);
        control->SetPos(0, portrait ? 150 - i * 109 : 126 - i * 88, 0);
    }
    const char *icons[] = {"icon_like", "icon_dislike", "icon_message", "icon_share"};
    for (const char *id : icons) {
        auto *icon = child(id);
        icon->SetSize(portrait ? 80 : 64, portrait ? 80 : 64, 0);
        icon->SetPos(0, portrait ? 17 : 10, 0);
    }
    for (const char *id : {"like_count", "dislike_count", "shorts_comment_count"})
        child(id)->SetPos(0, portrait ? -37 : -30, 0);

    auto *side = child("shorts_side");
    side->SetPos(portrait ? -78 : 256, portrait ? -230 : 0, 0);
    // In portrait the panel's box lies over the video and swallowed taps meant
    // for it. Its children keep their own boxes, so a zero-size parent leaves
    // only the byline, subscribe and title controls touchable there.
    if (!preview) side->SetSize(portrait ? 0 : 344, portrait ? 0 : 512, 0);
    auto *background = child("shorts_side_background");
    if (portrait) background->Hide(); else background->Show();
    const float byline_y = portrait ? -129 : 222;
    child("watch_avatar")->SetPos(portrait ? -146 : -128, byline_y, 0);
    child("watch_channel")->SetPos(portrait ? -65 : -53, byline_y, 0);
    child("watch_channel")->SetSize(portrait ? 102 : 92, 40, 0);
    child("control_subscribe")->SetPos(portrait ? 86 : 100, byline_y, 0);
    child("control_notification")->SetPos(portrait ? 3 : 17, byline_y, 0);
    child(preview ? "subscription_status" : "control_subscription_status")
        ->SetPos(portrait ? 86 : 100, byline_y, 0);
    if (preview) {
        child("shorts_title")->SetPos(portrait ? -8 : 0, portrait ? -193 : 165, 0);
        for (const char *id : {"stats", "description"}) {
            auto *widget = child(id);
            if (portrait) widget->Hide(); else widget->Show();
        }
    } else {
        auto *open_channel = child("open_channel");
        open_channel->SetSize(portrait ? 154 : 163, 48, 0);
        open_channel->SetPos(portrait ? -93 : -85, byline_y, 0);
        for (const char *id : {"shorts_description_scroll", "shorts_portrait_description_background"})
            child(id)->SetPos(0, portrait ? 122 : -34, 0);
        layout_comment_sheet(portrait);
        draw_comment_sheet();
    }
}

void set_shorts_portrait(bool enabled, bool resume) {
    if (enabled == shorts_portrait) {
        if (!enabled) {
            home->FindChild("shorts_portrait_more")->Hide();
            show_short_details();
        }
        return;
    }
    reset_short_pager(resume);
    // Rotating closes the sheet; rows are rebuilt at the new width on reopening.
    const bool had_comments = comments;
    if (comments || comment_loaded[0] || comment_loaded[1] || comment_loading) {
        comments = false;
        reset_short_comments();
    }
    vt_sheet_reset(&comment_sheet);
    shorts_portrait = enabled;
    auto *root = home->FindChild("shorts_root");
    root->SetSize(enabled ? VT_SHORTS_PORTRAIT_WIDTH : 856,
        enabled ? VT_SHORTS_PORTRAIT_HEIGHT : VT_SHORTS_HEIGHT, 0);
    root->SetPos(enabled ? 0 : 52, enabled ? 0 : -16, 0);
    rotate_shorts_canvas(root, enabled);
    layout_short_panel(home->FindChild("shorts_page"), enabled, false);
    layout_short_panel(home->FindChild("shorts_preview"), enabled, true);

    const auto *frame = video_uploaded && frame_textures ? &frame_textures[(frame_slot - 1) % 2] : nullptr;
    if (frame && frame->width && frame->height)
        fit_video_frame(home->FindChild("video_frame"), frame->width, frame->height,
            enabled ? VT_SHORTS_PORTRAIT_WIDTH : 288, short_video_height());

    auto *rotate = root->FindChild("shorts_rotate");
    rotate->SetSize(enabled ? 84 : 72, enabled ? 84 : 72, 0);
    rotate->SetPos(enabled ? 214 : -384, enabled ? 422 : 220, 0);
    auto *icon = rotate->FindChild("shorts_rotate_icon");
    icon->SetSize(enabled ? 80 : 56, enabled ? 80 : 56, 0);
    icon->SetTexture(plugin->GetTexture(enabled ? "icon_rotate_selected" : "icon_rotate"));
    auto *more = root->FindChild("shorts_portrait_more");
    more->SetActivate(enabled);
    if (enabled) more->Show(); else more->Hide();
    for (const char *id : {"rail", "rail_divider", "nav_search", "nav_home", "nav_shorts", "nav_subs", "nav_account"}) {
        auto *widget = home->FindChild(id);
        widget->SetActivate(!enabled);
        if (enabled) widget->Hide(); else widget->Show();
    }
    show_main_bottom_corner();
    show_short_details();
    if (had_comments) update_comment_panel();
    set_infobar(true);
}

void prepare_short_preview(int index) {
    const yt_video_t *video=index>=0 && index<shorts_feed.count?&shorts_feed.items[index]:nullptr;
    const char *id=video?video->video_id:"";
    if (shorts_preview_index==index && !strcmp(shorts_preview_video_id,id)) return;
    shorts_preview_index=index;
    snprintf(shorts_preview_video_id,sizeof shorts_preview_video_id,"%s",id);
    label(home,"shorts_preview_shorts_title",video?video->title:"");
    label(home,"shorts_preview_watch_channel",video?video->channel:"");
    SubscriptionView preview_subscription = {};
    if (video && video->channel_id[0]) {
        if (!strcmp(video->channel_id, media_subscription.channel_id)) preview_subscription = media_subscription;
        else if (!strcmp(video->channel_id, channel_subscription.channel_id)) preview_subscription = channel_subscription;
    }
    paint_subscription(home, preview_subscription, false, true);
    char stats[160]="";
    if (video) snprintf(stats,sizeof stats,"%s%s%s",video->views,
        video->views[0] && video->published[0]?"  ":"",video->published);
    label(home,"shorts_preview_stats",stats);
    vt_avatar_bind(home->FindChild("shorts_preview_watch_avatar"),video?video->avatar_url:"",video,VT_AVATAR_WATCH,true);
    loading(home,"shorts_preview_video_busy",shorts_preview_busy,true);
}

void draw_short_pager(float offset) {
    shorts_page_offset=offset;
    auto *page=home->FindChild("shorts_page");
    auto *preview=home->FindChild("shorts_preview");
    page->SetPos(0,-offset,0);
    if (offset!=0) {
        const float height=shorts_portrait?VT_SHORTS_PORTRAIT_HEIGHT:VT_SHORTS_HEIGHT;
        preview->SetPos(0,-offset+(offset<0?-height:height),0);
        preview->Show(); preview->SetActivate(false);
    } else preview->Hide();
}

void finish_short_motion() {
    int target=shorts_motion_target;
    if (target<0) { reset_short_pager(); return; }
    if (target<shorts_feed.count) { select_short(target); return; }
    if (!shorts_fetching && !shorts_feed.continuation[0]) { reset_short_pager();return; }
    shorts_waiting=true;
    home->FindChild("shorts_page")->Hide();
    home->FindChild("shorts_preview")->SetPos(0,0,0);
    home->FindChild("shorts_preview")->Show();
    if (!media_busy() && pb_player()) {
        VtDecoderPlayerStatus status;vt_decoder_get_status(pb_player(),&status);
        shorts_wait_was_playing=!status.paused;pb_pause(1);
    }
    select_short(target);
}

void settle_short_pager(int step,float offset) {
    shorts_motion_target=step?shorts_index+step:-1;
    const float height=shorts_portrait?VT_SHORTS_PORTRAIT_HEIGHT:VT_SHORTS_HEIGHT;
    float end=-step*height;
    home->FindChild("shorts_page")->SetActivate(false);
    vt_home_settle_begin(&shorts_motion,offset,end,sceKernelGetProcessTimeWide());
    shorts_motion.duration_us=220000;
    if (offset==end) { shorts_motion.active=0;finish_short_motion(); }
}

// Pause/play feedback, as on phones: the icon pops in at the center of the
// Short, holds a moment, then fades away. Driven per frame from tick().
uint64_t shorts_state_icon_at;  // when the current flash started; 0 = idle

void flash_short_state_icon(bool paused) {
    flash_short_icon(paused ? "icon_shorts_pause" : "icon_shorts_play");
}

// A tap waits out the double-tap window before pausing, so a double tap
// likes the Short without also pausing and resuming it.
static uint64_t shorts_tap_at;
static char shorts_tap_video[YT_VIDEO_ID_LEN];

static void like_short() {
    if (!logged_in) { rate_video(YT_RATING_LIKE); return; }
    // A double tap only ever likes; it never takes a like back.
    if (!(video_actions.rating_known && video_actions.rating == YT_RATING_LIKE)) rate_video(YT_RATING_LIKE);
    flash_short_icon("icon_like_selected");
}

void tap_short(uint64_t now) {
    if (shorts_tap_at && now - shorts_tap_at < SHORTS_DOUBLE_TAP_US &&
        !strcmp(shorts_tap_video, selected_video.video_id)) {
        shorts_tap_at = 0;
        like_short();
        return;
    }
    shorts_tap_at = now ? now : 1;
    snprintf(shorts_tap_video, sizeof shorts_tap_video, "%s", selected_video.video_id);
}

void resolve_short_tap(uint64_t now) {
    if (!shorts_tap_at || now - shorts_tap_at < SHORTS_DOUBLE_TAP_US) return;
    shorts_tap_at = 0;
    // The Short may have been swiped away or closed during the window.
    if (!shorts_visible || watch || strcmp(shorts_tap_video, selected_video.video_id) ||
        media_busy() || !pb_player()) return;
    VtDecoderPlayerStatus status;
    vt_decoder_get_status(pb_player(), &status);
    if (status.eof) return;
    pb_pause(!status.paused);
    flash_short_state_icon(!status.paused);
}

void flash_short_icon(const char *texture_id) {
    if (!home || !plugin) return;
    auto *icon = home->FindChild("shorts_state_icon");
    auto texture = plugin->GetTexture(texture_id);
    if (!icon || !texture.get()) return;
    icon->SetTexture(texture);
    shorts_state_icon_at = sceKernelGetProcessTimeWide();
    animate_short_state_icon(shorts_state_icon_at);
}

void hide_short_state_icon() {
    shorts_state_icon_at = 0;
    if (auto *icon = home ? home->FindChild("shorts_state_icon") : nullptr) icon->Hide();
}

void animate_short_state_icon(uint64_t now) {
    if (!shorts_state_icon_at || !home) return;
    auto *icon = home->FindChild("shorts_state_icon");
    if (!icon) return;
    const float t = (now - shorts_state_icon_at) / 1000.0f;  // ms
    VtPopFade frame;
    if (!vt_pop_fade(t, &frame)) { hide_short_state_icon(); return; }
    const float base = shorts_portrait ? 160.0f : 96.0f;
    icon->SetSize(base * frame.scale, base * frame.scale, 0);
    icon->SetMetaAlpha(frame.alpha);
    icon->Show();
}

void poll_short_swipe() {
    if (vt_pull_refresh_owns(&pull_refresh)) {
        if (shorts_visible && (shorts_swipe.dragging || shorts_page_offset != 0)) reset_short_pager();
        else vt_shorts_swipe_reset(&shorts_swipe);
        return;
    }
    if (!shorts_visible || shorts_stop_pending || info || player_options ||
        shorts_motion.active || shorts_waiting || vt_settings_active() || vt_dialog_active()) {
        if (!shorts_motion.active && !shorts_waiting && shorts_swipe.dragging) reset_short_pager();
        vt_shorts_swipe_reset(&shorts_swipe);return;
    }
    namespace touch=inputdevice::touchscreen;
    int contacts=0,pointer=shorts_swipe.pointer;bool pressed=false;
    for (int i=0;i<touch::MAX_REGION_NUM;++i) {
        const touch::Data *point=nullptr;touch::GetData(touch::PORT_FRONT,i,&point);
        if (point && (point->state==touch::Data::STATE_PRESS || point->state==touch::Data::STATE_MOVE)) {
            if (!contacts) { pointer=i;pressed=point->state==touch::Data::STATE_PRESS; } ++contacts;
        }
    }
    float x=shorts_swipe.last_x,y=shorts_swipe.last_y;
    if (contacts==1 || (!contacts && shorts_swipe.tracking)) {
        float px, py;
        if (touch::GetPointFromTopleft(touch::PORT_FRONT,pointer,px,py)>=0) {
            if (shorts_portrait) vt_shorts_portrait_point(&px, &py);
            x=px; y=py;
        }
    }
    // The native comments/description list owns touches in its portrait overlay.
    if (!shorts_swipe.tracking && comment_sheet_blocks(x, y)) pressed=false;
    if (shorts_portrait && !shorts_swipe.tracking && shorts_title_expanded &&
        x>=22 && x<366 && y>=366 && y<810) pressed=false;
    bool was_dragging=shorts_swipe.dragging;
    int step=vt_shorts_swipe_update(&shorts_swipe,contacts,pointer,pressed,x,y,
        sceKernelGetProcessTimeWide(),shorts_index,shorts_feed.count,
        shorts_feed.continuation[0] || shorts_fetching, shorts_portrait);
    if (shorts_swipe.dragging || was_dragging) {
        shorts_tap_until=sceKernelGetProcessTimeWide()+160000;
        float offset=shorts_swipe.offset;
        if (offset!=0) prepare_short_preview(shorts_index+(offset<0?1:-1));
        home->FindChild("shorts_page")->SetActivate(false);
        draw_short_pager(offset);
        if (!contacts || shorts_swipe.blocked) settle_short_pager(shorts_swipe.blocked?0:step,offset);
    }
}

} // namespace vt_probe
