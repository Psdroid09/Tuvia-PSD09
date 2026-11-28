/* GPL-3.0-only. Keep recent Vita plays and account history independent. */
#ifndef VT_PAF_HISTORY_PREVIEW_H
#define VT_PAF_HISTORY_PREVIEW_H

#include "paf_ui/backend.h"
#include <string.h>

struct HistoryPreview {
    struct Snapshot {
        yt_video_t items[PB_HISTORY_PREVIEW_COUNT];
        int count;

        void set(const yt_video_t *videos, int size) {
            count = size < PB_HISTORY_PREVIEW_COUNT ? size : PB_HISTORY_PREVIEW_COUNT;
            memcpy(items, videos, count * sizeof *items);
        }
    };

    Snapshot local, account;
    enum class AccountStatus { Pending, Ready, Failed };
    AccountStatus account_status;

    const Snapshot &visible(bool logged_in) const { return logged_in ? account : local; }

    bool update(const PbResult &result, bool discarded) {
        const bool signed_out = !result.logged_in && account_status != AccountStatus::Pending;
        if (signed_out) {
            account.count = 0;
            account_status = AccountStatus::Pending;
        }
        if (result.kind == PB_INIT || result.kind == PB_LOGOUT || (result.kind == PB_OPEN && !result.result)) {
            local.set(result.recent_history, result.recent_history_count);
            return true;
        }
        if (!discarded && (result.kind == PB_ACCOUNT_HISTORY || result.kind == PB_HISTORY)) {
            if (result.logged_in && (result.kind == PB_ACCOUNT_HISTORY || result.option == PB_HISTORY_FROM_ACCOUNT ||
                result.videos.continuation_source == YT_PAGE_HISTORY)) {
                // Empty refreshes can arrive before YouTube returns the history shelves.
                if (!result.result && result.videos.continuation_source == YT_PAGE_HISTORY) {
                    // The full History view streams later pages itself. Keep a longer
                    // preview until its own refresh finishes collecting the recent cards.
                    if (result.videos.count && (result.kind == PB_ACCOUNT_HISTORY ||
                        result.videos.count >= account.count || !result.videos.continuation[0]))
                        account.set(result.videos.items, result.videos.count);
                    account_status = AccountStatus::Ready;
                } else account_status = AccountStatus::Failed;
                return true;
            }
            if (!result.result && result.kind == PB_HISTORY && result.videos.continuation_source == YT_PAGE_NONE) {
                local.set(result.videos.items, result.videos.count);
                return true;
            }
        }
        return signed_out;
    }
};

#endif
