/* GPL-3.0-only. Firmware CommonGuiDialog, also used by NetStream/BHBB. */
#ifndef VT_NATIVE_DIALOG_H
#define VT_NATIVE_DIALOG_H
#include <paf.h>
typedef void (*VtDialogClosed)(int result);
typedef void (*VtDialogAction)();
bool vt_dialog_open(paf::Plugin *owner, const char *title, const char *message,
                    VtDialogClosed closed);
/* Result is 1 for Yes, 0 for No/back, and -1 when firmware cannot show it. */
bool vt_dialog_confirm(paf::Plugin *owner, const char *title, const char *message,
                       const char *yes, const char *no, VtDialogClosed closed);
void vt_dialog_message(const char *message);
void vt_dialog_qr(const paf::intrusive_ptr<paf::graph::Surface> &image,
                   const char *code, const char *instructions);
/* Optional QR action. Register before the next update; runs after closing. */
void vt_dialog_action(const char *label, VtDialogAction action);
void vt_dialog_finish(const char *message);
bool vt_dialog_active();
void vt_dialog_close();
void vt_dialog_update();
#endif
