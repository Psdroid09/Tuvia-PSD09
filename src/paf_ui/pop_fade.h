/* GPL-3.0-only. Timing curve for a "pop then fade" feedback icon. */
#ifndef VT_POP_FADE_H
#define VT_POP_FADE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct VtPopFade {
    float scale; /* 1.0 = the icon's base size */
    float alpha; /* 0..1 */
} VtPopFade;

enum {
    VT_POP_IN_MS = 140,  /* grows from 60% to full size while fading in */
    VT_POP_HOLD_MS = 500, /* fully shown until this point */
    VT_POP_END_MS = 800   /* fades out and swells slightly until here */
};

/* The icon's state ms milliseconds after it was triggered. Returns 0 once
 * the animation is over (the icon should be hidden), 1 otherwise. */
int vt_pop_fade(float ms, VtPopFade *out);

#ifdef __cplusplus
}
#endif

#endif
