/* GPL-3.0-only. Integer-sized modules with a four-module quiet zone. */
#include "yt/share_qr.h"
#include "yt/video_actions.h"
#include "qrcodegen.h"
#include <stdio.h>
#include <string.h>
int yt_share_qr(const char *id, uint8_t *rgba, unsigned width, size_t stride) {
    if (!yt_video_id_valid(id) || !rgba || width < 64 || width > 1024 || stride < width * 4) return -1;
    char url[40]; snprintf(url, sizeof url, "https://youtu.be/%s", id);
    uint8_t temp[qrcodegen_BUFFER_LEN_FOR_VERSION(4)], qr[qrcodegen_BUFFER_LEN_FOR_VERSION(4)];
    if (!qrcodegen_encodeText(url, temp, qr, qrcodegen_Ecc_MEDIUM, 1, 4, qrcodegen_Mask_AUTO, true)) return -1;
    int modules = qrcodegen_getSize(qr), scale = width / (modules + 8);
    if (!scale) return -1;
    int offset = ((int)width - modules * scale) / 2;
    for (unsigned y = 0; y < width; ++y) memset(rgba + y * stride, 255, width * 4);
    for (int y = 0; y < modules; ++y) for (int x = 0; x < modules; ++x) {
        if (!qrcodegen_getModule(qr, x, y)) continue;
        for (int yy = 0; yy < scale; ++yy) for (int xx = 0; xx < scale; ++xx) {
            uint8_t *pixel = rgba + (offset + y * scale + yy) * stride + (offset + x * scale + xx) * 4;
            pixel[0] = pixel[1] = pixel[2] = 0; pixel[3] = 255;
        }
    }
    return 0;
}
