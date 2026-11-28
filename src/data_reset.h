/* Tuvia — "Clear data" from Settings. Confirming writes a marker and quits;
 * the next launch wipes the data folder before anything opens a file in it,
 * so nothing still open (the log, the store) blocks the delete. */
#ifndef VITUBE_DATA_RESET_H
#define VITUBE_DATA_RESET_H

#include "app.h"

#define VITUBE_RESET_FLAG_PATH VITUBE_DATA_DIR "/reset.flag"

#ifdef __cplusplus
extern "C" {
#endif

/* Writes the marker. Returns 0 on success. */
int vt_data_reset_request(void);
/* At startup, before any logging: if the marker exists, deletes the whole
 * data folder. Returns 1 if it wiped the folder, 0 if there was nothing to do,
 * and a negative value if some of it could not be removed. */
int vt_data_reset_apply(void);

#ifdef __cplusplus
}
#endif

#endif
