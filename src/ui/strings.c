/* ViTube — which language the catalogue answers in, and where that choice is
 * stored. The catalogue itself is in strings_table.c and strings_<lang>.c. */
#include "ui/strings.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

#include "app.h"
#include "log.h"
#include "yt/region.h"

static VtLangChoice g_choice = VT_LANG_AUTO;

/* AUTO follows the region, because a build answering with English content and
 * German chrome is exactly the inconsistency the region setting introduced.
 * Every language the catalogue speaks is matched on the hl's language part
 * ("pt" and "pt-PT" both read Portuguese); anything else falls back to
 * English, the one language every remaining region can read. */
VtLangChoice vt_lang_for_hl(const char *hl) {
    static const struct { char a, b; VtLangChoice lang; } by_hl[] = {
        { 'd', 'e', VT_LANG_DE }, { 'e', 'n', VT_LANG_EN },
        { 'e', 's', VT_LANG_ES }, { 'p', 't', VT_LANG_PT },
        { 'i', 't', VT_LANG_IT }, { 'f', 'r', VT_LANG_FR }, { 'z', 'h', VT_LANG_ZH_TW },
    };
    /* zh-CN and zh-SG read Simplified; zh-TW, zh-HK and bare zh Traditional. */
    if (hl[0] == 'z' && hl[1] == 'h' && hl[2] == '-' &&
        ((hl[3] == 'C' && hl[4] == 'N') || (hl[3] == 'S' && hl[4] == 'G')))
        return VT_LANG_ZH_CN;
    for (unsigned i = 0; i < sizeof by_hl / sizeof *by_hl; i++)
        if (hl[0] == by_hl[i].a && hl[1] == by_hl[i].b) return by_hl[i].lang;
    return VT_LANG_EN;
}

VtLangChoice vt_lang_effective(void) {
    const VtLangChoice choice = vt_lang_choice();
    const VtLangChoice lang = choice != VT_LANG_AUTO ? choice : vt_lang_for_hl(yt_region_hl());
    return vt_lang_available(lang) ? lang : VT_LANG_EN;
}

const char *vt_str(VtStringId id) {
    const char *s = vt_str_in(vt_lang_effective(), id);
    /* English is the base every key has; blank UI is a worse failure than
     * untranslated UI, and tests/test_strings.c keeps English complete. */
    if (!s) s = vt_str_in(VT_LANG_EN, id);
    return s ? s : "";
}

/* Each language's own name, the one convention every user can find their
 * language under — unlike the current UI language's word for it. */
const char *vt_lang_label(VtLangChoice choice) {
    switch (choice) {
    case VT_LANG_DE: return "Deutsch";
    case VT_LANG_EN: return "English";
    case VT_LANG_ES: return "Espa\xc3\xb1ol";
    case VT_LANG_PT: return "Portugu\xc3\xaas";
    case VT_LANG_IT: return "Italiano";
    case VT_LANG_FR: return "Fran\xc3\xa7\x61is"; /* \x61 = 'a': it would
                                                     * otherwise extend \xa7 */
    case VT_LANG_ZH_TW: return "繁體中文";
    case VT_LANG_ZH_CN: return "简体中文";
    default:         return vt_str(S_LANG_AUTOMATIC);
    }
}

const char *vt_lang_effective_label(void) {
    return vt_lang_label(vt_lang_effective());
}

VtLangChoice vt_lang_choice(void) { return __atomic_load_n(&g_choice, __ATOMIC_ACQUIRE); }

VtLangChoice vt_lang_stored(void) {
    vt_io_lock();
    SceUID fd = sceIoOpen(VITUBE_LANG_PATH, SCE_O_RDONLY, 0);
    char c = '0';
    if (fd >= 0) {
        sceIoRead(fd, &c, 1);
        sceIoClose(fd);
    }
    vt_io_unlock();
    int v = c - '0';
    return (v > 0 && v < VT_LANG_CHOICE_COUNT) ? (VtLangChoice)v : VT_LANG_AUTO;
}

void vt_lang_load(void) {
    __atomic_store_n(&g_choice, vt_lang_stored(), __ATOMIC_RELEASE);
    vt_log("lang: choice=%s effective=%s", vt_lang_code(vt_lang_choice()),
           vt_lang_code(vt_lang_effective()));
}

void vt_lang_set_choice(VtLangChoice choice) {
    if (choice < 0 || choice >= VT_LANG_CHOICE_COUNT) return;
    __atomic_store_n(&g_choice, choice, __ATOMIC_RELEASE);
    /* 0777 for the same reason as oauth.json and hd.flag: a file written 0600
     * in this directory did not survive a relaunch. */
    vt_io_lock();
    sceIoMkdir(VITUBE_DATA_DIR, 0777);
    SceUID fd = sceIoOpen(VITUBE_LANG_PATH,
                          SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd >= 0) {
        char c = (char)('0' + (int)choice);
        sceIoWrite(fd, &c, 1);
        sceIoClose(fd);
    }
    vt_io_unlock();
    vt_log("lang set: choice=%s effective=%s", vt_lang_code(choice),
           vt_lang_code(vt_lang_effective()));
}
