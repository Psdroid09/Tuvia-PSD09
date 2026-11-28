/* GPL-3.0-only. YouTube TV handoff image for the current OAuth user code. */
#ifndef VITUBE_YT_LOGIN_QR_H
#define VITUBE_YT_LOGIN_QR_H
#include "yt/oauth.h"
/* Optional image; failure must not abort device-code sign-in.
 * On success the caller owns *image (free), containing a bounded PNG. */
int yt_login_qr(const yt_device_auth_t *auth, volatile int *cancel,
                void **image, size_t *image_size);
#endif
