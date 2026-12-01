/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* KONSEQUENT 73: a two-note paraphonic analogue-modelling synthesizer.
 *
 *   sources   OSC 1 and OSC 2 (a continuous wave: triangle - saw - square - narrow pulse, 16'..2'), OSC 2's FREQUENCY
 *             (+-7 semitones, +-3 octaves as a drone) and BEAT FREQ (+-3.5 Hz), HARD SYNC, KB RESET, DUO MODE (OSC 2
 *             follows the high or the low key, or drones), a square SUB one octave under OSC 1, pink NOISE
 *   mixer     five levels, each with its own on switch; past the middle they drive the filter; FDBK feeds the mixer's
 *             output back into itself
 *   filter    one transistor ladder, 20 Hz - 20 kHz, 6/12/18/24 dB slopes (self-oscillating in each), MULTIDRIVE (an
 *             OTA and a FET stage after the filter), EG AMT (bipolar), KB TRACK (0 - 2:1)
 *   EGs       two DAHDSR envelopes (FILTER, AMP), each with MULTI TRIG, RESET, SYNC, LOOP, LATCH, velocity and key
 *             tracking, linear or exponential attack
 *   mod       MOD 1 and MOD 2: an LFO each (TRI, SQR, SAW, RAMP, S+H, or F.EG/PGM), HI RANGE, SYNC, KB RESET; PITCH AMT
 *             to OSC 1, 2 or both; FILTER AMT; MOD AMT to the other LFO's rate, VCA, a wave, NOISE or EG TIME/PGM; the
 *             mod wheel, velocity and aftertouch scaling each bus
 *   glide     LCR, LCT or EXP, to OSC 1, 2 or both, GATED, LEGATO
 *   arp       UP, DOWN, ORDER, RANDOM, BACK/FORTH, INVERT, RANGE -2..+2, LATCH, SYNC, and a 64-step sequencer (REC, SEQ)
 *
 * One ks_t is one instance (one plugin): no globals. Parameters are floats in their own units (a knob 0..1, a choice
 * or a switch its index). All calls from one thread (the audio thread). The synth is mono; the REVERB after it
 * (dsp/fx.h) makes it stereo. */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------- the parameters --- */
/* MOD 1's parameters; MOD 2's are the same at M2(p) */
enum {
    M_RATE, M_SOURCE, M_HI, M_SYNC, M_KBRESET, M_PITCH, M_PITCH_OSC, M_FILTER, M_DEST, M_AMT,
    M_PGM_SRC, M_PGM_DEST, M_MW, M_VEL, M_AT, M_KBTRK,
    M_COUNT
};
#define M1(p) (P_MOD1 + (p))
#define M2(p) (P_MOD2 + (p))
/* the FILTER EG's; the AMP EG's at EA(p) */
enum {
    E_A, E_D, E_S, E_R, E_DELAY, E_HOLD, E_VEL, E_KB, E_MULTI, E_RESET, E_SYNC, E_LOOP, E_LATCH, E_EXP, E_DIV,
    E_COUNT
};
#define EF(p) (P_FEG + (p))
#define EA(p) (P_AEG + (p))
enum {
    P_MOD1 = 0,
    P_MOD2 = P_MOD1 + M_COUNT,
    P_FEG = P_MOD2 + M_COUNT,
    P_AEG = P_FEG + E_COUNT,
    P_O1_OCT = P_AEG + E_COUNT, P_O1_WAVE,                                             /* OSCILLATOR 1 */
    P_O2_OCT, P_O2_WAVE, P_O2_FREQ, P_O2_BEAT, P_SYNC, P_KBRESET, P_DUO, P_KBCTRL,     /* OSCILLATOR 2 */
    P_MX_O1, P_MX_SUB, P_MX_O2, P_MX_NOISE, P_MX_FB,                                   /* MIXER */
    P_ON_O1, P_ON_SUB, P_ON_O2, P_ON_NOISE, P_ON_FB,
    P_CUTOFF, P_RES, P_DRIVE, P_SLOPE, P_EGAMT, P_KBTRACK,                             /* FILTER */
    P_GL_TIME, P_GL_OSC, P_GL_TYPE, P_GL_GATED, P_GL_LEGATO, P_GL_ON,                  /* GLIDE */
    P_AR_RATE, P_AR_SYNC, P_AR_RANGE, P_AR_BF, P_AR_INVERT, P_AR_PATTERN, P_AR_ON, P_AR_LATCH,   /* ARPEGGIATOR */
    P_AR_GATE, P_AR_DIV, P_AR_SWING,
    P_VOLUME, P_FINE, P_KB_OCT, P_PRIORITY, P_BEND_UP, P_BEND_DN, P_BEND_DEST,         /* OUTPUT, PROGRAMMING */
    P_QUALITY,
    P_RV_ON, P_RV_TYPE, P_RV_DECAY, P_RV_MOD, P_RV_TONE, P_RV_MIX,                                        /* REVERB */
    KS_NPARAM
};

enum { PK_KNOB, PK_BIPOLAR, PK_CHOICE, PK_SWITCH };
typedef struct {
    const char *name;                    /* "MOD 1 LFO RATE" */
    uint8_t kind;
    uint8_t count;                       /* PK_CHOICE: the choices */
    float def;                           /* the default (INIT) */
    const char *const *choice;           /* PK_CHOICE: their names */
} ks_param_t;
extern const ks_param_t KS_PARAMS[KS_NPARAM];
extern const char *const KS_SHORT[KS_NPARAM];
const ks_param_t *ks_param_info(int p);
float ks_param_max(int p);               /* 1 for a knob or a switch, count - 1 for a choice */
void ks_value_text(int p, float v, char *out, int len);   /* the value as the panel shows it: "2.45 kHz" */
void ks_param_short(int p, char *out, int len);

/* the choices */
enum { OCT_16, OCT_8, OCT_4, OCT_2 };
enum { SRC_TRI, SRC_SQR, SRC_SAW, SRC_RAMP, SRC_SH, SRC_EGPGM, NSRC };
enum { PO_OSC1, PO_BOTH, PO_OSC2 };                       /* PITCH AMT to: OSC 1, both, OSC 2 (the LEDs 1 . 2) */
enum { MD_LFO, MD_VCA, MD_W1, MD_W2, MD_WBOTH, MD_NOISE, MD_EGPGM, NMD };
enum { PS_FEG, PS_AEG, PS_LFO, PS_NOISE, PS_VEL, PS_AT, PS_MW, PS_KEY, PS_RANDOM, NPS };   /* the PGM sources */
enum { PD_EGTIME, PD_CUTOFF, PD_RES, PD_DRIVE, PD_O1, PD_SUB, PD_O2, PD_NOISE, PD_FB, PD_O1PITCH, PD_O2PITCH,
       PD_EGAMT, PD_GLIDE, PD_BEAT, NPD };                                                  /* the PGM destinations */
enum { KC_LO, KC_OFF, KC_HI };                             /* DUO: OSC 2 follows the low key, none, the high key */
enum { SL_6, SL_12, SL_18, SL_24 };
enum { GO_OSC1, GO_BOTH, GO_OSC2 };
enum { GT_LCR, GT_LCT, GT_EXP };
enum { AP_UP, AP_DOWN, AP_ORDER, AP_RANDOM, AP_REC, AP_SEQ };
enum { PRI_LAST, PRI_LOW, PRI_HIGH };
enum { BD_NONE, BD_OSC1, BD_OSC2, BD_BOTH };
enum { Q_ECO, Q_HIGH, Q_ULTRA, Q_MAX, Q_RENDER, NQ };
enum { RV_PLATE, RV_CATHEDRAL };
enum { RP_OFF, RP_DOWN_OCT, RP_DOWN_5TH, RP_UP_5TH, RP_UP_OCT, RP_UP_2OCT };    /* the oscillators and the filter at 1x, 2x, 4x, 8x; RENDER 4x live, 8x offline */
/* clock divisions (the hardware's list, shortened): 4 .. 1/32 */
enum { DV_4, DV_2, DV_1, DV_2D, DV_2T, DV_4D, DV_4_, DV_4T, DV_8D, DV_8, DV_8T, DV_16D, DV_16, DV_16T, DV_32, DV_32T, NDV };

/* ----------------------------------------------------------------- the engine --- */
typedef struct ks ks_t;
ks_t *ks_new(float sample_rate);
void ks_free(ks_t *k);
void ks_set_rate(ks_t *k, float sample_rate);   /* (silences) */
void ks_param(ks_t *k, int p, float v);
float ks_get(const ks_t *k, int p);
void ks_defaults(ks_t *k);

void ks_note_on(ks_t *k, int note, float vel);   /* a MIDI note, vel 0..1 */
void ks_note_off(ks_t *k, int note);
void ks_sustain(ks_t *k, int on);
void ks_bend(ks_t *k, float v);                  /* -1..1 */
void ks_modwheel(ks_t *k, float v);              /* 0..1 */
void ks_pressure(ks_t *k, float v);              /* 0..1 */
/* the host's transport, each block: its tempo, where it is (quarter notes) and whether it plays */
void ks_transport(ks_t *k, float bpm, double ppq, int playing);
void ks_offline(ks_t *k, int on);
void ks_all_off(ks_t *k);
void ks_render(ks_t *k, float *l, float *r, int n);

/* the sequencer (PATTERN on REC: the keys write steps; these add a rest or tie the last step) */
#define KS_SEQ_MAX 64
enum { ST_NOTE, ST_REST, ST_TIE };
typedef struct { int8_t note, note2; uint8_t kind; } ks_step_t;   /* note2: DUO's second note (-1: none) */
void ks_seq_rest(ks_t *k);
void ks_seq_tie(ks_t *k);
void ks_seq_clear(ks_t *k);
int ks_seq_length(const ks_t *k);
const ks_step_t *ks_seq_steps(const ks_t *k);
void ks_seq_set(ks_t *k, const ks_step_t *steps, int n);
int ks_seq_pos(const ks_t *k);                   /* the step playing (-1: none) */

/* for the panel */
int ks_notes(const ks_t *k, int *n1, int *n2);   /* the notes OSC 1 and OSC 2 play now; 0 when silent */
float ks_env(const ks_t *k, int which);          /* 0 the filter EG, 1 the amp EG */
float ks_lfo(const ks_t *k, int which);          /* -1..1 */

#ifdef __cplusplus
}
#endif
