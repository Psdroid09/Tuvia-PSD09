/* GPL-3.0-only. All firmware dialog calls run on the PAF main update. */
#include "paf_ui/native_dialog.h"
#include "paf_ui/runtime.h"
#include <common_gui_dialog.h>
#include <psp2/sysmodule.h>
#include <stdint.h>

namespace {
using namespace sce::CommonGuiDialog;
paf::Plugin *owner;
paf::wstring *strings;
paf::intrusive_ptr<paf::graph::Surface> *qr_image;
VtDialogClosed on_closed;
VtDialogAction on_action;
int slot = -1;
uintptr_t generation;
bool active, pending_open, pending_close, pending_finish, pending_message, busy;
bool qr_mode, pending_qr, pending_action;
bool confirm_mode;
int confirm_result;

void message(const char *text) {
    paf::common::Utf8ToUtf16(text ? text : "", &strings[1]);
}

void dismiss(int instance, DIALOG_CB, void *cookie) {
    // Do not destroy a dialog or reactivate its parent inside its callback.
    if (active && !pending_close && instance == slot && reinterpret_cast<uintptr_t>(cookie) == generation) {
        pending_close = true;
    }
}

void confirm(int32_t, paf::ui::Handler *, paf::ui::Event *event, void *cookie) {
    if (active && confirm_mode && !pending_close && reinterpret_cast<uintptr_t>(cookie) == generation) {
        confirm_result = 1;
        pending_close = true;
    }
    if (event) event->Consume();
}

void decline(int32_t, paf::ui::Handler *, paf::ui::Event *event, void *cookie) {
    if (active && confirm_mode && reinterpret_cast<uintptr_t>(cookie) == generation) pending_close = true;
    if (event) event->Consume();
}

void decide(int32_t, paf::ui::Handler *, paf::ui::Event *event, void *cookie) {
    if (active && qr_mode && !pending_close && on_action && reinterpret_cast<uintptr_t>(cookie) == generation)
        pending_action = true;
    if (event) event->Consume();
}

void close_instance() {
    int previous = slot;
    slot = -1;
    if (previous >= 0) Dialog::Close(previous);
}

void ended(int result) {
    active = pending_open = pending_close = pending_finish = pending_message = false;
    qr_mode = pending_qr = false;
    confirm_mode = false;
    confirm_result = 0;
    pending_action = false; on_action = nullptr;
    if (qr_image) qr_image->clear();
    auto closed = on_closed;
    on_closed = nullptr;
    if (closed) closed(result);
}
}

bool vt_dialog_open(paf::Plugin *plugin, const char *title, const char *text,
                    VtDialogClosed closed) {
    if (active || !plugin ||
        sceSysmoduleIsLoadedInternal(SCE_SYSMODULE_INTERNAL_COMMON_GUI_DIALOG) < 0) return false;
    if (!strings) strings = new paf::wstring[4];
    if (!qr_image) qr_image = new paf::intrusive_ptr<paf::graph::Surface>();
    paf::common::Utf8ToUtf16(title ? title : "", &strings[0]);
    message(text);
    owner = plugin;
    on_closed = closed;
    active = pending_open = busy = true;
    pending_close = pending_finish = pending_message = false;
    qr_mode = pending_qr = false;
    confirm_mode = false;
    confirm_result = 0;
    pending_action = false; on_action = nullptr;
    return true;
}

bool vt_dialog_confirm(paf::Plugin *plugin, const char *title, const char *text,
                       const char *yes, const char *no, VtDialogClosed closed) {
    if (!vt_dialog_open(plugin, title, text, closed)) return false;
    confirm_mode = true;
    busy = false;
    paf::common::Utf8ToUtf16(yes, &strings[2]);
    paf::common::Utf8ToUtf16(no, &strings[3]);
    return true;
}

bool vt_dialog_active() { return active; }
void vt_dialog_close() { if (active) pending_close = true; }
void vt_dialog_message(const char *text) {
    if (active) { message(text); pending_message = true; }
}
void vt_dialog_finish(const char *text) {
    if (active) { message(text); pending_finish = true; }
}

void vt_dialog_qr(const paf::intrusive_ptr<paf::graph::Surface> &image,
                   const char *code, const char *instructions) {
    if (!active || !image.get() || pending_close || pending_finish) return;
    *qr_image = image;
    paf::common::Utf8ToUtf16(code, &strings[2]);
    message(instructions);
    pending_qr = true;
}

void vt_dialog_action(const char *label, VtDialogAction action) {
    if (!active || pending_close || pending_finish) return;
    paf::common::Utf8ToUtf16(label ? label : "", &strings[3]);
    on_action = action;
}

void vt_dialog_update() {
    if (!active) return;
    if (pending_close) { close_instance(); ended(confirm_result); return; }
    if (pending_action) {
        auto callback = on_action;
        close_instance(); ended(0);
        if (callback) callback();
        return;
    }
    if (pending_finish) {
        pending_finish = false;
        qr_mode = pending_qr = false;
        // Use the system OK layout for completion/errors, without a spinner.
        close_instance();
        busy = false;
        pending_open = true;
    } else if (pending_qr) {
        pending_qr = false;
        close_instance();
        qr_mode = true;
        pending_open = true;
    }
    if (pending_open) {
        pending_open = pending_message = false;
        if (!++generation) ++generation;
        const bool uses_view = qr_mode || confirm_mode;
        auto *layout = uses_view ? &Param::s_dialogXView : busy ? &Param::s_dialogCancelBusy : &Param::s_dialogOk;
        slot = Dialog::Show(owner, &strings[0], uses_view ? nullptr : &strings[1], layout,
            dismiss, reinterpret_cast<void *>(generation));
        if (slot < 0) { vt_paf_log("CommonGuiDialog Show failed"); ended(-1); }
        else if (confirm_mode) {
            auto *scroll = Dialog::GetWidget(slot, REGISTER_ID_SCROLL_VIEW);
            auto *box = scroll ? scroll->FindChild("dialog_view_box") : nullptr;
            paf::Plugin::TemplateOpenParam params;
            if (box) owner->TemplateOpen(box, "download_confirm_template", params);
            auto *body = box ? box->FindChild("confirm_body") : nullptr;
            auto *yes = box ? box->FindChild("confirm_yes") : nullptr;
            auto *no = box ? box->FindChild("confirm_no") : nullptr;
            if (!body || !yes || !no) {
                close_instance(); ended(-1); return;
            }
            body->SetString(strings[1]);
            yes->SetString(strings[2]);
            no->SetString(strings[3]);
            auto *cookie = reinterpret_cast<void *>(generation);
            yes->SetEventCallback(paf::ui::ButtonBase::CB_BTN_DECIDE, confirm, cookie);
            no->SetEventCallback(paf::ui::ButtonBase::CB_BTN_DECIDE, decline, cookie);
        } else if (qr_mode) {
            // Same native scroll-view/content-box route as NetStream's detail
            // dialogs. Only QR/text content is supplied; firmware owns the
            // frame, dimmer, scrolling and X button.
            auto *scroll = Dialog::GetWidget(slot, REGISTER_ID_SCROLL_VIEW);
            auto *box = scroll ? scroll->FindChild("dialog_view_box") : nullptr;
            paf::Plugin::TemplateOpenParam params;
            if (box) owner->TemplateOpen(box, on_action ? "share_qr_template" : "login_qr_template", params);
            auto *image = box ? box->FindChild("login_qr_image") : nullptr;
            auto *code = box ? box->FindChild("login_qr_code") : nullptr;
            auto *body = box ? box->FindChild("login_qr_body") : nullptr;
            if (image && code && body) {
                image->SetTexture(*qr_image);
                code->SetString(strings[2]);
                body->SetString(strings[1]);
                auto *button = on_action ? box->FindChild("qr_action") : nullptr;
                if (button) {
                    button->SetString(strings[3]);
                    button->SetEventCallback(paf::ui::ButtonBase::CB_BTN_DECIDE, decide, reinterpret_cast<void *>(generation));
                }
            } else {
                // A missing native view must still allow manual-code sign-in.
                vt_paf_log("Native QR content unavailable; keeping manual sign-in");
                strings[1] = strings[2] + L"\n\n" + strings[1];
                close_instance();
                qr_mode = false;
                pending_open = true;
            }
        }
    } else if (pending_message) {
        pending_message = false;
        auto *scroll = qr_mode ? Dialog::GetWidget(slot, REGISTER_ID_SCROLL_VIEW) : nullptr;
        auto *text = qr_mode ? (scroll ? scroll->FindChild("login_qr_body") : nullptr) :
            Dialog::GetWidget(slot, REGISTER_ID_TEXT_MESSAGE_1);
        if (text) text->SetString(strings[1]);
    }
}
