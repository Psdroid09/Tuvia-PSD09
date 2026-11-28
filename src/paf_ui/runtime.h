/* GPL-3.0-only. PAF loader; callable before any PAF import is used. */
#ifndef VITUBE_PAF_RUNTIME_H
#define VITUBE_PAF_RUNTIME_H
#ifdef __cplusplus
extern "C" {
#endif
int vt_paf_load(void);
void vt_paf_log(const char *message);
#ifdef __cplusplus
}
#endif
#endif
