/* ViTube — diagnostics logs: ux0:data/Tuvia/log.txt (backend, decoders)
 * and ux0:data/Tuvia/boot.log (native UI). Each run first moves the
 * previous run's file aside (log.prev.txt, boot.prev.log): check that one
 * after a crash. Logging is asynchronous: lines are buffered in memory and
 * a writer thread appends them every 200 ms, so callers never wait on
 * storage. Lines from the last moments before a crash can be missing. */
#ifndef VITUBE_LOG_H
#define VITUBE_LOG_H

#ifdef __cplusplus
extern "C" {
#endif

void vt_log_init(void);            /* starts the writer thread (also lazy) */
void vt_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void vt_log_boot(const char *message); /* one boot.log line */
void vt_log_flush(void);           /* writes everything buffered, now */

/* Global serialization for ALL of this app's ux0: file accesses. Only the
 * log writer takes it for logging; any other code doing sceIo* on ux0:
 * must wrap those calls in this lock — concurrent SceIo traffic was pinned
 * as a real-hardware crash cause on 2026-08-27 (see log.c). */
void vt_io_lock(void);
void vt_io_unlock(void);

/* Diagnostics sink of the decoder packages, defined strongly in log.c so
 * their internal error codes land in this same log instead of the weak no-op
 * they ship with (see log.c). Not meant to be called by app code — use
 * vt_log(). */
void log_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#ifdef __cplusplus
}
#endif

#endif
