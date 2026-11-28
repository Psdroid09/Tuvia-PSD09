/* GPL-3.0-only. Do not return PAF vectors through the simplified SDK types. */
#include "paf_ui/widget_position.h"
#include <string.h>

// Firmware returns its vector through a hidden first output pointer. The
// component's simplified v4 is a trivial four-float aggregate, so GCC instead
// expects s0-s3 and passes this in r0. The 00.24 core faults inside this export
// with r0=widget, r1=0; its correct native call requires r0=output, r1=widget.
// Keep the correction local, without changing math types used by working UI.
extern "C" void native_position(float *output, paf::ui::Widget *widget, int option,
    paf::ui::Widget *reference, const paf::math::v4 *offset)
    __asm__("_ZN3paf2ui6Widget12GetPosCenterEiPS1_RKNS_4math2v4E");

float vt_widget_center_y(paf::ui::Widget *widget, paf::ui::Widget *reference) {
    if (!widget) return 0;
    alignas(16) float position[4] = {};
    alignas(16) paf::math::v4 offset(0, 0);
    native_position(position, widget, paf::ui::Widget::GET_CURRENT, reference, &offset);
    return position[1];
}

float vt_widget_center_x(paf::ui::Widget *widget, paf::ui::Widget *reference) {
    if (!widget) return 0;
    alignas(16) float position[4] = {};
    alignas(16) paf::math::v4 offset(0, 0);
    native_position(position, widget, paf::ui::Widget::GET_CURRENT, reference, &offset);
    return position[0];
}

float vt_widget_height(paf::ui::Widget *widget) {
    static_assert(sizeof(paf::math::v4) == 4 * sizeof(float), "PAF vector storage mismatch");
    // GetSize returns a pointer. Read its Y component without a vector return.
    const auto *size = widget->GetSize(paf::ui::Widget::GET_CURRENT);
    float height = 0;
    if (size) memcpy(&height, reinterpret_cast<const unsigned char *>(size) + sizeof(float), sizeof height);
    return height;
}
