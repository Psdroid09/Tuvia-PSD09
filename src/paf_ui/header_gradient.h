/* GPL-3.0-only. Continuous header opacity ramp in one native texture. */
#ifndef VT_HEADER_GRADIENT_H
#define VT_HEADER_GRADIENT_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
int vt_header_gradient_fill(unsigned char *rgba, size_t width, size_t height, size_t stride);
#ifdef __cplusplus
}
#endif
#endif
