/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 37) */
#pragma once
#include "konsequent.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { int p; float v; } ks_set_t;            /* a parameter and its value; p -1 ends a list */
typedef struct { const char *name, *category; const ks_set_t *set; } ks_preset_t;
extern const ks_preset_t KS_PRESETS[];
extern const int KS_NPRESETS;
void ks_preset_values(int i, float *out);               /* every parameter's value in factory sound i (KS_NPARAM) */

#ifdef __cplusplus
}
#endif
