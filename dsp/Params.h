/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP) */
// OpenAM-SP's parameters. The sound is the Slim Phatty preset's fields in the units the unit stores (knobs 0..4095,
// switches their stored index), so a preset reads in and writes out unchanged. The globals come after it: the unit
// keeps them outside a preset too (its MASTER menus and performance controls).
#pragma once
#include "sysex.h"
#include <cstdint>

namespace sp
{
// The choices, in their stored order (the order of the OS 3.1 CC chart).
enum ModSource { MS_TRI, MS_SQR, MS_SAW, MS_RAMP, MS_FILTER_EG, MS_OSC2, NMODSRC }; // 5 and 6: MOD SRC 5 and 6 pick
enum ModDest { MD_PITCH, MD_FILTER, MD_WAVE, MD_OSC2, NMODDST };                      // MOD DEST2: OFF, then these
enum LfoTrigger { LT_OFF, LT_ON, LT_AUTO };
enum Octave { OCT_16, OCT_8, OCT_4, OCT_2 };
enum Gate { GT_LEGATO_ON, GT_LEGATO_OFF, GT_EG_RESET };
enum Priority { PR_GLOBAL, PR_LOW, PR_HIGH, PR_LAST };
enum ArpClock { AC_INTERNAL, AC_MIDI, AC_GLOBAL };
constexpr int NDIV = 22;                             // the clock divisions, 1/32 T to 4 WHOLE; ARP DIV's 22 is GLOBAL
enum ArpGate { AG_50, AG_100, AG_OVER_100, AG_GLOBAL };
enum ArpPattern { AP_UP, AP_DOWN, AP_ORDER };
enum ArpMode { AM_LOOP, AM_BACK_FORTH, AM_ONCE };
constexpr int SCALE_GLOBAL = 32;
constexpr int NVOICES = 7;
extern const int POLY_VOICES[NVOICES];               // VOICES: 1 (MONO, the unit) or 4 to 24 in fours
extern const float DIV_BEATS[NDIV];                  // each clock division's length in quarter notes

enum Param {
    // the preset: the codec's fields, in its order (P_x == SP_x)
    P_MOD_RATE, P_MOD_AMOUNT, P_MOD_SRC, P_MOD_DST, P_MOD_SRC5, P_MOD_SRC6, P_MOD_DST2, P_LFO_KB_TRIG,
    P_OSC1_OCT, P_OSC1_WAVE, P_OSC1_LEVEL, P_OSC2_OCT, P_OSC2_WAVE, P_OSC2_LEVEL, P_OSC2_FREQ, P_SYNC,
    P_GLIDE_RATE, P_GLIDE_ON, P_GLIDE_LEGATO,
    P_CUTOFF, P_RESONANCE, P_KB_AMOUNT, P_EG_AMOUNT, P_OVERLOAD, P_POLES,
    P_FLT_A, P_FLT_D, P_FLT_S, P_FLT_R, P_VOL_A, P_VOL_D, P_VOL_S, P_VOL_R, P_EG_RELEASE,
    P_FLT_SENS, P_VOL_SENS, P_GATE, P_KB_PRIORITY, P_PB_UP, P_PB_DOWN, P_SCALE,
    P_ARP_CLOCK, P_ARP_DIV, P_ARP_GATE, P_ARP_OCTAVES, P_ARP_PATTERN, P_ARP_MODE,
    NPATCH,
    // the globals
    P_ARP_ON = NPATCH, P_ARP_LATCH, P_TEMPO, P_ARP_CLOCK_G, P_ARP_DIV_G, P_ARP_GATE_G, P_LFO_SYNC, P_PRIORITY_G,
    P_PRESET_MWHL, P_OCTAVE, P_FINE_TUNE, P_OUTPUT, P_VOICES, P_QUALITY,
    NPARAM
};
static_assert(P_ARP_MODE == SP_ARP_MODE && NPATCH == SP_ARP_MODE + 1, "the preset's parameters are the codec's fields");

enum Kind : uint8_t { K_NUM, K_SIGNED, K_CHOICE, K_BPM, K_CENTS };

struct ParamDef {
    const char *id;                                  // the host's id (stable: saved projects)
    const char *name;                                // the host's and the display's name
    int lo, hi, def;
    Kind kind;
    const char *const *choice;
};
extern const ParamDef PARAMS[NPARAM];

// The CC that sets each parameter (OS 3.1's chart; cc -1: none). A knob reads 7 bits, or 14 with the LSB at cc + 32.
// For a switch, the largest step at or below the CC value picks the choice.
struct CcDef {
    int cc;
    const uint8_t *steps;                            // nullptr: a knob
    int nsteps;
};
extern const CcDef CC_MAP[NPARAM];

// The value as the unit's display shows it ("2048", "LAST", "+7").
void paramText(int p, int v, char *out, int n);
// The value in physical units ("~ 1.23 kHz"); empty when it has none.
void paramUnits(int p, int v, char *out, int n);

// The knobs' tapers, shared by the engine and paramUnits. Estimates between the manual's end points.
float lfoHz(int v);
float cutoffHz(int v);
float egSeconds(int v);
float glideSeconds(int v);
float osc2Semitones(int v);

// A preset: its 113 bytes as the unit stores them (the fields this code does not know stay as they came).
struct Program {
    sp_preset_t raw;
};
void programInit(Program &p);                        // a plain sawtooth with the filter open
// The parameter's value from the preset, and the other way. Two fields differ from their stored form: FILTER
// VELOCITY is stored 0..16 (8 is 0), and ARP OCTAVES in dagargo's order (+1 is 0, then +2, +3, -3, -2, -1, 0).
int programValue(const Program &p, int param);
void setProgramValue(Program &p, int param, int value);
} // namespace sp
