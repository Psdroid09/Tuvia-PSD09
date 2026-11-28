#include "paf_ui/native_dialog.h"
#include <common_gui_dialog.h>
#include <psp2/sysmodule.h>
#include <cassert>
#include <cstring>
using namespace sce::CommonGuiDialog;
Param Param::s_dialogCancelBusy, Param::s_dialogOk, Param::s_dialogXView;
struct {
    int shows, closes, callbacks, result, current, actions;
    bool fail, missing_module, in_callback, missing_view, share, confirmation;
    Param *layout;
    void (*dismiss)(int,DIALOG_CB,void *);
    void *cookie;
    paf::ui::Widget message;
    paf::ui::Widget scroll, box, image, code, body, action;
    paf::ui::Widget yes, no;
} state;
paf::Plugin plugin;
extern "C" void vt_paf_log(const char *) {}
int sceSysmoduleIsLoadedInternal(SceSysmoduleInternalModuleId id) {
    assert(id == SCE_SYSMODULE_INTERNAL_COMMON_GUI_DIALOG);
    return state.missing_module ? -1 : 0;
}
int Dialog::Show(paf::Plugin *owner,paf::wstring *title,paf::wstring *text,
                 Param *param,void(*dismiss)(int,DIALOG_CB,void*),void *data) {
    assert(!state.in_callback && owner == &plugin && *title == L"Sign in" && data);
    ++state.shows;state.layout=param;state.dismiss=dismiss;
    state.cookie=data;
    state.message.text=text ? *text : L"";
    return state.fail ? -1 : (state.current=state.shows);
}
int Dialog::Close(int slot) {
    assert(!state.in_callback && slot==state.current);++state.closes;
    // Reentrant/stale close notification must not dismiss a replacement.
    state.dismiss(slot,DIALOG_CB_CANCEL,state.cookie);return 0;
}
paf::ui::Widget *Dialog::GetWidget(int slot,REGISTER_ID id) {
    assert(slot == state.current);
    if (id == REGISTER_ID_SCROLL_VIEW) return state.missing_view ? nullptr : &state.scroll;
    assert(id == REGISTER_ID_TEXT_MESSAGE_1);
    return &state.message;
}
paf::ui::Widget *paf::ui::Widget::FindChild(paf::IDParam id) {
    if (this==&state.scroll && id.name=="dialog_view_box") return &state.box;
    if (this==&state.box && id.name=="login_qr_image") return &state.image;
    if (this==&state.box && id.name=="login_qr_code") return &state.code;
    if (this==&state.box && id.name=="login_qr_body") return &state.body;
    if (this==&state.box && id.name=="qr_action") return &state.action;
    if (this==&state.box && id.name=="confirm_body") return &state.body;
    if (this==&state.box && id.name=="confirm_yes") return &state.yes;
    if (this==&state.box && id.name=="confirm_no") return &state.no;
    return nullptr;
}
int paf::Plugin::TemplateOpen(paf::ui::Widget *parent, paf::IDParam id, const TemplateOpenParam &) {
    assert(parent==&state.box && id.name==(state.confirmation ? "download_confirm_template" :
        state.share ? "share_qr_template" : "login_qr_template"));return 0;
}
void closed(int result) { assert(!state.in_callback);++state.callbacks;state.result=result; }
void open_browser() { assert(!state.in_callback && !vt_dialog_active() && state.callbacks==1);++state.actions; }
int main(int argc,char **argv) {
    assert(argc==2);
    if (!strcmp(argv[1], "confirmation")) {
        state.confirmation = true;
        for (auto *choice : {&state.no, &state.yes}) {
            assert(vt_dialog_confirm(&plugin, "Sign in", "Stop?", "Yes", "No", closed));
            vt_dialog_update();
            assert(state.layout == &Param::s_dialogXView && state.body.text == L"Stop?");
            assert(state.yes.text == L"Yes" && state.no.text == L"No");
            state.in_callback = true;
            choice->event_cb(0, nullptr, nullptr, state.cookie);
            assert(vt_dialog_active());
            state.in_callback = false;
            vt_dialog_update();
            assert(state.result == (choice == &state.yes ? 1 : 0) && !vt_dialog_active());
        }
        assert(state.callbacks == 2 && state.closes == 2);
        return 0;
    }
    if (!strcmp(argv[1],"missing_module")) {
        state.missing_module=true;
        assert(!vt_dialog_open(&plugin,"Sign in","",closed));assert(!vt_dialog_active());return 0;
    }
    assert(vt_dialog_open(&plugin,"Sign in","",closed));
    assert(vt_dialog_active() && state.shows==0);
    assert(!vt_dialog_open(&plugin,"Duplicate","",closed));
    if (!strcmp(argv[1],"cancel_before_show")) {
        vt_dialog_close();vt_dialog_update();assert(state.shows==0 && state.callbacks==1);
        assert(!vt_dialog_active());return 0;
    }
    if (!strcmp(argv[1],"show_failure")) {
        state.fail=true;vt_dialog_update();assert(state.result==-1 && state.callbacks==1);
        assert(!vt_dialog_active());return 0;
    }
    vt_dialog_update();assert(state.layout==&Param::s_dialogCancelBusy);
    void *first_cookie=state.cookie;
    vt_dialog_message("Open the verification URL. Code ABCD.");vt_dialog_update();
    assert(state.message.text==L"Open the verification URL. Code ABCD.");assert(state.shows==1);
    if (!strcmp(argv[1],"share_action") || !strcmp(argv[1],"share_action_cancel")) {
        state.share=true;
        paf::intrusive_ptr<paf::graph::Surface> image(new paf::graph::Surface);
        vt_dialog_qr(image,"YouTube","Public video URL.");
        vt_dialog_action("Open in browser",open_browser);
        vt_dialog_update();
        assert(state.layout==&Param::s_dialogXView && state.action.text==L"Open in browser");
        assert(state.action.event_cb);
        state.action.event_cb(0,nullptr,nullptr,first_cookie);
        vt_dialog_update();assert(state.actions==0 && vt_dialog_active());
        void *cookie=state.action.event_cookie;
        state.in_callback=true;
        state.action.event_cb(0,nullptr,nullptr,cookie);
        state.action.event_cb(0,nullptr,nullptr,cookie);
        state.in_callback=false;
        assert(state.actions==0 && state.callbacks==0);
        bool cancel=!strcmp(argv[1],"share_action_cancel");
        if(cancel) vt_dialog_close();
        vt_dialog_update();
        assert(!vt_dialog_active() && state.callbacks==1 && state.actions==(cancel?0:1));
        // The same adapter must still open the ordinary login QR, without an action.
        state.share=false;
        assert(vt_dialog_open(&plugin,"Sign in","",closed));
        vt_dialog_qr(image,"LOGIN","Login code only.");vt_dialog_update();
        state.action.event_cb(0,nullptr,nullptr,cookie);vt_dialog_update();
        assert(vt_dialog_active() && state.actions==(cancel?0:1));
        vt_dialog_close();vt_dialog_update();return 0;
    }
    if (!strcmp(argv[1],"qr") || !strcmp(argv[1],"qr_fallback")) {
        paf::intrusive_ptr<paf::graph::Surface> image(new paf::graph::Surface);
        state.missing_view=!strcmp(argv[1],"qr_fallback");
        vt_dialog_qr(image,"ABCD-EFGH","Or open the verification URL.");
        vt_dialog_update();assert(state.callbacks==0);
        if (state.missing_view) {
            vt_dialog_update();assert(state.layout==&Param::s_dialogCancelBusy);
            assert(state.message.text.find(L"ABCD-EFGH")!=paf::wstring::npos);
        } else {
            assert(state.layout==&Param::s_dialogXView);
            assert(state.image.texture.get()==image.get() && state.code.text==L"ABCD-EFGH");
            assert(state.body.text==L"Or open the verification URL.");
        }
        vt_dialog_close();vt_dialog_update();assert(!vt_dialog_active());
        int shows=state.shows;
        vt_dialog_qr(image,"Late code","Late image");vt_dialog_update();assert(state.shows==shows);
        return 0;
    }
    vt_dialog_finish("Signed in successfully.");vt_dialog_update();
    assert(state.layout==&Param::s_dialogOk && state.shows==2 && state.closes==1);
    assert(state.callbacks==0 && vt_dialog_active());
    // Firmware may reuse a slot; a previous generation must still be ignored.
    state.in_callback=true;state.dismiss(state.current,DIALOG_CB_CANCEL,first_cookie);state.in_callback=false;
    vt_dialog_update();assert(vt_dialog_active());
    state.in_callback=true;state.dismiss(2,DIALOG_CB_CANCEL,state.cookie);state.in_callback=false;
    assert(vt_dialog_active() && state.callbacks==0);
    vt_dialog_update();assert(!vt_dialog_active() && state.callbacks==1 && state.result==0);
    vt_dialog_message("Late response");vt_dialog_finish("Late response");vt_dialog_update();
    assert(!vt_dialog_active() && state.shows==2);
    assert(vt_dialog_open(&plugin,"Sign in","",closed));vt_dialog_update();
    vt_dialog_close();vt_dialog_update();assert(state.callbacks==2);
}
