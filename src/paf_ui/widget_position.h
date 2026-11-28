/* GPL-3.0-only. Firmware vector-return ABI boundary. */
#ifndef VT_WIDGET_POSITION_H
#define VT_WIDGET_POSITION_H
#include <paf.h>
float vt_widget_center_y(paf::ui::Widget *widget, paf::ui::Widget *reference);
float vt_widget_center_x(paf::ui::Widget *widget, paf::ui::Widget *reference);
float vt_widget_height(paf::ui::Widget *widget);
#endif
