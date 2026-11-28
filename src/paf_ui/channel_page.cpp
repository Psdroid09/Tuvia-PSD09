/* GPL-3.0-only. The channel page: profile hero and banner, swipeable tabs
 * (videos, Shorts, playlists, posts, about, one playlist), paging and the
 * channel opened from an author, subscription feed or search. */
#include "paf_ui/probe_internal.h"

namespace vt_probe {

void set_channel_profile_visible(bool visible, bool animate) {
    channel_profile_visible = visible;
    auto *overlay = channel_page->FindChild("channel_profile_overlay");
    overlay->SetActivate(visible);
    paint_subscription(channel_page, channel_subscription, true);
    const auto transition = animate ? common::transition::Type_FadeinFast : common::transition::Type_Reset;
    if (visible) overlay->Show(transition);
    else overlay->Hide(transition);
}

const char *const channel_tab_labels[] = {"channel_label_videos", "channel_label_shorts", "channel_label_playlists",
    "channel_label_posts", "channel_label_info"};

// Tab names and retry buttons: set when the page is built and again when
// the language changes, since the page outlives a language switch.
void paint_channel_labels() {
    if (!channel_page) return;
    const VtStringId names[] = {S_CHANNEL_TAB_VIDEOS, S_NAV_SHORTS, S_PLAYLISTS, S_CHANNEL_TAB_POSTS, S_CHANNEL_TAB_INFO};
    for (int i = 0; i < 5; ++i) label(channel_page, channel_tab_labels[i], vt_str(names[i]));
    for (auto &pane : channel_panes) if (pane.root) label(pane.root, "channel_retry", vt_str(S_RETRY));
}

bool init_channel_view() {
    if (channel_page) return channel_panes[1].root != nullptr;
    auto *root = home->FindChild("root");
    const int before = root->GetChildrenNum();
    Plugin::TemplateOpenParam params;
    plugin->TemplateOpen(root, "channel_page_template", params);
    if (root->GetChildrenNum() <= before) return false;
    channel_page = root->GetChild(before);
    channel_page->SetBehind(home->FindChild("rail"));
    init_header_fade(channel_header_fade, channel_page->FindChild("channel_header"),
        "channel_header_solid", "channel_header_shield", channel_top_inset);
    channel_hero = channel_page->FindChild("channel_hero");
    channel_hero_parent = channel_page;
    auto *pager = channel_page->FindChild("channel_pager");
    for (int i = 0; i < 2; ++i) {
        const int before_pane = pager->GetChildrenNum();
        plugin->TemplateOpen(pager, "channel_pane_template", params);
        if (pager->GetChildrenNum() <= before_pane) { channel_page->Hide(); return false; }
        auto &pane = channel_panes[i];
        pane.root = pager->GetChild(before_pane);
        pane.tab = -1;
        pane.list = static_cast<ui::ListView *>(pane.root->FindChild("channel_grid"));
        populate(pane.list, first_channel_group + i);
        pane.header = pane.root->FindChild("channel_scroll_header");
        pane.list->SetSegmentHeader(0, pane.header, false, false);
        for (const char *id : {"channel_empty", "channel_playlist_heading"})
            pane.root->FindChild(id)->SetActivate(false);
        bind(pane.root, "channel_retry", channel_retry_action);
        label(pane.root, "channel_retry", vt_str(S_RETRY));
        indicator(pane.root, "channel_busy", false);
        pane.root->SetActivate(false);
        pane.root->Hide();
    }
    const char *buttons[] = {"channel_tab_videos", "channel_tab_shorts", "channel_tab_playlists", "channel_tab_posts", "channel_tab_info"};
    for (int i = 0; i < 5; ++i) {
        bind(channel_page, buttons[i], channel_tab_action + i);
        channel_page->FindChild(channel_tab_labels[i])->SetActivate(false);
    }
    paint_channel_labels();
    const char *passive[] = {"channel_banner", "channel_banner_scrim", "channel_profile_avatar",
        "channel_profile_name", "channel_profile_stats", "channel_brand"};
    for (const char *id : passive) channel_page->FindChild(id)->SetActivate(false);
    make_channel_scrim(channel_page->FindChild("channel_banner_scrim"));
    bind(channel_page, "channel_banner_tap", channel_banner_action);
    bind(channel_page, "channel_subscribe", channel_subscribe_action);
    bind(channel_page, "channel_subscription_status", subscription_status_action);
    bind(channel_page, "channel_notification", notification_action);
    return true;
}

int active_channel_tab() { return channel_panes[channel_front].tab; }

int channel_tab_position(int tab) {
    return tab == YT_CHANNEL_PLAYLIST ? YT_CHANNEL_PLAYLISTS : tab;
}

float channel_scroll_header_height(int tab) {
    return channel_top_inset + channel_hero_height + (tab == YT_CHANNEL_PLAYLIST ? channel_playlist_heading_height : 0);
}

bool reparent_channel_hero(ui::Widget *parent) {
    if (parent == channel_hero_parent) return true;
    const int result = channel_hero->SetParent(parent, nullptr, 0);
    if (result < 0) {
        vt_paf_log("Unable to move the channel banner to its scroll container");
        return false;
    }
    channel_hero_parent = parent;
    return true;
}

float channel_hero_bottom() {
    const float bottom = channel_page_center_y - vt_widget_center_y(channel_hero, channel_page) + channel_hero_height / 2;
    return bottom < channel_content_top ? channel_content_top : bottom;
}

void hold_channel_hero() {
    if (channel_hero_parent == channel_page) return;
    const float center = vt_widget_center_y(channel_hero, channel_page);
    if (!reparent_channel_hero(channel_page)) return;
    // The panes can be recycled mid-flight. Keep one banner above both at its current height.
    channel_hero_scroll = center - channel_hero_start_y;
    channel_hero->SetPos(0, center, 0);
    channel_hero->SetBehind(channel_page->FindChild("channel_header"));
    channel_hero->SetActivate(false);
}

void attach_channel_hero(ChannelPane &pane) {
    if (!reparent_channel_hero(pane.header)) return;
    channel_hero->SetPos(0, (channel_scroll_header_height(pane.tab) - channel_hero_height) / 2 - channel_top_inset, 0);
    channel_hero->SetActivate(true);
}

void focus_channel_header(ChannelPane &pane, float scroll) {
    if (scroll <= 0) {
        pane.list->FocusRect(math::v4(0, 0, 1, 1), nullptr);
        return;
    }
    if (scroll >= channel_scroll_header_height(pane.tab)) {
        if (pane.list->GetCellNum(0)) pane.list->SetFocus(0, 0, ui::ListView::FOCUS_ALIGN_TYPE_HEAD, nullptr);
        return;
    }
    pane.list->FocusRect(math::v4(0, scroll, category_page_width, scroll_view_height), nullptr);
}

void bind_channel_pane(int index, int tab, bool refresh) {
    auto &pane = channel_panes[index];
    if (pane.tab == tab && !refresh) return;
    auto *list = pane.list;
    list->BlockSync();
    const auto old = list->GetCellNum(0);
    if (old) list->DeleteCell(0, 0, old);
    const int group = first_channel_group + index;
    ++pane.revision;
    for (int i = 0; i < VT_PAGED_VIDEO_LIMIT; ++i) {
        cells[group][i] = nullptr;
        thumbs[group * VT_PAGED_VIDEO_LIMIT + i].clear();
        thumb_failed[group][i] = false;
    }
    memset(pane.row_measure, 0, sizeof pane.row_measure);
    pane.tab = tab;
    const bool playlist = tab == YT_CHANNEL_PLAYLIST;
    auto *heading = pane.header->FindChild("channel_playlist_heading");
    if (playlist) {
        label(pane.header, "channel_playlist_heading", channel_playlist_title);
        heading->Show();
    } else heading->Hide();
    pane.header->SetSize(category_page_width, channel_scroll_header_height(tab), 0);
    if (tab >= 0) {
        const bool rows = channel_text_rows(tab);
        list->SetSegmentLayoutType(0, rows ? ui::ListView::LAYOUT_TYPE_LIST_VARIABLE : ui::ListView::LAYOUT_TYPE_GRID);
        list->SetCellSizeDefault(0, rows ? math::v4(856, 104) : math::v4(270, 244));
        const int count = rows ? channel_tabs[tab].row_count : channel_tabs[tab].videos.count;
        if (count) list->InsertCell(0, 0, count);
    }
    list->UnblockSync();
    list->SyncViewSize();
    focus_channel_header(pane, tab >= 0 && channel_hero_parent == channel_page && !refresh ? channel_hero_scroll : 0);
    update_channel_pane_status(pane);
}

void paint_channel_tab(int tab) {
    const char *labels[] = {"channel_label_videos", "channel_label_shorts", "channel_label_playlists",
        "channel_label_posts", "channel_label_info"};
    for (int i = 0; i < channel_tab_count; ++i)
        text_color(channel_page, labels[i], i == channel_tab_position(tab));
}

void reset_channel_tab(int tab) {
    auto &state = channel_tabs[tab];
    state.videos.count = 0;
    state.videos.continuation[0] = 0;
    state.videos.continuation_source = YT_PAGE_NONE;
    state.generation = ++channel_generation;
    state.row_count = 0;
    state.requested = state.loading = state.loaded = state.more = state.page_failed = false;
    state.error[0] = 0;
}

void request_channel_tab(int tab, bool refresh) {
    auto &state = channel_tabs[tab];
    if (refresh) reset_channel_tab(tab);
    if (!refresh && (state.loaded || state.loading || state.error[0])) return;
    state.requested = true;
    if (job == PB_CHANNEL_TAB && (refresh || channel_job_tab != tab)) {
        pb_cancel();
        discard_result = true;
    }
    for (auto &pane : channel_panes)
        if (pane.tab == tab) update_channel_pane_status(pane);
}

void finish_channel_pager() {
    if (channel_flight.active) channel_front = vt_home_flight_destination(&channel_flight);
    else if (channel_target >= 0) channel_front = 1 - channel_front;
    channel_flight.active = channel_settle.active = 0;
    channel_target = channel_preview = -1;
    auto &front = channel_panes[channel_front];
    auto &back = channel_panes[1 - channel_front];
    front.root->SetPos(0, 0, 0);
    front.root->Show();
    front.root->SetActivate(true);
    attach_channel_hero(front);
    back.root->SetActivate(false);
    back.root->Hide();
    bind_channel_pane(1 - channel_front, -1);
    paint_channel_tab(front.tab);
}

void draw_channel_pager(float offset) {
    if (channel_flight.active) {
        VtHomeFlightFrame frame;
        vt_home_flight_frame(&channel_flight, offset, category_page_width, &frame);
        for (int i = 0; i < 2; ++i) {
            const int tab = frame.category[i] == channel_flight.from ? channel_flight_origin : frame.category[i];
            bind_channel_pane(i, tab);
            channel_panes[i].root->SetPos(frame.x[i], 0, 0);
            channel_panes[i].root->Show();
            channel_panes[i].root->SetActivate(false);
        }
        return;
    }
    channel_panes[channel_front].root->SetPos(offset, 0, 0);
    auto *back = channel_panes[1 - channel_front].root;
    if (offset != 0) {
        back->SetPos(offset + (offset < 0 ? category_page_width : -category_page_width), 0, 0);
        back->Show();
    } else back->Hide();
}

void select_channel_tab(int tab) {
    const int current = active_channel_tab();
    if (tab == current || channel_tab_position(tab) == channel_tab_position(current)) {
        const bool refresh = tab == current || tab == YT_CHANNEL_PLAYLIST;
        request_channel_tab(tab, refresh);
        bind_channel_pane(channel_front, tab, refresh);
        attach_channel_hero(channel_panes[channel_front]);
        paint_channel_tab(tab);
        return;
    }
    if (!vt_home_flight_begin(&channel_flight, &channel_settle, channel_tab_position(current),
            channel_tab_position(tab), channel_front, category_page_width, sceKernelGetProcessTimeWide())) return;
    channel_flight_origin = current;
    channel_target = tab;
    hold_channel_hero();
    paint_channel_tab(tab);
    draw_channel_pager(0);
    request_channel_tab(tab);
}

void poll_channel_swipe() {
    if (vt_pull_refresh_owns(&pull_refresh)) { vt_home_swipe_reset(&channel_swipe); return; }
    const auto touch = read_swipe_touch(channel_swipe);
    const uint64_t now = sceKernelGetProcessTimeWide();
    const int position = channel_tab_position(active_channel_tab());
    const bool was_dragging = channel_swipe.dragging;
    const int step = vt_home_swipe_update(&channel_swipe, touch.contacts, touch.pointer,
        touch.pressed && touch.y >= channel_hero_bottom(),
        touch.x, touch.y, now, position, category_page_width);
    if (!channel_swipe.dragging && !was_dragging) return;
    channel_click_until = now + 120000;
    watch_open_pending = false;
    channel_row_pending = -1;
    const float offset = channel_swipe.offset;
    if (offset != 0) {
        hold_channel_hero();
        const int neighbor = position + (offset < 0 ? 1 : -1);
        bind_channel_pane(1 - channel_front, neighbor);
        if (channel_preview != neighbor) request_channel_tab(neighbor);
        channel_preview = neighbor;
    }
    channel_panes[channel_front].root->SetActivate(false);
    draw_channel_pager(offset);
    if (!touch.contacts || channel_swipe.blocked) {
        channel_target = step ? position + step : -1;
        if (step) play_page_swipe_sound();
        if (channel_target >= 0) paint_channel_tab(channel_target);
        const float destination = step ? -step * category_page_width : 0;
        vt_home_settle_begin(&channel_settle, offset, destination, now);
        vt_home_swipe_reset(&channel_swipe);
        if (offset == destination) finish_channel_pager();
    }
}

void update_channel_profile() {
    label(channel_page, "channel_profile_name", channel_profile.title);
    char stats[YT_CHANNEL_MAX + 2 * YT_META_MAX + 12] = {};
    for (const char *part : {channel_profile.handle, channel_profile.subscribers, channel_profile.videos}) {
        if (!part[0]) continue;
        size_t used = strlen(stats);
        snprintf(stats + used, sizeof stats - used, "%s%s", used ? " \xc2\xb7 " : "", part);
    }
    label(channel_page, "channel_profile_stats", stats);
    paint_subscription(channel_page, channel_subscription, true);
}

void open_channel_view() {
    if (!init_channel_view()) { channel_open_pending = {}; return; }
    const auto entry = channel_open_pending;
    channel_open_pending = {};
    if (channel_visible && !strcmp(channel_id, entry.id) && active_channel_tab() == entry.tab &&
        (entry.tab != YT_CHANNEL_PLAYLIST || !strcmp(channel_playlist_id, entry.playlist_id))) {
        set_channel_profile_visible(!entry.profile_hidden, false);
        return;
    }
    if (channel_visible) close_channel_view();
    cancel_home_pager();
    home_category_pending = -1;
    hold_header_fade();
    auto &pane = home_panes[home_front];
    pane.root->SetActivate(false);
    pane.root->Hide();
    for (const char *id : {"home_header", "subscription_strip", "subscription_brand_cover"}) {
        auto *widget = home->FindChild(id);
        widget->SetActivate(false);
        widget->Hide();
    }
    home->FindChild("home_status")->Hide();
    channel_visible = true;
    update_account_page();
    ++channel_session;
    channel_front = 0;
    channel_target = channel_preview = -1;
    channel_settle.active = channel_flight.active = 0;
    channel_tab_pending = channel_row_pending = -1;
    channel_click_until = 0;
    vt_home_swipe_reset(&channel_swipe);
    for (int tab = 0; tab <= YT_CHANNEL_PLAYLIST; ++tab) reset_channel_tab(tab);
    snprintf(channel_playlist_id, sizeof channel_playlist_id, "%s", entry.playlist_id);
    snprintf(channel_playlist_title, sizeof channel_playlist_title, "%s", entry.playlist_title);
    bind_channel_pane(0, entry.tab, true);
    finish_channel_pager();
    snprintf(channel_id, sizeof channel_id, "%s", entry.id);
    channel_profile = {};
    snprintf(channel_profile.title, sizeof channel_profile.title, "%s", entry.title);
    snprintf(channel_profile.avatar, sizeof channel_profile.avatar, "%s", entry.avatar);
    update_subscription_channel(channel_subscription, channel_id, true);
    vt_avatar_bind(channel_page->FindChild("channel_profile_avatar"), channel_profile.avatar, nullptr, VT_AVATAR_HOME);
    auto *banner = channel_page->FindChild("channel_banner");
    banner->SetTexture(intrusive_ptr<graph::Surface>());
    banner->Hide();
    channel_page->FindChild("channel_banner_scrim")->Hide();
    channel_page->FindChild("channel_banner_tap")->SetActivate(false);
    set_channel_profile_visible(!entry.profile_hidden, false);
    channel_banner_needed = false;
    channel_page->Show();
    channel_page->SetActivate(true);
    show_main_bottom_corner();
    request_channel_tab(entry.tab);
    update_channel_profile();
}

void close_channel_view() {
    channel_visible = channel_banner_needed = false;
    ++channel_session;
    channel_tab_pending = channel_row_pending = -1;
    channel_target = channel_preview = -1;
    channel_settle.active = channel_flight.active = 0;
    vt_home_swipe_reset(&channel_swipe);
    if (job == PB_CHANNEL_TAB || job == PB_CHANNEL_BANNER) { pb_cancel(); discard_result = true; }
    for (int i = 0; i < 2; ++i) {
        bind_channel_pane(i, -1);
        channel_panes[i].root->Hide();
        channel_panes[i].root->SetActivate(false);
    }
    vt_avatar_unbind(channel_page->FindChild("channel_profile_avatar"));
    channel_page->FindChild("channel_banner")->SetTexture(intrusive_ptr<graph::Surface>());
    channel_page->SetActivate(false);
    channel_page->Hide();
    show_main_bottom_corner(!home_return_until);
    home->FindChild("home_header")->SetActivate(true);
    home_panes[home_front].root->SetActivate(true);
}

void return_from_channel() {
    if (active_channel_tab() == YT_CHANNEL_PLAYLIST) { channel_tab_pending = YT_CHANNEL_PLAYLISTS; return; }
    channel_open_pending = {};
    select_navigation(home_destination, false);
    if (previous_page_count) {
        restore_previous_page();
        return;
    }
    if (home_destination == 0 && last_feed.kind == PB_SEARCH && last_feed.option == PB_SEARCH_USER)
        show_search_result_query(true);
    update_home_empty_state(home_group());
}

void merge_channel_profile(const yt_channel_profile_t &profile) {
    for (int i = YT_CHANNEL_VIDEOS; i < YT_CHANNEL_INFO; ++i) {
        if (profile.params[i][0])
            snprintf(channel_profile.params[i], sizeof channel_profile.params[i], "%s", profile.params[i]);
    }
    if (profile.title[0]) snprintf(channel_profile.title, sizeof channel_profile.title, "%s", profile.title);
    if (profile.handle[0]) snprintf(channel_profile.handle, sizeof channel_profile.handle, "%s", profile.handle);
    if (profile.subscribers[0]) snprintf(channel_profile.subscribers, sizeof channel_profile.subscribers, "%s", profile.subscribers);
    if (profile.videos[0]) snprintf(channel_profile.videos, sizeof channel_profile.videos, "%s", profile.videos);
    if (profile.description[0]) snprintf(channel_profile.description, sizeof channel_profile.description, "%s", profile.description);
    if (profile.avatar[0] && strcmp(profile.avatar, channel_profile.avatar)) {
        snprintf(channel_profile.avatar, sizeof channel_profile.avatar, "%s", profile.avatar);
        vt_avatar_bind(channel_page->FindChild("channel_profile_avatar"), channel_profile.avatar,
            nullptr, VT_AVATAR_HOME, false, true);
    }
    if (profile.banner[0] && strcmp(profile.banner, channel_profile.banner)) {
        snprintf(channel_profile.banner, sizeof channel_profile.banner, "%s", profile.banner);
        channel_banner_needed = true;
    }
    update_channel_profile();
}

void apply_channel_rows(int tab, const yt_channel_page_t &page) {
    auto &state = channel_tabs[tab];
    auto *rows = channel_rows[tab - YT_CHANNEL_PLAYLISTS];
    for (int i = 0; i < page.count && state.row_count < channel_row_limit; ++i) {
        const auto &row = page.rows[i];
        bool seen = false;
        for (int j = 0; j < state.row_count && !seen; ++j) {
            const auto &prior = rows[j];
            seen = row.playlist_id[0] ? !strcmp(prior.playlist_id, row.playlist_id) :
                !strcmp(prior.text, row.text) && !strcmp(prior.meta, row.meta) && !strcmp(prior.image, row.image);
        }
        if (!seen) rows[state.row_count++] = row;
    }
}

void apply_channel_page(const PbResult &result, bool discarded) {
    const int tab = result.option & ~PB_CHANNEL_CONTINUATION;
    if (!channel_visible || tab < 0 || tab > YT_CHANNEL_PLAYLIST) return;
    auto &state = channel_tabs[tab];
    if (result.generation != state.generation) return;
    const bool more = result.option & PB_CHANNEL_CONTINUATION;
    state.loading = state.more = false;
    if (discarded || result.result < 0) {
        if (discarded) state.requested = !more;
        else if (more) state.page_failed = true;
        else snprintf(state.error, sizeof state.error, "%s", result.error);
        for (auto &pane : channel_panes) {
            if (pane.tab == tab) update_channel_pane_status(pane);
        }
        return;
    }
    if (!more) merge_channel_profile(result.channel.profile);
    state.loaded = true;
    auto &feed = state.videos;
    if (channel_text_rows(tab)) {
        const int old = state.row_count;
        if (tab == YT_CHANNEL_INFO && channel_profile.description[0]) {
            auto &row = channel_rows[tab - YT_CHANNEL_PLAYLISTS][0];
            row = {};
            snprintf(row.meta, sizeof row.meta, "%s", vt_str(S_DESCRIPTION));
            state.row_count = 1;
        } else if (tab != YT_CHANNEL_INFO) {
            apply_channel_rows(tab, result.channel);
        }
        if (strcmp(feed.continuation, result.videos.continuation))
            snprintf(feed.continuation, sizeof feed.continuation, "%s", result.videos.continuation);
        else feed.continuation[0] = 0;
        for (auto &pane : channel_panes) {
            if (pane.tab != tab) continue;
            if (state.row_count > old) pane.list->InsertCell(0, old, state.row_count - old);
            update_channel_pane_status(pane);
        }
    } else {
        const int old = feed.count;
        int anchors[2] = {};
        if (more && old + result.videos.count > VT_PAGED_VIDEO_LIMIT) {
            for (int i = 0; i < 2; ++i)
                if (channel_panes[i].tab == tab) anchors[i] = visible_anchor(channel_panes[i].list, old);
        }
        int dropped = 0;
        if (more) dropped = vt_video_feed_append(&feed, &result.videos);
        else vt_video_feed_replace(&feed, &result.videos);
        // A replacement starts the feed over: fill and rebuild all of it, not
        // just the items past the old count (those kept no channel or avatar).
        const int first = more ? old - dropped : 0;
        for (int i = first; i < feed.count; ++i) {
            auto &video = feed.items[i];
            if (tab != YT_CHANNEL_PLAYLIST || !strcmp(video.channel_id, channel_id)) {
                if (!video.channel[0]) snprintf(video.channel, sizeof video.channel, "%s", channel_profile.title);
                if (!video.channel_id[0]) snprintf(video.channel_id, sizeof video.channel_id, "%s", channel_id);
                if (!video.avatar_url[0]) snprintf(video.avatar_url, sizeof video.avatar_url, "%s", channel_profile.avatar);
            }
        }
        for (int i = 0; i < 2; ++i) {
            auto &pane = channel_panes[i];
            if (pane.tab != tab) continue;
            if (!more && old) rebuild_feed_cells(first_channel_group + i, 0);
            else if (dropped) rebuild_feed_cells(first_channel_group + i, anchors[i] > dropped ? anchors[i] - dropped : 0);
            else if (feed.count > first) pane.list->InsertCell(0, first, feed.count - first);
            update_channel_pane_status(pane);
        }
    }
}

void measure_channel_rows(ChannelPane &pane) {
    auto *list = pane.list;
    bool changed = false;
    for (int i = 0; i < channel_tabs[pane.tab].row_count; ++i) {
        if (!pane.row_measure[i] || --pane.row_measure[i]) continue;
        auto *item = list->GetListItem(0, i);
        if (!item) continue;
        auto *body = static_cast<ui::Text *>(item->FindChild("channel_row_text"));
        if (!body) continue;
        uint32_t lines = 0;
        body->GetLineCount(lines);
        const auto &row = channel_rows[pane.tab - YT_CHANNEL_PLAYLISTS][i];
        // Allow for a native layout pass before sizing the virtualized row.
        if (!lines) {
            const char *text = pane.tab == YT_CHANNEL_INFO ? channel_profile.description : row.text;
            for (const char *p = text; *p; ++p) if (*p == '\n') ++lines;
            lines += 1 + strlen(text) / 40;
        }
        const float body_height = 24.0f * lines + 4;
        float height = (row.meta[0] ? 35 : 12) + body_height + 12;
        if (row.image[0] && height < 104) height = 104;
        if (!changed) list->BlockSync();
        layout_channel_row(item, row, height, body_height);
        body->SetMetaAlpha(1);
        list->SetCellSize(0, i, math::v4(856, height));
        changed = true;
    }
    if (changed) {
        list->UnblockSync();
        list->SyncViewSize();
    }
}

void poll_channel_pagination() {
    if (channel_swipe.dragging || channel_settle.active) return;
    auto &pane = channel_panes[channel_front];
    auto &state = channel_tabs[pane.tab];
    if (!state.loaded || state.more || !state.videos.continuation[0] || state.row_count >= channel_row_limit) return;
    const int count = channel_text_rows(pane.tab) ? state.row_count : state.videos.count;
    if (!at_list_tail(pane.list, count)) { state.page_failed = false; return; }
    if (state.page_failed) return;
    fetch(PB_CHANNEL_TAB, state.videos.continuation, pane.tab | PB_CHANNEL_CONTINUATION);
    queued.generation = state.generation;
    state.more = true;
    update_channel_pane_status(pane);
}

void tick_channel_view() {
    if (home_card_author.video_id[0]) {
        if (!home_card_author_current()) clear_home_card_author();
        else if (home_card_author.channel_id[0]) {
            queue_author_channel(home_card_author);
            clear_home_card_author();
        }
    }
    if (watch || info || watch_return_previous || shorts_stop_pending || home_return_until || quitting ||
        vt_settings_active() || vt_dialog_active()) {
        if (channel_visible && channel_swipe.dragging) finish_channel_pager();
        vt_home_swipe_reset(&channel_swipe);
        return;
    }
    if (channel_open_pending.id[0] && !leaving) open_channel_view();
    if (!channel_visible) return;
    if (channel_settle.active) {
        draw_channel_pager(vt_home_settle_update(&channel_settle, sceKernelGetProcessTimeWide()));
        if (!channel_settle.active) finish_channel_pager();
    } else if (home->IsActivated()) poll_channel_swipe();
    if (!channel_settle.active && !channel_swipe.dragging && channel_row_pending >= 0) {
        const int i = channel_row_pending;
        channel_row_pending = -1;
        const auto &row = channel_rows[0][i];
        if (active_channel_tab() == YT_CHANNEL_PLAYLISTS &&
            i < channel_tabs[YT_CHANNEL_PLAYLISTS].row_count && row.playlist_id[0]) {
            snprintf(channel_playlist_id, sizeof channel_playlist_id, "%s", row.playlist_id);
            snprintf(channel_playlist_title, sizeof channel_playlist_title, "%s", row.text);
            channel_tab_pending = YT_CHANNEL_PLAYLIST;
        }
    }
    if (!channel_settle.active && !channel_swipe.dragging && channel_tab_pending >= 0) {
        const int tab = channel_tab_pending;
        channel_tab_pending = -1;
        select_channel_tab(tab);
    }
    for (auto &pane : channel_panes)
        if (channel_text_rows(pane.tab)) measure_channel_rows(pane);
    if (!startup.ready || job || has_queued) return;
    const int tab = channel_target >= 0 ? channel_target :
        channel_preview >= 0 ? channel_preview : active_channel_tab();
    auto &state = channel_tabs[tab];
    if (state.requested) {
        fetch(PB_CHANNEL_TAB, tab == YT_CHANNEL_PLAYLIST ? channel_playlist_id : channel_id, tab);
        if (tab < YT_CHANNEL_INFO)
            snprintf(queued.tab_params, sizeof queued.tab_params, "%s", channel_profile.params[tab]);
        queued.generation = state.generation;
        state.requested = false;
        state.loading = true;
    } else if (!image_worker && channel_banner_needed) {
        fetch(PB_CHANNEL_BANNER, channel_profile.banner);
        queued.generation = channel_session;
    } else {
        PbRequest avatar = {};
        if (vt_avatar_request_for(channel_page->FindChild("channel_profile_avatar"), &avatar)) {
            queued = avatar;
            has_queued = true;
        }
    }
}

void apply_channel_banner(const PbResult &result) {
    if (!channel_visible || result.generation != channel_session) return;
    channel_banner_needed = false;
    if (!set_banner_image(channel_page->FindChild("channel_banner"), result, 856.0f / 143.0f)) return;
    channel_page->FindChild("channel_banner_scrim")->Show();
    channel_page->FindChild("channel_banner_tap")->SetActivate(true);
}

} // namespace vt_probe
