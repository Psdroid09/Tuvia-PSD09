/* GPL-3.0-only. Typed search results: mixed video, channel, playlist and
 * Shorts sections with filters, inline subscriptions and section headers. */
#include "paf_ui/probe_internal.h"

namespace vt_probe {

bool search_results_active() {
    return search_view && search_view->active && home_destination == 0 && !channel_visible &&
        !shorts_visible && saved_page == SavedPage::Closed;
}

void update_search_visibility(bool force) {
    if (!search_view) return;
    const bool visible = search_results_active();
    if (visible) {
        home_panes[home_front].root->Hide();
        home_panes[home_front].root->SetActivate(false);
    }
    if (!force && visible == search_view->shown) return;
    search_view->shown = visible;
    search_view->root->SetActivate(visible);
    if (visible) {
        search_view->root->Show();
        show_search_result_query(true);
        home_footer(false);
    } else {
        search_view->root->Hide();
        if (home_destination == 0) show_search_result_query(false);
    }
}

void paint_search_channel(size_t index) {
    auto &row = search_view->channels[index];
    if (!row.cell) return;
    const bool featured = search_view->layout.featured(index);
    auto *item = row.cell;
    const float height = featured ? 140 : 88;
    item->SetSize(856, height, 0);
    rect(item->FindChild("search_channel_avatar"), 34, featured ? 12 : 10,
        featured ? 90 : 68, featured ? 90 : 68, 856, height);
    rect(item->FindChild("search_channel_name"), featured ? 144 : 118, 4,
        featured ? 680 : 552, 40, 856, height);
    rect(item->FindChild("search_channel_stats"), featured ? 144 : 118, 44,
        featured ? 680 : 552, 23, 856, height);
    rect(item->FindChild("channel_subscribe"), featured ? 144 : 705, featured ? 77 : 29, 112, 32, 856, height);
    rect(item->FindChild("channel_subscription_status"), featured ? 184 : 705, featured ? 77 : 29, 112, 32, 856, height);
    rect(item->FindChild("channel_notification"), featured ? 144 : 665, featured ? 75 : 27, 36, 36, 856, height);
    rect(item->FindChild("search_channel_open"), 22, 0, featured ? 812 : 670,
        featured ? 72 : 88, 856, height);
    if (!featured && row.subscription.state == YT_SUBSCRIPTION_ACTIVE)
        rect(item->FindChild("search_channel_open"), 22, 0, 637, 88, 856, height);
    // Set the native pitch as well as the RCO style. The inherited default
    // pitch can exceed this compact row's text window and hide its only line.
    for (const char *id : {"search_channel_name", "search_channel_stats"}) {
        auto *text = static_cast<ui::Text *>(item->FindChild(id));
        text->SetLayoutAttribute(graph::TextLayoutAttribute_WordWrap, false);
        text->SetLayoutAttribute(graph::TextLayoutAttribute_LinePitch,
            !strcmp(id, "search_channel_name") ? 30.0f : 20.0f);
        text->SetLayoutAttribute(graph::TextLayoutAttribute_Ellipsis, true);
    }
    label(item, "search_channel_name", row.data.channel.title);
    char stats[YT_CHANNEL_MAX + 2 * YT_META_MAX + 12] = {};
    for (const char *part : {row.data.handle, row.data.subscribers, row.data.videos}) {
        if (!part[0]) continue;
        const size_t used = strlen(stats);
        snprintf(stats + used, sizeof stats - used, "%s%s", used ? " \xc2\xb7 " : "", part);
    }
    label(item, "search_channel_stats", stats);
    auto *banner = item->FindChild("search_channel_banner");
    auto *scrim = item->FindChild("search_channel_scrim");
    if (featured && row.banner.get()) {
        rect(banner, 0, 0, 856, 122, 856, height);
        rect(scrim, 0, 0, 856, 122, 856, height);
        banner->SetTexture(row.banner);
        banner->Show();
        scrim->Show();
    } else { banner->Hide(); scrim->Hide(); }
    paint_subscription(item, row.subscription, true, false);
}

void paint_search_subscriptions() {
    if (!search_view) return;
    for (size_t i = 0; i < search_view->channels.size(); ++i) paint_search_channel(i);
}

void apply_search_subscription(const PbResult &result, bool discard) {
    if (!search_view) return;
    const bool wrote = result.kind == PB_SUBSCRIBE;
    const uint64_t now = sceKernelGetProcessTimeWide();
    for (auto &row : search_view->channels) {
        auto &view = row.subscription;
        if (strcmp(view.channel_id, result.channel_id)) continue;
        if (discard) { view.needs_check = logged_in; continue; }
        if (result.result) { if (!wrote) view.failed = true; continue; }
        if (!wrote && view.confirmed_at && now - view.confirmed_at < 15000000 &&
            view.state != result.subscription_state) continue;
        if (wrote) view.confirmed_at = now;
        view.state = result.subscription_state;
        apply_notification_result(view, result, now);
        view.needs_check = view.failed = false;
    }
}

class SearchResultsFactory : public ui::listview::ItemFactory {
public:
    ui::ListItem *Create(CreateParam &param) override {
        const int mapped = search_view->layout.index(param.segment_index, param.cell_index);
        if (mapped < 0) return nullptr;
        const size_t index = static_cast<size_t>(mapped);
        const bool channel = param.segment_index == SearchLayout::BANNERS || param.segment_index == SearchLayout::CHANNELS;
        if (channel ? index >= search_view->channels.size() : index >= search_view->cards.size()) return nullptr;
        const int before = param.parent->GetChildrenNum();
        Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(param.parent, channel ? "search_channel_template" : "video_card_template", params);
        if (param.parent->GetChildrenNum() == before) return nullptr;
        auto *item = static_cast<ui::ListItem *>(param.parent->GetChild(before));
        if (channel) {
            auto &row = search_view->channels[index];
            row.cell = item;
            for (const char *id : {"search_channel_avatar", "search_channel_banner", "search_channel_scrim",
                "search_channel_name", "search_channel_stats"}) item->FindChild(id)->SetActivate(false);
            bind(item, "search_channel_open", search_channel_action + index);
            bind(item, "channel_subscribe", search_subscribe_action + index);
            bind(item, "channel_subscription_status", search_subscription_action + index);
            bind(item, "channel_notification", search_notification_action + index);
            vt_avatar_bind(item->FindChild("search_channel_avatar"), row.data.channel.avatar_url, nullptr, VT_AVATAR_HOME);
            if (search_view->layout.featured(index)) make_channel_scrim(item->FindChild("search_channel_scrim"));
            paint_search_channel(index);
        } else {
            auto &row = search_view->cards[index];
            row.cell = item;
            const int avatar = row.playlist_id[0] ? 0 : search_avatar_action + index;
            paint_video_card(item, row.video, false, search_card_action + index, true, avatar, false);
            if (row.playlist_id[0]) {
                vt_avatar_unbind(item->FindChild("card_avatar"));
                item->FindChild("card_avatar")->Hide();
                label(item, "card_meta", vt_str(S_PLAYLIST));
            }
            auto *image = item->FindChild("card_image");
            if (row.image.get()) { image->SetTexture(row.image); image->Show(); }
            else image->Hide();
            indicator(item, "card_busy", !row.image.get() && !row.image_failed);
        }
        return item;
    }
    void Dispose(DisposeParam &param) override {
        if (param.segment_index == SearchLayout::BANNERS || param.segment_index == SearchLayout::CHANNELS) {
            vt_avatar_unbind(param.list_item->FindChild("search_channel_avatar"));
            // Cells can be disposed after a new layout is installed. Match the
            // actual widget rather than applying its old segment index again.
            for (auto &row : search_view->channels) if (row.cell == param.list_item) {
                row.cell = nullptr;
                row.banner.clear();
                row.banner_needed = row.banner_url[0];
                break;
            }
        } else {
            vt_avatar_unbind(param.list_item->FindChild("card_avatar"));
            for (auto &row : search_view->cards) if (row.cell == param.list_item) {
                row.cell = nullptr;
                row.image.clear();
                break;
            }
        }
        ui::listview::ItemFactory::Dispose(param);
    }
};

bool begin_search_results(const char *query, int filter) {
    if (!search_view) {
        auto *root = home->FindChild("root");
        const int before = root->GetChildrenNum();
        Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(root, "search_results_template", params);
        if (root->GetChildrenNum() == before) return false;
        search_view = new SearchView();
        search_view->root = root->GetChild(before);
        search_view->root->SetBehind(home->FindChild("home_header"));
        search_view->list = static_cast<ui::ListView *>(search_view->root->FindChild("search_results_list"));
        auto *list = search_view->list;
        list->InsertSegment(0, SearchLayout::SEGMENTS);
        for (int i = 0; i < SearchLayout::SEGMENTS; ++i) {
            const bool channel = i == SearchLayout::BANNERS || i == SearchLayout::CHANNELS;
            list->SetSegmentLayoutType(i, channel ? ui::ListView::LAYOUT_TYPE_LIST_VARIABLE : ui::ListView::LAYOUT_TYPE_GRID);
            list->SetCellSizeDefault(i, channel ? math::v4(856, i == SearchLayout::BANNERS ? 140 : 88) : math::v4(270, 244));
        }
        list->SetScrollType(ui::ListView::SCROLL_TYPE_VERTICAL);
        list->SetItemFactory(new SearchResultsFactory());
        const char *headers[] = {"search_results_spacer", "search_results_cards_spacer",
            "search_results_channels_spacer", "search_results_more_spacer"};
        for (int i = 0; i < SearchLayout::SEGMENTS; ++i)
            search_view->headers[i] = search_view->root->FindChild(headers[i]);
        vt_search_bind_headers(list, search_view->headers);
        bind(search_view->root, "search_results_retry", search_retry_action);
        label(search_view->root, "search_results_retry", vt_str(S_RETRY));
        indicator(search_view->root, "search_results_busy", false);
    }
    auto &view = *search_view;
    for (int segment = 0; segment < SearchLayout::SEGMENTS; ++segment) {
        const size_t old = view.list->GetCellNum(segment);
        if (old) view.list->DeleteCell(segment, 0, old);
    }
    view.cards.clear(); view.channels.clear(); view.layout = SearchLayout();
    view.token[0] = view.inflight[0] = 0;
    vt_search_resize_headers(view.headers, view.layout.first_segment(), home_header_height);
    view.filter = filter;
    view.active = view.loading = true;
    view.shown = false;
    view.pending = false;
    view.failed = false;
    ++view.generation;
    snprintf(view.query, sizeof view.query, "%s", query);
    label(view.root, "search_results_empty", "");
    view.root->FindChild("search_results_retry")->Hide();
    view.root->FindChild("search_results_retry")->SetActivate(false);
    update_search_visibility();
    return true;
}

void apply_search_result(const PbResult &result, bool discard) {
    if (!search_view || !search_view->active || result.generation != search_view->generation) return;
    auto &view = *search_view;
    if (result.kind == PB_SEARCH_PROFILE) {
        if (result.option < 0 || static_cast<size_t>(result.option) >= view.channels.size()) return;
        auto &row = view.channels[result.option];
        if (!discard && !result.result) {
            const auto &profile = result.channel.profile;
            auto &channel = row.data;
            if (profile.handle[0]) snprintf(channel.handle, sizeof channel.handle, "%s", profile.handle);
            if (!channel.subscribers[0] && profile.subscribers[0])
                snprintf(channel.subscribers, sizeof channel.subscribers, "%s", profile.subscribers);
            if (profile.videos[0]) snprintf(channel.videos, sizeof channel.videos, "%s", profile.videos);
            snprintf(row.banner_url, sizeof row.banner_url, "%s", profile.banner);
            row.banner_needed = row.banner_url[0];
            paint_search_channel(result.option);
        } else if (discard) row.profile_needed = true;
        return;
    }
    if (result.kind == PB_SEARCH_IMAGE) {
        const int channel_index = result.option < 0 ? -1 - result.option : -1;
        const bool channel_image = channel_index >= 0 && static_cast<size_t>(channel_index) < view.channels.size();
        if (discard) { if (channel_image) view.channels[channel_index].banner_needed = true; return; }
        int32_t error = -1;
        auto texture = !result.result ? load_image_surface(result, error) : intrusive_ptr<graph::Surface>();
        if (channel_image) {
            auto &row = view.channels[channel_index];
            if (row.cell) {
                row.banner = texture;
                paint_search_channel(channel_index);
            } else row.banner_needed = row.banner_url[0];
        } else if (result.option >= 0 && static_cast<size_t>(result.option) < view.cards.size()) {
            auto &row = view.cards[result.option];
            row.image_failed = !texture.get();
            if (row.cell) {
                row.image = texture;
                indicator(row.cell, "card_busy", false);
                if (texture.get()) {
                    auto *image = row.cell->FindChild("card_image");
                    image->SetTexture(texture); image->Show();
                }
            }
        }
        return;
    }
    view.loading = false;
    if (discard) { view.pending = result.kind == PB_SEARCH; return; }
    view.failed = result.result < 0;
    auto *retry = view.root->FindChild("search_results_retry");
    retry->SetActivate(view.failed);
    if (view.failed) {
        retry->Show();
        label(view.root, "search_results_empty", vt_str(S_ERR_SEARCH_LOAD));
        return;
    }
    retry->Hide();
    const auto &page = result.search;
    const size_t first_channel = view.channels.size(), first_card = view.cards.size();
    for (int i = 0; i < page.channel_count && view.channels.size() < VT_PAGED_VIDEO_LIMIT; ++i) {
        bool duplicate = false;
        for (const auto &row : view.channels)
            if (!strcmp(row.data.channel.channel_id, page.channels[i].channel.channel_id)) { duplicate = true; break; }
        if (duplicate || (view.filter != YT_SEARCH_ALL && view.filter != YT_SEARCH_CHANNELS)) continue;
        SearchChannel row{};
        row.data = page.channels[i];
        row.profile_needed = true;
        update_subscription_channel(row.subscription, row.data.channel.channel_id, true);
        view.channels.push_back(row);
    }
    for (int i = 0; i < page.videos.count && view.cards.size() < VT_PAGED_VIDEO_LIMIT; ++i) {
        const auto &video = page.videos.items[i];
        const bool playlist = page.playlist_ids[i][0];
        if ((view.filter == YT_SEARCH_CHANNELS) || (view.filter == YT_SEARCH_PLAYLISTS && !playlist) ||
            (view.filter == YT_SEARCH_VIDEOS && (playlist || video.is_short)) ||
            (view.filter == YT_SEARCH_SHORTS && (playlist || !video.is_short))) continue;
        bool duplicate = false;
        for (const auto &row : view.cards) {
            if (playlist ? !strcmp(row.playlist_id, page.playlist_ids[i]) :
                !row.playlist_id[0] && !strcmp(row.video.video_id, video.video_id)) { duplicate = true; break; }
        }
        if (duplicate) continue;
        SearchCard row{};
        row.video = video;
        snprintf(row.playlist_id, sizeof row.playlist_id, "%s", page.playlist_ids[i]);
        view.cards.push_back(row);
    }
    std::vector<double> subscribers;
    for (const auto &row : view.channels) subscribers.push_back(yt_search_subscriber_count(row.data.subscribers));
    SearchLayout next;
    next.update(subscribers, view.cards.size());
    char layout_log[160];
    snprintf(layout_log, sizeof layout_log, "Search layout banners=%u first_cards=%d channels=%u remaining_cards=%d",
        static_cast<unsigned>(next.banners.size()), next.count(SearchLayout::FIRST_VIDEOS),
        static_cast<unsigned>(next.channels.size()), next.count(SearchLayout::MORE_VIDEOS));
    vt_paf_log(layout_log);
    const bool moved_channels = view.layout.banners != next.banners || view.layout.channels != next.channels;
    view.list->BlockSync();
    if (moved_channels) for (int segment : {SearchLayout::BANNERS, SearchLayout::CHANNELS}) {
        const auto old = view.list->GetCellNum(segment);
        if (old) view.list->DeleteCell(segment, 0, old);
    }
    view.layout = next;
    vt_search_resize_headers(view.headers, view.layout.first_segment(), home_header_height);
    for (int segment = 0; segment < SearchLayout::SEGMENTS; ++segment) {
        const int old = view.list->GetCellNum(segment), count = view.layout.count(segment);
        if (count > old) view.list->InsertCell(segment, old, count - old);
    }
    view.list->UnblockSync();
    view.list->SyncViewSize();
    const bool changed = view.channels.size() != first_channel || view.cards.size() != first_card;
    view.token[0] = 0;
    if (view.cards.size() < VT_PAGED_VIDEO_LIMIT && view.channels.size() < VT_PAGED_VIDEO_LIMIT &&
        strcmp(page.videos.continuation, view.inflight))
        snprintf(view.token, sizeof view.token, "%s", page.videos.continuation);
    label(view.root, "search_results_empty", view.channels.empty() && view.cards.empty() ? vt_str(S_NO_RESULTS) : "");
    if (result.kind == PB_SEARCH && changed) view.list->FocusRect(math::v4(0, 0, 1, 1), nullptr);
}

void poll_search_results() {
    if (!search_results_active()) return;
    auto &view = *search_view;
    loading(view.root, "search_results_busy", view.busy, view.loading);
    if (!startup.ready || job || has_queued || watch || info || home_return_until || quitting || leaving ||
        vt_settings_active() || vt_dialog_active() || shorts_stop_pending || watch_open_pending) return;
    if (view.loading) return;
    if (view.pending) {
        fetch(PB_SEARCH, view.query, view.filter);
        return;
    }
    const int tail = view.layout.tail_segment();
    if (!view.failed && view.token[0] && at_list_tail(view.list, view.layout.count(tail), tail)) {
        queued = {};
        queued.kind = PB_SEARCH_MORE;
        queued.option = view.filter;
        queued.generation = view.generation;
        snprintf(queued.text, sizeof queued.text, "%s", view.token);
        snprintf(queued.search_query, sizeof queued.search_query, "%s", view.query);
        snprintf(view.inflight, sizeof view.inflight, "%s", view.token);
        view.loading = has_queued = true;
        return;
    }
    for (size_t i = 0; i < view.channels.size(); ++i) {
        auto &row = view.channels[i];
        if (!row.cell) continue;
        PbRequest avatar = {};
        if (vt_avatar_request_for(row.cell->FindChild("search_channel_avatar"), &avatar)) {
            queued = avatar; has_queued = true; return;
        }
        if (logged_in && row.subscription.needs_check) {
            fetch(PB_SUBSCRIPTION_STATE, row.subscription.channel_id);
            return;
        }
        if (!view.layout.featured(i)) continue;
        if (row.profile_needed) {
            fetch(PB_SEARCH_PROFILE, row.data.channel.channel_id, i);
            queued.generation = view.generation;
            row.profile_needed = false;
            return;
        }
        if (!image_worker && row.banner_needed) {
            fetch(PB_SEARCH_IMAGE, row.banner_url, -1 - static_cast<int>(i));
            queued.generation = view.generation;
            row.banner_needed = false;
            return;
        }
    }
    // With the image worker, card art is requested by pump_search_images().
    if (!image_worker) for (size_t i = 0; i < view.cards.size(); ++i) {
        auto &row = view.cards[i];
        if (!row.cell || row.image.get() || row.image_failed) continue;
        char fallback[160];
        snprintf(fallback, sizeof fallback, "https://i.ytimg.com/vi/%s/mqdefault.jpg", row.video.video_id);
        const char *url = row.video.is_short && row.video.video_id[0] ? fallback :
            row.video.thumb_url[0] ? row.video.thumb_url : row.video.video_id[0] ? fallback : "";
        if (!url[0]) { row.image_failed = true; indicator(row.cell, "card_busy", false); continue; }
        fetch(PB_SEARCH_IMAGE, url, i);
        queued.generation = view.generation;
        return;
    }
}

void pump_search_images() {
    if (!search_results_active() || watch || info || leaving) return;
    auto &view = *search_view;
    for (size_t i = 0; i < view.channels.size(); ++i) {
        auto &row = view.channels[i];
        if (!row.cell || !row.banner_needed || !view.layout.featured(i)) continue;
        if (!image_url_usable(row.banner_url)) { row.banner_needed = false; continue; }
        if (vt_image_submit(PB_SEARCH_IMAGE, -1 - static_cast<int>(i), view.generation, nullptr, row.banner_url, nullptr) < 0)
            return;
        row.banner_needed = false;
    }
    for (size_t i = 0; i < view.cards.size(); ++i) {
        auto &row = view.cards[i];
        if (!row.cell || row.image.get() || row.image_failed) continue;
        char fallback[160];
        snprintf(fallback, sizeof fallback, "https://i.ytimg.com/vi/%s/mqdefault.jpg", row.video.video_id);
        const char *url = row.video.is_short && row.video.video_id[0] ? fallback :
            row.video.thumb_url[0] ? row.video.thumb_url : row.video.video_id[0] ? fallback : "";
        if (!image_url_usable(url)) { row.image_failed = true; indicator(row.cell, "card_busy", false); continue; }
        if (vt_image_pending(PB_SEARCH_IMAGE) >= search_pending_limit) return;
        if (vt_image_submit(PB_SEARCH_IMAGE, static_cast<int>(i), view.generation, row.video.video_id, url, nullptr) < 0) return;
    }
}

} // namespace vt_probe
