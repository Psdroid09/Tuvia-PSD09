#pragma once
#include <paf.h>
namespace sce { namespace CommonGuiDialog {
enum DIALOG_CB { DIALOG_CB_CANCEL = 3 };
enum REGISTER_ID { REGISTER_ID_TEXT_MESSAGE_1 = 1, REGISTER_ID_SCROLL_VIEW = 9 };
struct Param { static Param s_dialogCancelBusy, s_dialogOk, s_dialogXView; };
struct Dialog {
    static int Show(paf::Plugin *, paf::wstring *, paf::wstring *, Param *,
                    void (*)(int,DIALOG_CB,void *), void *);
    static int Close(int);
    static paf::ui::Widget *GetWidget(int,REGISTER_ID);
};
}}
