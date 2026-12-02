/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP) */
#include "Params.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sp
{
const int POLY_VOICES[NVOICES] = {1, 4, 8, 12, 16, 20, 24};
const float DIV_BEATS[NDIV] = {1.0f / 12, 0.125f, 1.0f / 6, 0.25f, 1.0f / 3, 0.375f, 0.5f, 2.0f / 3, 0.75f, 1.0f,
                               4.0f / 3, 1.5f, 2.0f, 8.0f / 3, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 12.0f, 16.0f};

static const char *const ONOFF[] = {"OFF", "ON"};
static const char *const MODSRC[NMODSRC] = {"TRI", "SQR", "SAW", "RAMP", "FILT EG / S-H", "OSC 2 / NOISE"};
static const char *const MODDST[NMODDST] = {"PITCH", "FILTER", "WAVE", "OSC 2"};
static const char *const SRC5[] = {"FILT EG", "S-H"};
static const char *const SRC6[] = {"OSC 2", "NOISE"};
static const char *const MODDST2[] = {"OFF", "PITCH", "FILTER", "WAVE", "OSC 2"};
static const char *const LFOTRIG[] = {"OFF", "ON", "AUTO"};
static const char *const OCTAVE[] = {"16'", "8'", "4'", "2'"};
static const char *const GLIDEMODE[] = {"ON", "LEGATO"};
static const char *const POLES[] = {"1", "2", "3", "4"};
static const char *const GATE[] = {"LEG ON", "LEG OFF", "EGR RESET"};
static const char *const PRIORITY[] = {"GLOB", "LOW", "HIGH", "LAST"};
static const char *const BEND_UP[] = {"0", "+2", "+3", "+4", "+5", "+7", "+12"};
static const char *const BEND_DOWN[] = {"0", "-2", "-3", "-4", "-5", "-7", "-12"};
static const char *const ARPCLOCK[] = {"INT", "MIDI", "GLOBAL"};
static const char *const DIVISION[NDIV + 1] = {"1/32 T", "1/32", "1/16 T", "1/16", "1/8 T", "1/16 DOT", "1/8",
                                               "1/4 T", "1/8 DOT", "1/4", "1/2 T", "1/4 DOT", "1/2", "WH T",
                                               "1/2 DOT", "WH", "WH+1/4", "WH+1/2", "WH+1/2DT", "2 WHOLE",
                                               "3 WHOLE", "4 WHOLE", "GLOBAL"};
static const char *const ARPGATE[] = {"50%", "100%", ">100%", "GLOBAL"};
static const char *const PATTERN[] = {"UP", "DN", "ORDER"};
static const char *const MODE[] = {"LOOP", "BACK/FORTH", "ONCE"};
static const char *const CLOCK[] = {"INTERNAL", "HOST"};
static const char *const PRIORITY_G[] = {"LOW", "HIGH", "LAST"};
static const char *const VOICES[NVOICES] = {"MONO", "4 VOICES", "8 VOICES", "12 VOICES", "16 VOICES", "20 VOICES",
                                            "24 VOICES"};
static const char *const QUALITY[] = {"ECO", "HIGH"};
static const char *const UNISON_MODE[] = {"OFF", "MONO", "POLY"};

#define KNOB(id, name, def) {id, name, 0, 4095, def, K_NUM, nullptr}
#define C(id, name, n, def, list) {id, name, 0, (n) - 1, def, K_CHOICE, list}

// The defaults make INIT. They use the manual's defaults where it gives one.
const ParamDef PARAMS[NPARAM] = {
    KNOB("mod_rate", "Mod Rate", 2048),
    KNOB("mod_amount", "Mod Amount", 2048),
    C("mod_src", "Mod Source", NMODSRC, MS_TRI, MODSRC),
    C("mod_dst", "Mod Destination", NMODDST, MD_PITCH, MODDST),
    C("mod_src5", "Mod Source 5", 2, 0, SRC5),
    C("mod_src6", "Mod Source 6", 2, 0, SRC6),
    C("mod_dst2", "Mod Destination 2", 5, 0, MODDST2),
    C("lfo_kb_trig", "LFO KB Trigger", 3, LT_OFF, LFOTRIG),
    C("osc1_oct", "Osc 1 Octave", 4, OCT_8, OCTAVE),
    KNOB("osc1_wave", "Osc 1 Wave", 1365),
    KNOB("osc1_level", "Osc 1 Level", 4095),
    C("osc2_oct", "Osc 2 Octave", 4, OCT_8, OCTAVE),
    KNOB("osc2_wave", "Osc 2 Wave", 1365),
    KNOB("osc2_level", "Osc 2 Level", 0),
    KNOB("osc2_freq", "Osc 2 Frequency", 2048),
    C("sync", "Sync", 2, 0, ONOFF),
    KNOB("glide_rate", "Glide Rate", 1024),
    C("glide", "Glide", 2, 0, ONOFF),
    C("glide_mode", "Glide Mode", 2, 0, GLIDEMODE),
    KNOB("cutoff", "Cutoff", 4095),
    KNOB("resonance", "Resonance", 0),
    KNOB("kb_amount", "KB Amount", 0),
    KNOB("eg_amount", "EG Amount", 2048),
    KNOB("overload", "Overload", 0),
    C("poles", "Filter Poles", 4, 3, POLES),
    KNOB("flt_attack", "Filter Attack", 0),
    KNOB("flt_decay", "Filter Decay", 2048),
    KNOB("flt_sustain", "Filter Sustain", 4095),
    KNOB("flt_release", "Filter Release", 1024),
    KNOB("vol_attack", "Volume Attack", 0),
    KNOB("vol_decay", "Volume Decay", 2048),
    KNOB("vol_sustain", "Volume Sustain", 4095),
    KNOB("vol_release", "Volume Release", 1024),
    C("eg_release", "EGR Release", 2, 1, ONOFF),
    {"flt_sens", "Filter Velocity", -8, 8, 0, K_SIGNED, nullptr},
    {"vol_sens", "Volume Velocity", 0, 15, 0, K_NUM, nullptr},
    C("gate", "Gate", 3, GT_LEGATO_ON, GATE),
    C("kb_priority", "KB Priority", 4, PR_GLOBAL, PRIORITY),
    C("bend_up", "Bend Up", 7, 1, BEND_UP),
    C("bend_down", "Bend Down", 7, 1, BEND_DOWN),
    {"scale", "Tuning Scale", 0, SCALE_GLOBAL, SCALE_GLOBAL, K_NUM, nullptr},
    C("arp_clock", "Arp Clock", 3, AC_GLOBAL, ARPCLOCK),
    C("arp_div", "Arp Division", NDIV + 1, NDIV, DIVISION),
    C("arp_gate", "Arp Gate", 4, AG_GLOBAL, ARPGATE),
    {"arp_octaves", "Arp Octaves", -3, 3, 1, K_SIGNED, nullptr},
    C("arp_pattern", "Arp Pattern", 3, AP_UP, PATTERN),
    C("arp_mode", "Arp Mode", 3, AM_LOOP, MODE),
    C("arp_on", "Arp On", 2, 0, ONOFF),
    C("arp_latch", "Arp Latch", 2, 0, ONOFF),
    {"tempo", "Tempo", 20, 300, 120, K_BPM, nullptr},
    C("arp_clock_g", "Arp Clock (Global)", 2, 0, CLOCK),
    C("arp_div_g", "Arp Division (Global)", NDIV, 9, DIVISION),
    C("arp_gate_g", "Arp Gate (Global)", 3, AG_50, ARPGATE),
    C("lfo_sync", "LFO Sync", 2, 0, CLOCK),
    C("kb_priority_g", "KB Priority (Global)", 3, 2, PRIORITY_G),
    C("preset_mwhl", "Preset Mod Wheel", 2, 0, ONOFF),
    {"octave", "Octave", -2, 2, 0, K_SIGNED, nullptr},
    {"fine_tune", "Fine Tune", -300, 300, 0, K_CENTS, nullptr},
    C("output", "Output", 2, 1, ONOFF),
    C("voices", "Voices", NVOICES, 0, VOICES),
    C("quality", "Quality", 2, 1, QUALITY),
    KNOB("hpf", "High Pass", 0),
    C("unison", "Unison", 3, UN_OFF, UNISON_MODE),
    {"unison_voices", "Unison Voices", 2, 24, 4, K_NUM, nullptr},
    {"unison_detune", "Unison Detune", 0, 50, 11, K_CENTS, nullptr},
    {"unison_spread", "Unison Spread", 0, 100, 0, K_PERCENT, nullptr},
};

static const uint8_t OFF_ON[] = {0, 64};
static const uint8_t STEP16[] = {0, 16, 32, 48, 64, 80, 96};
static const uint8_t OCTAVES[] = {16, 32, 48, 64};
static const uint8_t STEP43[] = {0, 43, 86};
static const uint8_t STEP32[] = {0, 32, 64, 96};
static const uint8_t STEP25[] = {0, 25, 50, 75, 100};
static const uint8_t STEP8[] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120};
static const uint8_t FLT_SENS[] = {0, 12, 19, 26, 33, 40, 47, 54, 61, 68, 75, 82, 89, 96, 103, 110, 117};
static const uint8_t SCALES[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
                                 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
static const uint8_t DIVISIONS[] = {0, 6, 12, 18, 24, 30, 36, 42, 48, 54, 60, 66,
                                    72, 78, 84, 90, 96, 102, 108, 114, 120, 126, 127};
static const uint8_t ARP_OCTAVES[] = {0, 19, 38, 57, 71, 90, 109};

#define KNOB_CC(cc) {cc, nullptr, 0}
#define STEPS(cc, list, n) {cc, list, n}
#define NO_CC {-1, nullptr, 0}
const CcDef CC_MAP[NPARAM] = {
    KNOB_CC(3), KNOB_CC(6), STEPS(68, STEP16, 6), STEPS(69, STEP16, 4), STEPS(104, OFF_ON, 2),
    STEPS(105, OFF_ON, 2), STEPS(106, STEP25, 5), STEPS(93, STEP43, 3),
    STEPS(74, OCTAVES, 4), KNOB_CC(9), KNOB_CC(15), STEPS(75, OCTAVES, 4), KNOB_CC(11), KNOB_CC(16), KNOB_CC(10),
    STEPS(77, OFF_ON, 2),
    KNOB_CC(5), STEPS(65, OFF_ON, 2), STEPS(94, OFF_ON, 2),
    KNOB_CC(19), KNOB_CC(21), KNOB_CC(22), KNOB_CC(27), KNOB_CC(18), STEPS(109, STEP32, 4),
    KNOB_CC(23), KNOB_CC(24), KNOB_CC(25), KNOB_CC(26), KNOB_CC(28), KNOB_CC(29), KNOB_CC(30), KNOB_CC(31),
    STEPS(88, OFF_ON, 2),
    STEPS(110, FLT_SENS, 17), STEPS(92, STEP8, 16), STEPS(112, STEP43, 3), STEPS(111, STEP32, 4),
    STEPS(107, STEP16, 7), STEPS(108, STEP16, 7), STEPS(113, SCALES, 33),
    STEPS(114, STEP43, 3), STEPS(115, DIVISIONS, NDIV + 1), STEPS(95, STEP32, 4), STEPS(116, ARP_OCTAVES, 7),
    STEPS(117, STEP43, 3), STEPS(118, STEP43, 3),
    STEPS(90, OFF_ON, 2), STEPS(91, OFF_ON, 2), NO_CC, NO_CC, NO_CC, NO_CC, STEPS(102, OFF_ON, 2), NO_CC,
    NO_CC, NO_CC, NO_CC, NO_CC, NO_CC, NO_CC,
    NO_CC, NO_CC, NO_CC, NO_CC, NO_CC,
};

void paramText(int p, int v, char *out, int n)
{
    const ParamDef &d = PARAMS[p];
    if (p == P_SCALE && v == SCALE_GLOBAL) {
        std::snprintf(out, (size_t)n, "GLOBAL");
        return;
    }
    switch (d.kind) {
    case K_SIGNED: std::snprintf(out, (size_t)n, v > 0 ? "+%d" : "%d", v); break;
    case K_CHOICE: std::snprintf(out, (size_t)n, "%s", d.choice[std::clamp(v, d.lo, d.hi)]); break;
    case K_BPM: std::snprintf(out, (size_t)n, "%d BPM", v); break;
    case K_CENTS: std::snprintf(out, (size_t)n, v > 0 && d.lo < 0 ? "+%d CT" : "%d CT", v); break;
    case K_PERCENT: std::snprintf(out, (size_t)n, "%d%%", v); break;
    case K_NUM:
    default: std::snprintf(out, (size_t)n, "%d", v);
    }
}

// The manual gives each range's ends. The curves are estimates until recordings calibrate them (docs/hardware/).
float lfoHz(int v) { return 0.2f * std::pow(2500.0f, (float)v / 4095.0f); }          // 0.2 to 500 Hz, 6 Hz at 11 o'clock
float cutoffHz(int v) { return 20.0f * std::pow(800.0f, (float)v / 4095.0f); }       // 20 Hz to 16 kHz
float hpfHz(int v) { return 20.0f * std::pow(200.0f, (float)v / 4095.0f); }          // 20 Hz to 4 kHz
float egSeconds(int v) { return 0.001f * std::pow(10000.0f, (float)v / 4095.0f); }   // 1 ms to 10 s
float glideSeconds(int v) { return 0.0005f * std::pow(2000.0f, (float)v / 4095.0f); } // the lag's time constant; ~5 s over 9 octaves at the top
float osc2Semitones(int v) { return ((float)v / 4095.0f * 2.0f - 1.0f) * 7.0f; }       // exactly -7 to +7 (the unit calibrates its ends)

static void hzText(float hz, char *out, int n)
{
    if (hz < 10.0f) {
        std::snprintf(out, (size_t)n, "~ %.2f Hz", hz);
        return;
    }
    if (hz < 1000.0f) {
        std::snprintf(out, (size_t)n, "~ %.0f Hz", hz);
        return;
    }
    std::snprintf(out, (size_t)n, "~ %.2f kHz", hz / 1000.0f);
}

static void secondsText(float s, char *out, int n)
{
    if (s < 1.0f) {
        std::snprintf(out, (size_t)n, "~ %.0f ms", s * 1000.0f);
        return;
    }
    std::snprintf(out, (size_t)n, "~ %.2f s", s);
}

void paramUnits(int p, int v, char *out, int n)
{
    switch (p) {
    case P_MOD_RATE: hzText(lfoHz(v), out, n); return;
    case P_CUTOFF: hzText(cutoffHz(v), out, n); return;
    case P_HPF:
        if (v == 0) {
            std::snprintf(out, (size_t)n, "OFF");
            return;
        }
        hzText(hpfHz(v), out, n);
        return;
    case P_FLT_A: case P_FLT_D: case P_FLT_R: case P_VOL_A: case P_VOL_D: case P_VOL_R:
        secondsText(egSeconds(v), out, n);
        return;
    case P_GLIDE_RATE: secondsText(glideSeconds(v), out, n); return;
    case P_OSC2_FREQ: std::snprintf(out, (size_t)n, "%+.2f ST", osc2Semitones(v)); return;
    case P_EG_AMOUNT: std::snprintf(out, (size_t)n, "%+.0f%%", (float)(v - 2048) / 20.47f); return;
    default: break;
    }
    if (PARAMS[p].kind != K_NUM || PARAMS[p].hi != 4095) {
        out[0] = 0;
        return;
    }
    std::snprintf(out, (size_t)n, "%.0f%%", (float)v / 40.95f);
}

int programValue(const Program &p, int param)
{
    const int stored = sp_get(&p.raw, param);
    if (param == P_ARP_OCTAVES) return (stored + 4) % 7 - 3;
    if (param == P_FLT_SENS) return stored - 8;
    return stored;
}

void setProgramValue(Program &p, int param, int value)
{
    if (param == P_ARP_OCTAVES) {
        sp_set(&p.raw, param, (value + 6) % 7);
        return;
    }
    sp_set(&p.raw, param, param == P_FLT_SENS ? value + 8 : value);
}

void programInit(Program &p)
{
    // The unknown bits as most presets in the owner's bank have them.
    static const sp_preset_t TYPICAL = {{
        0x01, 0x02, 0x01, 0x00, 0x06, 0x25, 0x25, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0xb8, 0x00, 0x01,
        0x01, 0x01, 0x02, 0x09, 0x0b, 0x18, 0x22, 0xff, 0xf0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x21, 0x01, 0x00, 0x04, 0x00, 0x00, 0x00, 0xff, 0xff, 0xbf, 0xff, 0x00, 0xff, 0xff, 0xf0, 0xff, 0xf0, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xf0, 0xa8, 0xf6, 0xff, 0xff, 0x00, 0x00, 0x94, 0x10, 0xa8, 0xf6, 0xa7, 0xff, 0x00,
        0x00, 0x7f, 0xff, 0xff, 0xff, 0xff, 0xf0, 0xff, 0xf0, 0x00, 0x00, 0xff, 0xf0, 0x80, 0x00, 0x80, 0x00, 0xc0,
        0xc5, 0x00, 0xff, 0x80, 0x00, 0x80, 0x00, 0x7f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0xff,
        0xf0, 0x16, 0x03, 0xc5, 0x20,
    }};
    p.raw = TYPICAL;
    for (int i = 0; i < NPATCH; i++) setProgramValue(p, i, PARAMS[i].def);
    sp_set_name(&p.raw, "INIT");
}
} // namespace sp
