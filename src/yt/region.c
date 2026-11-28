/* ViTube — stored hl/gl choice. See region.h. */
#include "yt/region.h"

#include <psp2/apputil.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/system_param.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "log.h"

/* Deliberately short. This is a handheld with a d-pad, and the list only has
 * to cover "the language I read" — YouTube itself falls back sensibly for
 * everything the pair does not pin down. */
static const yt_region_t g_regions[] = {
    { "Deutschland",       "de", "DE" },
    { "\xc3\x96sterreich", "de", "AT" },
    { "Schweiz",           "de", "CH" },
    { "USA",               "en", "US" },
    /* Split literal: a 'b' after \x9f would be read as part of the escape. */
    { "Gro\xc3\x9f" "britannien", "en", "GB" },
    { "France",            "fr", "FR" },
    { "Espa\xc3\xb1\x61",  "es", "ES" },
    { "Italia",            "it", "IT" },
    /* Append only: region.txt stores the choice as its index.
     * YouTube's bare "pt" is Brazilian Portuguese (Portugal is "pt-PT"). */
    { "Brasil",            "pt", "BR" },
    { "台灣",               "zh-TW", "TW" },
    { "香港",               "zh-HK", "HK" },
    { "日本",               "ja", "JP" },
    { "대한민국",            "ko", "KR" },
};
#define REGION_COUNT ((int)(sizeof g_regions / sizeof *g_regions))

static int g_index; /* 0 until yt_region_load() says otherwise */
static const char *g_language;

int yt_region_count(void) { return REGION_COUNT; }

const yt_region_t *yt_region_at(int index) {
    if (index < 0 || index >= REGION_COUNT) index = 0;
    return &g_regions[index];
}

static int region_with_gl(const char *gl) {
    for (int i = 0; i < REGION_COUNT; i++)
        if (strcmp(g_regions[i].gl, gl) == 0) return i;
    return 3; /* USA / en */
}

/* First run, no stored choice: follow the console. Every language the
 * catalogue speaks (strings.c derives the UI language from hl, and
 * age_minutes() in parse.c reads its date words) lands in its home region,
 * so the chrome, the toasts and the content agree from the first launch.
 * Everything else — including a Portugal console, which has no pt-PT region
 * to land in — starts in USA/en. Every failure falls through to en/US: a
 * locale probe must never be able to break a launch. */
static int region_from_console(void) {
    static const struct { int lang; const char *gl; } home[] = {
        { SCE_SYSTEM_PARAM_LANG_GERMAN,        "DE" },
        { SCE_SYSTEM_PARAM_LANG_FRENCH,        "FR" },
        { SCE_SYSTEM_PARAM_LANG_SPANISH,       "ES" },
        { SCE_SYSTEM_PARAM_LANG_ITALIAN,       "IT" },
        { SCE_SYSTEM_PARAM_LANG_PORTUGUESE_BR, "BR" },
        { SCE_SYSTEM_PARAM_LANG_CHINESE_T,     "TW" },
        { SCE_SYSTEM_PARAM_LANG_JAPANESE,      "JP" },
        { SCE_SYSTEM_PARAM_LANG_KOREAN,        "KR" },
    };
    int fallback = region_with_gl("US");
    SceAppUtilInitParam init = {0};
    SceAppUtilBootParam boot = {0};
    int init_ret = sceAppUtilInit(&init, &boot);
    int lang = -1;
    int get_ret = sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &lang);
    if (init_ret == 0) sceAppUtilShutdown();
    if (get_ret < 0) {
        vt_log("region: system language unavailable (init=0x%08X get=0x%08X)",
               (unsigned)init_ret, (unsigned)get_ret);
        return fallback;
    }
    vt_log("region: console language %d", lang);
    for (unsigned i = 0; i < sizeof home / sizeof *home; i++)
        if (home[i].lang == lang) return region_with_gl(home[i].gl);
    return fallback;
}

/* -2: no region.txt; -1: unreadable; otherwise the stored index. */
static long read_stored_region(void) {
    vt_io_lock();
    SceUID fd = sceIoOpen(VITUBE_REGION_PATH, SCE_O_RDONLY, 0);
    char text[16] = {0};
    int have_file = fd >= 0;
    if (have_file) {
        if (sceIoRead(fd, text, sizeof text - 1) <= 0) have_file = 0;
        sceIoClose(fd);
    }
    vt_io_unlock();
    if (!have_file) return -2;
    char *end = text;
    long index = strtol(text, &end, 10);
    return end == text ? -1 : index;
}

int yt_region_stored(void) {
    const long index = read_stored_region();
    return index >= 0 && index < REGION_COUNT ? (int)index : -1;
}

void yt_region_load(void) {
    long index = read_stored_region();
    const int have_file = index != -2;
    if (!have_file) index = region_from_console();
    int selected = (index >= 0 && index < REGION_COUNT) ? (int)index : 3;
    __atomic_store_n(&g_index, selected, __ATOMIC_RELEASE);
    vt_log("region: %s (%s/%s)%s", g_regions[selected].label,
           g_regions[selected].hl, g_regions[selected].gl,
           have_file ? "" : " (from the console, not stored)");
}

int yt_region_index(void) { return __atomic_load_n(&g_index, __ATOMIC_ACQUIRE); }

void yt_region_set_index(int index) {
    if (index < 0 || index >= REGION_COUNT) return;
    __atomic_store_n(&g_index, index, __ATOMIC_RELEASE);
    /* Single digit, same shape as hd.flag — and the same reason the mode is
     * 0777: a file written 0600 in this directory did not survive a relaunch
     * (see store_refresh_token in oauth.c). */
    vt_io_lock();
    sceIoMkdir(VITUBE_DATA_DIR, 0777);
    SceUID fd = sceIoOpen(VITUBE_REGION_PATH,
                          SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd >= 0) {
        char text[16];
        int length = snprintf(text, sizeof text, "%d", index);
        sceIoWrite(fd, text, length);
        sceIoClose(fd);
    }
    vt_io_unlock();
    vt_log("region set: %s (%s/%s)", g_regions[index].label,
           g_regions[index].hl, g_regions[index].gl);
}

void yt_region_set_language(const char *hl) { __atomic_store_n(&g_language, hl, __ATOMIC_RELEASE); }
const char *yt_region_hl(void) {
    const char *hl = __atomic_load_n(&g_language, __ATOMIC_ACQUIRE);
    return hl ? hl : g_regions[yt_region_index()].hl;
}
const char *yt_region_gl(void) { return g_regions[yt_region_index()].gl; }
