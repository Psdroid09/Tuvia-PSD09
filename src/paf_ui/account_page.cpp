/* GPL-3.0-only. The signed-in personal page (profile, banner, history strip,
 * native rows) and the saved library it opens: playlists, a playlist, and
 * offline downloads with the active transfer. */
#include "paf_ui/probe_internal.h"

namespace vt_probe {

const char *account_row_names[account_row_count] = {"history", "channel", "playlists", "downloads", "session"};
const int account_row_actions[account_row_count] = {401, account_channel_action, account_playlists_action,
    account_downloads_action, account_session_action};

void show_account_overlay(bool visible, bool animate) {
    account_overlay_visible = visible;
    if (!account_page) return;
    auto *overlay = account_page->FindChild("account_profile_overlay");
    const auto transition = animate ? common::transition::Type_FadeinFast : common::transition::Type_Reset;
    if (visible) overlay->Show(transition);
    else overlay->Hide(transition);
}

bool account_banner_ready;

void reset_account_banner() {
    account_banner_ready = false;
    ++account_banner_generation;
    account_banner_url[0] = 0;
    account_banner_info_needed = logged_in && account_profile.channel_id[0];
    account_banner_image_needed = false;
    if (account_page) {
        auto *banner = account_page->FindChild("account_banner");
        banner->SetTexture(intrusive_ptr<graph::Surface>());
        banner->Hide();
        account_page->FindChild("account_banner_tap")->SetActivate(false);
    }
    show_account_overlay(true, false);
}

class AccountHistoryFactory : public ui::listview::ItemFactory {
public:
    ui::ListItem *Create(CreateParam &param) override {
        const int index = param.cell_index - 1;
        const bool spacer = index == -1 || index == account_history_count;
        if (index < -1 || index > account_history_count) return nullptr;
        const int before = param.parent->GetChildrenNum();
        Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(param.parent, spacer ? "account_history_spacer_template" : "account_preview_template", params);
        if (param.parent->GetChildrenNum() == before) return nullptr;
        auto *card = static_cast<ui::ListItem *>(param.parent->GetChild(before));
        if (spacer) {
            card->SetActivate(false);
            return card;
        }
        account_preview_cards[index] = card;
        for (const char *id : {"account_preview_image", "account_preview_title", "account_preview_author"})
            card->FindChild(id)->SetActivate(false);
        bind(card, "account_preview", account_preview_action + index);
        label(card, "account_preview_title", account_history[index].title);
        label(card, "account_preview_author", account_history[index].channel);
        if (account_preview_textures[index].get())
            card->FindChild("account_preview_image")->SetTexture(account_preview_textures[index]);
        return card;
    }

    void Dispose(DisposeParam &param) override {
        const int index = param.cell_index - 1;
        if (index >= 0 && index < PB_HISTORY_PREVIEW_COUNT && account_preview_cards[index] == param.list_item)
            account_preview_cards[index] = nullptr;
        ui::listview::ItemFactory::Dispose(param);
    }
};

void insert_account_history_cells() {
    if (!account_history_count) return;
    const int last = account_history_count + 1;
    account_history_strip->InsertCell(0, 0, last + 1);
    account_history_strip->SetCellSize(0, 0, math::v4(account_history_left_inset, account_history_strip_height));
    account_history_strip->SetCellSize(0, last, math::v4(account_history_right_inset, account_history_strip_height));
}

bool account_subpage_motion, account_page_shown;

// The system Settings' 3D push, with PAF's own transitions. They animate a
// widget around the screen centre, so each page sits in a full-screen frame
// centred there (see the *_frame planes in the RCO); the page keeps its offset
// beside the rail inside it.
//   In:   the sub-page comes from the front (SlideFromFront); the personal
//         page recedes (SlideToBack1).
//   Back: both play in reverse: the sub-page leaves to the front and the
//         personal page comes forward again.
constexpr auto subpage_in = common::transition::Type_3D_SlideFromFront;
constexpr auto subpage_back = common::transition::Type_3D_SlideToBack1;
constexpr uint64_t subpage_fallback_us = 400000;
struct SubpagePush { bool active, forward; uint64_t end; ui::Widget *back, *also_hide; };
SubpagePush subpage_push;

void finish_subpage_push() {
    auto &push = subpage_push;
    if (!push.active) return;
    push.active = false;
    // The receded page is hidden, and its transition state reset, only now.
    if (push.forward) push.back->Hide(common::transition::Type_Reset);
    if (push.also_hide) push.also_hide->Hide();
}

void start_subpage_push(ui::Widget *front, ui::Widget *back, bool forward, ui::Widget *also_hide) {
    finish_subpage_push();
    if (!back) {
        if (front) { if (forward) front->Show(); else front->Hide(); }
        if (also_hide) also_hide->Hide();
        return;
    }
    float front_time = 0, back_time = 0;
    if (forward) {
        if (front) front_time = front->Show(subpage_in);
        back_time = common::transition::Do(0, back, subpage_back, false, false);
    } else {
        back->Show();
        back_time = common::transition::DoReverse(0, back, subpage_back, false, false);
        if (front) front_time = front->Hide(subpage_in);
    }
    char trace[128];
    snprintf(trace, sizeof trace, "Sub-page push %s: front %.3f back %.3f",
             forward ? "in" : "back", static_cast<double>(front_time), static_cast<double>(back_time));
    vt_paf_log(trace);
    // Do() appears to report its length in seconds (Show() returns a status);
    // anything implausible falls back to a fixed wait.
    const uint64_t length = back_time > 0 && back_time < 3 ? static_cast<uint64_t>(back_time * 1000000) : subpage_fallback_us;
    subpage_push = {true, forward, sceKernelGetProcessTimeWide() + length + 30000, back, also_hide};
}

void poll_subpage_push(uint64_t now) {
    if (subpage_push.active && now >= subpage_push.end) finish_subpage_push();
}

void update_account_page() {
    const bool visible = home_destination == account_destination && !channel_visible && saved_page == SavedPage::Closed;
    if (!account_page && visible) {
        auto *root = home->FindChild("root");
        Plugin::TemplateOpenParam params;
        const int before = root->GetChildrenNum();
        plugin->TemplateOpen(root, "account_page_template", params);
        if (root->GetChildrenNum() == before) return;
        account_page = root->GetChild(before);
        account_page->SetBehind(home->FindChild("rail"));
        init_header_fade(account_header_fade, account_page->FindChild("account_header"),
            "account_header_solid", "account_header_shield", account_header_height);
        auto *content = account_page->FindChild("account_content");
        auto *list = static_cast<ui::ListView *>(account_page->FindChild("account_scroll"));
        list->InsertSegment(0, 1);
        list->SetSegmentLayoutType(0, ui::ListView::LAYOUT_TYPE_LIST);
        list->SetScrollType(ui::ListView::SCROLL_TYPE_VERTICAL);
        list->SetSegmentHeader(0, account_page->FindChild("account_scroll_header"), false, false);
        make_channel_scrim(account_page->FindChild("account_banner_scrim"));
        account_page->FindChild("account_banner")->Hide();
        account_page->FindChild("account_banner_tap")->SetActivate(false);
        bind(account_page, "account_banner_tap", account_banner_action);
        for (const char *id : {"account_brand", "account_banner", "account_banner_scrim", "account_avatar", "account_name", "account_handle", "account_history_empty"})
            account_page->FindChild(id)->SetActivate(false);
        for (int i = 0; i < account_row_count; ++i) {
            char button_id[48], title_id[48];
            snprintf(button_id, sizeof button_id, "account_%s_fallback", account_row_names[i]);
            snprintf(title_id, sizeof title_id, "account_%s_label", account_row_names[i]);
            auto *button = account_page->FindChild(button_id);
            auto *title = account_page->FindChild(title_id);
            title->SetActivate(false);
            bind(account_page, button_id, account_row_actions[i]);
            account_rows[i] = {button, title};
        }
        account_preview_textures = new intrusive_ptr<graph::Surface>[PB_HISTORY_PREVIEW_COUNT];
        account_history_right_fade = content->FindChild("account_history_right_fade");
        make_horizontal_scrim(account_history_right_fade, account_history_fade_width, 0, account_history_fade_width - 1, 255, true);
        account_history_right_fade->SetActivate(false);
        account_history_right_fade->Hide();
        account_history_strip = static_cast<ui::ListView *>(content->FindChild("account_history_strip"));
        account_history_strip->InsertSegment(0, 1);
        account_history_strip->SetSegmentLayoutType(0, ui::ListView::LAYOUT_TYPE_LIST_VARIABLE);
        account_history_strip->SetScrollType(ui::ListView::SCROLL_TYPE_HORIZONTAL);
        account_history_strip->SetCellSizeDefault(0, math::v4(account_history_card_width, account_history_strip_height));
        account_history_strip->SetItemFactory(new AccountHistoryFactory());
        account_history_strip->BlockSync();
        insert_account_history_cells();
        account_history_strip->UnblockSync();
        account_history_strip->SyncViewSize();
    }
    if (!account_page) return;
    account_page->SetActivate(visible);
    // Opening a sub-page sends the personal page back; returning brings it forward.
    const bool changed = visible != account_page_shown;
    const bool motion = changed && account_subpage_motion;
    if (changed) account_subpage_motion = false;
    account_page_shown = visible;
    if (!visible) {
        // A sub-page push hides it once its animation ends.
        if (changed && !motion) account_page->Hide();
        return;
    }
    if (changed) account_page->Show();
    label(account_page, "account_name", account_profile.name[0] ? account_profile.name : logged_in ? "YouTube" : vt_str(S_SIGN_IN));
    // Signed out there is no banner at all, not even the grey base, and the
    // header opens sign-in instead of hiding the profile.
    for (const char *id : {"account_hero_base", "account_banner_scrim"}) {
        auto *widget = account_page->FindChild(id);
        if (logged_in) widget->Show(); else widget->Hide();
    }
    if (!logged_in) {
        account_page->FindChild("account_banner")->Hide();
        if (!account_overlay_visible) show_account_overlay(true, false);
    }
    account_page->FindChild("account_banner_tap")->SetActivate(!logged_in || account_banner_ready);
    char handle[YT_CHANNEL_MAX + 1] = {};
    if (account_profile.handle[0]) snprintf(handle, sizeof handle, "%s%s",
        account_profile.handle[0] == '@' ? "" : "@", account_profile.handle);
    label(account_page, "account_handle", handle);
    const char *captions[] = {vt_str(S_HISTORY), vt_str(S_MY_CHANNEL), vt_str(S_PLAYLISTS), vt_str(S_DOWNLOADS),
        vt_str(logged_in ? S_SIGN_OUT : S_SIGN_IN)};
    for (int i = 0; i < account_row_count; ++i) {
        auto &row = account_rows[i];
        auto *title = static_cast<ui::Text *>(row.title);
        title->SetString(wide(captions[i]));
        const bool enabled = i != 1 || logged_in;
        title->SetStyleAttribute(graph::TextStyleAttribute_Color, 0, 0,
                                 enabled ? math::v4(0.10f, 0.10f, 0.10f, 1) : math::v4(0.52f, 0.52f, 0.52f, 1));
        row.button->SetActivate(enabled);
    }
    auto *empty = account_page->FindChild("account_history_empty");
    const auto history_status = history_preview.account_status;
    if (!account_history_count && (!logged_in || history_status != HistoryPreview::AccountStatus::Pending)) {
        empty->SetString(wide(logged_in && history_status == HistoryPreview::AccountStatus::Failed ?
            vt_str(S_ERR_HISTORY_LOAD) : vt_str(S_EMPTY_HISTORY)));
        empty->Show();
    } else empty->Hide();
    account_history_strip->SetActivate(account_history_count > 0);
}

void update_account_history_fade() {
    if (!account_history_right_fade || home_destination != account_destination || channel_visible || watch || info) return;
    int alpha = 0;
    const int content_width = account_history_left_inset + account_history_count * account_history_card_width + account_history_right_inset;
    if (content_width > account_history_strip_width) {
        auto *last = account_preview_cards[account_history_count - 1];
        // Reduce the fade as the last card comes fully into view.
        const float clipped = last ? vt_widget_center_x(last, account_history_strip) +
            (account_history_card_width - account_history_strip_width) / 2.0f : account_history_fade_width;
        if (clipped > 0)
            alpha = clipped >= account_history_fade_width ? 255 : static_cast<int>(clipped * 255 / account_history_fade_width);
    }
    if (alpha == account_history_fade_alpha) return;
    if (alpha) {
        if (!account_history_fade_alpha) account_history_right_fade->Show();
        account_history_right_fade->SetMetaAlpha(alpha / 255.0f);
    } else account_history_right_fade->Hide();
    account_history_fade_alpha = alpha;
}

void install_native_account_rows() {
    if (account_rows_native || !account_page || home_destination != account_destination || channel_visible ||
        saved_page != SavedPage::Closed) return;
    auto *settings = vt_settings_resources();
    if (!settings) return;
    account_rows_native = true;
    for (int i = 0; i < account_row_count; ++i) {
        char parent_id[48];
        snprintf(parent_id, sizeof parent_id, "account_%s_row", account_row_names[i]);
        auto *parent = account_page->FindChild(parent_id);
        Plugin::TemplateOpenParam params;
        const int before = parent->GetChildrenNum();
        // Use the firmware's 840×80 action row, as in NetStream settings.
        settings->TemplateOpen(parent, IDParam(uint32_t(0x6386D9A1)), params);
        if (parent->GetChildrenNum() == before) continue;
        auto *button = parent->GetChild(before);
        if (!button) continue;
        auto *title = button->FindChild(IDParam(uint32_t(0x2FBCDEAE)));
        if (!title) { button->Hide(); button->SetActivate(false); continue; }
        // The personal page uses a smaller label on the same native button.
        title->SetActivate(false);
        title->Hide();
        if (auto *arrow = button->FindChild(IDParam(uint32_t(0xDD31503B)))) {
            arrow->SetActivate(false);
        }
        button->SetEventCallback(ui::ButtonBase::CB_BTN_DECIDE, action,
                                 reinterpret_cast<void *>(static_cast<intptr_t>(account_row_actions[i])));
        account_rows[i].button->SetActivate(false);
        account_rows[i].button->Hide();
        button->SetBehind(account_rows[i].title);
        account_rows[i].button = button;
    }
    update_account_page();
}

void paint_download_percent(ui::Widget *item, int percent) {
    char text[8];
    if (percent < 0) snprintf(text, sizeof text, "…");
    else snprintf(text, sizeof text, "%d%%", percent);
    label(item, item->FindChild("download_progress_text") ? "download_progress_text" : "card_duration", text);
}

class SavedLibraryFactory : public ui::listview::ItemFactory {
public:
    ui::ListItem *Create(CreateParam &param) override {
        const auto index = static_cast<size_t>(param.cell_index);
        const bool active = param.segment_index == SAVED_ACTIVE_SEGMENT;
        if (active ? !saved_library->download_generation : index >= saved_library->count()) return nullptr;
        const int command = active ? active_download_action : saved_row_action + param.cell_index;
        if (saved_page == SavedPage::Playlists) {
            const auto &row = saved_library->playlists[index];
            return create_channel_row(param, row, row.text, command);
        }
        const int before = param.parent->GetChildrenNum();
        Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(param.parent, "video_card_template", params);
        if (param.parent->GetChildrenNum() == before) return nullptr;
        auto *item = static_cast<ui::ListItem *>(param.parent->GetChild(before));
        auto &row = active ? saved_library->active_download : saved_library->rows[index];
        row.cell = item;
        row.cover_loaded = false;
        paint_video_card(item, row.video, false, command, true, 0, row.itag != 0);
        if (active) {
            Plugin::TemplateOpenParam badge_params;
            plugin->TemplateOpen(item->FindChild("video_card"), "download_progress_badge_template", badge_params);
            if (auto *badge = item->FindChild("download_progress_badge")) {
                badge->SetActivate(false);
                item->FindChild("card_duration_bg")->Hide();
            }
            paint_download_percent(item, saved_library->download_percent);
        }
        item->FindChild("card_image")->Hide();
        indicator(item, "card_busy", !row.cover_failed);
        return item;
    }

    void Dispose(DisposeParam &param) override {
        auto *item = param.list_item;
        if (auto *cover = item->FindChild("channel_row_image")) vt_avatar_unbind(cover);
        else {
            vt_avatar_unbind(item->FindChild("card_avatar"));
            const auto i = static_cast<size_t>(param.cell_index);
            if (param.segment_index == SAVED_ACTIVE_SEGMENT) {
                if (saved_library->active_download.cell == item) saved_library->active_download.cell = nullptr;
            } else if (i < saved_library->rows.size() && saved_library->rows[i].cell == item)
                saved_library->rows[i].cell = nullptr;
        }
        ui::listview::ItemFactory::Dispose(param);
    }
};

void close_saved_library(bool animate) {
    if (saved_page == SavedPage::Closed) return;
    saved_page = SavedPage::Closed;
    saved_library->root->SetActivate(false);
    // An animated close leaves the page to the push, which hides it at the end.
    if (!animate) saved_library->root->Hide();
    ++saved_library->generation;
    saved_library->pending = saved_library->loading = false;
}

void update_saved_library_status() {
    auto &library = *saved_library;
    auto *retry = library.root->FindChild("saved_library_retry");
    retry->SetActivate(library.failed);
    if (library.failed) retry->Show(); else retry->Hide();
    indicator(library.root, "saved_library_busy", library.loading || library.pending);
    const char *empty = vt_str(library.failed ? S_UNABLE_TO_LOAD_DOT : saved_page == SavedPage::Downloads ?
        S_EMPTY_DOWNLOADS : saved_page == SavedPage::Playlist ? S_EMPTY_PLAYLIST : S_EMPTY_SAVED_PLAYLISTS);
    label(library.root, "saved_library_empty", !library.count() && !library.download_generation &&
        !library.loading && !library.pending ? empty : "");
}

void sync_download_card() {
    if (saved_page != SavedPage::Downloads) return;
    auto &library = *saved_library;
    VtDownloadStatus status;
    yt_video_t video;
    vt_download_snapshot(&status, &video);
    const uint64_t current = status.state == VT_DOWNLOAD_RUNNING ? status.generation : 0;
    const int percent = !status.total ? -1 : status.received >= status.total ? 99 :
        static_cast<int>(100.0 * status.received / status.total);
    if (current != library.download_generation) {
        if (library.download_generation) {
            library.list->DeleteCell(SAVED_ACTIVE_SEGMENT, 0, 1);
            if (status.state == VT_DOWNLOAD_DONE && status.generation == library.download_generation)
                library.reload_downloads = true;
        }
        library.active_download = {};
        library.download_generation = current;
        library.download_percent = percent;
        if (current) {
            library.active_download.video = video;
            // Reserve the width of a three-character percentage badge.
            snprintf(library.active_download.video.duration, sizeof video.duration, "99%%");
            library.list->InsertCell(SAVED_ACTIVE_SEGMENT, 0, 1);
        }
        update_saved_library_status();
    } else if (current && percent != library.download_percent) {
        library.download_percent = percent;
        if (auto *cell = library.active_download.cell) paint_download_percent(cell, percent);
    }
}

void open_saved_library(SavedPage page, const char *playlist_id, const char *title) {
    finish_subpage_push();
    const bool from_search = saved_page == SavedPage::Closed ? search_results_active() : saved_library->from_search;
    if (!saved_library) {
        auto *parent = home->FindChild("root");
        const int before = parent->GetChildrenNum();
        Plugin::TemplateOpenParam params;
        plugin->TemplateOpen(parent, "saved_library_template", params);
        if (parent->GetChildrenNum() == before) return;
        saved_library = new SavedLibrary{};
        saved_library->root = parent->GetChild(before);
        saved_library->root->SetBehind(home->FindChild("rail"));
        auto *list = static_cast<ui::ListView *>(saved_library->root->FindChild("saved_library_list"));
        saved_library->list = list;
        list->InsertSegment(0, 2);
        list->SetSegmentLayoutType(SAVED_ACTIVE_SEGMENT, ui::ListView::LAYOUT_TYPE_GRID);
        list->SetCellSizeDefault(SAVED_ACTIVE_SEGMENT, math::v4(270, 244));
        list->SetSegmentLayoutType(SAVED_ROWS_SEGMENT, ui::ListView::LAYOUT_TYPE_LIST);
        list->SetScrollType(ui::ListView::SCROLL_TYPE_VERTICAL);
        list->SetItemFactory(new SavedLibraryFactory());
        label(saved_library->root, "saved_library_retry", vt_str(S_RETRY));
        bind(saved_library->root, "saved_library_retry", saved_retry_action);
        saved_library->root->FindChild("saved_library_empty")->SetActivate(false);
    }
    auto &library = *saved_library;
    library.from_search = from_search;
    const bool pushed = saved_page == SavedPage::Closed && account_subpage_motion;
    saved_page = page;
    ++library.generation;
    if (job && !mutation(job) && !video_request(job) && job != PB_INIT && job != PB_STOP) {
        pb_cancel();
        discard_result = true;
    }
    library.pending = true;
    library.loading = library.failed = false;
    library.token[0] = library.inflight[0] = 0;
    snprintf(library.playlist_id, sizeof library.playlist_id, "%s", playlist_id);
    snprintf(library.heading, sizeof library.heading, "%s", page == SavedPage::Playlist ? title :
        page == SavedPage::Downloads ? vt_str(S_DOWNLOADS) : vt_str(S_PLAYLISTS));
    const auto cells = library.list->GetCellNum(SAVED_ROWS_SEGMENT);
    if (cells) library.list->DeleteCell(SAVED_ROWS_SEGMENT, 0, cells);
    if (library.list->GetCellNum(SAVED_ACTIVE_SEGMENT)) library.list->DeleteCell(SAVED_ACTIVE_SEGMENT, 0, 1);
    library.active_download = {};
    library.download_generation = 0;
    library.reload_downloads = false;
    library.rows.clear();
    library.playlists.clear();
    const bool playlists = page == SavedPage::Playlists;
    library.list->SetSegmentLayoutType(SAVED_ROWS_SEGMENT, playlists ? ui::ListView::LAYOUT_TYPE_LIST : ui::ListView::LAYOUT_TYPE_GRID);
    library.list->SetCellSizeDefault(SAVED_ROWS_SEGMENT, playlists ? math::v4(856, 104) : math::v4(270, 244));
    library.list->SyncViewSize();
    library.root->Show();
    library.root->SetActivate(true);
    label(library.root, "saved_library_heading", library.heading);
    update_account_page();
    if (pushed) start_subpage_push(library.root, account_page, true);
    show_main_bottom_corner();
    sync_download_card();
    update_saved_library_status();
}

void back_from_saved_library() {
    if (saved_library->from_search) {
        close_saved_library();
        home->FindChild("home_header")->Show();
        home->FindChild("home_header")->SetActivate(true);
        update_search_visibility();
        show_main_bottom_corner();
    } else if (saved_page == SavedPage::Playlist) open_saved_library(SavedPage::Playlists);
    else {
        account_subpage_motion = true;
        close_saved_library(true);
        update_account_page();
        start_subpage_push(saved_library->root, account_page, false);
        show_main_bottom_corner();
    }
}

bool saved_library_request(int kind) {
    return kind == PB_SAVED_PLAYLISTS || kind == PB_SAVED_PLAYLIST || kind == PB_SAVED_DOWNLOADS || kind == PB_SEARCH_PLAYLIST;
}

void apply_saved_library(const PbResult &result, bool discard) {
    if (saved_page == SavedPage::Closed || result.generation != saved_library->generation) return;
    auto &library = *saved_library;
    library.loading = false;
    if (discard || result.result == -2) library.pending = true;
    else if (result.result < 0) library.failed = true;
    else {
        const auto first = library.count();
        if (saved_page == SavedPage::Playlists) {
            for (int i = 0; i < result.channel.count; ++i) {
                const auto &item = result.channel.rows[i];
                bool duplicate = false;
                for (const auto &existing : library.playlists)
                    if (!strcmp(existing.playlist_id, item.playlist_id)) { duplicate = true; break; }
                if (!duplicate) library.playlists.push_back(item);
            }
        } else for (int i = 0; i < result.videos.count; ++i) {
            SavedRow row{};
            row.video = result.videos.items[i];
            row.itag = result.download_itags[i];
            library.rows.push_back(row);
        }
        const auto added = library.count() - first;
        if (added) library.list->InsertCell(SAVED_ROWS_SEGMENT, first, added);
        const char *token = result.videos.continuation;
        snprintf(library.token, sizeof library.token, "%s", strcmp(token, library.inflight) ? token : "");
    }
    update_saved_library_status();
}

void poll_saved_library() {
    if (saved_page == SavedPage::Closed || !startup.ready || watch || info || home_return_until ||
        watch_open_pending || vt_settings_active() || vt_dialog_active() || job || has_queued || quitting) return;
    auto &library = *saved_library;
    if (library.loading) return;
    if (library.reload_downloads && saved_page == SavedPage::Downloads) {
        open_saved_library(SavedPage::Downloads);
        return;
    }
    const auto &active = library.active_download;
    if (library.download_generation && active.cell && !active.cover_loaded && !active.cover_failed) {
        queued = {};
        queued.kind = PB_SAVED_COVER;
        queued.option = -1;
        queued.position = library.download_generation;
        queued.video = active.video;
        queued.generation = library.generation;
        has_queued = true;
        return;
    }
    if (library.failed || (!library.pending && (!library.token[0] ||
        !at_list_tail(library.list, library.count(), SAVED_ROWS_SEGMENT)))) {
        for (size_t i = 0; i < library.rows.size(); ++i) {
            const auto &row = library.rows[i];
            if (!row.cell || row.cover_loaded || row.cover_failed) continue;
            queued = {};
            queued.kind = PB_SAVED_COVER;
            queued.option = static_cast<int>(i);
            queued.local_itag = row.itag;
            queued.video = row.video;
            queued.generation = library.generation;
            has_queued = true;
            break;
        }
        return;
    }
    queued = {};
    queued.kind = saved_page == SavedPage::Downloads ? PB_SAVED_DOWNLOADS :
        saved_page == SavedPage::Playlist ? (library.from_search ? PB_SEARCH_PLAYLIST : PB_SAVED_PLAYLIST) : PB_SAVED_PLAYLISTS;
    if (saved_page == SavedPage::Downloads) queued.option = atoi(library.token);
    else {
        const bool more = library.token[0];
        queued.option = more;
        snprintf(queued.text, sizeof queued.text, "%s", more ? library.token : library.playlist_id);
    }
    snprintf(library.inflight, sizeof library.inflight, "%s", library.token);
    queued.generation = library.generation;
    has_queued = true;
    library.pending = false;
    library.loading = true;
    update_saved_library_status();
}

void apply_account_history(const yt_video_t *items, int size) {
    const int count = size < PB_HISTORY_PREVIEW_COUNT ? size : PB_HISTORY_PREVIEW_COUNT;
    if (count == account_history_count && !memcmp(account_history, items, count * sizeof(yt_video_t))) {
        update_account_page();
        return;
    }
    if (account_history_strip) {
        account_history_strip->BlockSync();
        const auto previous_count = account_history_strip->GetCellNum(0);
        if (previous_count) account_history_strip->DeleteCell(0, 0, previous_count);
    }
    account_history_count = count;
    memcpy(account_history, items, count * sizeof(yt_video_t));
    ++account_history_revision;
    for (int i = 0; i < PB_HISTORY_PREVIEW_COUNT; ++i) {
        account_preview_pending[i] = i < count;
        if (account_preview_textures) account_preview_textures[i].clear();
    }
    if (account_history_strip) {
        insert_account_history_cells();
        account_history_strip->UnblockSync();
        account_history_strip->SyncViewSize();
        if (count) account_history_strip->FocusRect(math::v4(0, 0, 1, 1), nullptr);
    }
    update_account_page();
}

void apply_saved_cover(const PbResult &result) {
    if (saved_page != SavedPage::Playlist && saved_page != SavedPage::Downloads) return;
    auto &library = *saved_library;
    const auto index = static_cast<size_t>(result.option);
    const bool active = result.option == -1;
    if (result.generation != library.generation ||
        (active ? !library.download_generation : index >= library.rows.size())) return;
    auto &row = active ? library.active_download : library.rows[index];
    if (!row.cell || strcmp(row.video.video_id, result.video_id)) return;
    int32_t error = 0;
    const auto texture = result.result == 0 ? load_image_surface(result, error) : intrusive_ptr<graph::Surface>();
    row.cover_loaded = texture.get() != nullptr;
    row.cover_failed = !row.cover_loaded;
    indicator(row.cell, "card_busy", false);
    if (row.cover_loaded) {
        auto *image = row.cell->FindChild("card_image");
        image->SetTexture(texture);
        image->Show();
    }
}

void apply_account_banner(const PbResult &result) {
    if (logged_in && account_page && result.generation == account_banner_generation &&
        set_banner_image(account_page->FindChild("account_banner"), result, 856.0f / 138.0f)) {
        account_banner_ready = true;
        account_page->FindChild("account_banner_tap")->SetActivate(true);
    }
}

void apply_account_thumb(const PbResult &result) {
    if (result.result || result.generation != account_history_revision ||
        result.option < 0 || result.option >= PB_HISTORY_PREVIEW_COUNT) return;
    auto *card = account_preview_cards[result.option];
    int32_t error = 0;
    auto texture = load_image_surface(result, error);
    account_preview_textures[result.option] = texture;
    if (card && texture.get()) card->FindChild("account_preview_image")->SetTexture(texture);
}

void pump_account_images() {
    if (!account_page || saved_page != SavedPage::Closed || home_destination != account_destination ||
        channel_visible || media_page() || home_return_until) return;
    if (logged_in && account_banner_image_needed) {
        if (!image_url_usable(account_banner_url)) account_banner_image_needed = false;
        else if (vt_image_submit(PB_ACCOUNT_BANNER, 0, account_banner_generation, nullptr, account_banner_url, nullptr) >= 0)
            account_banner_image_needed = false;
    }
    for (int i = 0; i < account_history_count; ++i) {
        if (!account_preview_cards[i] || !account_preview_pending[i]) continue;
        char url[160];
        snprintf(url, sizeof url, "https://i.ytimg.com/vi/%s/mqdefault.jpg", account_history[i].video_id);
        if (vt_image_submit(PB_ACCOUNT_THUMB, i, account_history_revision, account_history[i].video_id, url, nullptr) < 0) break;
        account_preview_pending[i] = false;
    }
}

} // namespace vt_probe
