/* GPL-3.0-only. Public watch URL, encoded locally. */
#ifndef VITUBE_SHARE_QR_H
#define VITUBE_SHARE_QR_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int yt_share_qr(const char *id, uint8_t *rgba, unsigned width, size_t stride);
#ifdef __cplusplus
}
#endif
#endif
