/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 37) */
/* The parameters' functions (the tables: params_data.c) and the knobs' curves, shared with the engine. */
#include "konsequent.h"
#include <math.h>
#include <stdio.h>

const ks_param_t *ks_param_info(int p)
{
    if (p < 0 || p >= KS_NPARAM) return 0;
    return &KS_PARAMS[p];
}

float ks_param_max(int p)
{
    const ks_param_t *i = ks_param_info(p);
    if (!i) return 1;
    return i->kind == PK_CHOICE ? (float)(i->count - 1) : 1.0f;
}

static void hz_text(float hz, char *out, int len)
{
    if (hz < 10.0f) snprintf(out, (size_t)len, "%.2f Hz", hz);
    else if (hz < 1000.0f) snprintf(out, (size_t)len, "%.0f Hz", hz);
    else snprintf(out, (size_t)len, "%.2f kHz", hz / 1000.0f);
}
static void time_text(float s, char *out, int len)
{
    if (s < 0.0095f) snprintf(out, (size_t)len, "%.1f ms", s * 1000.0f);
    else if (s < 1.0f) snprintf(out, (size_t)len, "%.0f ms", s * 1000.0f);
    else snprintf(out, (size_t)len, "%.2f s", s);
}

void ks_value_text(int i, float v, char *out, int len)
{
    const ks_param_t *d = ks_param_info(i);
    if (!d) { snprintf(out, (size_t)len, "?"); return; }
    if (d->kind == PK_CHOICE) {
        int k = (int)lroundf(v); k = k < 0 ? 0 : k >= d->count ? d->count - 1 : k;
        snprintf(out, (size_t)len, "%s", d->choice[k]);
        return;
    }
    if (d->kind == PK_SWITCH) { snprintf(out, (size_t)len, "%s", v > 0.5f ? "ON" : "OFF"); return; }
    if (i >= P_FEG && i < P_AEG + E_COUNT) {
        int e = (i - P_FEG) % E_COUNT;
        if (e == E_A || e == E_D || e == E_R) { time_text(0.001f * powf(10000.0f, v), out, len); return; }
        if (e == E_DELAY || e == E_HOLD) { if (v < 0.001f) snprintf(out, (size_t)len, "0 ms"); else time_text(0.001f * powf(10000.0f, v), out, len); return; }
        if (e == E_S) { snprintf(out, (size_t)len, "%.1f", v * 10.0f); return; }
        if (e == E_KB) { snprintf(out, (size_t)len, "%.2f:1", v * 2.0f); return; }
    }
    if (i < P_FEG) {
        int m = (i - P_MOD1) % M_COUNT;
        if (m == M_RATE) { hz_text(0.1f * powf(1000.0f, v), out, len); return; }
    }
    switch (i) {
    case P_CUTOFF: hz_text(20.0f * powf(1000.0f, v), out, len); return;
    case P_KBTRACK: snprintf(out, (size_t)len, "%.2f:1", v * 2.0f); return;
    case P_O2_FREQ: snprintf(out, (size_t)len, "%+.2f st", (v - 0.5f) * 14.0f); return;
    case P_O2_BEAT: snprintf(out, (size_t)len, "%+.2f Hz", (v - 0.5f) * 7.0f); return;
    case P_FINE: snprintf(out, (size_t)len, "%+.0f ct", (v - 0.5f) * 200.0f); return;
    case P_GL_TIME: time_text(0.001f * powf(10000.0f, v) - 0.001f, out, len); return;
    case P_AR_RATE: snprintf(out, (size_t)len, "%.0f BPM", 2.0f + 278.0f * v); return;
    case P_AR_GATE: case P_AR_SWING: snprintf(out, (size_t)len, "%.0f%%", v * 100.0f); return;
    case P_RV_DECAY: if (v > 0.985f) snprintf(out, (size_t)len, "HOLD"); else time_text(0.4f * powf(100.0f, v / 0.98f), out, len); return;
    case P_RV_TONE: hz_text(1200.0f * powf(15.0f, v), out, len); return;
    case P_MX_O1: case P_MX_SUB: case P_MX_O2: case P_MX_NOISE: case P_MX_FB: case P_RES: case P_DRIVE: case P_VOLUME:
        snprintf(out, (size_t)len, "%.1f", v * 10.0f); return;
    default: break;
    }
    if (d->kind == PK_BIPOLAR) { snprintf(out, (size_t)len, "%+.1f", (v - 0.5f) * 10.0f); return; }
    snprintf(out, (size_t)len, "%.0f%%", v * 100.0f);
}

void ks_param_short(int p, char *out, int len)
{
    if (p < 0 || p >= KS_NPARAM) { snprintf(out, (size_t)len, "?"); return; }
    snprintf(out, (size_t)len, "%s", KS_SHORT[p]);
}
