/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* KONSEQUENT 73's REVERB, after the synth (mono in, stereo out): a lush, modulated algorithmic reverb with two spaces,
 * PLATE (a dense figure-eight tank) and CATHEDRAL (a large eight-line feedback network); DECAY (to an endless hold at
 * the top), MODULATE, TONE (the damping inside the tail), MIX. The rest has fixed values set for a bass (a short
 * predelay, a mid size, the lows kept out of the tail); a PITCH shift in the tail and a SWELL are in the engine, off.
 *
 * One fx_t per instance; all its memory taken in fx_new / fx_set_rate (never while rendering). */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct fx fx_t;
typedef struct {
    int rv_on, rv_type, rv_pitch;
    float rv_decay, rv_pre, rv_size, rv_mod, rv_rate, rv_locut, rv_hicut, rv_pmix, rv_swell, rv_mix;
} fx_params_t;

fx_t *fx_new(float sample_rate);
void fx_free(fx_t *f);
void fx_set_rate(fx_t *f, float sample_rate);   /* (clears) */
void fx_clear(fx_t *f);
/* one sample: in the synth's output; out the stereo pair; trig 1 on a note's attack (for SWELL) */
void fx_tick(fx_t *f, const fx_params_t *p, float in, float *l, float *r, int trig);

#ifdef __cplusplus
}
#endif
