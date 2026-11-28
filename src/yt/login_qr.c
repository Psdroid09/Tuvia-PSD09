/* GPL-3.0-only. Protocol reference: YouTube UWP Innertube/TvSignInClient.cs. */
#include "yt/login_qr.h"
#include "yt/region.h"
#include "net/http.h"
#include <jansson.h>
#include <mbedtls/base64.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define QR_LIMIT (1024u * 1024u)
#define HANDOFF_URL "https://www.youtube.com/youtubei/v1/mdx/handoff"

static uint32_t big32(const unsigned char *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int valid_png(const void *image, size_t size) {
    const unsigned char *p = image;
    if (size < 33 || memcmp(p, "\x89PNG\r\n\x1a\n", 8) ||
        big32(p + 8) != 13 || memcmp(p + 12, "IHDR", 4)) return 0;
    uint32_t w = big32(p + 16), h = big32(p + 20);
    return w >= 21 && w <= 1024 && h == w;
}

int yt_login_qr(const yt_device_auth_t *auth, volatile int *cancel,
                void **image, size_t *image_size) {
    *image = NULL;
    *image_size = 0;
    if (!auth || !auth->user_code[0] || (cancel && *cancel)) return -1;
    json_t *client = json_pack("{ss,ss,ss,ss,ss,ss,ss}",
        "clientName", "TVHTML5", "clientVersion", "7.20251217.19.00",
        "deviceMake", "Samsung", "deviceModel", "SmartTV", "platform", "TV",
        "hl", yt_region_hl(), "gl", yt_region_gl());
    json_t *rapid = json_pack("{ss,ss,ss}",
        "qrPresetStyle", "HANDOFF_QR_LIMITED_PRESET_STYLE_MODERN_BIG_DOTS_INVERT_WITH_YT_LOGO",
        "userCode", auth->user_code, "rapidQrFeature", "RAPID_QR_FEATURE_DEFAULT");
    if (!client || !rapid) { json_decref(client); json_decref(rapid); return -1; }
    json_t *request = json_pack("{s:{so},s:{so}}",
        "context", "client", client, "handoffQrParams", "rapidQrParams", rapid);
    char *body = request ? json_dumps(request, JSON_COMPACT) : NULL;
    json_decref(request);
    if (!body) return -1;
    const char *headers[] = {"User-Agent: Mozilla/5.0 (SMART-TV; Linux; Tizen 6.0)", NULL};
    http_buf_t response = {0}, png = {0};
    long status = 0;
    int ret = http_post(HANDOFF_URL, "application/json", body, strlen(body),
        headers, cancel, &response, &status);
    free(body);
    if (ret < 0 || status != 200 || !response.data || response.len > QR_LIMIT ||
        (cancel && *cancel)) { http_buf_free(&response); return -1; }
    json_t *root = json_loadb(response.data, response.len, 0, NULL);
    http_buf_free(&response);
    json_t *node = json_object_get(root, "rapidQrRenderer");
    node = json_object_get(node, "qrCodeRenderer");
    node = json_object_get(node, "qrCodeImage");
    node = json_array_get(json_object_get(node, "thumbnails"), 0);
    const char *url = json_string_value(json_object_get(node, "url"));
    static const char prefix[] = "data:image/png;base64,";
    if (url && !strncmp(url, prefix, sizeof prefix - 1)) {
        const unsigned char *base64 = (const unsigned char *)url + sizeof prefix - 1;
        size_t length = strlen((const char *)base64), needed = 0;
        ret = mbedtls_base64_decode(NULL, 0, &needed, base64, length);
        if (ret == MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL && needed && needed <= QR_LIMIT) {
            png.data = malloc(needed);
            if (png.data) {
                ret = mbedtls_base64_decode((unsigned char *)png.data, needed, &png.len, base64, length);
                if (ret != 0) http_buf_free(&png);
            }
        }
    } else if (url && !strncmp(url, "https://", 8)) {
        ret = http_get(url, NULL, cancel, &png, &status);
        if (ret < 0 || status != 200) http_buf_free(&png);
    }
    json_decref(root);
    if (!png.data || png.len > QR_LIMIT || (cancel && *cancel) || !valid_png(png.data, png.len)) {
        http_buf_free(&png);
        return -1;
    }
    *image = png.data;
    *image_size = png.len;
    return 0;
}
