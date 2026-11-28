/* Host stand-in for src/ui/strings.c: answers in the English base without the
 * language setting (strings.c needs the psp2 file API and the region). Link it
 * together with src/ui/strings_en.c. */
#include "ui/strings.h"

#include <stddef.h>

extern const char *const vt_strings_en[VT_STR_COUNT];

const char *vt_str(VtStringId id) {
    if ((int)id < 0 || id >= VT_STR_COUNT || !vt_strings_en[id]) return "";
    return vt_strings_en[id];
}
