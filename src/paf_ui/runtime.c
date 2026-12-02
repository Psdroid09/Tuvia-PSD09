/* GPL-3.0-only. Keep this C file independent of PAF/C++ constructors. */
#include "paf_ui/runtime.h"
#include <psp2/kernel/clib.h>
#include <psp2/sysmodule.h>
#include <string.h>
#include "log.h"

void vt_paf_log(const char *message) {
    sceClibPrintf("Tuvia: %s\n", message);
    // Buffered: a writer thread appends it to boot.log (see log.c).
    vt_log_boot(message);
}

int vt_paf_load(void) {
    vt_paf_log("Starting native runtime probe 01.00 b1 (network and hardware playback)");
    struct {
        unsigned heap_size;
        int a2, a3, dialog_mode, heap_option1, heap_option2;
    } params = {40 * 1024 * 1024, 0xEA60, 0x40000, 0, 0, 0};
    int result = -1;
    SceSysmoduleOpt opt;
    memset(&opt, 0, sizeof opt);
    opt.result = &result;
    int ret = sceSysmoduleLoadModuleInternalWithArg(
        SCE_SYSMODULE_INTERNAL_PAF, sizeof params, &params, &opt);
    if (ret < 0 || result < 0) {
        sceClibPrintf("Tuvia: PAF load failed 0x%08x / 0x%08x\n", ret, result);
        vt_paf_log("PAF module failed to load; see kernel console for error codes");
        return ret < 0 ? ret : result;
    }
    vt_paf_log("PAF module loaded");
    return 0;
}
