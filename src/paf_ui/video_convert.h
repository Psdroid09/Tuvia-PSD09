/* GPL-3.0-only. NV12 display conversion, independent of PAF allocation. */
#ifndef VT_PAF_VIDEO_CONVERT_H
#define VT_PAF_VIDEO_CONVERT_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Limited-range BT.601 NV12, UV after pitch * texture_height bytes.
 * Copies only visible pixels. Destination padding is left untouched. */
int vt_paf_nv12_rgba(const uint8_t *source, uint32_t pitch,
                     uint32_t texture_height, uint32_t width, uint32_t height,
                     uint8_t *destination, size_t stride);
#ifdef __cplusplus
}
#endif
#endif
