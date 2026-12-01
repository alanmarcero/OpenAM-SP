/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* The factory sounds: each INIT with a few parameters changed. */
#include "presets.h"

#define E { -1, 0 }
#define FEG(a, d, s, r) { EF(E_A), a }, { EF(E_D), d }, { EF(E_S), s }, { EF(E_R), r }
#define AEG(a, d, s, r) { EA(E_A), a }, { EA(E_D), d }, { EA(E_S), s }, { EA(E_R), r }

static const ks_set_t S_INIT[] = { E };

/* ------------------------------------------------------------------- BASS --- */
static const ks_set_t S_FOUNDATION[] = {   /* the classic: two saws (one an octave down) and a little sub, the ladder closing */
    { P_MX_O1, 0.56f }, { P_MX_O2, 0.46f }, { P_MX_SUB, 0.3f }, { P_O2_FREQ, 0.503f }, { P_O2_OCT, OCT_16 },
    { P_CUTOFF, 0.4f }, { P_RES, 0.2f }, { P_EGAMT, 0.74f }, { P_DRIVE, 0.22f },
    FEG(0.0f, 0.56f, 0.3f, 0.3f), AEG(0.0f, 0.5f, 0.9f, 0.34f), E };
static const ks_set_t S_GROWL[] = {
    { P_O1_WAVE, 0.45f }, { P_O2_WAVE, 0.33f }, { P_MX_O1, 0.58f }, { P_MX_O2, 0.5f }, { P_MX_SUB, 0.3f },
    { P_O2_BEAT, 0.56f }, { P_MX_FB, 0.4f }, { P_CUTOFF, 0.33f }, { P_RES, 0.36f }, { P_EGAMT, 0.78f },
    { P_DRIVE, 0.55f }, FEG(0.0f, 0.54f, 0.32f, 0.3f), AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_REESE[] = {
    { P_MX_O1, 0.56f }, { P_MX_O2, 0.56f }, { P_O2_BEAT, 0.62f }, { P_O2_OCT, OCT_8 }, { P_MX_SUB, 0.28f },
    { P_CUTOFF, 0.44f }, { P_RES, 0.15f }, { P_EGAMT, 0.6f }, { P_DRIVE, 0.32f }, { P_SLOPE, SL_12 },
    FEG(0.05f, 0.6f, 0.6f, 0.4f), AEG(0.02f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_PLUCKBASS[] = {
    { P_O1_WAVE, 0.62f }, { P_MX_O1, 0.6f }, { P_MX_SUB, 0.32f }, { P_CUTOFF, 0.26f }, { P_RES, 0.44f },
    { P_EGAMT, 0.82f }, { P_DRIVE, 0.2f }, FEG(0.0f, 0.46f, 0.0f, 0.28f), AEG(0.0f, 0.44f, 0.0f, 0.34f), E };
static const ks_set_t S_ACIDLINE[] = {
    { P_O1_WAVE, 1.0f / 3.0f }, { P_MX_O1, 0.62f }, { P_CUTOFF, 0.26f }, { P_RES, 0.62f }, { P_EGAMT, 0.8f },
    { P_DRIVE, 0.48f }, { P_SLOPE, SL_18 }, { P_GL_ON, 1 }, { P_GL_TIME, 0.22f }, { P_GL_LEGATO, 1 }, { P_GL_TYPE, GT_LCT },
    FEG(0.0f, 0.36f, 0.05f, 0.3f), AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_SUBQUAKE[] = {   /* a round sub: the triangle and the sub oscillator under it */
    { P_O1_WAVE, 0.0f }, { P_MX_O1, 0.62f }, { P_MX_SUB, 0.4f }, { P_CUTOFF, 0.4f },
    { P_EGAMT, 0.58f }, { P_DRIVE, 0.22f }, FEG(0.0f, 0.5f, 0.3f, 0.3f), AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_WOBBLE[] = {
    { P_MX_O1, 0.56f }, { P_MX_O2, 0.52f }, { P_O2_WAVE, 0.6f }, { P_MX_SUB, 0.32f }, { P_CUTOFF, 0.26f }, { P_RES, 0.4f },
    { P_DRIVE, 0.5f }, { M1(M_SYNC), 1 }, { M1(M_RATE), 0.55f }, { M1(M_FILTER), 0.92f }, { M1(M_MW), 0.0f },
    { M1(M_SOURCE), SRC_TRI }, AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_FMBASS[] = {
    { P_O1_WAVE, 0.0f }, { P_MX_O1, 0.62f }, { P_MX_SUB, 0.3f }, { P_CUTOFF, 0.34f }, { P_EGAMT, 0.74f }, { P_RES, 0.2f },
    { M1(M_HI), 1 }, { M1(M_RATE), 0.62f }, { M1(M_KBTRK), 0.5f }, { M1(M_FILTER), 0.74f }, { M1(M_MW), 0.0f },
    { M1(M_SOURCE), SRC_TRI }, { M1(M_KBRESET), 1 }, FEG(0.0f, 0.5f, 0.2f, 0.3f), AEG(0.0f, 0.45f, 0.8f, 0.34f), E };

/* ------------------------------------------------------------------- LEAD --- */
static const ks_set_t S_SOLOLEAD[] = {
    { P_MX_O1, 0.55f }, { P_MX_O2, 0.55f }, { P_O2_FREQ, 0.505f }, { P_O2_OCT, OCT_8 }, { P_CUTOFF, 0.48f },
    { P_RES, 0.22f }, { P_EGAMT, 0.66f }, { P_DRIVE, 0.3f }, { P_GL_ON, 1 }, { P_GL_TIME, 0.3f }, { P_GL_LEGATO, 1 },
    { M1(M_PITCH), 0.56f }, { M1(M_RATE), 0.56f }, FEG(0.12f, 0.55f, 0.6f, 0.4f), AEG(0.02f, 0.5f, 1.0f, 0.38f), E };
static const ks_set_t S_SYNCSCREAM[] = {
    { P_SYNC, 1 }, { P_MX_O1, 0.2f }, { P_MX_O2, 0.65f }, { P_O2_OCT, OCT_4 }, { P_CUTOFF, 0.62f }, { P_RES, 0.15f },
    { P_DRIVE, 0.45f }, { M2(M_SOURCE), SRC_EGPGM }, { M2(M_PGM_SRC), PS_FEG }, { M2(M_PITCH), 0.82f },
    { M2(M_PITCH_OSC), PO_OSC2 }, FEG(0.0f, 0.55f, 0.3f, 0.4f), AEG(0.0f, 0.5f, 1.0f, 0.35f),
    { P_GL_ON, 1 }, { P_GL_TIME, 0.2f }, { M1(M_PITCH), 0.56f }, E };
static const ks_set_t S_SQUARELEAD[] = {
    { P_O1_WAVE, 0.67f }, { P_O2_WAVE, 0.82f }, { P_MX_O1, 0.5f }, { P_MX_O2, 0.45f }, { P_O2_OCT, OCT_4 },
    { P_O2_FREQ, 0.501f }, { P_CUTOFF, 0.55f }, { P_RES, 0.12f }, { P_EGAMT, 0.6f },
    { M1(M_PITCH), 0.56f }, FEG(0.05f, 0.5f, 0.6f, 0.35f), AEG(0.01f, 0.5f, 1.0f, 0.35f), E };
static const ks_set_t S_DUOFIFTH[] = {
    { P_DUO, 1 }, { P_KBCTRL, KC_HI }, { P_MX_O1, 0.55f }, { P_MX_O2, 0.55f }, { P_O2_WAVE, 0.55f }, { P_CUTOFF, 0.5f },
    { P_RES, 0.18f }, { P_EGAMT, 0.62f }, { P_DRIVE, 0.25f }, { P_GL_ON, 1 }, { P_GL_TIME, 0.28f },
    FEG(0.02f, 0.55f, 0.55f, 0.4f), AEG(0.01f, 0.5f, 1.0f, 0.4f), E };
static const ks_set_t S_WHISTLE[] = {
    { P_MX_O1, 0.0f }, { P_ON_O1, 0 }, { P_RES, 0.82f }, { P_CUTOFF, 0.42f }, { P_KBTRACK, 0.5f }, { P_SLOPE, SL_24 },
    { M1(M_PITCH), 0.0f }, { M1(M_FILTER), 0.53f }, { M1(M_RATE), 0.56f }, AEG(0.08f, 0.5f, 1.0f, 0.4f), E };
static const ks_set_t S_FEEDBACKLEAD[] = {
    { P_MX_O1, 0.6f }, { P_MX_O2, 0.5f }, { P_O2_FREQ, 0.506f }, { P_MX_FB, 0.62f }, { P_CUTOFF, 0.5f }, { P_RES, 0.3f },
    { P_EGAMT, 0.65f }, { P_DRIVE, 0.55f }, { M1(M_PITCH), 0.56f }, FEG(0.02f, 0.5f, 0.5f, 0.4f),
    AEG(0.01f, 0.5f, 1.0f, 0.35f), E };

/* -------------------------------------------------------------------- PAD --- */
static const ks_set_t S_SLOWBLOOM[] = {
    { P_MX_O1, 0.55f }, { P_MX_O2, 0.55f }, { P_O2_BEAT, 0.545f }, { P_O1_WAVE, 0.2f }, { P_CUTOFF, 0.32f },
    { P_RES, 0.2f }, { P_EGAMT, 0.7f }, FEG(0.72f, 0.7f, 0.5f, 0.68f), AEG(0.62f, 0.6f, 1.0f, 0.7f),
    { M2(M_SOURCE), SRC_TRI }, { M2(M_RATE), 0.3f }, { M2(M_DEST), MD_WBOTH }, { M2(M_AMT), 0.7f }, E };
static const ks_set_t S_DRONEFIELD[] = {
    { P_DUO, 1 }, { P_KBCTRL, KC_OFF }, { P_O2_FREQ, 0.5f }, { P_MX_O1, 0.5f }, { P_MX_O2, 0.5f }, { P_MX_NOISE, 0.15f },
    { P_CUTOFF, 0.4f }, { P_RES, 0.35f }, { M2(M_SOURCE), SRC_SH }, { M2(M_RATE), 0.38f }, { M2(M_FILTER), 0.62f },
    AEG(0.6f, 0.6f, 1.0f, 0.72f), FEG(0.5f, 0.6f, 0.6f, 0.6f), { P_EGAMT, 0.6f }, E };
static const ks_set_t S_LOOPSTRINGS[] = {
    { P_MX_O1, 0.55f }, { P_MX_O2, 0.55f }, { P_O2_FREQ, 0.504f }, { P_CUTOFF, 0.4f }, { P_EGAMT, 0.66f },
    { EF(E_LOOP), 1 }, FEG(0.55f, 0.6f, 0.4f, 0.6f), AEG(0.5f, 0.6f, 1.0f, 0.66f), { M1(M_PITCH), 0.53f }, E };

/* ------------------------------------------------------------------- KEYS --- */
static const ks_set_t S_CLAVI[] = {
    { P_O1_WAVE, 0.85f }, { P_MX_O1, 0.6f }, { P_CUTOFF, 0.38f }, { P_RES, 0.25f }, { P_EGAMT, 0.75f }, { P_KBTRACK, 0.6f },
    FEG(0.0f, 0.33f, 0.1f, 0.3f), AEG(0.0f, 0.45f, 0.0f, 0.3f), { EF(E_VEL), 0.8f }, { EA(E_VEL), 0.6f }, E };
static const ks_set_t S_BELLTONE[] = {
    { P_O1_WAVE, 0.0f }, { P_O2_WAVE, 0.0f }, { P_SYNC, 0 }, { P_O2_OCT, OCT_2 }, { P_O2_FREQ, 0.5f + 3.86f / 14.0f },
    { P_MX_O1, 0.5f }, { P_MX_O2, 0.4f }, { P_CUTOFF, 0.7f }, { P_EGAMT, 0.6f }, FEG(0.0f, 0.55f, 0.0f, 0.55f),
    AEG(0.0f, 0.62f, 0.0f, 0.62f), E };
static const ks_set_t S_ORGANDUO[] = {
    { P_DUO, 1 }, { P_KBCTRL, KC_HI }, { P_O1_WAVE, 0.08f }, { P_O2_WAVE, 0.08f }, { P_MX_O1, 0.5f }, { P_MX_O2, 0.5f },
    { P_MX_SUB, 0.25f }, { P_CUTOFF, 0.62f }, AEG(0.0f, 0.4f, 1.0f, 0.18f), E };

/* -------------------------------------------------------------------- ARP --- */
static const ks_set_t S_ARPPULSE[] = {
    { P_AR_ON, 1 }, { P_AR_LATCH, 1 }, { P_AR_RANGE, 3 }, { P_AR_DIV, DV_16 }, { P_O1_WAVE, 0.7f }, { P_MX_O1, 0.6f },
    { P_MX_SUB, 0.35f }, { P_CUTOFF, 0.3f }, { P_RES, 0.4f }, { P_EGAMT, 0.74f }, { P_DRIVE, 0.3f },
    FEG(0.0f, 0.32f, 0.1f, 0.28f), AEG(0.0f, 0.4f, 0.3f, 0.3f), E };
static const ks_set_t S_BOUNCE[] = {
    { P_AR_ON, 1 }, { P_AR_LATCH, 1 }, { P_AR_BF, 1 }, { P_AR_RANGE, 4 }, { P_AR_DIV, DV_16 }, { P_AR_INVERT, 1 }, { P_MX_O1, 0.6f },
    { P_MX_O2, 0.4f }, { P_O2_OCT, OCT_4 }, { P_CUTOFF, 0.42f }, { P_RES, 0.3f }, { P_EGAMT, 0.7f },
    FEG(0.0f, 0.34f, 0.15f, 0.3f), AEG(0.0f, 0.4f, 0.2f, 0.3f), E };
static const ks_set_t S_ENVTRAIN[] = {   /* the envelopes synced to the clock: a rhythmic filter */
    { P_MX_O1, 0.6f }, { P_MX_O2, 0.55f }, { P_O2_FREQ, 0.505f }, { P_CUTOFF, 0.25f }, { P_RES, 0.45f }, { P_EGAMT, 0.8f },
    { EF(E_SYNC), 1 }, { EF(E_DIV), DV_16 }, { EF(E_LOOP), 1 }, FEG(0.0f, 0.3f, 0.0f, 0.25f), AEG(0.02f, 0.5f, 1.0f, 0.4f),
    { P_DRIVE, 0.35f }, E };

/* --------------------------------------------------------------------- FX --- */
static const ks_set_t S_LASER[] = {
    { P_MX_O1, 0.6f }, { P_O1_WAVE, 0.0f }, { M1(M_SOURCE), SRC_EGPGM }, { M1(M_PGM_SRC), PS_FEG }, { M1(M_PITCH), 0.95f },
    { M1(M_MW), 0.0f }, { P_CUTOFF, 0.8f }, FEG(0.0f, 0.42f, 0.0f, 0.4f), AEG(0.0f, 0.45f, 0.0f, 0.4f), E };
static const ks_set_t S_COMPUTER[] = {
    { P_MX_O1, 0.55f }, { P_O1_WAVE, 0.5f }, { P_CUTOFF, 0.45f }, { P_RES, 0.6f }, { M1(M_SOURCE), SRC_SH },
    { M1(M_RATE), 0.62f }, { M1(M_PITCH), 0.7f }, { M1(M_FILTER), 0.7f }, { M1(M_MW), 0.0f },
    AEG(0.0f, 0.5f, 1.0f, 0.3f), E };
static const ks_set_t S_CHAOS[] = {
    { P_MX_O1, 0.65f }, { P_MX_O2, 0.65f }, { P_SYNC, 1 }, { P_O2_OCT, OCT_2 }, { P_MX_FB, 0.85f }, { P_DRIVE, 0.85f },
    { P_CUTOFF, 0.55f }, { P_RES, 0.5f }, { M2(M_SOURCE), SRC_TRI }, { M2(M_HI), 1 }, { M2(M_RATE), 0.55f },
    { M2(M_PITCH), 0.75f }, { M2(M_PITCH_OSC), PO_OSC2 }, AEG(0.0f, 0.5f, 1.0f, 0.4f), E };
static const ks_set_t S_SURF[] = {
    { P_ON_O1, 0 }, { P_MX_NOISE, 0.6f }, { P_CUTOFF, 0.45f }, { P_RES, 0.3f }, { M1(M_SOURCE), SRC_TRI },
    { M1(M_RATE), 0.2f }, { M1(M_FILTER), 0.8f }, { M1(M_MW), 0.0f }, { M2(M_RATE), 0.17f }, { M2(M_DEST), MD_VCA },
    { M2(M_AMT), 0.75f }, AEG(0.6f, 0.5f, 1.0f, 0.7f), E };

/* ----------------------------------------------------------------- PERC --- */
static const ks_set_t S_KICK[] = {
    { P_O1_WAVE, 0.0f }, { P_ON_O1, 0 }, { P_RES, 0.88f }, { P_CUTOFF, 0.18f }, { P_EGAMT, 0.75f }, { P_KBTRACK, 0.5f },
    FEG(0.0f, 0.3f, 0.0f, 0.3f), AEG(0.0f, 0.45f, 0.0f, 0.4f), { P_DRIVE, 0.4f }, E };
static const ks_set_t S_SNARE[] = {
    { P_O1_WAVE, 0.0f }, { P_MX_O1, 0.45f }, { P_MX_NOISE, 0.7f }, { P_CUTOFF, 0.7f }, { P_EGAMT, 0.6f },
    FEG(0.0f, 0.28f, 0.0f, 0.28f), AEG(0.0f, 0.36f, 0.0f, 0.36f), { P_DRIVE, 0.45f }, E };


/* ------------------------------------------------------------- more of each --- */
static const ks_set_t S_DEEPPULSE[] = {   /* a round bass from the narrow pulse, the 12 dB slope */
    { P_O1_WAVE, 0.86f }, { P_MX_O1, 0.62f }, { P_MX_SUB, 0.32f }, { P_SLOPE, SL_12 }, { P_CUTOFF, 0.36f }, { P_RES, 0.18f },
    { P_EGAMT, 0.7f }, FEG(0.0f, 0.54f, 0.28f, 0.3f), AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_DUOBASS[] = {   /* DUO: the low key and a held drone fifth */
    { P_DUO, 1 }, { P_KBCTRL, KC_HI }, { P_MX_O1, 0.58f }, { P_MX_O2, 0.46f }, { P_O2_OCT, OCT_16 }, { P_MX_SUB, 0.26f },
    { P_CUTOFF, 0.35f }, { P_RES, 0.24f }, { P_EGAMT, 0.72f }, { P_DRIVE, 0.36f }, FEG(0.0f, 0.56f, 0.3f, 0.3f),
    AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_RUBBER[] = {
    { P_O1_WAVE, 0.15f }, { P_MX_O1, 0.64f }, { P_MX_SUB, 0.26f }, { P_CUTOFF, 0.3f }, { P_RES, 0.5f }, { P_EGAMT, 0.76f },
    { P_GL_ON, 1 }, { P_GL_TIME, 0.25f }, { P_GL_TYPE, GT_EXP }, FEG(0.0f, 0.5f, 0.22f, 0.3f), AEG(0.0f, 0.45f, 0.9f, 0.34f), E };
static const ks_set_t S_DRIVENLEAD[] = {
    { P_MX_O1, 0.7f }, { P_MX_O2, 0.65f }, { P_O2_FREQ, 0.5f + 5.0f / 14.0f }, { P_CUTOFF, 0.52f }, { P_RES, 0.3f },
    { P_DRIVE, 0.75f }, { P_EGAMT, 0.62f }, { P_GL_ON, 1 }, { P_GL_TIME, 0.22f }, { M1(M_PITCH), 0.56f },
    FEG(0.02f, 0.5f, 0.55f, 0.4f), AEG(0.01f, 0.5f, 1.0f, 0.36f), E };
static const ks_set_t S_PORTAMENTO[] = {
    { P_O1_WAVE, 0.67f }, { P_MX_O1, 0.6f }, { P_MX_O2, 0.4f }, { P_O2_OCT, OCT_4 }, { P_CUTOFF, 0.5f }, { P_RES, 0.2f },
    { P_GL_ON, 1 }, { P_GL_TIME, 0.45f }, { P_GL_TYPE, GT_LCT }, { M1(M_PITCH), 0.57f }, FEG(0.05f, 0.5f, 0.6f, 0.4f),
    AEG(0.02f, 0.5f, 1.0f, 0.45f), E };
static const ks_set_t S_VOWEL[] = {   /* the filter swept by MOD 2's triangle, slowly, with resonance */
    { P_MX_O1, 0.6f }, { P_MX_O2, 0.6f }, { P_O2_FREQ, 0.505f }, { P_CUTOFF, 0.38f }, { P_RES, 0.62f }, { P_SLOPE, SL_12 },
    { M2(M_RATE), 0.38f }, { M2(M_FILTER), 0.7f }, AEG(0.08f, 0.5f, 1.0f, 0.5f), E };
static const ks_set_t S_GLASSDUO[] = {
    { P_DUO, 1 }, { P_KBCTRL, KC_HI }, { P_O1_WAVE, 0.0f }, { P_O2_WAVE, 0.0f }, { P_O2_OCT, OCT_4 }, { P_MX_O1, 0.5f },
    { P_MX_O2, 0.5f }, { P_CUTOFF, 0.62f }, { P_EGAMT, 0.55f }, FEG(0.3f, 0.6f, 0.5f, 0.6f), AEG(0.35f, 0.6f, 0.9f, 0.66f),
    { M1(M_PITCH), 0.53f }, E };
static const ks_set_t S_TREMKEYS[] = {
    { P_O1_WAVE, 0.25f }, { P_MX_O1, 0.6f }, { P_MX_SUB, 0.3f }, { P_CUTOFF, 0.5f }, { P_EGAMT, 0.6f },
    { M2(M_RATE), 0.5f }, { M2(M_DEST), MD_VCA }, { M2(M_AMT), 0.72f }, FEG(0.0f, 0.5f, 0.3f, 0.45f),
    AEG(0.0f, 0.55f, 0.6f, 0.45f), E };
static const ks_set_t S_SEQRUN[] = {   /* the sequencer's pattern, a short pluck */
    { P_AR_ON, 1 }, { P_AR_LATCH, 1 }, { P_AR_PATTERN, AP_ORDER }, { P_AR_RANGE, 3 }, { P_AR_DIV, DV_16 },
    { P_MX_O1, 0.6f }, { P_MX_O2, 0.5f }, { P_O2_FREQ, 0.505f }, { P_CUTOFF, 0.28f }, { P_RES, 0.5f }, { P_EGAMT, 0.75f },
    FEG(0.0f, 0.3f, 0.05f, 0.28f), AEG(0.0f, 0.38f, 0.2f, 0.28f), { P_DRIVE, 0.3f }, E };
static const ks_set_t S_GATEDPAD[] = {   /* the amp EG synced and looping: a pad that pulses on the tempo */
    { P_MX_O1, 0.55f }, { P_MX_O2, 0.55f }, { P_O2_BEAT, 0.55f }, { P_CUTOFF, 0.42f }, { P_RES, 0.2f },
    { EA(E_SYNC), 1 }, { EA(E_LOOP), 1 }, { EA(E_DIV), DV_8 }, AEG(0.05f, 0.4f, 0.3f, 0.3f), E };
static const ks_set_t S_ZAP[] = {
    { P_O1_WAVE, 0.4f }, { P_MX_O1, 0.6f }, { P_CUTOFF, 0.6f }, { P_RES, 0.5f }, { M1(M_SOURCE), SRC_EGPGM },
    { M1(M_PGM_SRC), PS_AEG }, { M1(M_PITCH), 0.9f }, { M1(M_MW), 0.0f }, AEG(0.0f, 0.3f, 0.0f, 0.3f), E };
static const ks_set_t S_HIHAT[] = {
    { P_ON_O1, 0 }, { P_MX_NOISE, 0.8f }, { P_CUTOFF, 0.9f }, { P_SLOPE, SL_6 }, AEG(0.0f, 0.2f, 0.0f, 0.2f), E };

/* ------------------------------------------------------------ the core: basses --- */
static const ks_set_t S_MOOGFAT[] = {   /* a saw and a square a few cents apart, a little sub, the mixer warm into the ladder */
    { P_O1_WAVE, 1.0f / 3.0f }, { P_O2_WAVE, 2.0f / 3.0f }, { P_O2_FREQ, 0.503f },
    { P_MX_O1, 0.58f }, { P_MX_O2, 0.5f }, { P_MX_SUB, 0.32f }, { P_CUTOFF, 0.42f }, { P_RES, 0.2f }, { P_EGAMT, 0.76f },
    { P_DRIVE, 0.28f }, { P_KBTRACK, 0.5f }, FEG(0.0f, 0.56f, 0.3f, 0.3f), AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_SUBPRESSURE[] = {   /* a clean, round sub: the triangle and the sub oscillator, the filter half open */
    { P_O1_WAVE, 0.08f }, { P_MX_O1, 0.62f }, { P_MX_SUB, 0.4f }, { P_CUTOFF, 0.5f }, { P_RES, 0.05f },
    { P_EGAMT, 0.58f }, { P_DRIVE, 0.1f }, FEG(0.0f, 0.5f, 0.4f, 0.3f), AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_PUNCHFUNK[] = {   /* a snappy pulse with legato glide */
    { P_O1_WAVE, 0.78f }, { P_MX_O1, 0.62f }, { P_MX_SUB, 0.26f }, { P_CUTOFF, 0.34f }, { P_RES, 0.34f }, { P_EGAMT, 0.82f },
    { P_DRIVE, 0.26f }, { P_GL_ON, 1 }, { P_GL_LEGATO, 1 }, { P_GL_TIME, 0.2f }, { EF(E_VEL), 0.7f },
    FEG(0.0f, 0.48f, 0.2f, 0.25f), AEG(0.0f, 0.42f, 0.7f, 0.34f), E };
static const ks_set_t S_DIRTYGROWL[] = {   /* feedback into the mixer, MULTIDRIVE high: a bass with teeth */
    { P_MX_O1, 0.6f }, { P_MX_O2, 0.52f }, { P_O2_BEAT, 0.56f }, { P_MX_SUB, 0.28f }, { P_MX_FB, 0.5f },
    { P_CUTOFF, 0.37f }, { P_RES, 0.3f }, { P_EGAMT, 0.76f }, { P_DRIVE, 0.54f }, FEG(0.0f, 0.54f, 0.32f, 0.28f),
    AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_DEEPHOUSE[] = {
    { P_O1_WAVE, 2.0f / 3.0f }, { P_MX_O1, 0.62f }, { P_MX_SUB, 0.3f }, { P_CUTOFF, 0.34f }, { P_RES, 0.3f }, { P_EGAMT, 0.72f },
    { P_SLOPE, SL_24 }, { P_DRIVE, 0.2f }, FEG(0.0f, 0.5f, 0.22f, 0.3f), AEG(0.0f, 0.44f, 0.6f, 0.34f), E };
static const ks_set_t S_ROOT12[] = {   /* one saw and the sub through the 12 dB slope: open, woody */
    { P_MX_O1, 0.62f }, { P_MX_SUB, 0.3f }, { P_SLOPE, SL_12 }, { P_CUTOFF, 0.34f }, { P_RES, 0.15f }, { P_EGAMT, 0.7f },
    { P_DRIVE, 0.22f }, FEG(0.0f, 0.56f, 0.32f, 0.3f), AEG(0.0f, 0.5f, 1.0f, 0.34f), E };
static const ks_set_t S_DUBBASS[] = {   /* round, a dark plate behind it */
    { P_O1_WAVE, 0.15f }, { P_MX_O1, 0.62f }, { P_MX_SUB, 0.34f }, { P_CUTOFF, 0.42f }, { P_RES, 0.2f }, { P_EGAMT, 0.64f },
    { P_RV_ON, 1 }, { P_RV_DECAY, 0.4f }, { P_RV_TONE, 0.3f }, { P_RV_MIX, 0.2f }, FEG(0.0f, 0.54f, 0.3f, 0.3f), AEG(0.0f, 0.5f, 1.0f, 0.34f), E };

/* ------------------------------------------------------------ with the effects --- */
static const ks_set_t S_SPACELEAD[] = {
    { P_MX_O1, 0.6f }, { P_MX_O2, 0.55f }, { P_O2_FREQ, 0.506f }, { P_CUTOFF, 0.5f }, { P_RES, 0.25f }, { P_EGAMT, 0.62f },
    { P_GL_ON, 1 }, { P_GL_TIME, 0.25f }, { M1(M_PITCH), 0.56f }, { P_RV_ON, 1 }, { P_RV_DECAY, 0.62f }, { P_RV_MIX, 0.3f },
    FEG(0.02f, 0.5f, 0.55f, 0.4f), AEG(0.01f, 0.5f, 1.0f, 0.4f), E };
static const ks_set_t S_SHIMMER[] = {   /* a drone into the cathedral */
    { P_DUO, 1 }, { P_KBCTRL, KC_HI }, { P_O1_WAVE, 0.1f }, { P_O2_WAVE, 0.2f }, { P_MX_O1, 0.5f }, { P_MX_O2, 0.5f },
    { P_CUTOFF, 0.5f }, { P_RES, 0.15f }, { P_RV_ON, 1 }, { P_RV_TYPE, RV_CATHEDRAL }, { P_RV_DECAY, 0.8f },
    { P_RV_MIX, 0.5f }, { P_RV_MOD, 0.5f },
    AEG(0.55f, 0.6f, 1.0f, 0.7f), E };
static const ks_set_t S_PLATEKEYS[] = {
    { P_O1_WAVE, 0.3f }, { P_MX_O1, 0.6f }, { P_MX_SUB, 0.25f }, { P_CUTOFF, 0.45f }, { P_EGAMT, 0.66f }, { P_RV_ON, 1 },
    { P_RV_DECAY, 0.45f }, { P_RV_MIX, 0.28f }, FEG(0.0f, 0.45f, 0.25f, 0.4f), AEG(0.0f, 0.55f, 0.4f, 0.45f), E };
static const ks_set_t S_FROZEN[] = {   /* DECAY at HOLD: play, and the space stays */
    { P_O1_WAVE, 0.0f }, { P_MX_O1, 0.55f }, { P_MX_O2, 0.4f }, { P_O2_OCT, OCT_4 }, { P_CUTOFF, 0.55f }, { P_RV_ON, 1 },
    { P_RV_TYPE, RV_CATHEDRAL }, { P_RV_DECAY, 1.0f }, { P_RV_MIX, 0.55f }, { P_RV_TONE, 0.45f },
    AEG(0.2f, 0.5f, 1.0f, 0.5f), E };

#define P_(n, c, s) { n, c, s }
const ks_preset_t KS_PRESETS[] = {
    P_("INIT", "INIT", S_INIT),
    P_("FOUNDATION", "BASS", S_FOUNDATION), P_("GROWL", "BASS", S_GROWL), P_("WIDE REESE", "BASS", S_REESE),
    P_("PLUCK BASS", "BASS", S_PLUCKBASS), P_("ACID LINE", "BASS", S_ACIDLINE), P_("SUB QUAKE", "BASS", S_SUBQUAKE),
    P_("WOBBLE 1/4", "BASS", S_WOBBLE), P_("AUDIO RATE", "BASS", S_FMBASS),
    P_("SOLO LEAD", "LEAD", S_SOLOLEAD), P_("SYNC SCREAM", "LEAD", S_SYNCSCREAM), P_("SQUARE LEAD", "LEAD", S_SQUARELEAD),
    P_("DUO FIFTHS", "LEAD", S_DUOFIFTH), P_("WHISTLE", "LEAD", S_WHISTLE), P_("FEEDBACK LEAD", "LEAD", S_FEEDBACKLEAD),
    P_("SLOW BLOOM", "PAD", S_SLOWBLOOM), P_("DRONE FIELD", "PAD", S_DRONEFIELD), P_("LOOP STRINGS", "PAD", S_LOOPSTRINGS),
    P_("CLAVI", "KEYS", S_CLAVI), P_("BELL TONE", "KEYS", S_BELLTONE), P_("ORGAN DUO", "KEYS", S_ORGANDUO),
    P_("ARP PULSE", "ARP", S_ARPPULSE), P_("BOUNCE", "ARP", S_BOUNCE), P_("ENV TRAIN", "ARP", S_ENVTRAIN),
    P_("LASER", "FX", S_LASER), P_("COMPUTER", "FX", S_COMPUTER), P_("CHAOS", "FX", S_CHAOS), P_("SURF", "FX", S_SURF),
    P_("FILTER KICK", "PERC", S_KICK), P_("NOISE SNARE", "PERC", S_SNARE),
    P_("DEEP PULSE", "BASS", S_DEEPPULSE), P_("DUO BASS", "BASS", S_DUOBASS), P_("RUBBER", "BASS", S_RUBBER),
    P_("DRIVEN LEAD", "LEAD", S_DRIVENLEAD), P_("PORTAMENTO", "LEAD", S_PORTAMENTO), P_("VOWEL", "PAD", S_VOWEL),
    P_("GLASS DUO", "KEYS", S_GLASSDUO), P_("TREMOLO KEYS", "KEYS", S_TREMKEYS), P_("SEQ RUN", "ARP", S_SEQRUN),
    P_("GATED PAD", "ARP", S_GATEDPAD), P_("ZAP", "FX", S_ZAP), P_("NOISE HAT", "PERC", S_HIHAT),
    P_("FETTES BRETT", "BASS", S_MOOGFAT), P_("SUB PRESSURE", "BASS", S_SUBPRESSURE), P_("PUNCH FUNK", "BASS", S_PUNCHFUNK),
    P_("DIRTY GROWL", "BASS", S_DIRTYGROWL), P_("DEEP HOUSE", "BASS", S_DEEPHOUSE), P_("ROOT 12", "BASS", S_ROOT12),
    P_("DUB BASS", "BASS", S_DUBBASS), P_("SPACE LEAD", "LEAD", S_SPACELEAD), P_("SHIMMER", "PAD", S_SHIMMER),
    P_("PLATE KEYS", "KEYS", S_PLATEKEYS), P_("FROZEN", "FX", S_FROZEN),
};
const int KS_NPRESETS = (int)(sizeof KS_PRESETS / sizeof KS_PRESETS[0]);

void ks_preset_values(int i, float *out)
{
    for (int p = 0; p < KS_NPARAM; p++) out[p] = KS_PARAMS[p].def;
    if (i < 0 || i >= KS_NPRESETS) return;
    for (const ks_set_t *s = KS_PRESETS[i].set; s->p >= 0; s++) out[s->p] = s->v;
}
