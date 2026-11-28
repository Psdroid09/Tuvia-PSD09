/* GPL-3.0-only. The decoder stays in hardware; PAF receives opaque RGBA. */
#include "paf_ui/video_convert.h"
#include <string.h>
#if defined(__ARM_NEON)
#include <arm_neon.h>

static uint8x8_t channel(int16x8_t luma, int16x8_t u, int16x8_t v,
                        int16_t u_factor, int16_t v_factor) {
    int32x4_t low = vmull_n_s16(vget_low_s16(luma), 298);
    int32x4_t high = vmull_n_s16(vget_high_s16(luma), 298);
    low = vmlal_n_s16(low, vget_low_s16(u), u_factor);
    high = vmlal_n_s16(high, vget_high_s16(u), u_factor);
    low = vmlal_n_s16(low, vget_low_s16(v), v_factor);
    high = vmlal_n_s16(high, vget_high_s16(v), v_factor);
    return vqmovun_s16(vcombine_s16(vqrshrn_n_s32(low, 8), vqrshrn_n_s32(high, 8)));
}
#endif

static uint8_t clamp_channel(int value) {
    if (value < 0) return 0;
    if (value > 255) return 255;
    return (uint8_t)value;
}

int vt_paf_nv12_rgba(const uint8_t *source, uint32_t pitch,
                     uint32_t texture_height, uint32_t width, uint32_t height,
                     uint8_t *destination, size_t stride) {
    if (!source || !destination || !width || !height || width > 1920 || height > 1088 ||
        pitch < ((width + 1u) & ~1u) || texture_height < height ||
        (texture_height & 1u) || stride < width * 4u || stride > 8192)
        return -1;
    const uint8_t *chroma = source + (size_t)pitch * texture_height;
    /* The destination is a PAF texture in uncached memory: the many small
     * NEON stores cost more than the conversion itself. Each row is built in
     * a cached buffer and written out with one bulk copy. */
    static uint8_t row[1920 * 4] __attribute__((aligned(64)));
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t *luma = source + (size_t)y * pitch;
        const uint8_t *uv = chroma + (size_t)(y / 2) * pitch;
        uint8_t *out = row;
        uint32_t x = 0;
#if defined(__ARM_NEON)
        for (; x + 8 <= width; x += 8) {
            uint8x8_t interleaved = vld1_u8(uv + x);
            uint8x8x2_t separated = vuzp_u8(interleaved, interleaved);
            uint8x8_t u_bytes = vzip_u8(separated.val[0], separated.val[0]).val[0];
            uint8x8_t v_bytes = vzip_u8(separated.val[1], separated.val[1]).val[0];
            int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(u_bytes, vdup_n_u8(128)));
            int16x8_t v = vreinterpretq_s16_u16(vsubl_u8(v_bytes, vdup_n_u8(128)));
            int16x8_t c = vreinterpretq_s16_u16(vmovl_u8(vqsub_u8(vld1_u8(luma + x), vdup_n_u8(16))));
            uint8x8x4_t rgba;
            rgba.val[0] = channel(c, u, v, 0, 409);
            rgba.val[1] = channel(c, u, v, -100, -208);
            rgba.val[2] = channel(c, u, v, 516, 0);
            rgba.val[3] = vdup_n_u8(255);
            vst4_u8(out + x * 4, rgba);
        }
#endif
        for (; x < width; ++x) {
            int c = luma[x] > 16 ? luma[x] - 16 : 0;
            int u = uv[x & ~1u] - 128;
            int v = uv[(x & ~1u) + 1] - 128;
            out[x * 4] = clamp_channel((298 * c + 409 * v + 128) >> 8);
            out[x * 4 + 1] = clamp_channel((298 * c - 100 * u - 208 * v + 128) >> 8);
            out[x * 4 + 2] = clamp_channel((298 * c + 516 * u + 128) >> 8);
            out[x * 4 + 3] = 255;
        }
        memcpy(destination + (size_t)y * stride, row, (size_t)width * 4u);
    }
    return 0;
}
