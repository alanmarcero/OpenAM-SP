/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* KONSEQUENT 73's MPC skin, drawn with the VST3's own art (src/Art.cpp: the brushed panel, the knurled knobs with
 * their aluminium caps; the panel's fonts, ice blue buttons and LEDs), large for a finger on the MPC's screen (Live III,
 * XL: 1280 x 628 for a plugin page). Six pages on the six function keys:
 *
 *   OSC     OSCILLATORS (1 and 2) and the MIXER
 *   FILTER  the FILTER (CUTOFF large) and the FILTER EG with all eight knobs (no KNOB SHIFT on the MPC)
 *   AMP     the AMP EG with all eight knobs, GLIDE, OUTPUT
 *   MOD     MOD 1 and MOD 2 side by side
 *   ARP     the ARPEGGIATOR and the SEQUENCER (its 64 steps lit as they play)
 *   SCREEN  a large display with eight menu pages (what the hardware keeps in its menus) and the patch's keys
 *   REVERB  (F6 again) four large knobs: DECAY, MODULATE, TONE, MIX; ON and the SPACE
 *
 * Each page is cut up: its background, and every control at every value (a knob's film strip with its value under it;
 * a button's looks; each LED of a row; the display's pages and their values). manifest.json says what each picture
 * is, its MPC handle and when it is shown, for make_skin.py. With --preview: each page as the MPC shows it.
 *
 *   k37_skin_render <out folder> [--preview]                                                                      */
#include "../../src/PluginEditor.h"
#include "../../src/Art.h"
#include "../../dsp/presets.h"
#include "BinaryData.h"
#include <cstdio>
#include <map>
#include <vector>

using juce::Colour;
using juce::Graphics;
using juce::Image;
using juce::Rectangle;
using juce::String;
using juce::var;

namespace {
constexpr int TW = 1280, TH = 628;
constexpr float PI = 3.14159265f;
const Colour AMBER(0xff6cc8ff), C_WHITE(0xfff4f6f8), C_TEXT(0xffe0e2e6), C_DIM(0xff9a9ea6), C_OLED(0xffa9e2ff);   /* (AMBER: now the ice blue light; the name kept) */
constexpr int KD = 88, KS = 76, KC = 150;   /* the knobs: normal, a rotary switch, the cutoff */

/* ------------------------------------------------------------------ the MPC plugin's parameters --- */
/* (mpc/plugin/src/KonsequentMpc.cpp) 0 VOLUME, the engine's in order, then INIT, REST, TIE, CLEAR, SEQ STEP, SEQ LEN */
constexpr int X_INIT = KS_NPARAM, X_REST = KS_NPARAM + 1, X_TIE = KS_NPARAM + 2, X_CLEAR = KS_NPARAM + 3,
              X_SEQSTEP = KS_NPARAM + 4, X_SEQLEN = KS_NPARAM + 5, NMPC = KS_NPARAM + 6;
int M(int p) { return p == P_VOLUME ? 0 : p < P_VOLUME ? p + 1 : p; }   /* an engine parameter's MPC index */
int E(int i) { return i == 0 ? P_VOLUME : i <= P_VOLUME ? i - 1 : i; } /* and back */
String H(int i) { return "Parameter " + String(i); }

struct Info { bool cont; int steps; juce::StringArray names; bool bipolar; float def; };
Info info(int i)
{
    if (i >= KS_NPARAM) {
        if (i >= X_SEQSTEP) return { false, KS_SEQ_MAX + 1, {}, false, 0 };
        return { false, 2, { "OFF", "ON" }, false, 0 };
    }
    const ks_param_t *d = ks_param_info(E(i));
    float def[KS_NPARAM];
    ks_preset_values(0, def);
    Info r{ false, 2, {}, false, def[E(i)] };
    if (d->kind == PK_CHOICE) { r.steps = d->count; for (int k = 0; k < d->count; k++) r.names.add(d->choice[k]); }
    else if (d->kind == PK_SWITCH) r.names = { "OFF", "ON" };
    else { r.cont = true; r.steps = 0; r.bipolar = d->kind == PK_BIPOLAR; }
    return r;
}
String valueText(int i, float v)
{
    if (i >= KS_NPARAM) return String((int)v);
    char t[32];
    ks_value_text(E(i), v, t, (int)sizeof t);
    return t;
}

/* -------------------------------------------------------------------------------------- controls --- */
struct Cond { String h; int a, b, steps; };
struct Ctl {
    enum Kind { KNOB, BUTTON, LEDS, IMAGE, VALUE } kind;
    int p = -1;                          /* the MPC parameter (-1: a local handle or none) */
    String label;
    Rectangle<float> r;                  /* where it is cut */
    float cx = 0, cy = 0, d = KD;        /* a knob's centre and size; a button's centre */
    std::vector<String> stepLabels;      /* a rotary switch's positions */
    String minT, maxT;
    enum Mode { TOGGLE, MOMENTARY, SET, CYCLE } mode = TOGGLE;
    int setTo = 0;
    String local;
    int localSteps = 0;
    bool litAlways = false, litNever = false, wide = false;
    std::vector<String> names;           /* LEDS: the names over the LEDs */
    Image pic;
    std::vector<Cond> show;
    int q = -1;                          /* the Q-Link slot (0..15: row 0 the top row, Q-Links 13..16) */
};
struct Section { String title; Rectangle<float> r; };
std::function<void(Graphics &, int)> pageArt;   /* the ARP page's sequencer pages, drawn on its background */
struct Text { Rectangle<float> r; String t; bool tag; };
struct Page {
    String name;
    int key, sub = 0;                    /* the function key; sub 1: the key pressed again */
    std::vector<Section> secs;
    std::vector<Ctl> ctls;
    std::vector<Text> texts;
    std::vector<std::function<void(Graphics &)>> extra;
};

/* a knob's rectangle: the ring, its labels around, the label and the value under it */
Rectangle<float> knobRect(float cx, float cy, float d)
{
    float ring = d + 18.0f, w = std::max(d + 30.0f, 116.0f);
    return { cx - w * 0.5f, cy - ring * 0.5f - 16.0f, w, ring + 16.0f + 50.0f };
}

struct Builder {
    Page pg;
    Builder(const char *name, int key) { pg.name = name; pg.key = key; }
    void sec(const char *t, float x, float w, float y = 6, float h = 574) { pg.secs.push_back({ t, { x, y, w, h } }); }
    Ctl &K(int p, const char *label, float cx, float cy, float d = KD, int q = -1)
    {
        Ctl c; c.kind = Ctl::KNOB; c.p = p; c.label = label; c.cx = cx; c.cy = cy; c.d = d; c.q = q;
        c.r = knobRect(cx, cy, d);
        pg.ctls.push_back(c);
        return pg.ctls.back();
    }
    Ctl &B(int p, const char *label, float cx, float cy, Ctl::Mode m = Ctl::TOGGLE, float w = 110)
    {
        Ctl c; c.kind = Ctl::BUTTON; c.p = p; c.label = label; c.cx = cx; c.cy = cy; c.mode = m;
        c.r = { cx - w * 0.5f, cy - 26.0f, w, m == Ctl::CYCLE ? 82.0f : 66.0f };
        pg.ctls.push_back(c);
        return pg.ctls.back();
    }
    Ctl &S(int p, const char *label, float cx, float cy, std::vector<String> pos)   /* a rotary switch */
    {
        auto &c = K(p, label, cx, cy, KS);
        c.stepLabels = std::move(pos);
        float w = KS + 96.0f;
        c.r = c.r.withX(cx - w * 0.5f).withWidth(w);
        return c;
    }
    Ctl &L(int p, std::vector<String> names, float cx, float cy, float w, const char *label = "")
    {
        Ctl c; c.kind = Ctl::LEDS; c.p = p; c.names = std::move(names); c.cx = cx; c.cy = cy; c.label = label;
        c.r = { cx - w * 0.5f, cy - 28.0f, w, 60.0f };
        pg.ctls.push_back(c);
        if (*label) pg.texts.push_back({ { cx - w * 0.5f, cy + 36.0f, w, 18.0f }, label, false });
        return pg.ctls.back();
    }
    void T(float x, float y, const char *t, bool tag = false) { pg.texts.push_back({ { x, y, 220, 20 }, t, tag }); }
};

/* ------------------------------------------------------------------------------------ the drawing --- */
ks_ui::Fonts &F() { return ks_ui::Fonts::get(); }

void drawKnob(Graphics &g, const Ctl &c, float t, const String &value, int sel)
{
    float d = c.d, ring = d + 18.0f, cx = c.cx, cy = c.cy;
    bool step = !c.stepLabels.empty();
    int n = step ? (int)c.stepLabels.size() - 1 : 10;
    for (int i = 0; i <= n; i++) {
        float a = -0.75f * PI + 1.5f * PI * (float)i / (float)n;
        bool major = step || i == 0 || i == 10 || i == 5;
        float r0 = ring * 0.5f - (major ? 7.0f : 5.0f), r1 = ring * 0.5f;
        g.setColour(major ? Colour(0xffdcdcdc) : Colour(0xff8a8d91));
        g.drawLine(cx + std::sin(a) * r0, cy - std::cos(a) * r0, cx + std::sin(a) * r1, cy - std::cos(a) * r1, major ? 2.0f : 1.4f);
        if (step) {
            float rr = r1 + 15.0f;
            g.setFont(F().label(13.0f));
            g.setColour(i == sel ? C_WHITE : Colour(0xffa7a9ac));
            g.drawText(c.stepLabels[(size_t)i], Rectangle<float>(cx + std::sin(a) * rr - 30, cy - std::cos(a) * rr - 8, 60, 16), juce::Justification::centred);
        }
    }
    if (!step && (c.minT.isNotEmpty() || c.maxT.isNotEmpty())) {   /* the scale's ends, under the ticks' ends */
        g.setFont(F().label(12.5f));
        g.setColour(C_DIM);
        float e = ring * 0.5f * 0.7071f;
        g.drawText(c.minT, Rectangle<float>(cx - e - 24, cy + e + 2, 40, 15), juce::Justification::centredRight);
        g.drawText(c.maxT, Rectangle<float>(cx + e - 16, cy + e + 2, 44, 15), juce::Justification::centredLeft);
    }
    /* the cap's colour by the parameter's section, as on the VST3's panel */
    int cap = 0;
    if (c.p >= 0 && c.p < KS_NPARAM) {
        int e = E(c.p);
        if (e >= P_O1_OCT && e <= P_ON_FB) cap = 1;
        else if (e >= P_CUTOFF && e <= P_KBTRACK) cap = 2;
        else if ((e >= P_FEG && e < P_AEG + E_COUNT) || (e >= P_RV_ON && e <= P_RV_MIX)) cap = 3;
        else if (e < P_FEG) cap = 4;
    }
    auto img = ks_art::knob(d, (juce::uint32)(c.p * 7919 + (int)c.cx * 13 + (int)c.cy), cap);
    float size = d + 26.0f;
    g.drawImage(img, Rectangle<float>(cx - size * 0.5f, cy - size * 0.5f + 2.0f, size, size), juce::RectanglePlacement::stretchToFit);
    /* the pointer: on the knob's top, as seen at the knob's slight angle */
    float R = d * 0.5f, a = -0.75f * PI + 1.5f * PI * t;
    float ty = cy - ks_art::KNOB_TOP * R * ks_art::KNOB_SIN;
    float sx = std::sin(a), sy = -std::cos(a) * ks_art::KNOB_COS;
    float r0 = R * ks_art::KNOB_GRIP * 0.22f, r1 = R * ks_art::KNOB_GRIP * 0.8f;
    g.setColour(juce::Colours::black.withAlpha(0.75f));
    g.drawLine(cx + sx * r0, ty + sy * r0, cx + sx * r1, ty + sy * r1, 4.4f);
    g.setColour(cap == 1 ? Colour(0xff1c1b19) : Colour(0xfff7f7f5));
    g.drawLine(cx + sx * r0, ty + sy * r0 + 0.3f, cx + sx * r1, ty + sy * r1 + 0.3f, 3.0f);
    float ly = cy + ring * 0.5f + 8.0f;
    g.setColour(Colour(0xffe2e3e5));
    g.setFont(F().label(16.0f));
    g.drawFittedText(c.label, (int)c.r.getX(), (int)ly, (int)c.r.getWidth(), 20, juce::Justification::centredTop, 1, 0.75f);
    g.setFont(F().oled(15.0f));
    g.setColour(AMBER.brighter(0.25f));
    g.drawFittedText(value, (int)c.r.getX(), (int)ly + 22, (int)c.r.getWidth(), 18, juce::Justification::centredTop, 1, 0.7f);
}

void drawButton(Graphics &g, const Ctl &c, bool on, const String &value)
{
    float bw = c.wide ? std::min(c.r.getWidth() - 12.0f, 170.0f) : 62.0f;
    Rectangle<float> b(c.cx - bw * 0.5f, c.cy - 16.0f, bw, 30.0f);
    const float rad = 4.0f;
    g.setColour(Colour(0xff040405)); g.fillRoundedRectangle(b.expanded(2.2f), rad + 2.0f);
    g.setColour(Colour(0x22ffffff)); g.drawLine(b.getX() - 1, b.getBottom() + 2.6f, b.getRight() + 1, b.getBottom() + 2.6f, 1.0f);
    if (on) {
        for (int i = 6; i >= 1; i--) {
            g.setColour(AMBER.withAlpha(0.07f + 0.04f * (float)(6 - i)));
            g.fillRoundedRectangle(b.expanded((float)i * 1.1f + 0.6f), rad + (float)i);
        }
        juce::ColourGradient body(Colour(0xffffffff).interpolatedWith(AMBER, 0.4f), b.getCentreX(), b.getCentreY(), AMBER.darker(0.2f), b.getRight(), b.getBottom(), true);
        g.setGradientFill(body); g.fillRoundedRectangle(b, rad);
        g.setColour(Colour(0x80ffffff)); g.drawLine(b.getX() + 3, b.getY() + 1.2f, b.getRight() - 3, b.getY() + 1.2f, 1.0f);
    } else {
        juce::ColourGradient body(Colour(0xff36332e), 0, b.getY(), Colour(0xff1a1918), 0, b.getBottom(), false);
        g.setGradientFill(body); g.fillRoundedRectangle(b, rad);
        g.setColour(AMBER.withAlpha(0.10f)); g.fillRoundedRectangle(b.reduced(8.0f, 9.0f), 2.0f);
        juce::ColourGradient sheen(Colour(0x22ffffff), 0, b.getY(), Colour(0x00ffffff), 0, b.getCentreY(), false);
        g.setGradientFill(sheen); g.fillRoundedRectangle(b.reduced(1.0f, 0.5f), rad);
        g.setColour(Colour(0x40ffffff)); g.drawLine(b.getX() + 3, b.getY() + 1.0f, b.getRight() - 3, b.getY() + 1.0f, 0.8f);
    }
    g.setColour(Colour(0xff020202)); g.drawRoundedRectangle(b, rad, 1.0f);
    g.setFont(F().label(14.5f));
    g.setColour(on || c.mode == Ctl::CYCLE ? C_WHITE : Colour(0xffc4c6c9));
    g.drawFittedText(c.label, (int)c.r.getX(), (int)b.getBottom() + 6, (int)c.r.getWidth(), 18, juce::Justification::centredTop, 1, 0.7f);
    if (c.mode == Ctl::CYCLE) {
        g.setFont(F().oled(15.0f));
        g.setColour(AMBER.brighter(0.25f));
        g.drawFittedText(value, (int)c.r.getX(), (int)b.getBottom() + 26, (int)c.r.getWidth(), 18, juce::Justification::centredTop, 1, 0.6f);
    }
}

/* an LED row: the names over the LEDs; LED i lit or not */
Rectangle<float> ledCell(const Ctl &c, int i)
{
    float cw = c.r.getWidth() / (float)c.names.size();
    return { c.r.getX() + cw * (float)i, c.r.getY(), cw, c.r.getHeight() };
}
void drawLed(Graphics &g, const Ctl &c, int i, bool lit)
{
    auto cell = ledCell(c, i);
    float cx = cell.getCentreX();
    g.setFont(F().label(15.0f));
    g.setColour(lit ? C_WHITE : C_DIM);
    g.drawText(c.names[(size_t)i], Rectangle<float>(cell.getX(), cell.getY() + 4, cell.getWidth(), 18), juce::Justification::centred);
    Rectangle<float> led(cx - 8.0f, cell.getY() + 30.0f, 16.0f, 16.0f);
    g.setColour(Colour(0xff050505)); g.fillEllipse(led.expanded(2.0f));
    if (lit) {
        for (int r = 7; r >= 1; r--) { g.setColour(AMBER.withAlpha(0.07f)); g.fillEllipse(led.expanded((float)r)); }
        juce::ColourGradient lg(AMBER.brighter(0.8f), cx - 2, led.getY() + 3, AMBER.darker(0.1f), cx, led.getBottom(), true);
        g.setGradientFill(lg); g.fillEllipse(led);
    } else {
        g.setColour(AMBER.withMultipliedBrightness(0.22f)); g.fillEllipse(led);
        g.setColour(Colour(0x30ffffff)); g.fillEllipse(led.reduced(5.0f).translated(-1.5f, -1.5f));
    }
}

/* a value in the display: ice blue, the display's font */
void drawValue(Graphics &g, const Ctl &c, const String &v)
{
    g.setFont(F().oled(c.r.getHeight() * 0.62f));
    g.setColour(C_OLED.withAlpha(0.18f));
    g.drawText(v, c.r.reduced(8, 0).translated(0, 1.0f), juce::Justification::centredRight, false);
    g.setColour(C_OLED);
    g.drawText(v, c.r.reduced(8, 0), juce::Justification::centredRight, false);
}

/* the default (the INIT sound's) value of a parameter, as the control shows it */
float defValue(int p) { return info(p).def; }

/* a control at a value: v in the parameter's units (a knob 0..1, a choice its index) */
void paintCtl(Graphics &g, const Ctl &c, float v, int led = -1, bool lit = false)
{
    switch (c.kind) {
    case Ctl::KNOB: {
        auto in = info(c.p);
        float t = in.cont ? v : v / (float)std::max(1, in.steps - 1);
        drawKnob(g, c, t, valueText(c.p, v), (int)std::lround(v));
        break;
    }
    case Ctl::BUTTON: drawButton(g, c, lit, c.p >= 0 ? valueText(c.p, v) : String()); break;
    case Ctl::LEDS: drawLed(g, c, led, lit); break;
    case Ctl::VALUE: drawValue(g, c, valueText(c.p, v)); break;
    case Ctl::IMAGE: g.drawImageAt(c.pic, (int)c.r.getX(), (int)c.r.getY()); break;
    }
}

/* ---------------------------------------------------------------------------------------- pages --- */
#define MOD(m, p) ((m) ? M(P_MOD2 + (p)) : M(P_MOD1 + (p)))

Page oscPage()
{
    Builder b("OSC", 0);
    b.sec("OSCILLATORS", 8, 652);
    b.sec("MIXER", 668, 604);
    /* OSC 1: OCTAVE, WAVE; HARD SYNC, KB RESET */
    b.T(22, 54, "1", true);
    b.S(M(P_O1_OCT), "OCTAVE", 120, 126, { "16'", "8'", "4'", "2'" });
    b.K(M(P_O1_WAVE), "WAVE", 276, 126, KD, 8);
    b.B(M(P_SYNC), "HARD SYNC", 430, 126);
    b.B(M(P_KBRESET), "KB RESET", 570, 126);
    /* OSC 2: OCTAVE, WAVE, FREQUENCY, BEAT FREQ */
    b.T(22, 236, "2", true);
    b.S(M(P_O2_OCT), "OCTAVE", 120, 312, { "16'", "8'", "4'", "2'" });
    b.K(M(P_O2_WAVE), "WAVE", 276, 312, KD, 4);
    { auto &k = b.K(M(P_O2_FREQ), "FREQUENCY", 430, 312, KD, 5); k.minT = "-7"; k.maxT = "+7"; }
    { auto &k = b.K(M(P_O2_BEAT), "BEAT FREQ", 578, 312, KD, 6); k.minT = "-3.5"; k.maxT = "+3.5"; }
    /* DUO: KB CTRL, DUO MODE */
    b.L(M(P_KBCTRL), { "LO", "OFF", "HI" }, 200, 500, 240, "KB CTRL");
    b.B(M(P_DUO), "DUO MODE", 430, 500);
    /* the MIXER: five levels, each with its ON under it */
    const int lv[5] = { P_MX_O1, P_MX_SUB, P_MX_O2, P_MX_NOISE, P_MX_FB }, on[5] = { P_ON_O1, P_ON_SUB, P_ON_O2, P_ON_NOISE, P_ON_FB };
    const char *nm[5] = { "OSC 1", "SUB", "OSC 2", "NOISE", "FDBK" };
    for (int i = 0; i < 5; i++) {
        float cx = 668.0f + 62.0f + (float)i * 120.0f;
        auto &k = b.K(M(lv[i]), nm[i], cx, 190, 84, i < 4 ? i : 12);
        (void)k;
        b.B(M(on[i]), "ON", cx, 420, Ctl::TOGGLE, 108);
    }
    b.pg.extra.push_back([](Graphics &g) {     /* the divider between OSC 1 and OSC 2 */
        g.setColour(Colour(0x90000000)); g.drawLine(24, 222, 644, 222, 1.0f);
        g.setColour(Colour(0x14ffffff)); g.drawLine(24, 223, 644, 223, 1.0f);
        g.setColour(Colour(0xffc9cacc)); g.setFont(F().heading(13.0f));
        g.drawText(String::fromUTF8("5 = UNITY  \xc2\xb7  ABOVE DRIVES THE FILTER"), Rectangle<float>(668, 520, 604, 20), juce::Justification::centred);
    });
    return b.pg;
}

void egPage(Builder &b, int base, float x0, float w, int qrow)
{
    const char *kn[8] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "DELAY", "HOLD", "VEL AMT", "KB TRACK" };
    const int ke[8] = { E_A, E_D, E_S, E_R, E_DELAY, E_HOLD, E_VEL, E_KB };
    float cw = w / 4.0f;
    for (int i = 0; i < 8; i++) {
        float cx = x0 + cw * ((float)(i % 4) + 0.5f), cy = i < 4 ? 126.0f : 318.0f;
        int q = -1;
        if (qrow >= 0) q = (i < 4 ? qrow : qrow + 1) * 4 + i % 4;
        b.K(M(base + ke[i]), kn[i], cx, cy, KD, q);
    }
    const char *bn[5] = { "MULTI TRIG", "RESET", "SYNC", "LOOP", "LATCH ON" };
    const int be[5] = { E_MULTI, E_RESET, E_SYNC, E_LOOP, E_LATCH };
    float bw = w / 5.0f;
    for (int i = 0; i < 5; i++) b.B(M(base + be[i]), bn[i], x0 + bw * ((float)i + 0.5f), 506, Ctl::TOGGLE, bw - 6);
}

Page filterPage()
{
    Builder b("FILTER", 1);
    b.sec("FILTER", 8, 516);
    b.sec("FILTER EG", 532, 740);
    { auto &k = b.K(M(P_CUTOFF), "CUTOFF", 266, 150, KC, 1); k.minT = "20Hz"; k.maxT = "20kHz"; }
    { auto &k = b.K(M(P_RES), "RESONANCE", 84, 126, KD, 0); (void)k; }
    { auto &k = b.K(M(P_DRIVE), "MULTIDRIVE", 448, 126, KD, 2); (void)k; }
    { auto &k = b.K(M(P_EGAMT), "EG AMT", 150, 376, KD, 12); k.minT = "-5"; k.maxT = "+5"; }
    { auto &k = b.K(M(P_KBTRACK), "KB TRACK", 382, 376, KD, 13); k.minT = "0"; k.maxT = "2:1"; }
    b.L(M(P_SLOPE), { "6", "12", "18", "24" }, 266, 520, 320, "SLOPE  dB/OCT");
    egPage(b, P_FEG, 540, 724, 1);
    return b.pg;
}

Page ampPage()
{
    Builder b("AMP", 2);
    b.sec("AMP EG", 8, 752);
    b.sec("GLIDE", 768, 252);
    b.sec("OUTPUT", 1028, 244);
    egPage(b, P_AEG, 16, 736, 0);
    b.K(M(P_GL_TIME), "TIME", 894, 126, KD, 8);
    b.L(M(P_GL_OSC), { "1", "BOTH", "2" }, 894, 262, 216, "OSC");
    b.L(M(P_GL_TYPE), { "LCR", "LCT", "EXP" }, 894, 374, 216, "TYPE");
    b.B(M(P_GL_GATED), "GATED", 812, 506, Ctl::TOGGLE, 80);
    b.B(M(P_GL_LEGATO), "LEGATO", 894, 506, Ctl::TOGGLE, 80);
    b.B(M(P_GL_ON), "ON", 976, 506, Ctl::TOGGLE, 80);
    b.K(M(P_VOLUME), "VOLUME", 1150, 126, KD, 9);
    { auto &k = b.K(M(P_FINE), "FINE TUNE", 1150, 318, KD); k.minT = "-1"; k.maxT = "+1"; }
    b.B(M(P_KB_OCT), "KB OCTAVE", 1150, 492, Ctl::CYCLE, 140);
    return b.pg;
}

Page modPage()
{
    Builder b("MOD", 3);
    for (int m = 0; m < 2; m++) {     /* each bus: its four knobs in a row (MOD 1 Q-Links 13-16, MOD 2 9-12) */
        float x0 = m ? 644.0f : 8.0f;
        b.sec(m ? "MOD 2" : "MOD 1", x0, 628);
        { auto &k = b.K(MOD(m, M_RATE), m ? "LFO 2 RATE" : "LFO 1 RATE", x0 + 88, 126, KD, m * 4); k.minT = ".1"; k.maxT = "100"; }
        { auto &k = b.K(MOD(m, M_PITCH), "PITCH AMT", x0 + 238, 126, KD, m * 4 + 1); k.minT = "-5"; k.maxT = "+5"; }
        { auto &k = b.K(MOD(m, M_FILTER), "FILTER AMT", x0 + 388, 126, KD, m * 4 + 2); k.minT = "-5"; k.maxT = "+5"; }
        { auto &k = b.K(MOD(m, M_AMT), m ? "MOD 2 AMT" : "MOD 1 AMT", x0 + 538, 126, KD, m * 4 + 3); k.minT = "-5"; k.maxT = "+5"; }
        b.S(MOD(m, M_SOURCE), "SOURCE", x0 + 112, 336, { "TRI", "SQR", "SAW", "RAMP", "S+H", "EG/PGM" });
        b.L(MOD(m, M_PITCH_OSC), { "1", "BOTH", "2" }, x0 + 316, 318, 190, "PITCH OSC");
        auto &d = b.B(MOD(m, M_DEST), "DEST", x0 + 518, 316, Ctl::CYCLE, 190);
        d.wide = true;
        b.B(MOD(m, M_HI), "HI RANGE", x0 + 112, 508);
        b.B(MOD(m, M_SYNC), "SYNC", x0 + 316, 508);
        b.B(MOD(m, M_KBRESET), "KB RESET", x0 + 518, 508);
    }
    return b.pg;
}

Page arpPage()
{
    Builder b("ARP", 4);
    b.sec("ARPEGGIATOR", 8, 752);
    b.sec("SEQUENCER", 768, 504);
    { auto &k = b.K(M(P_AR_RATE), "RATE", 100, 126, KD, 0); k.minT = "2"; k.maxT = "280"; }
    b.K(M(P_AR_GATE), "GATE LENGTH", 250, 126, KD, 1);
    b.K(M(P_AR_SWING), "SWING", 400, 126, KD, 2);
    b.B(M(P_AR_DIV), "CLOCK DIV", 560, 116, Ctl::CYCLE, 130);
    b.B(M(P_AR_SYNC), "SYNC", 690, 116);
    b.L(M(P_AR_PATTERN), { "UP", "DWN", "ORDR", "RND", "REC", "SEQ" }, 384, 290, 690, "PATTERN");
    b.L(M(P_AR_RANGE), { "-2", "-1", "0", "+1", "+2" }, 270, 400, 460, "RANGE");
    b.B(M(P_AR_BF), "BACK/FORTH", 580, 400);
    b.B(M(P_AR_INVERT), "INVERT", 700, 400);
    b.B(M(P_AR_ON), "ON", 160, 516);
    b.B(M(P_AR_LATCH), "LATCH", 320, 516);
    /* the sequencer: REST, TIE, CLEAR (presses); its 64 steps on four pages of 4 x 4 square steps (a UI-only value: the
       page shown, < PAGE and PAGE > step it): the length dim, the step playing bright */
    b.B(X_REST, "REST", 862, 80, Ctl::MOMENTARY);
    b.B(X_TIE, "TIE", 1020, 80, Ctl::MOMENTARY);
    b.B(X_CLEAR, "CLEAR", 1178, 80, Ctl::MOMENTARY);
    const int NP = 4;
    const String LS = "Local/" + String(NP) + "/seqpage";
    const float gx = 792, gy = 156, sq = 84, gap = 12;
    auto cell = [=](int j) { return Rectangle<float>(gx + (sq + gap) * (float)(j % 4), gy + (sq + gap) * (float)(j / 4), sq, sq); };
    const Rectangle<float> area(780, 136, 484, 408);
    const float dx = 1212, dy = 186;       /* the page dots */
    for (int k = 0; k < NP; k++) {
        /* the page: its 16 empty steps with their numbers, the dots with this page lit */
        Ctl c; c.kind = Ctl::IMAGE; c.r = area;
        c.pic = Image(Image::RGB, (int)area.getWidth(), (int)area.getHeight(), true);
        b.pg.ctls.push_back(c);
        b.pg.ctls.back().show = { { LS, k, k, NP } };
        b.pg.ctls.back().p = -2 - k;      /* (drawn later, on the background: see background()) */
        for (int j = 0; j < 16; j++) {
            int i = k * 16 + j;
            for (int lit = 0; lit < 2; lit++) {
                Ctl l; l.kind = Ctl::IMAGE; l.r = cell(j).reduced(4);
                l.pic = Image(Image::ARGB, (int)l.r.getWidth(), (int)l.r.getHeight(), true);
                Graphics g(l.pic);
                auto rr = Rectangle<float>(0, 0, l.r.getWidth(), l.r.getHeight());
                if (lit) {
                    juce::ColourGradient lg(AMBER.brighter(0.7f), rr.getCentreX(), rr.getY(), AMBER, rr.getCentreX(), rr.getBottom(), false);
                    g.setGradientFill(lg); g.fillRoundedRectangle(rr, 5);
                    g.setColour(Colour(0x90ffffff)); g.drawLine(6, 2, rr.getWidth() - 6, 2, 1.2f);
                } else {
                    g.setColour(AMBER.withMultipliedBrightness(0.42f)); g.fillRoundedRectangle(rr, 5);
                    g.setColour(Colour(0x30ffffff)); g.fillRoundedRectangle(rr.withHeight(10).reduced(3, 2), 3);
                }
                g.setColour(lit ? Colour(0xff2a1a05) : Colour(0xffffe2b0));
                g.setFont(F().label(16.0f));
                g.drawText(String(i + 1), rr.reduced(8, 6), juce::Justification::bottomRight);
                l.show = { { LS, k, k, NP },
                           lit ? Cond{ H(X_SEQSTEP), i + 1, i + 1, KS_SEQ_MAX + 1 } : Cond{ H(X_SEQLEN), i + 1, KS_SEQ_MAX, KS_SEQ_MAX + 1 } };
                b.pg.ctls.push_back(l);
            }
        }
        /* < PAGE and PAGE >: each a key for this page, setting the page before / after */
        auto &pv = b.B(-1, "< PAGE", 1222, 322, Ctl::SET, 92);
        pv.local = LS; pv.localSteps = NP; pv.setTo = (k + NP - 1) % NP; pv.litNever = true; pv.show = { { LS, k, k, NP } };
        auto &nx = b.B(-1, "PAGE >", 1222, 430, Ctl::SET, 92);
        nx.local = LS; nx.localSteps = NP; nx.setTo = (k + 1) % NP; nx.litNever = true; nx.show = { { LS, k, k, NP } };
    }
    /* the pages' pictures: the background, the empty steps, the page's numbers, its dot lit */
    b.pg.extra.push_back([](Graphics &g) {
        g.setColour(Colour(0xffc9cacc)); g.setFont(F().heading(12.5f));
        g.drawText(String::fromUTF8("REC: KEYS WRITE STEPS  \xc2\xb7  SEQ + ON: A KEY PLAYS IT"), Rectangle<float>(768, 548, 504, 18), juce::Justification::centred);
    });
    pageArt = [=](Graphics &g, int k) {
        for (int j = 0; j < 16; j++) {
            auto r = cell(j).reduced(4);
            g.setColour(Colour(0xff050506)); g.fillRoundedRectangle(r.expanded(2.5f), 7);
            g.setColour(Colour(0xff1d1c1a)); g.fillRoundedRectangle(r, 5);
            g.setColour(Colour(0x16ffffff)); g.fillRoundedRectangle(r.withHeight(10).reduced(3, 2), 3);
            g.setColour(C_DIM); g.setFont(F().label(16.0f));
            g.drawText(String(k * 16 + j + 1), r.reduced(8, 6), juce::Justification::bottomRight);
        }
        g.setFont(F().heading(13.0f)); g.setColour(Colour(0xffc9cacc));
        g.drawText("PAGE", Rectangle<float>(dx - 46, dy - 40, 92, 16), juce::Justification::centred);
        for (int d = 0; d < 4; d++) {
            float x = dx - 33 + 22.0f * (float)d;
            Rectangle<float> led(x - 7, dy - 7, 14, 14);
            g.setColour(Colour(0xff050505)); g.fillEllipse(led.expanded(2));
            if (d == k) {
                for (int r = 6; r >= 1; r--) { g.setColour(AMBER.withAlpha(0.08f)); g.fillEllipse(led.expanded((float)r)); }
                g.setColour(AMBER); g.fillEllipse(led);
            } else { g.setColour(AMBER.withMultipliedBrightness(0.22f)); g.fillEllipse(led); }
            g.setColour(d == k ? C_WHITE : C_DIM); g.setFont(F().label(13.0f));
            g.drawText(String(d + 1), Rectangle<float>(x - 10, dy + 12, 20, 14), juce::Justification::centred);
        }
        g.setColour(C_DIM); g.setFont(F().label(13.0f));
        g.drawText(String(k * 16 + 1) + "-" + String(k * 16 + 16), Rectangle<float>(dx - 46, dy + 36, 92, 16), juce::Justification::centred);
    };
    return b.pg;
}


Page reverbPage()
{
    Builder b("REVERB", 5);
    b.pg.sub = 1;                        /* (F6 pressed again: SCREEN first) */
    b.sec("REVERB", 8, 1264);
    /* four large knobs, the Q-Links 13-16 on them; ON and the SPACE under them */
    const float cw = 1264.0f / 4.0f;
    const int ps[4] = { P_RV_DECAY, P_RV_MOD, P_RV_TONE, P_RV_MIX };
    const char *nm[4] = { "DECAY", "MODULATE", "TONE", "MIX" };
    for (int i = 0; i < 4; i++) b.K(M(ps[i]), nm[i], 8.0f + cw * ((float)i + 0.5f), 190, KC - 10, i);
    b.B(M(P_RV_ON), "ON", 8.0f + cw * 1.0f, 496);
    b.L(M(P_RV_TYPE), { "PLATE", "CATHEDRAL" }, 8.0f + cw * 2.6f, 494, 300, "SPACE");
    return b.pg;
}

/* the SCREEN page: eight menu pages in a large display, chosen with the menu keys (a UI-only value: no parameter) */
struct Screen { const char *title; std::vector<std::pair<const char *, int>> rows; };
std::vector<Screen> screens()
{
    auto m = [](int k, int p) { return MOD(k, p); };
    return {
        { "MOD 1", { { "MOD WHEEL", m(0, M_MW) }, { "VELOCITY", m(0, M_VEL) }, { "AFTERTOUCH", m(0, M_AT) }, { "PGM SOURCE", m(0, M_PGM_SRC) },
                     { "PGM DEST", m(0, M_PGM_DEST) }, { "LFO KB TRACK", m(0, M_KBTRK) } } },
        { "MOD 2", { { "MOD WHEEL", m(1, M_MW) }, { "VELOCITY", m(1, M_VEL) }, { "AFTERTOUCH", m(1, M_AT) }, { "PGM SOURCE", m(1, M_PGM_SRC) },
                     { "PGM DEST", m(1, M_PGM_DEST) }, { "LFO KB TRACK", m(1, M_KBTRK) } } },
        { "ROUTING", { { "MOD 1 SOURCE", m(0, M_SOURCE) }, { "MOD 1 PITCH>", m(0, M_PITCH_OSC) }, { "MOD 1 DEST", m(0, M_DEST) },
                       { "MOD 2 SOURCE", m(1, M_SOURCE) }, { "MOD 2 PITCH>", m(1, M_PITCH_OSC) }, { "MOD 2 DEST", m(1, M_DEST) } } },
        { "FILTER EG", { { "EXP ATTACK", M(EF(E_EXP)) }, { "CLOCK DIV", M(EF(E_DIV)) }, { "MULTI TRIG", M(EF(E_MULTI)) }, { "RESET", M(EF(E_RESET)) },
                         { "SYNC", M(EF(E_SYNC)) }, { "LOOP", M(EF(E_LOOP)) }, { "LATCH ON", M(EF(E_LATCH)) } } },
        { "AMP EG", { { "EXP ATTACK", M(EA(E_EXP)) }, { "CLOCK DIV", M(EA(E_DIV)) }, { "MULTI TRIG", M(EA(E_MULTI)) }, { "RESET", M(EA(E_RESET)) },
                      { "SYNC", M(EA(E_SYNC)) }, { "LOOP", M(EA(E_LOOP)) }, { "LATCH ON", M(EA(E_LATCH)) } } },
        { "ARP / SEQ", { { "PATTERN", M(P_AR_PATTERN) }, { "RANGE", M(P_AR_RANGE) }, { "CLOCK DIV", M(P_AR_DIV) }, { "GATE LENGTH", M(P_AR_GATE) },
                         { "SWING", M(P_AR_SWING) }, { "RATE", M(P_AR_RATE) }, { "SYNC", M(P_AR_SYNC) } } },
        { "KEYS", { { "KB OCTAVE", M(P_KB_OCT) }, { "PRIORITY", M(P_PRIORITY) }, { "BEND UP", M(P_BEND_UP) }, { "BEND DOWN", M(P_BEND_DN) },
                    { "BEND DEST", M(P_BEND_DEST) }, { "FINE TUNE", M(P_FINE) } } },
        { "VOICE", { { "DUO MODE", M(P_DUO) }, { "KB CTRL", M(P_KBCTRL) }, { "HARD SYNC", M(P_SYNC) }, { "OSC KB RESET", M(P_KBRESET) },
                     { "GLIDE TYPE", M(P_GL_TYPE) }, { "GLIDE OSC", M(P_GL_OSC) }, { "QUALITY", M(P_QUALITY) } } },
    };
}

Page screenPage(const std::vector<Screen> &scr)
{
    Builder b("SCREEN", 5);
    b.sec("MENU", 8, 892);
    b.sec("PATCH", 908, 364);
    const int NS = (int)scr.size();
    const String LS = "Local/" + String(NS) + "/screen";
    /* the menu keys: lit on their own page; a press shows it */
    for (int k = 0; k < NS; k++) {
        float cx = 8.0f + 112.0f + 222.0f * (float)(k % 4), cy = k < 4 ? 70.0f : 146.0f;
        auto key = [&](int a, int z, bool lit) {
            if (a > z) return;
            auto &c = b.B(-1, scr[(size_t)k].title, cx, cy, Ctl::SET, 200);
            c.wide = true; c.local = LS; c.localSteps = NS; c.setTo = k;
            c.litAlways = lit; c.litNever = !lit;
            c.show = { { LS, a, z, NS } };
        };
        key(0, k - 1, false);
        key(k + 1, NS - 1, false);
        key(k, k, true);
    }
    /* the display: each page's picture (its title, its rows' names), its values each a control */
    const Rectangle<float> o(28, 200, 852, 352);
    const float th = 46, rh = 44;
    for (int k = 0; k < NS; k++) {
        auto &s = scr[(size_t)k];
        Ctl c; c.kind = Ctl::IMAGE; c.r = o;
        c.pic = Image(Image::RGB, (int)o.getWidth(), (int)o.getHeight(), true);
        {
            Graphics g(c.pic);
            g.fillAll(Colour(0xff050505));
            juce::ColourGradient gl(Colour(0xff040506), 0, 0, Colour(0xff0d1013), o.getWidth(), o.getHeight(), false);
            g.setGradientFill(gl); g.fillRect(Rectangle<float>(0, 0, o.getWidth(), o.getHeight()));
            g.setFont(F().oled(24.0f));
            g.setColour(C_OLED);
            g.drawText(s.title, Rectangle<float>(22, 10, 500, th - 12), juce::Justification::centredLeft);
            g.setColour(C_OLED.withAlpha(0.55f));
            g.setFont(F().oled(16.0f));
            g.drawText(String(k + 1) + "/" + String(NS), Rectangle<float>(o.getWidth() - 100, 10, 80, th - 12), juce::Justification::centredRight);
            g.setColour(C_OLED.withAlpha(0.3f)); g.fillRect(16.0f, th, o.getWidth() - 32, 1.5f);
            for (size_t i = 0; i < s.rows.size(); i++) {
                float y = th + 6 + rh * (float)i;
                if (i % 2 == 1) { g.setColour(C_OLED.withAlpha(0.04f)); g.fillRect(Rectangle<float>(12, y, o.getWidth() - 24, rh)); }
                g.setFont(F().oled(21.0f));
                g.setColour(C_OLED.withAlpha(0.8f));
                g.drawText(s.rows[i].first, Rectangle<float>(26, y, 440, rh), juce::Justification::centredLeft);
            }
            /* the glass: a soft reflection over it */
            juce::Path refl;
            refl.startNewSubPath(0, 0); refl.lineTo(o.getWidth() * 0.55f, 0); refl.lineTo(o.getWidth() * 0.32f, o.getHeight()); refl.lineTo(0, o.getHeight()); refl.closeSubPath();
            g.setColour(Colour(0x0cffffff)); g.fillPath(refl);
        }
        c.show = { { LS, k, k, NS } };
        b.pg.ctls.push_back(c);
        for (size_t i = 0; i < s.rows.size(); i++) {
            Ctl v; v.kind = Ctl::VALUE; v.p = s.rows[i].second;
            v.r = Rectangle<float>(o.getX() + 460, o.getY() + th + 6 + rh * (float)i, o.getWidth() - 480, rh);
            v.show = { { LS, k, k, NS } };
            b.pg.ctls.push_back(v);
        }
    }
    b.pg.extra.push_back([o](Graphics &g) { ks_art::bezel(g, o.expanded(6)); });
    /* PATCH: VOLUME, INIT, QUALITY, KB OCTAVE */
    b.K(M(P_VOLUME), "VOLUME", 1090, 126, 96, 0);
    b.B(X_INIT, "INIT", 1000, 320, Ctl::MOMENTARY);
    b.B(M(P_QUALITY), "QUALITY", 1180, 320, Ctl::CYCLE, 140);
    b.L(M(P_KB_OCT), { "-2", "-1", "0", "+1", "+2" }, 1090, 480, 320, "KB OCTAVE");
    b.pg.extra.push_back([](Graphics &g) {
        g.setColour(C_DIM); g.setFont(F().heading(12.0f));
        g.drawText(String::fromUTF8("TAP A VALUE AND DRAG  \xc2\xb7  DOUBLE TAP: THE MPC'S EDITOR"), Rectangle<float>(8, 562, 892, 16), juce::Justification::centred);
    });
    return b.pg;
}

/* ---------------------------------------------------------------------------------- background --- */
Image panelFace()
{
    static Image face;
    if (!face.isValid()) face = ks_art::panel(TW, TH);
    return face;
}

Image background(const Page &pg)
{
    Image img(Image::RGB, TW, TH, true);
    Graphics g(img);
    g.drawImage(panelFace(), Rectangle<float>(0, 0, (float)TW, (float)TH), juce::RectanglePlacement::stretchToFit);
    for (auto &s : pg.secs) {
        auto plate = s.r.withTrimmedTop(24).reduced(3, 0);
        g.setColour(Colour(0x26000000)); g.fillRoundedRectangle(plate, 5);
        g.setColour(Colour(0x44000000)); g.drawRoundedRectangle(plate, 5, 1.0f);
        g.setColour(Colour(0x12ffffff)); g.drawLine(plate.getX() + 4, plate.getBottom() + 0.5f, plate.getRight() - 4, plate.getBottom() + 0.5f, 1.0f);
        auto hf = F().heading(15.0f);
        float tw = juce::GlyphArrangement::getStringWidth(hf, s.title), cx = s.r.getCentreX(), hy = s.r.getY() + 11;
        g.setColour(AMBER.withAlpha(0.55f));
        g.drawLine(s.r.getX() + 14, hy, cx - tw * 0.5f - 10, hy, 1.5f);
        g.drawLine(cx + tw * 0.5f + 10, hy, s.r.getRight() - 14, hy, 1.5f);
        g.setColour(Colour(0xffeceded)); g.setFont(hf);
        g.drawText(s.title, Rectangle<float>(cx - tw * 0.5f - 6, hy - 10, tw + 12, 20), juce::Justification::centred);
    }
    for (auto &t : pg.texts) {
        if (t.tag) {
            g.setFont(F().heading(15.0f));
            float w = juce::GlyphArrangement::getStringWidth(F().heading(15.0f), t.t) + 14;
            Rectangle<float> r(t.r.getX(), t.r.getY() - 2, w, 24);
            g.setColour(Colour(0xffd9d9d6)); g.drawRoundedRectangle(r, 3, 1.4f);
            g.drawText(t.t, r, juce::Justification::centred);
        } else {
            g.setColour(Colour(0xffc9cacc)); g.setFont(F().heading(13.5f));
            g.drawText(t.t, t.r, juce::Justification::centred);
        }
    }
    for (auto &f : pg.extra) f(g);
    /* the bottom strip: the name, the page; the maker's tag */
    auto brand = F().heading(22.0f).withExtraKerningFactor(0.28f);
    float nw = juce::GlyphArrangement::getStringWidth(brand, "KONSEQUENT");
    g.setFont(brand);
    g.setColour(Colour(0xfff2f2f0)); g.drawText("KONSEQUENT", Rectangle<float>(18, 592, 300, 30), juce::Justification::centredLeft);
    g.setColour(AMBER); g.drawText("73", Rectangle<float>(18 + nw + 8, 592, 60, 30), juce::Justification::centredLeft);
    g.setColour(Colour(0xffa9abae)); g.setFont(F().heading(15.0f));
    g.drawText(pg.name, Rectangle<float>(18 + nw + 70, 592, 300, 30), juce::Justification::centredLeft);
    auto tag = juce::ImageCache::getFromMemory(BinaryData::swtdr34mztag_png, BinaryData::swtdr34mztag_pngSize);
    if (tag.isValid()) {
        float th = 18, tw = th * (float)tag.getWidth() / (float)tag.getHeight();
        g.drawImage(tag, Rectangle<float>((float)TW - 20 - tw, 598, tw, th), juce::RectanglePlacement::centred);
    }
    return img;
}

/* the page's dust, smudges and scratches (over the controls too) */
Image pageGrime;
/* the background cut at r with the control drawn on it, the grime over both */
Image cut(const Image &bg, juce::Rectangle<int> r, std::function<void(Graphics &)> paint)
{
    Image out(Image::RGB, r.getWidth(), r.getHeight(), true);
    Graphics g(out);
    g.drawImageAt(bg, -r.getX(), -r.getY());
    g.addTransform(juce::AffineTransform::translation((float)-r.getX(), (float)-r.getY()));
    paint(g);
    return out;
}

void writePng(const Image &img, const juce::File &f)
{
    f.deleteFile();
    juce::FileOutputStream os(f);
    juce::PNGImageFormat().writeImageToStream(img, os);
}
var rectVar(juce::Rectangle<int> r) { return juce::Array<var>{ r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
var condsVar(const std::vector<Cond> &cs)
{
    juce::Array<var> a;
    for (auto &c : cs)
        a.add(c.a == c.b ? "IndexedEnabling/" + String(c.a) + "/" + String(c.steps) + "/" + c.h
                         : "RangedEnabling/" + String(c.a) + "/" + String(c.b) + "/" + String(c.steps) + "/" + c.h);
    return a;
}
} // namespace

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) { std::fprintf(stderr, "usage: %s <out folder> [--preview]\n", argv[0]); return 2; }
    bool preview = argc > 2 && String(argv[2]) == "--preview";
    juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
    dir.deleteRecursively();
    dir.createDirectory();
    juce::SharedResourcePointer<ks_ui::UiResources> res;
    auto scr = screens();
    std::vector<Page> pages = { oscPage(), filterPage(), ampPage(), modPage(), arpPage(), screenPage(scr), reverbPage() };
    juce::Array<var> pageList;
    int pn = 0;
    for (auto &pg : pages) {
        String tag = pg.name.toLowerCase();
        Image bg = background(pg);                /* (the dust and smudges on the panel itself, under every control) */
        pageGrime = ks_art::grime(TW, TH, 1.0f, 0x37u + (juce::uint32)pg.key * 977u + (juce::uint32)pg.sub * 31u);
        { Graphics gg(bg); gg.drawImageAt(pageGrime, 0, 0); }
        Image bgg = bg;
        for (auto &c : pg.ctls)               /* (the sequencer's pages: the background with that page's steps) */
            if (c.kind == Ctl::IMAGE && c.p <= -2) {
                Graphics g(c.pic);
                g.drawImageAt(bg, -(int)c.r.getX(), -(int)c.r.getY());
                g.addTransform(juce::AffineTransform::translation(-c.r.getX(), -c.r.getY()));
                if (pageArt) pageArt(g, -2 - c.p);
                c.p = -1;
            }
        if (preview) {                   /* the page as the MPC shows it: the INIT sound, the first display page */
            Graphics g(bg);
            for (auto &c : pg.ctls) {
                bool shown = true;
                for (auto &cd : c.show) {
                    int v = cd.h.startsWith("Local") ? 0 : cd.h == H(X_SEQLEN) ? 12 : cd.h == H(X_SEQSTEP) ? 5 : 0;
                    shown = shown && v >= cd.a && v <= cd.b;
                }
                if (!shown) continue;
                float v = c.p >= 0 ? defValue(c.p) : 0;
                if (c.kind == Ctl::LEDS) for (int i = 0; i < (int)c.names.size(); i++) paintCtl(g, c, v, i, (int)std::lround(v) == i);
                else if (c.kind == Ctl::BUTTON) paintCtl(g, c, v, -1, c.litAlways || (!c.litNever && c.mode == Ctl::TOGGLE && v > 0.5f));
                else paintCtl(g, c, v);
            }
            writePng(bg, dir.getChildFile(String(++pn) + "-" + pg.name + ".png"));
            continue;
        }
        writePng(bgg, dir.getChildFile(tag + "_panel.png"));
        juce::Array<var> list;
        int k = 0;
        for (auto &c : pg.ctls) {
            auto *o = new juce::DynamicObject();
            String base = tag + "_" + String(k++).paddedLeft('0', 3);
            o->setProperty("handle", c.local.isNotEmpty() ? c.local : c.p >= 0 ? H(c.p) : String());
            o->setProperty("id", c.p >= 0 ? "p" + String(c.p) : String("local"));
            o->setProperty("show", condsVar(c.show));
            o->setProperty("q", c.q);
            auto in = c.p >= 0 ? info(c.p) : Info{ false, c.localSteps, {}, false, 0 };
            int steps = c.local.isNotEmpty() ? c.localSteps : in.steps;
            o->setProperty("steps", steps);
            juce::Array<var> names;
            for (auto &t : in.names) names.add(t);
            o->setProperty("names", c.local.isNotEmpty() ? juce::Array<var>() : names);
            auto r = c.r.getSmallestIntegerContainer();
            if (c.kind == Ctl::KNOB || c.kind == Ctl::VALUE) {
                int frames = in.cont ? std::max(2, std::min(128, 16000 / (r.getHeight() + 1))) : steps;
                Image strip(Image::RGB, r.getWidth(), r.getHeight() * frames, true);
                {
                    Graphics sg(strip);
                    for (int f = 0; f < frames; f++) {
                        float v = in.cont ? (float)f / (float)(frames - 1) : (float)f;
                        sg.drawImageAt(cut(bg, r, [&](Graphics &g) { paintCtl(g, c, v); }), 0, f * r.getHeight());
                    }
                }
                String f = base + (c.kind == Ctl::VALUE ? "_value.png" : "_knob.png");
                writePng(strip, dir.getChildFile(f));
                o->setProperty("kind", "knob");
                o->setProperty("bipolar", in.bipolar);
                o->setProperty("rect", rectVar(r));
                o->setProperty("frames", frames);
                o->setProperty("strip", f);
            } else if (c.kind == Ctl::BUTTON) {
                o->setProperty("kind", "button");
                o->setProperty("rect", rectVar(r));
                String mode = c.mode == Ctl::CYCLE ? "cycle" : c.mode == Ctl::MOMENTARY ? "momentary" : c.mode == Ctl::SET ? "set" : "toggle";
                o->setProperty("mode", mode);
                o->setProperty("set", c.setTo);
                if (c.mode == Ctl::CYCLE) {
                    juce::Array<var> imgs, nx;
                    for (int v = 0; v < steps; v++) {
                        String f = base + "_v" + String(v) + ".png";
                        writePng(cut(bg, r, [&](Graphics &g) { paintCtl(g, c, (float)v, -1, false); }), dir.getChildFile(f));
                        imgs.add(f);
                        nx.add((v + 1) % steps);
                    }
                    o->setProperty("imgs", imgs);
                    o->setProperty("next", nx);
                } else {
                    String on = base + "_on.png", off = base + "_off.png";
                    writePng(cut(bg, r, [&](Graphics &g) { paintCtl(g, c, 1, -1, !c.litNever); }), dir.getChildFile(on));
                    writePng(cut(bg, r, [&](Graphics &g) { paintCtl(g, c, 0, -1, c.litAlways); }), dir.getChildFile(off));
                    o->setProperty("on", on);
                    o->setProperty("off", off);
                }
            } else if (c.kind == Ctl::LEDS) {
                o->setProperty("kind", "leds");
                juce::Array<var> rows;
                for (int i = 0; i < (int)c.names.size(); i++) {
                    auto rr = ledCell(c, i).getSmallestIntegerContainer();
                    auto *ro = new juce::DynamicObject();
                    ro->setProperty("rect", rectVar(rr));
                    ro->setProperty("value", i);
                    String on = base + "_led" + String(i) + "_on.png", off = base + "_led" + String(i) + "_off.png";
                    writePng(cut(bg, rr, [&](Graphics &g) { paintCtl(g, c, 0, i, true); }), dir.getChildFile(on));
                    writePng(cut(bg, rr, [&](Graphics &g) { paintCtl(g, c, 0, i, false); }), dir.getChildFile(off));
                    ro->setProperty("on", on);
                    ro->setProperty("off", off);
                    rows.add(var(ro));
                }
                o->setProperty("rows", rows);
            } else {
                String f = base + "_img.png";
                writePng(c.pic, dir.getChildFile(f));
                o->setProperty("kind", "image");
                o->setProperty("rect", rectVar(r.withSize(c.pic.getWidth(), c.pic.getHeight())));
                o->setProperty("image", f);
            }
            list.add(var(o));
        }
        auto *po = new juce::DynamicObject();
        po->setProperty("name", pg.name);
        po->setProperty("key", pg.key);
        po->setProperty("sub", pg.sub);
        po->setProperty("background", tag + "_panel.png");
        po->setProperty("controls", list);
        pageList.add(var(po));
        std::printf("%-8s %d controls\n", pg.name.toRawUTF8(), (int)pg.ctls.size());
    }
    if (preview) return 0;
    /* Program mode's Q-Links (bottom left Q-Link 1): 1-4 LFO 1 RATE, MOD 1 FILTER AMT, GLIDE, VOLUME; 5-8 the AMP EG;
       9-12 the FILTER EG; 13-16 CUTOFF, RESONANCE, MULTIDRIVE, EG AMT */
    juce::Array<var> program;
    for (int p : { M(P_MOD1 + M_RATE), M(P_MOD1 + M_FILTER), M(P_GL_TIME), M(P_VOLUME), M(EA(E_A)), M(EA(E_D)), M(EA(E_S)), M(EA(E_R)),
                   M(EF(E_A)), M(EF(E_D)), M(EF(E_S)), M(EF(E_R)), M(P_CUTOFF), M(P_RES), M(P_DRIVE), M(P_EGAMT) })
        program.add(p);
    auto *m = new juce::DynamicObject();
    m->setProperty("pages", pageList);
    m->setProperty("program", program);
    m->setProperty("nparams", NMPC);
    dir.getChildFile("manifest.json").replaceWithText(juce::JSON::toString(var(m)));
    std::printf("manifest.json in %s\n", dir.getFullPathName().toRawUTF8());
    return 0;
}
