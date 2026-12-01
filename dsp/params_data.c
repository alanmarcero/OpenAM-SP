/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* The parameters: names, kinds and defaults (the INIT sound: OSC 1 saw at 8', the filter open, the amp EG an organ
 * gate), and their short names for the MPC's screen. Tables only; the functions are in params.c. */
#include "konsequent.h"

static const char *const C_OCT[] = { "16'", "8'", "4'", "2'" };
static const char *const C_SRC[] = { "TRI", "SQR", "SAW", "RAMP", "S+H", "F.EG/PGM" };
static const char *const C_PO[] = { "OSC 1", "BOTH", "OSC 2" };
static const char *const C_MD1[] = { "LFO 2 RATE", "VCA LEVEL", "OSC 1 WAVE", "OSC 2 WAVE", "BOTH WAVES", "NOISE LEVEL", "EG TIME/PGM" };
static const char *const C_MD2[] = { "LFO 1 RATE", "VCA LEVEL", "OSC 1 WAVE", "OSC 2 WAVE", "BOTH WAVES", "NOISE LEVEL", "EG TIME/PGM" };
static const char *const C_PS1[] = { "FILTER EG", "AMP EG", "LFO 2", "NOISE", "VELOCITY", "AFTERTOUCH", "MOD WHEEL", "KEY", "RANDOM" };
static const char *const C_PS2[] = { "FILTER EG", "AMP EG", "LFO 1", "NOISE", "VELOCITY", "AFTERTOUCH", "MOD WHEEL", "KEY", "RANDOM" };
static const char *const C_PD[] = { "EG TIMES", "CUTOFF", "RESONANCE", "MULTIDRIVE", "OSC 1 LEVEL", "SUB LEVEL", "OSC 2 LEVEL",
                                    "NOISE LEVEL", "FDBK LEVEL", "OSC 1 PITCH", "OSC 2 PITCH", "F.EG AMT", "GLIDE TIME",
                                    "BEAT FREQ" };
static const char *const C_KC[] = { "LO", "OFF", "HI" };
static const char *const C_SL[] = { "6 dB", "12 dB", "18 dB", "24 dB" };
static const char *const C_GO[] = { "OSC 1", "BOTH", "OSC 2" };
static const char *const C_GT[] = { "LCR", "LCT", "EXP" };
static const char *const C_RANGE[] = { "-2", "-1", "0", "+1", "+2" };
static const char *const C_PAT[] = { "UP", "DWN", "ORDR", "RND", "REC", "SEQ" };
static const char *const C_DIV[] = { "4", "2", "1", "1/2.", "1/2T", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T",
                                     "1/16.", "1/16", "1/16T", "1/32", "1/32T" };
static const char *const C_KBO[] = { "-2", "-1", "0", "+1", "+2" };
static const char *const C_PRI[] = { "LAST", "LOW", "HIGH" };
static const char *const C_BEND[] = { "0", "1", "2", "3", "4", "5", "7", "12", "24" };
static const char *const C_BD[] = { "NONE", "OSC 1", "OSC 2", "BOTH" };
static const char *const C_RVT[] = { "PLATE", "CATHEDRAL" };
static const char *const C_Q[] = { "ECO 1X", "HIGH 2X", "ULTRA 4X", "MAX 8X", "RENDER 8X" };

#define K(n, d) { n, PK_KNOB, 0, d, 0 }
#define B(n, d) { n, PK_BIPOLAR, 0, d, 0 }
#define S(n, d) { n, PK_SWITCH, 2, d, 0 }
#define C(n, c, d) { n, PK_CHOICE, sizeof c / sizeof c[0], d, c }

#define MOD(i, MD, PS, mw)                                                                                     \
    [P_MOD##i + M_RATE] = K("MOD " #i " LFO RATE", 0.52f),                                                       \
    [P_MOD##i + M_SOURCE] = C("MOD " #i " SOURCE", C_SRC, SRC_TRI),                                              \
    [P_MOD##i + M_HI] = S("MOD " #i " HI RANGE", 0),                                                             \
    [P_MOD##i + M_SYNC] = S("MOD " #i " SYNC", 0),                                                               \
    [P_MOD##i + M_KBRESET] = S("MOD " #i " KB RESET", 0),                                                        \
    [P_MOD##i + M_PITCH] = B("MOD " #i " PITCH AMT", 0.5f),                                                      \
    [P_MOD##i + M_PITCH_OSC] = C("MOD " #i " PITCH OSC", C_PO, PO_BOTH),                                         \
    [P_MOD##i + M_FILTER] = B("MOD " #i " FILTER AMT", 0.5f),                                                    \
    [P_MOD##i + M_DEST] = C("MOD " #i " DEST", MD, MD_W1),                                                       \
    [P_MOD##i + M_AMT] = B("MOD " #i " AMT", 0.5f),                                                              \
    [P_MOD##i + M_PGM_SRC] = C("MOD " #i " PGM SOURCE", PS, PS_FEG),                                             \
    [P_MOD##i + M_PGM_DEST] = C("MOD " #i " PGM DEST", C_PD, PD_EGTIME),                                         \
    [P_MOD##i + M_MW] = K("MOD " #i " MOD WHEEL", mw),                                                           \
    [P_MOD##i + M_VEL] = K("MOD " #i " VELOCITY", 0),                                                            \
    [P_MOD##i + M_AT] = K("MOD " #i " AFTERTOUCH", 0),                                                           \
    [P_MOD##i + M_KBTRK] = K("MOD " #i " LFO KB TRACK", 0)

#define EG(base, nm, a, d, s, r)                                                                                  \
    [base + E_A] = K(nm " ATTACK", a),                                                                           \
    [base + E_D] = K(nm " DECAY", d),                                                                            \
    [base + E_S] = K(nm " SUSTAIN", s),                                                                          \
    [base + E_R] = K(nm " RELEASE", r),                                                                          \
    [base + E_DELAY] = K(nm " DELAY", 0),                                                                        \
    [base + E_HOLD] = K(nm " HOLD", 0),                                                                          \
    [base + E_VEL] = K(nm " VEL AMT", 0.5f),                                                                     \
    [base + E_KB] = K(nm " KB TRACK", 0),                                                                        \
    [base + E_MULTI] = S(nm " MULTI TRIG", 0),                                                                   \
    [base + E_RESET] = S(nm " RESET", 0),                                                                        \
    [base + E_SYNC] = S(nm " SYNC", 0),                                                                          \
    [base + E_LOOP] = S(nm " LOOP", 0),                                                                          \
    [base + E_LATCH] = S(nm " LATCH", 0),                                                                        \
    [base + E_EXP] = S(nm " EXP ATTACK", 0),                                                                     \
    [base + E_DIV] = C(nm " CLOCK DIV", C_DIV, DV_4_)

const ks_param_t KS_PARAMS[KS_NPARAM] = {
    MOD(1, C_MD1, C_PS1, 1.0f),
    MOD(2, C_MD2, C_PS2, 0.0f),
    EG(P_FEG, "FILTER EG", 0.0f, 0.45f, 0.6f, 0.35f),
    EG(P_AEG, "AMP EG", 0.0f, 0.45f, 1.0f, 0.2f),
    [P_O1_OCT] = C("OSC 1 OCTAVE", C_OCT, OCT_8),
    [P_O1_WAVE] = K("OSC 1 WAVE", 1.0f / 3.0f),
    [P_O2_OCT] = C("OSC 2 OCTAVE", C_OCT, OCT_8),
    [P_O2_WAVE] = K("OSC 2 WAVE", 1.0f / 3.0f),
    [P_O2_FREQ] = B("OSC 2 FREQUENCY", 0.5f),
    [P_O2_BEAT] = B("OSC 2 BEAT FREQ", 0.5f),
    [P_SYNC] = S("HARD SYNC", 0),
    [P_KBRESET] = S("OSC KB RESET", 0),
    [P_DUO] = S("DUO MODE", 0),
    [P_KBCTRL] = C("OSC 2 KB CTRL", C_KC, KC_HI),
    [P_MX_O1] = K("MIXER OSC 1", 0.5f),
    [P_MX_SUB] = K("MIXER SUB", 0),
    [P_MX_O2] = K("MIXER OSC 2", 0),
    [P_MX_NOISE] = K("MIXER NOISE", 0),
    [P_MX_FB] = K("MIXER FDBK", 0),
    [P_ON_O1] = S("OSC 1 ON", 1),
    [P_ON_SUB] = S("SUB ON", 1),
    [P_ON_O2] = S("OSC 2 ON", 1),
    [P_ON_NOISE] = S("NOISE ON", 1),
    [P_ON_FB] = S("FDBK ON", 1),
    [P_CUTOFF] = K("FILTER CUTOFF", 1.0f),
    [P_RES] = K("FILTER RESONANCE", 0),
    [P_DRIVE] = K("FILTER MULTIDRIVE", 0),
    [P_SLOPE] = C("FILTER SLOPE", C_SL, SL_24),
    [P_EGAMT] = B("FILTER EG AMT", 0.5f),
    [P_KBTRACK] = K("FILTER KB TRACK", 0.5f),
    [P_GL_TIME] = K("GLIDE TIME", 0.3f),
    [P_GL_OSC] = C("GLIDE OSC", C_GO, GO_BOTH),
    [P_GL_TYPE] = C("GLIDE TYPE", C_GT, GT_LCR),
    [P_GL_GATED] = S("GLIDE GATED", 0),
    [P_GL_LEGATO] = S("GLIDE LEGATO", 0),
    [P_GL_ON] = S("GLIDE ON", 0),
    [P_AR_RATE] = K("ARP RATE", 0.42f),
    [P_AR_SYNC] = S("ARP SYNC", 1),
    [P_AR_RANGE] = C("ARP RANGE", C_RANGE, 2),
    [P_AR_BF] = S("ARP BACK/FORTH", 0),
    [P_AR_INVERT] = S("ARP INVERT", 0),
    [P_AR_PATTERN] = C("ARP PATTERN", C_PAT, AP_UP),
    [P_AR_ON] = S("ARP ON", 0),
    [P_AR_LATCH] = S("ARP LATCH", 0),
    [P_AR_GATE] = K("ARP GATE LENGTH", 0.5f),
    [P_AR_DIV] = C("ARP CLOCK DIV", C_DIV, DV_8),
    [P_AR_SWING] = K("ARP SWING", 0.5f),
    [P_VOLUME] = K("VOLUME", 0.7f),
    [P_FINE] = B("FINE TUNE", 0.5f),
    [P_KB_OCT] = C("KB OCTAVE", C_KBO, 2),
    [P_PRIORITY] = C("KB PRIORITY", C_PRI, PRI_LAST),
    [P_BEND_UP] = C("BEND UP", C_BEND, 2),
    [P_BEND_DN] = C("BEND DOWN", C_BEND, 2),
    [P_BEND_DEST] = C("BEND DEST", C_BD, BD_BOTH),
    [P_QUALITY] = C("QUALITY", C_Q, Q_HIGH),
    [P_RV_ON] = S("REVERB ON", 0),
    [P_RV_TYPE] = C("REVERB SPACE", C_RVT, RV_PLATE),
    [P_RV_DECAY] = K("REVERB DECAY", 0.5f),
    [P_RV_MOD] = K("REVERB MODULATE", 0.35f),
    [P_RV_TONE] = K("REVERB TONE", 0.55f),
    [P_RV_MIX] = K("REVERB MIX", 0.3f),
};

#define MS(i)                                                                                                     \
    [P_MOD##i + M_RATE] = "M" #i " Rate", [P_MOD##i + M_SOURCE] = "M" #i " Source", [P_MOD##i + M_HI] = "M" #i " HiRng", \
    [P_MOD##i + M_SYNC] = "M" #i " Sync", [P_MOD##i + M_KBRESET] = "M" #i " KbRst", [P_MOD##i + M_PITCH] = "M" #i " Pitch", \
    [P_MOD##i + M_PITCH_OSC] = "M" #i " P.Osc", [P_MOD##i + M_FILTER] = "M" #i " Filter", [P_MOD##i + M_DEST] = "M" #i " Dest", \
    [P_MOD##i + M_AMT] = "M" #i " Amt", [P_MOD##i + M_PGM_SRC] = "M" #i " PgmSrc", [P_MOD##i + M_PGM_DEST] = "M" #i " PgmDst", \
    [P_MOD##i + M_MW] = "M" #i " MW", [P_MOD##i + M_VEL] = "M" #i " Vel", [P_MOD##i + M_AT] = "M" #i " AT",          \
    [P_MOD##i + M_KBTRK] = "M" #i " KbTrk"
#define ES(b, x)                                                                                                  \
    [b + E_A] = x " Att", [b + E_D] = x " Dec", [b + E_S] = x " Sus", [b + E_R] = x " Rel", [b + E_DELAY] = x " Dly", \
    [b + E_HOLD] = x " Hold", [b + E_VEL] = x " Vel", [b + E_KB] = x " KbTrk", [b + E_MULTI] = x " Multi",          \
    [b + E_RESET] = x " Reset", [b + E_SYNC] = x " Sync", [b + E_LOOP] = x " Loop", [b + E_LATCH] = x " Latch",     \
    [b + E_EXP] = x " ExpAtt", [b + E_DIV] = x " Div"

const char *const KS_SHORT[KS_NPARAM] = {
    MS(1), MS(2), ES(P_FEG, "FEG"), ES(P_AEG, "AEG"),
    [P_O1_OCT] = "Osc1 Oct", [P_O1_WAVE] = "Osc1 Wave", [P_O2_OCT] = "Osc2 Oct", [P_O2_WAVE] = "Osc2 Wave",
    [P_O2_FREQ] = "Osc2 Freq", [P_O2_BEAT] = "Beat Freq", [P_SYNC] = "Hard Sync", [P_KBRESET] = "Osc KbRst",
    [P_DUO] = "Duo Mode", [P_KBCTRL] = "KB Ctrl",
    [P_MX_O1] = "Mix Osc1", [P_MX_SUB] = "Mix Sub", [P_MX_O2] = "Mix Osc2", [P_MX_NOISE] = "Mix Noise", [P_MX_FB] = "Mix Fdbk",
    [P_ON_O1] = "Osc1 On", [P_ON_SUB] = "Sub On", [P_ON_O2] = "Osc2 On", [P_ON_NOISE] = "Noise On", [P_ON_FB] = "Fdbk On",
    [P_CUTOFF] = "Cutoff", [P_RES] = "Resonance", [P_DRIVE] = "Multidrive", [P_SLOPE] = "Slope", [P_EGAMT] = "EG Amt",
    [P_KBTRACK] = "KB Track",
    [P_GL_TIME] = "Glide", [P_GL_OSC] = "Glide Osc", [P_GL_TYPE] = "Glide Type", [P_GL_GATED] = "Gl Gated",
    [P_GL_LEGATO] = "Gl Legato", [P_GL_ON] = "Glide On",
    [P_AR_RATE] = "Arp Rate", [P_AR_SYNC] = "Arp Sync", [P_AR_RANGE] = "Arp Range", [P_AR_BF] = "Back/Forth",
    [P_AR_INVERT] = "Invert", [P_AR_PATTERN] = "Pattern", [P_AR_ON] = "Arp On", [P_AR_LATCH] = "Latch",
    [P_AR_GATE] = "Arp Gate", [P_AR_DIV] = "Arp Div", [P_AR_SWING] = "Swing",
    [P_VOLUME] = "Volume", [P_FINE] = "Fine Tune", [P_KB_OCT] = "KB Octave", [P_PRIORITY] = "Priority",
    [P_BEND_UP] = "Bend Up", [P_BEND_DN] = "Bend Down", [P_BEND_DEST] = "Bend Dest", [P_QUALITY] = "Quality",
    [P_RV_ON] = "Reverb On", [P_RV_TYPE] = "Rev Space", [P_RV_DECAY] = "Rev Decay", [P_RV_MOD] = "Rev Mod",
    [P_RV_TONE] = "Rev Tone", [P_RV_MIX] = "Rev Mix",
};
