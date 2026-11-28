#include "paf_ui/widget_position.h"
#include <cassert>
#include <cstdint>
paf::ui::Widget widget, reference;
float expected_y;
int calls;
extern "C" void firmware_position(float *,paf::ui::Widget *,int,
    paf::ui::Widget *,const paf::math::v4 *)
    __asm__("_ZN3paf2ui6Widget12GetPosCenterEiPS1_RKNS_4math2v4E");
extern "C" void firmware_position(float *out,paf::ui::Widget *self,int option,
    paf::ui::Widget *ref,const paf::math::v4 *offset) {
    // Model the native output-first ABI, not the SDK's HFA return declaration.
    assert(self==&widget && ref==&reference && option==paf::ui::Widget::GET_CURRENT);
    assert(reinterpret_cast<uintptr_t>(out)%16==0 && reinterpret_cast<uintptr_t>(offset)%16==0);
    for (float n : offset->data) assert(n==0);
    out[0]=-270;out[1]=expected_y;out[2]=0;out[3]=1;++calls;
}
int main() {
    widget.size.data[1] = 144;
    assert(vt_widget_height(&widget) == 144);
    assert(vt_widget_center_y(nullptr,&reference)==0 && calls==0);
    assert(vt_widget_center_x(nullptr,&reference)==0 && calls==0);
    for (float y : {45.5f,109.5f,-42.25f,2048.0f}) {
        expected_y=y;assert(vt_widget_center_y(&widget,&reference)==y);
    }
    assert(vt_widget_center_x(&widget,&reference)==-270);
    assert(calls==5);
}
