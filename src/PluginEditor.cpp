/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), OpenAM-SP changes Alan Marcero */
#include "PluginEditor.h"
#include "PanelDialog.h"
#include "PatchFolderIO.h"
#include "WindowSize.h"
#include <cstring>

using namespace spui;
using namespace sp;
using Panel = SpPanel;

namespace
{
constexpr double SHOW_FOR = 1.6, NEWS_FOR = 3.5;     // seconds on the LCD: a touched control, a message
constexpr float UPPER_H = 512.0f / MM, TOTAL_H = (float)Panel::H / MM;
constexpr float BAND_TOP = 10.05f, BAND_BOTTOM = 16.18f, FRAME_BOTTOM = 122.88f, TITLE = 3.15f, LABEL = 2.25f, OPTION = 1.75f;
const juce::Rectangle<float> PITCH_SLOT{27.8f, 145.0f, 13.4f, 42.0f}, MOD_SLOT{57.8f, 145.0f, 13.4f, 42.0f};
const juce::Rectangle<float> KB_WELL{96.0f, 137.4f, 328.2f, 61.2f};
constexpr float CAP = 10.5f, ROW1 = 78.85f, ROW2 = 104.75f, BASE1 = 89.6f, BASE2 = 115.8f, LINE2 = 4.5f;
// An EDIT cell from its row's top: the label's baseline, the knob's centre, the readout's top
constexpr float CELL_LABEL = 1.95f, LABEL_AT = 3.6f, KNOB_AT = 11.2f, READ_AT = 18.0f, READ_H = 3.8f, CELL_CAP = 8.0f;
inline bool isMenuTrigger(const juce::MouseEvent &e) { return e.mods.isPopupMenu() || e.mods.isAltDown(); }
inline bool isSecondaryReleaseWhileLeftHeld(const juce::MouseEvent &e) noexcept
{
    return e.mods.isRightButtonDown() && !e.mods.isLeftButtonDown();
}
constexpr int PANIC_CELL = -1, ACTIVITY_CELL = -2, UNISON_ANALOG_CELL = -3;
const juce::Rectangle<float> LCD_BEZEL{33.05f, 27.8f, 64.15f, 17.5f}, LCD_OPENING{34.6f, 29.15f, 61.0f, 14.5f};
const juce::Point<float> LCD_TEXT{66.28f, 36.8f};

// FRONT's buttons: the label under each (its first line on the row's baseline), what each does, and the parameter it
// selects for its section's knob or switches. DOWN and UP leave their first line to the OCTAVE over both; SOURCE,
// DESTINATION, SYNC and EG take their print from the art (a bracket, the 1 -> 2 arrow, the polarity sign).
enum class Does { select, toggle, step, master, preset, cursor, enter, down, up };
struct Button {
    float x, y;
    const char *label;
    Does does;
    int param = -1, section = -1;
};
const Button BUTTONS[] = {
    {26.7f, ROW1, "MASTER", Does::master}, {43.2f, ROW1, "PRESET", Does::preset}, {86.0f, ROW1, "CURSOR", Does::cursor},
    {102.9f, ROW1, "ENTER", Does::enter}, {122.5f, ROW1, "LFO RATE", Does::select, P_MOD_RATE, 0},
    {151.4f, ROW1, "", Does::step, P_MOD_SRC}, {180.7f, ROW1, "OCTAVE", Does::step, P_OSC1_OCT},
    {216.1f, ROW1, "GLIDE", Does::select, P_GLIDE_RATE, 1}, {233.8f, ROW1, "FREQ", Does::select, P_OSC2_FREQ, 1},
    {251.6f, ROW1, "OCTAVE", Does::step, P_OSC2_OCT}, {278.6f, ROW1, "CUTOFF", Does::select, P_CUTOFF, 2},
    {296.4f, ROW1, "RES", Does::select, P_RESONANCE, 2}, {323.7f, ROW1, "A", Does::select, P_VOL_A, 3},
    {341.8f, ROW1, "D", Does::select, P_VOL_D, 3}, {360.0f, ROW1, "S", Does::select, P_VOL_S, 3},
    {377.8f, ROW1, "R", Does::select, P_VOL_R, 3}, {401.7f, ROW1, "OUTPUT\nON / OFF", Does::toggle, P_OUTPUT},
    {64.6f, ROW2, "GLIDE\nON / OFF", Does::toggle, P_GLIDE_ON}, {86.4f, ROW2, "\nDOWN", Does::down, P_OCTAVE},
    {101.7f, ROW2, "\nUP", Does::up, P_OCTAVE}, {122.3f, ROW2, "AMOUNT", Does::select, P_MOD_AMOUNT, 0},
    {151.4f, ROW2, "", Does::step, P_MOD_DST}, {180.4f, ROW2, "WAVE", Does::select, P_OSC1_WAVE, 1},
    {198.1f, ROW2, "LEVEL", Does::select, P_OSC1_LEVEL, 1}, {216.1f, ROW2, "", Does::toggle, P_SYNC},
    {233.9f, ROW2, "WAVE", Does::select, P_OSC2_WAVE, 1}, {251.7f, ROW2, "LEVEL", Does::select, P_OSC2_LEVEL, 1},
    {269.5f, ROW2, "KB", Does::select, P_KB_AMOUNT, 2}, {287.6f, ROW2, "", Does::select, P_EG_AMOUNT, 2},
    {305.1f, ROW2, "O.L.", Does::select, P_OVERLOAD, 2}, {323.8f, ROW2, "A", Does::select, P_FLT_A, 3},
    {341.8f, ROW2, "D", Does::select, P_FLT_D, 3}, {360.0f, ROW2, "S", Does::select, P_FLT_S, 3},
    {377.9f, ROW2, "R", Does::select, P_FLT_R, 3},
};
const juce::Point<float> SECTION_KNOBS[4] = {{142.85f, 42.75f}, {215.9f, 42.75f}, {287.6f, 42.9f}, {350.8f, 42.75f}};

// FRONT's small LEDs: lit while param has value
struct LedPlace {
    float x, y;
    int param, value;
};
const LedPlace LEDS[] = {
    {141.6f, 71.8f, P_MOD_SRC, MS_SAW}, {141.6f, 77.9f, P_MOD_SRC, MS_SQR}, {141.6f, 83.9f, P_MOD_SRC, MS_TRI},
    {161.5f, 71.8f, P_MOD_SRC, MS_RAMP}, {161.5f, 77.9f, P_MOD_SRC, MS_FILTER_EG}, {161.5f, 83.9f, P_MOD_SRC, MS_OSC2},
    {141.5f, 101.95f, P_MOD_DST, MD_FILTER}, {141.5f, 108.05f, P_MOD_DST, MD_PITCH},
    {161.4f, 101.95f, P_MOD_DST, MD_WAVE}, {161.4f, 108.05f, P_MOD_DST, MD_OSC2},
    {180.65f, 54.6f, P_OSC1_OCT, OCT_2}, {180.65f, 59.3f, P_OSC1_OCT, OCT_4}, {180.65f, 64.0f, P_OSC1_OCT, OCT_8},
    {180.65f, 68.8f, P_OSC1_OCT, OCT_16}, {251.2f, 54.6f, P_OSC2_OCT, OCT_2}, {251.2f, 59.3f, P_OSC2_OCT, OCT_4},
    {251.2f, 64.0f, P_OSC2_OCT, OCT_8}, {251.2f, 68.8f, P_OSC2_OCT, OCT_16},
};

// Print: centred on x (align -1: from x, 1: up to x), y its baseline. A key's legend may have a second line (after
// a \n), LINE2 lower.
struct Legend {
    const char *text = "";
    float x = 0.0f, y = 0.0f;
    Face face = Face::label;
    float cap = LABEL;
    int align = 0;
    juce::Colour colour = col::ink;
};
const Legend FRONT_LEGENDS[] = {
    {"VALUE", 64.45f, BASE1}, {"VOLUME", 401.6f, 28.2f}, {"OCTAVE", 94.05f, BASE2}, {"FINE TUNE", 34.95f, 121.1f},
    {"SYNC", 216.1f, 119.7f}, {"EG", 286.3f, BASE2, Face::label, LABEL, 1},
    {"1", 179.1f, 40.8f, Face::title, 7.0f}, {"2", 252.1f, 40.8f, Face::title, 7.3f},
    {"2'", 178.7f, 55.5f, Face::label, 1.8f, 1}, {"4'", 178.7f, 60.2f, Face::label, 1.8f, 1},
    {"8'", 178.7f, 64.9f, Face::label, 1.8f, 1}, {"16'", 178.7f, 69.7f, Face::label, 1.8f, 1},
    {"2'", 253.6f, 55.5f, Face::label, 1.8f, -1}, {"4'", 253.6f, 60.2f, Face::label, 1.8f, -1},
    {"8'", 253.6f, 64.9f, Face::label, 1.8f, -1}, {"16'", 253.6f, 69.7f, Face::label, 1.8f, -1},
    {"FILT.", 164.0f, 77.33f, Face::option, OPTION, -1}, {"ENV", 164.0f, 79.83f, Face::option, OPTION, -1},
    {"OSC.2", 164.2f, 84.7f, Face::option, OPTION, -1}, {"FILTER", 139.1f, 102.8f, Face::option, OPTION, 1},
    {"PITCH", 139.1f, 108.9f, Face::option, OPTION, 1}, {"WAVE", 164.2f, 102.8f, Face::option, OPTION, -1},
    {"OSC.2", 164.2f, 108.9f, Face::option, OPTION, -1},
};
struct IconPlace {
    Icon icon;
    float x, y, w, h;                                // centred on x, y
};
const IconPlace FRONT_ICONS[] = {
    {Icon::triangle, 198.1f, 57.9f, 3.9f, 2.3f}, {Icon::saw, 203.3f, 22.1f, 4.0f, 2.3f}, {Icon::square, 234.1f, 27.8f, 6.5f, 1.7f},
    {Icon::pulse, 234.0f, 57.9f, 6.1f, 2.6f}, {Icon::saw, 137.2f, 71.9f, 3.3f, 1.8f}, {Icon::square, 137.5f, 77.9f, 4.3f, 1.4f},
    {Icon::triangle, 137.5f, 83.8f, 3.3f, 1.8f}, {Icon::ramp, 166.2f, 71.8f, 3.3f, 1.9f}, {Icon::cutoff, 279.0f, 67.3f, 8.1f, 7.4f},
    {Icon::resonance, 297.3f, 67.6f, 8.0f, 7.3f}, {Icon::attack, 322.4f, 68.5f, 6.5f, 4.1f}, {Icon::decay, 341.3f, 68.4f, 6.5f, 4.1f},
    {Icon::sustain, 360.0f, 68.5f, 6.5f, 4.1f}, {Icon::release, 379.0f, 68.7f, 6.5f, 4.1f}, {Icon::polarity, 291.0f, 114.5f, 5.4f, 5.6f},
    {Icon::left, 78.7f, 105.2f, 1.8f, 1.8f}, {Icon::right, 109.5f, 105.1f, 1.8f, 1.8f},
};

// EDIT's cells: a control for every parameter, from its row's top
struct Cell {
    int param;
    float x, top;
    const char *label;
};
constexpr float TA0 = 16.18f, TA1 = 40.69f, TB0 = 71.96f, TB1 = 97.73f;
constexpr float READ_W = 15.6f, HPF_X = 324.7f;
const juce::Rectangle<float> HPF_TRACK{HPF_X - 4.8f, 24.4f, 9.6f, 29.6f};
const Cell CELLS[] = {
    {P_MOD_RATE, 123.9f, TA0, "LFO RATE"}, {P_MOD_AMOUNT, 143.5f, TA0, "AMOUNT"},
    {P_MOD_SRC, 123.9f, TA1, "SOURCE"}, {P_MOD_DST, 143.5f, TA1, "DESTINATION"},
    {P_OSC1_OCT, 165.5f, TA0, "OCTAVE 1"}, {P_OSC1_WAVE, 185.1f, TA0, "WAVE 1"}, {P_OSC1_LEVEL, 204.7f, TA0, "LEVEL 1"},
    {P_SYNC, 224.3f, TA0, "SYNC"}, {P_GLIDE_RATE, 243.9f, TA0, "GLIDE"},
    {P_OSC2_OCT, 165.5f, TA1, "OCTAVE 2"}, {P_OSC2_WAVE, 185.1f, TA1, "WAVE 2"}, {P_OSC2_LEVEL, 204.7f, TA1, "LEVEL 2"},
    {P_OSC2_FREQ, 224.3f, TA1, "FREQ 2"}, {P_GLIDE_ON, 243.9f, TA1, "GLIDE ON"},
    {P_CUTOFF, 265.9f, TA0, "CUTOFF"}, {P_RESONANCE, 285.5f, TA0, "RES"}, {P_KB_AMOUNT, 305.1f, TA0, "KB AMOUNT"},
    {P_EG_AMOUNT, 265.9f, TA1, "EG AMOUNT"}, {P_OVERLOAD, 285.5f, TA1, "OVERLOAD"}, {ACTIVITY_CELL, 305.1f, TA1, "ACTIVITY"},
    {P_VOL_A, 346.75f, TA0, "VOL ATTACK"}, {P_VOL_D, 366.35f, TA0, "VOL DECAY"}, {P_VOL_S, 385.95f, TA0, "VOL SUSTAIN"},
    {P_VOL_R, 405.55f, TA0, "VOL RELEASE"}, {P_FLT_A, 346.75f, TA1, "FLT ATTACK"}, {P_FLT_D, 366.35f, TA1, "FLT DECAY"},
    {P_FLT_S, 385.95f, TA1, "FLT SUSTAIN"}, {P_FLT_R, 405.55f, TA1, "FLT RELEASE"},
    {P_POLES, 27.2825f, TB0, "POLES"}, {P_EG_RELEASE, 45.7025f, TB0, "EG RELEASE"}, {P_GATE, 64.1225f, TB0, "GATE"},
    {P_GLIDE_LEGATO, 82.5425f, TB0, "GLIDE MODE"}, {P_LFO_KB_TRIG, 100.9625f, TB0, "LFO KB TRIG"},
    {P_FLT_SENS, 119.3825f, TB0, "FILT VEL"}, {P_VOL_SENS, 137.8025f, TB0, "VOL VEL"},
    {P_MOD_SRC5, 27.2825f, TB1, "MOD SRC 5"}, {P_MOD_SRC6, 45.7025f, TB1, "MOD SRC 6"}, {P_MOD_DST2, 64.1225f, TB1, "MOD DEST 2"},
    {P_PB_UP, 82.5425f, TB1, "BEND UP"}, {P_PB_DOWN, 100.9625f, TB1, "BEND DOWN"}, {P_KB_PRIORITY, 119.3825f, TB1, "KB PRIORITY"},
    {P_SCALE, 137.8025f, TB1, "SCALE"},
    {P_ARP_ON, 159.5675f, TB0, "ARP"}, {P_ARP_LATCH, 177.9875f, TB0, "LATCH"}, {P_ARP_CLOCK, 196.4075f, TB0, "CLOCK"},
    {P_ARP_DIV, 214.8275f, TB0, "DIVISION"}, {P_ARP_GATE, 159.5675f, TB1, "GATE"}, {P_ARP_OCTAVES, 177.9875f, TB1, "OCTAVES"},
    {P_ARP_PATTERN, 196.4075f, TB1, "PATTERN"}, {P_ARP_MODE, 214.8275f, TB1, "MODE"},
    {P_UNISON, 236.5925f, TB0, "MODE"}, {UNISON_ANALOG_CELL, 255.0125f, TB0, "ANALOG"}, {P_UNISON_VOICES, 273.4325f, TB0, "VOICES"},
    {P_UNISON_DETUNE, 245.8025f, TB1, "DETUNE"}, {P_UNISON_SPREAD, 264.2225f, TB1, "SPREAD"},
    {P_TEMPO, 295.1975f, TB0, "TEMPO"}, {P_ARP_CLOCK_G, 313.6175f, TB0, "ARP CLOCK"}, {P_ARP_DIV_G, 332.0375f, TB0, "ARP DIV"},
    {P_ARP_GATE_G, 350.4575f, TB0, "ARP GATE"}, {P_LFO_SYNC, 368.8775f, TB0, "LFO SYNC"},
    {P_PRIORITY_G, 387.2975f, TB0, "KB PRIORITY"}, {P_PRESET_MWHL, 405.7175f, TB0, "MOD WHEEL"},
    {P_OCTAVE, 295.1975f, TB1, "OCTAVE"}, {P_FINE_TUNE, 313.6175f, TB1, "FINE TUNE"}, {P_OUTPUT, 332.0375f, TB1, "OUTPUT"},
    {Panel::VOLUME, 350.4575f, TB1, "VOLUME"}, {P_VOICES, 368.8775f, TB1, "VOICES"}, {P_QUALITY, 387.2975f, TB1, "QUALITY"},
    {PANIC_CELL, 405.7175f, TB1, "PANIC"},
};

// A band's dark cuts at the section borders
void drawCuts(juce::Graphics &g, std::initializer_list<float> xs, float top)
{
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    g.setColour(col::face);
    for (const float x : xs)
        g.fillRect(snapped({x - 0.25f, top, 0.5f, BAND_BOTTOM - BAND_TOP}, sc));
}

// ------------------------------------------------------------------------------------------------- the parts
// A part of the panel, placed and drawn in the face's millimetres; hit: where it takes the mouse
class Part : public juce::Component
{
public:
    Part(juce::Rectangle<float> mm, juce::Rectangle<float> hitArea) : hit(hitArea)
    {
        setBounds(juce::Rectangle<float>((mm.getX() + EAR) * MM, mm.getY() * MM, mm.getWidth() * MM, mm.getHeight() * MM)
                      .getSmallestIntegerContainer());
    }
    void paint(juce::Graphics &g) override
    {
        g.addTransform(juce::AffineTransform::translation(EAR, 0.0f).scaled(MM).translated(-getPosition().toFloat()));
        paintMm(g);
    }
    bool hitTest(int x, int y) override { return hit.contains((float)(x + getX()) / MM - EAR, (float)(y + getY()) / MM); }
    virtual void paintMm(juce::Graphics &) = 0;

private:
    juce::Rectangle<float> hit;
};

// A knob's body: the sprite, rendered again when the pixel density changes
class KnobBody : public Part
{
public:
    KnobBody(juce::Point<float> c, KnobSize s)
        : Part(juce::Rectangle<float>(2.0f * KNOBS[(int)s].reach, 2.0f * KNOBS[(int)s].reach).withCentre(c),
               juce::Rectangle<float>(2.0f * (s == KnobSize::big ? KNOBS[(int)s].reach : KNOBS[(int)s].skirt + 1.5f),
                                      2.0f * (s == KnobSize::big ? KNOBS[(int)s].reach : KNOBS[(int)s].skirt + 1.5f))
                   .withCentre(c)),
          centre(c), size(s) {}
    void paintMm(juce::Graphics &g) override
    {
        const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (sprite.image.isNull() || std::abs(sc - spriteScale) > 0.001f) {
            spriteScale = sc;
            sprite = renderKnob(size, centre, sc);
        }
        g.drawImageTransformed(sprite.image, juce::AffineTransform::translation(sprite.topLeft.toFloat()).scaled(1.0f / sc).translated(-EAR, 0.0f));
    }

protected:
    const juce::Point<float> centre;
    const KnobSize size;

private:
    Sprite sprite;
    float spriteScale = 0.0f;
};

// A knob for the parameter that target() names (a FRONT section's follows its selection). Drag up or down (shift:
// finely), turn the wheel, double-click for the default.
class Knob : public KnobBody, public Panel::Live
{
public:
    Knob(Panel &pn, juce::Point<float> c, KnobSize s, std::function<int()> which) : KnobBody(c, s), panel(pn), target(std::move(which)) {}
    ~Knob() override
    {
        if (dragging)
            panel.params[held]->endChangeGesture();
    }

    void paintMm(juce::Graphics &g) override
    {
        if (size == KnobSize::big)
            drawRing(g, centre, shown);
        KnobBody::paintMm(g);
        drawKnobDot(g, centre, size, shown);
    }
    void poll() override
    {
        const float v = panel.position(target());
        if (std::abs(v - shown) < 1e-6f)
            return;
        shown = v;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        right = isMenuTrigger(e);
        startY = e.position.y;
        held = target();
        if (right) {
            panel.proc.midiCc.showMenu(panel.params[held]->paramID, *this);
            return;
        }
        if (panel.proc.midiCc.isLocked(panel.params[held]->paramID))
            return;
        dragging = true;
        startV = panel.position(held);
        panel.params[held]->beginChangeGesture();
        panel.touch(held);
        panel.poll();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (right || !dragging)
            return;
        const float dy = startY - e.position.y;
        const bool fine = e.mods.isShiftDown();
        const int n = (int)(dy / (fine ? 24.0f : 12.0f));    // a step every 12 units (24 with shift)
        auto *q = panel.params[held];
        panel.touch(held);
        if (q->getNumSteps() <= 40) {
            const auto &range = q->getNormalisableRange();
            const float nextPlain = juce::jlimit(range.start, range.end, q->convertFrom0to1(startV) + (float)n);
            q->setValueNotifyingHost(q->convertTo0to1(nextPlain));
            panel.poll();
            return;
        }
        q->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, startV + dy / (fine ? 900.0f : 220.0f)));
        panel.poll();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (right || !dragging || isSecondaryReleaseWhileLeftHeld(e))
            return;
        dragging = false;
        panel.params[held]->endChangeGesture();
        panel.proc.captureUndoSnapshot();
        panel.poll();
    }
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w) override
    {
        if (!panel.proc.extendedSettings.scrollWheelEnabled || dragging)
            return;
        const int d = (w.deltaY > 0.0f) - (w.deltaY < 0.0f);
        if (d == 0)
            return;
        const int p = target();
        auto *q = panel.params[p];
        if (panel.proc.midiCc.isLocked(q->paramID))
            return;
        // a notch: 1 % of the travel, or one step (shift, or a switch)
        const auto &range = q->getNormalisableRange();
        const float step = range.interval / range.getRange().getLength();
        const float by = range.interval > 0.0f && (e.mods.isShiftDown() || q->getNumSteps() <= 40) ? step : juce::jmax(step, 0.01f);
        q->beginChangeGesture();
        q->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, panel.position(p) + (float)d * by));
        q->endChangeGesture();
        panel.proc.captureUndoSnapshot();
        panel.touch(p);
        panel.poll();
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e))
            return;
        const int p = dragging ? held : target();
        auto *q = panel.params[p];
        if (panel.proc.midiCc.isLocked(q->paramID))
            return;
        if (!dragging)
            q->beginChangeGesture();
        dragging = false;
        q->setValueNotifyingHost(q->getDefaultValue());
        q->endChangeGesture();
        panel.proc.captureUndoSnapshot();
        panel.touch(p);
        panel.poll();
    }

private:
    Panel &panel;
    std::function<int()> target;
    float shown = -1.0f, startY = 0.0f, startV = 0.0f;
    int held = 0;
    bool right = false;
    bool dragging = false;
};

// A vertical slider for a single parameter (HPF on EDIT). Drag up or down (shift: finely), wheel, double-click to reset.
class Slider : public Part, public Panel::Live
{
public:
    Slider(Panel &pn, juce::Rectangle<float> trackMm, int param)
        : Part(trackMm.expanded(1.2f, 3.0f), trackMm.expanded(1.2f, 3.0f)), panel(pn), track(trackMm), p(param) {}
    ~Slider() override
    {
        if (dragging)
            panel.params[p]->endChangeGesture();
    }

    void paintMm(juce::Graphics &g) override { drawSliderCap(g, track, shown); }
    void poll() override
    {
        const float v = panel.position(p);
        if (std::abs(v - shown) < 1e-6f)
            return;
        shown = v;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        right = isMenuTrigger(e);
        startY = e.position.y;
        if (right) {
            panel.proc.midiCc.showMenu(panel.params[p]->paramID, *this);
            return;
        }
        if (panel.proc.midiCc.isLocked(panel.params[p]->paramID))
            return;
        dragging = true;
        startV = panel.position(p);
        panel.params[p]->beginChangeGesture();
        panel.touch(p);
        panel.poll();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (right || !dragging)
            return;
        const float dy = startY - e.position.y;
        const float scale = e.mods.isShiftDown() ? 900.0f : track.getHeight() * MM;
        panel.touch(p);
        panel.params[p]->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, startV + dy / scale));
        panel.poll();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (right || !dragging || isSecondaryReleaseWhileLeftHeld(e))
            return;
        dragging = false;
        panel.params[p]->endChangeGesture();
        panel.proc.captureUndoSnapshot();
        panel.poll();
    }
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w) override
    {
        if (!panel.proc.extendedSettings.scrollWheelEnabled || dragging)
            return;
        const int d = (w.deltaY > 0.0f) - (w.deltaY < 0.0f);
        if (d == 0)
            return;
        auto *q = panel.params[p];
        if (panel.proc.midiCc.isLocked(q->paramID))
            return;
        const auto &range = q->getNormalisableRange();
        const float step = range.interval / range.getRange().getLength();
        const float by = e.mods.isShiftDown() && range.interval > 0.0f ? step : 0.01f;
        q->beginChangeGesture();
        q->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, panel.position(p) + (float)d * by));
        q->endChangeGesture();
        panel.proc.captureUndoSnapshot();
        panel.touch(p);
        panel.poll();
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e))
            return;
        auto *q = panel.params[p];
        if (panel.proc.midiCc.isLocked(q->paramID))
            return;
        if (!dragging)
            q->beginChangeGesture();
        dragging = false;
        q->setValueNotifyingHost(q->getDefaultValue());
        q->endChangeGesture();
        panel.proc.captureUndoSnapshot();
        panel.touch(p);
        panel.poll();
    }

private:
    Panel &panel;
    juce::Rectangle<float> track;
    int p;
    float shown = -1.0f, startY = 0.0f, startV = 0.0f;
    bool right = false;
    bool dragging = false;
};

// VALUE: an endless encoder. Dragged up or down (shift: finely) or turned it steps (onTurn); pushed it acts (onPush).
class Encoder : public KnobBody
{
public:
    Encoder(Panel &pn, juce::Point<float> c, std::function<void(int)> turn, std::function<void()> push)
        : KnobBody(c, KnobSize::small), panel(pn), onTurn(std::move(turn)), onPush(std::move(push)) {}
    juce::String ccId;

    void mouseDown(const juce::MouseEvent &e) override
    {
        right = isMenuTrigger(e);
        if (right) {
            if (ccId.isNotEmpty())
                panel.proc.midiCc.showMenu(ccId, *this);
            return;
        }
        startY = e.position.y;
        steps = 0;
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (right)
            return;
        const int n = (int)((startY - e.position.y) / (e.mods.isShiftDown() ? 24.0f : 12.0f));   // a step every 12 units
        if (n != steps)
            onTurn(n - steps);
        steps = n;
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!right && !isSecondaryReleaseWhileLeftHeld(e) && steps == 0)
            onPush();
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        if (!panel.proc.extendedSettings.scrollWheelEnabled)
            return;
        const int d = (w.deltaY > 0.0f) - (w.deltaY < 0.0f);
        if (d != 0)
            onTurn(d);
    }

private:
    Panel &panel;
    std::function<void(int)> onTurn;
    std::function<void()> onPush;
    float startY = 0.0f;
    int steps = 0;
    bool right = false;
};

// A rubber button lit as light() says. It acts when let go; one with an arrow (PREV, NEXT) acts at once and again and
// again while held. Its recess and legend are print: the page draws them.
class Key : public Part, public Panel::Live, private juce::Timer
{
public:
    Key(Panel &pn, juce::Rectangle<float> capMm, std::function<void()> press, std::function<Light()> lightOf)
        : Part(capMm.expanded(2.6f), capMm.expanded(0.9f)), onPress(std::move(press)), cap(capMm), light(std::move(lightOf)), panel(pn) {}
    ~Key() override { stopTimer(); }
    std::function<void()> onPress;
    std::function<void(const juce::MouseEvent &)> onMenu;
    const juce::Rectangle<float> cap;
    Legend legend;
    juce::String ccId;                               // the parameter that a right click maps a CC to (none: no menu)
    int arrow = 0;                                   // a triangle printed on the cap: -1 left, 1 right

    void paintMm(juce::Graphics &g) override
    {
        drawButton(g, cap, shown, down);
        if (arrow == 0)
            return;
        const auto c = cap.getCentre().translated(down ? PRESS.x : 0.0f, down ? PRESS.y : 0.0f);
        drawIcon(g, arrow < 0 ? Icon::left : Icon::right, juce::Rectangle<float>(1.9f, 2.2f).withCentre(c), juce::Colour(0xff1d1d1d));
    }
    void poll() override
    {
        if (!light)
            return;
        const auto l = light();
        if (l == shown)
            return;
        shown = l;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e)) {
            if (onMenu) {
                onMenu(e);
                return;
            }
            if (ccId.isNotEmpty())
                panel.proc.midiCc.showMenu(ccId, *this);
            return;
        }
        if (ccId.isNotEmpty() && getComponentID().startsWith("key:") && panel.proc.midiCc.isLocked(ccId))
            return;
        down = true;
        repaint();
        if (arrow == 0)
            return;
        onPress();
        startTimer(350);                             // a moment's wait, then quickly on
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!down || isSecondaryReleaseWhileLeftHeld(e))
            return;
        down = false;
        repaint();
        stopTimer();
        if (arrow == 0 && onPress && hitTest(e.x, e.y))
            onPress();
        poll();
    }

private:
    void timerCallback() override
    {
        onPress();
        startTimer(110);
    }
    std::function<Light()> light;
    Panel &panel;
    Light shown = Light::off;
    bool down = false;
};

// A small square LED, as bright as level() (0..1)
class Led : public Part, public Panel::Live
{
public:
    Led(juce::Point<float> c, std::function<float()> levelOf)
        : Part(juce::Rectangle<float>(6.0f, 6.0f).withCentre(c), {}), centre(c), level(std::move(levelOf)) {}
    void paintMm(juce::Graphics &g) override { drawLed(g, centre, shown); }
    void poll() override
    {
        const float v = std::round(juce::jlimit(0.0f, 1.0f, level()) * 24.0f) / 24.0f;   // no repaint for a hair's change
        if (std::abs(v - shown) < 1e-6f)
            return;
        shown = v;
        repaint();
    }

private:
    juce::Point<float> centre;
    std::function<float()> level;
    float shown = -1.0f;
};

// The LCD: a click lists every preset, the wheel steps through them
class Lcd : public Part, public Panel::Live
{
public:
    explicit Lcd(Panel &pn) : Part(LCD_OPENING, LCD_OPENING), panel(pn)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTitle("Preset Display");
        setDescription("Click to choose preset; scroll to step");
    }
    void paintMm(juce::Graphics &g) override { drawLcd(g, LCD_OPENING, LCD_TEXT, lines[0], lines[1]); }
    void poll() override
    {
        const juce::String l0 = panel.lcdLine(0), l1 = panel.lcdLine(1);
        if (l0 == lines[0] && l1 == lines[1])
            return;
        lines[0] = l0;
        lines[1] = l1;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (!isMenuTrigger(e))
            panel.menu(Panel::PRESETS, getScreenBounds());
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        if (!panel.proc.extendedSettings.scrollWheelEnabled)
            return;
        if (w.deltaY != 0.0f)
            panel.stepPreset(w.deltaY > 0.0f ? -1 : 1);
    }

private:
    Panel &panel;
    juce::String lines[2];
};

// An EDIT cell's value: in physical units when it has them, else as the parameter's text
class Readout : public Part, public Panel::Live
{
public:
    Readout(Panel &pn, juce::Rectangle<float> r, int param) : Part(r, {}), panel(pn), window(r), p(param) {}
    Readout(Panel &pn, juce::Rectangle<float> r, std::function<juce::String()> textOf)
        : Part(r, {}), panel(pn), window(r), customText(std::move(textOf)) {}
    void paintMm(juce::Graphics &g) override { drawReadout(g, window, text); }
    void poll() override
    {
        if (customText) {
            const juce::String next = customText();
            if (next != text) {
                text = next;
                repaint();
            }
            return;
        }
        const float v = panel.position(p);
        if (std::abs(v - shown) < 1e-6f)
            return;
        shown = v;
        char units[32] = "";
        if (p < NPARAM)
            paramUnits(p, panel.proc.value(p), units, sizeof units);
        const juce::String inUnits(units), plain = panel.params[p]->getText(v, 16);
        text = (inUnits.isEmpty() ? plain : inUnits).trimCharactersAtStart("~ ");
        repaint();
    }

private:
    Panel &panel;
    juce::Rectangle<float> window;
    int p = 0;
    std::function<juce::String()> customText;
    float shown = -1.0f;
    juce::String text;
};

// Little Phatty Stage II backlit pitch-bend (spring-return) and modulation wheels.
class Wheel : public Part, public Panel::Live
{
public:
    Wheel(Panel &pn, juce::Rectangle<float> slotMm, bool pitchWheel)
        : Part(slotMm.expanded(1.4f), slotMm.expanded(1.4f)), panel(pn), slot(slotMm), isPitch(pitchWheel),
          value(pitchWheel ? 0.5f : 0.0f)
    {
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    }
    ~Wheel() override { cancelDrag(); }
    void cancelDrag()
    {
        if (!dragging)
            return;
        dragging = false;
        if (isPitch) {
            resetPitch();
            return;
        }
        repaint();
    }
    void visibilityChanged() override
    {
        if (!isVisible())
            cancelDrag();
    }
    void paintMm(juce::Graphics &g) override { drawPhattyWheel(g, slot, value, isPitch, dragging); }
    void poll() override
    {
        if (dragging)
            return;
        const float liveVal = isPitch ? juce::jlimit(0.0f, 1.0f, 0.5f + 0.5f * panel.proc.pitchBendNow.load(std::memory_order_relaxed))
                                      : juce::jlimit(0.0f, 1.0f, panel.proc.modWheelNow.load(std::memory_order_relaxed));
        if (std::abs(liveVal - value) < 1e-4f)
            return;
        value = liveVal;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e))
            return;
        dragging = true;
        startY = e.position.y;
        startV = value;
        repaint();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!dragging)
            return;
        const float travel = slot.getHeight() * MM * (e.mods.isShiftDown() ? 2.6f : 0.85f);
        setWheel(juce::jlimit(0.0f, 1.0f, startV + (startY - e.position.y) / juce::jmax(1.0f, travel)));
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!dragging || isSecondaryReleaseWhileLeftHeld(e))
            return;
        cancelDrag();
    }
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w) override
    {
        if (!panel.proc.extendedSettings.scrollWheelEnabled || isPitch || std::abs(w.deltaY) < 1e-6f)
            return;
        const float step = e.mods.isShiftDown() ? 0.01f : 0.05f;
        setWheel(juce::jlimit(0.0f, 1.0f, value + (w.deltaY > 0.0f ? step : -step)));
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e))
            return;
        setWheel(isPitch ? 0.5f : 0.0f);
    }

private:
    void resetPitch()
    {
        setWheel(0.5f);
    }
    void setWheel(float next)
    {
        value = next;
        const double ts = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (isPitch) {
            const int raw = juce::jlimit(0, 16383, (int)std::lround(value * 16383.0f));
            panel.proc.pitchBendNow.store((float)(raw - 8192) / 8192.0f, std::memory_order_relaxed);
            panel.proc.uiMidi.addMessageToQueue(juce::MidiMessage::pitchWheel(1, raw).withTimeStamp(ts));
            repaint();
            return;
        }
        const int ccVal = juce::jlimit(0, 127, (int)std::lround(value * 127.0f));
        panel.proc.modWheelNow.store((float)ccVal / 127.0f, std::memory_order_relaxed);
        panel.proc.uiMidi.addMessageToQueue(juce::MidiMessage::controllerEvent(1, 1, ccVal).withTimeStamp(ts));
        repaint();
    }

    Panel &panel;
    juce::Rectangle<float> slot;
    bool isPitch = false, dragging = false;
    float value = 0.0f, startY = 0.0f, startV = 0.0f;
};

// 37-key Little Phatty keyboard (C2..C5, MIDI 36..72: 22 white, 15 black).
class PhattyKeyboard : public juce::Component, private juce::MidiKeyboardStateListener, private juce::AsyncUpdater
{
public:
    static constexpr int LOW_NOTE = 36, HIGH_NOTE = 72, NUM_WHITE = 22;

    PhattyKeyboard(juce::MidiKeyboardState &ks, juce::Rectangle<float> wellMm) : state(ks)
    {
        setBounds(juce::Rectangle<float>((wellMm.getX() + EAR) * MM, wellMm.getY() * MM, wellMm.getWidth() * MM, wellMm.getHeight() * MM)
                      .getSmallestIntegerContainer());
        state.addListener(this);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setOpaque(true);
    }
    ~PhattyKeyboard() override
    {
        cancelPendingUpdate();
        cancelDrag();
        state.removeListener(this);
    }
    void cancelDrag()
    {
        leftDragging = false;
        if (mouseNote >= 0) {
            state.noteOff(1, mouseNote, 0.0f);
            mouseNote = -1;
            repaint();
        }
    }
    void visibilityChanged() override
    {
        if (!isVisible())
            cancelDrag();
    }
    void paint(juce::Graphics &g) override
    {
        using namespace juce;
        const float w = (float)getWidth(), h = (float)getHeight();
        g.fillAll(Colour(0xff070709));

        std::array<bool, 128> down{};
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++)
            down[(size_t)n] = state.isNoteOnForChannels(0xffff, n);

        // Pass 1: Warm ivory synth-action white keys
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++) {
            if (isBlack(n))
                continue;
            const auto r = keyRect(n);
            const bool pressed = down[(size_t)n], hover = hoverNote == n && !pressed;
            const auto k = r.withTrimmedLeft(0.8f).withTrimmedRight(0.8f).withTrimmedBottom(pressed ? 1.5f : 5.0f);
            const float lipH = pressed ? 6.5f : 11.5f;
            const auto face = k.withTrimmedBottom(lipH), lip = k.withTop(face.getBottom());

            ColourGradient grad(Colour(pressed ? 0xfff8dec4 : (hover ? 0xfffaf8f2 : 0xfff4f3ec)), face.getX(), face.getY(),
                                Colour(pressed ? 0xfff2c59a : (hover ? 0xffefece2 : 0xffe6e5dc)), face.getX(), face.getBottom(), false);
            grad.addColour(0.16, Colour(pressed ? 0xfff6d2ae : 0xfffaf9f4));
            g.setGradientFill(grad);
            g.fillRoundedRectangle(k, 2.8f);

            ColourGradient lipGrad(Colour(pressed ? 0xffe47826 : 0xffcbc9be), lip.getX(), lip.getY(),
                                   Colour(pressed ? 0xff9b3a08 : 0xff98968d), lip.getX(), lip.getBottom(), false);
            g.setGradientFill(lipGrad);
            g.fillRoundedRectangle(lip.expanded(0.0f, 0.6f), 2.2f);

            g.setColour(pressed ? Colour(0xffffa040).withAlpha(0.82f) : Colours::white.withAlpha(0.88f));
            g.drawHorizontalLine((int)face.getBottom(), face.getX() + 1.2f, face.getRight() - 1.2f);
            g.setColour(Colours::white.withAlpha(pressed ? 0.25f : 0.62f));
            g.drawVerticalLine((int)(k.getX() + 0.8f), k.getY() + 3.0f, face.getBottom() - 1.0f);

            if (pressed) {
                g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.28f), k.getX(), k.getCentreY(),
                                                 Colours::transparentBlack, k.getX() + 6.5f, k.getCentreY(), false));
                g.fillRect(k.withWidth(6.5f));
                g.setGradientFill(ColourGradient(Colours::transparentBlack, k.getRight() - 6.5f, k.getCentreY(),
                                                 Colours::black.withAlpha(0.22f), k.getRight(), k.getCentreY(), false));
                g.fillRect(k.withLeft(k.getRight() - 6.5f));
                g.setColour(Colour(0xffff6e1c));
                g.fillRoundedRectangle(face.getCentreX() - face.getWidth() * 0.24f, face.getBottom() - 7.5f, face.getWidth() * 0.48f, 3.2f, 1.5f);
            }
            if (n % 12 == 0) {
                g.setColour(pressed ? Colour(0xff7e2b06) : Colour(0xff807e76));
                g.setFont(Font(FontOptions(12.0f, Font::bold)));
                g.drawText("C" + String(n / 12 - 1), (int)face.getX(), (int)(face.getBottom() - 28.0f), (int)face.getWidth(), 15,
                           Justification::centred);
            }
        }

        // Deep crimson felt strip and top keybed overhang shadow
        g.setColour(Colour(0xff521114));
        g.fillRect(0.0f, 0.0f, w, 5.5f);
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.68f), 0.0f, 3.5f, Colours::transparentBlack, 0.0f, 20.0f, false));
        g.fillRect(0.0f, 3.5f, w, 16.5f);

        // Pass 2: Sculpted glossy piano-black sharps
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++) {
            if (!isBlack(n))
                continue;
            const auto r = keyRect(n);
            const bool pressed = down[(size_t)n], hover = hoverNote == n && !pressed;
            const float shX = pressed ? 1.8f : 4.2f, shY = pressed ? 2.5f : 6.0f;
            g.setColour(Colours::black.withAlpha(pressed ? 0.28f : 0.36f));
            g.fillRoundedRectangle(r.translated(shX, shY), 3.4f);

            const auto bk = pressed ? r.translated(0.0f, 2.2f) : r;
            g.setGradientFill(ColourGradient(Colour(0xff242428), bk.getX(), bk.getY(), Colour(0xff09090b), bk.getX(), bk.getBottom(), false));
            g.fillRoundedRectangle(bk, 3.0f);

            const float rampH = pressed ? 10.0f : 15.0f;
            const auto ramp = bk.reduced(1.8f, 1.2f).removeFromBottom(rampH);
            g.setGradientFill(ColourGradient(Colour(pressed ? 0xffc85818 : 0xff46474d), ramp.getX(), ramp.getY(),
                                             Colour(pressed ? 0xff5a1f05 : 0xff111114), ramp.getX(), ramp.getBottom(), false));
            g.fillRoundedRectangle(ramp, 2.2f);

            const auto topCap = bk.reduced(3.0f, 0.0f).withTrimmedTop(1.5f).withTrimmedBottom(rampH + 0.8f);
            g.setGradientFill(ColourGradient(Colour(pressed ? 0xff4c2814 : (hover ? 0xff3b3c42 : 0xff303136)), topCap.getX(), topCap.getY(),
                                             Colour(pressed ? 0xff221007 : 0xff151518), topCap.getX(), topCap.getBottom(), false));
            g.fillRoundedRectangle(topCap, 2.0f);

            g.setColour(Colours::white.withAlpha(pressed ? 0.22f : 0.16f));
            g.drawVerticalLine((int)(topCap.getX() + 0.8f), topCap.getY() + 2.5f, topCap.getBottom() - 2.5f);
            g.setColour(pressed ? Colour(0xffff8a28).withAlpha(0.9f) : Colours::white.withAlpha(0.28f));
            g.drawHorizontalLine((int)topCap.getBottom(), topCap.getX() + 1.5f, topCap.getRight() - 1.5f);
            if (pressed) {
                g.setColour(Colour(0xffff7820));
                g.fillRoundedRectangle(topCap.getCentreX() - topCap.getWidth() * 0.28f, topCap.getBottom() - 7.5f, topCap.getWidth() * 0.56f, 2.8f, 1.2f);
            }
            g.setColour(Colours::black.withAlpha(0.8f));
            g.drawRoundedRectangle(bk, 3.0f, 1.0f);
        }
        g.setColour(Colours::black.withAlpha(0.62f));
        g.drawHorizontalLine((int)(h - 1.0f), 0.0f, w);
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e))
            return;
        leftDragging = true;
        const int n = hitNote(e.position);
        if (n < 0)
            return;
        mouseNote = n;
        state.noteOn(1, n, velocityAt(e.position.y, isBlack(n)));
        repaint();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!leftDragging)
            return;
        const int n = hitNote(e.position);
        if (n == mouseNote)
            return;
        if (mouseNote >= 0)
            state.noteOff(1, mouseNote, 0.0f);
        mouseNote = n;
        if (mouseNote >= 0)
            state.noteOn(1, mouseNote, velocityAt(e.position.y, isBlack(mouseNote)));
        repaint();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!leftDragging || isSecondaryReleaseWhileLeftHeld(e))
            return;
        cancelDrag();
    }
    void mouseMove(const juce::MouseEvent &e) override
    {
        const int n = hitNote(e.position);
        if (n == hoverNote)
            return;
        hoverNote = n;
        repaint();
    }
    void mouseExit(const juce::MouseEvent &) override
    {
        if (hoverNote < 0)
            return;
        hoverNote = -1;
        repaint();
    }

private:
    static bool isBlack(int note)
    {
        const int pc = ((note % 12) + 12) % 12;
        return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
    }
    juce::Rectangle<float> keyRect(int note) const
    {
        const float whiteW = (float)getWidth() / (float)NUM_WHITE, h = (float)getHeight();
        const int rel = note - LOW_NOTE, oct = rel / 12, pc = rel % 12;
        static constexpr int WHITE_IN_OCT[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
        const int wi = oct * 7 + WHITE_IN_OCT[pc];
        if (!isBlack(note))
            return {(float)wi * whiteW, 0.0f, whiteW, h};
        static constexpr float SHIFT[12] = {0.0f, -0.09f, 0.0f, 0.09f, 0.0f, 0.0f, -0.10f, 0.0f, 0.0f, 0.0f, 0.10f, 0.0f};
        const float bw = whiteW * 0.62f, bh = h * 0.60f, cx = ((float)wi + 1.0f + SHIFT[pc]) * whiteW;
        return {cx - bw * 0.5f, 0.0f, bw, bh};
    }
    int hitNote(juce::Point<float> p) const
    {
        if (!getLocalBounds().toFloat().contains(p))
            return -1;
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++)
            if (isBlack(n) && keyRect(n).contains(p))
                return n;
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++)
            if (!isBlack(n) && keyRect(n).contains(p))
                return n;
        return -1;
    }
    float velocityAt(float y, bool black) const
    {
        const float maxH = black ? (float)getHeight() * 0.60f : (float)getHeight();
        return juce::jlimit(0.45f, 0.98f, 0.45f + 0.52f * juce::jlimit(0.0f, 1.0f, y / juce::jmax(1.0f, maxH)));
    }
    void handleNoteOn(juce::MidiKeyboardState *, int, int, float) override { triggerAsyncUpdate(); }
    void handleNoteOff(juce::MidiKeyboardState *, int, int, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { repaint(); }

    juce::MidiKeyboardState &state;
    int mouseNote = -1, hoverNote = -1;
    bool leftDragging = false;
};
} // namespace

// ============================================================================================== the panel
template <class T, class... A> T *Panel::add(juce::Component &parent, A &&...a)
{
    auto c = std::make_unique<T>(std::forward<A>(a)...);
    T *raw = c.get();
    parent.addAndMakeVisible(*raw);
    if (auto *lv = dynamic_cast<Live *>(raw))
        live.push_back(lv);
    parts.push_back(std::move(c));
    return raw;
}

Panel::SpPanel(SpProcessor &p) : proc(p)
{
    setLookAndFeel(&look);
    setSize(W, H);
    for (int i = 0; i < NPARAM; i++)
        params[i] = proc.param(i);
    params[VOLUME] = proc.apvts.getParameter("volume");
    shownSeq = proc.dumpSeq;
    shownPatchSeq = proc.patchChangeRevision();
    for (auto &pg : pages) {
        pg.setBounds(0, 0, W, H);
        pg.setInterceptsMouseClicks(false, true);
        pg.setOpaque(true);
        addChildComponent(pg);
    }
    buildFront();
    buildEdit();

    // on both pages: the LCD, PREV and NEXT, the page tabs, the ears' buttons
    lcd = add<Lcd>(*this, *this);
    for (const int d : {-1, 1}) {
        const float x = d < 0 ? 24.6f : 105.15f;
        auto *k = add<Key>(*this, *this, juce::Rectangle<float>(7.0f, 7.0f).withCentre({x, 34.3f}), [this, d] { stepPreset(d); }, nullptr);
        k->arrow = d;
        k->legend = {d < 0 ? "PREV" : "NEXT", x, 43.4f, Face::label, 2.0f, 0, col::darkInk};
    }
    add<Key>(*this, *this, juce::Rectangle<float>(5.6f, 5.6f).withCentre({59.65f, 52.2f}), [this] { showPage(FRONT); },
             [this] { return page == FRONT ? Light::red : Light::off; })
        ->legend = {"FRONT", 54.4f, 53.2f, Face::label, 2.0f, 1, col::darkInk};
    add<Key>(*this, *this, juce::Rectangle<float>(5.6f, 5.6f).withCentre({69.65f, 52.2f}), [this] { showPage(EDIT); },
             [this] { return page == EDIT ? Light::red : Light::off; })
        ->legend = {"EDIT", 74.9f, 53.2f, Face::label, 2.0f, -1, col::darkInk};
    add<Key>(*this, *this, juce::Rectangle<float>(CAP, CAP).withCentre({-14.7f, 42.75f}), [this] { writeDialog(); },
             [this] { return dialog != nullptr ? Light::red : Light::off; })
        ->legend = {"WRITE", -14.7f, 53.5f};
    add<Key>(*this, *this, juce::Rectangle<float>(CAP, CAP).withCentre({-14.7f, ROW1}), [this] { run(IMPORT); }, nullptr)
        ->legend = {"IMPORT", -14.7f, BASE1};
    auto *receive = add<Key>(*this, *this, juce::Rectangle<float>(CAP, CAP).withCentre({446.5f, 42.75f}), nullptr,
                             [this] { return menuOpen == RECEIVE ? Light::red : Light::off; });
    receive->onPress = [this, receive] { menu(RECEIVE, receive->getScreenBounds()); };
    receive->legend = {"RECEIVE", 446.5f, 53.5f};
    auto *ports = add<Key>(*this, *this, juce::Rectangle<float>(CAP, CAP).withCentre({446.5f, ROW1}), nullptr,
                           [this] { return menuOpen == PORTS ? Light::red : Light::off; });
    ports->onPress = [this, ports] { menu(PORTS, ports->getScreenBounds()); };
    ports->legend = {"MIDI\nPORTS", 446.5f, BASE1};
    add<Wheel>(*this, *this, PITCH_SLOT, true)->setComponentID("wheel:pitch");
    add<Wheel>(*this, *this, MOD_SLOT, false)->setComponentID("wheel:mod");
    add<PhattyKeyboard>(*this, proc.keyboardState, KB_WELL)->setComponentID("keyboard:phatty");
    showPage(FRONT);
    poll();                                          // the first paint shows the values
    startTimerHz(30);
}

Panel::~SpPanel()
{
    stopTimer();
    dialog.deleteAndZero();
    setLookAndFeel(nullptr);
}

float Panel::position(int p) const
{
    auto *q = params[p];
    if (p == VOLUME)
        return q->convertTo0to1(proc.volumeValue());
    return q->convertTo0to1((float)proc.value(p));
}

void Panel::touch(int p)
{
    shownParam = p;
    msg.clear();
    shownAt = juce::Time::getMillisecondCounterHiRes() * 0.001;
}

void Panel::message(const juce::String &lines)
{
    msg = lines;
    shownParam = -1;
    shownAt = juce::Time::getMillisecondCounterHiRes() * 0.001;
}

juce::String Panel::lcdLine(int row) const
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (msg.isNotEmpty() && now - shownAt < NEWS_FOR)
        return juce::StringArray::fromLines(msg)[row].substring(0, 16);
    if (shownParam >= 0 && now - shownAt < SHOW_FOR) {
        auto *q = params[shownParam];
        if (row == 0)
            return q->getName(32).toUpperCase().replace("DESTINATION", "DEST").replace(" (GLOBAL)", " GL").substring(0, 16);
        char units[32] = "";
        if (shownParam < NPARAM)
            paramUnits(shownParam, proc.value(shownParam), units, sizeof units);
        const juce::String a = q->getText(position(shownParam), 16), b(units);
        return ((a + " ").paddedRight(' ', 16 - b.length()) + b).substring(0, 16);
    }
    if (row == 0)
        return proc.activePatchDisplayName().substring(0, 16);
    // as on the unit: "A" at the end while the arp runs, "L" while it is latched
    const juce::String state = proc.edited() ? "PANEL ACTIVE" : "PRESET ACTIVE";
    if (proc.value(P_ARP_ON) == 0)
        return state;
    return state.paddedRight(' ', 15) + (proc.value(P_ARP_LATCH) != 0 ? "L" : "A");
}

void Panel::stepPreset(int d)
{
    const int n = proc.programCount();
    proc.setCurrentProgram(((proc.getCurrentProgram() + d) % n + n) % n);
    message({});
    poll();
}

void Panel::showPage(int index)
{
    page = index;
    pages[FRONT].setVisible(index == FRONT);
    pages[EDIT].setVisible(index == EDIT);
}

void Panel::menu(int which, juce::Rectangle<int> screen)
{
    juce::PopupMenu m, receive, ports;
    receive.addItem(RECEIVE_PANEL, "Panel");
    receive.addItem(RECEIVE_BANK, "All presets (bank)");
    if (which == MASTER || which == PORTS) {
        inPorts.clear();
        outPorts.clear();
        for (const auto &d : juce::MidiInput::getAvailableDevices())
            inPorts.add(d.name);
        for (const auto &d : juce::MidiOutput::getAvailableDevices())
            outPorts.add(d.name);
        ports.addSectionHeader("FROM THE UNIT (MIDI IN)");
        ports.addItem(IN_PORT, "None", true, proc.inPort.isEmpty());
        for (int i = 0; i < inPorts.size(); i++)
            ports.addItem(IN_PORT + 1 + i, inPorts[i], true, inPorts[i] == proc.inPort);
        ports.addSectionHeader("TO THE UNIT (MIDI OUT)");
        ports.addItem(OUT_PORT, "None", true, proc.outPort.isEmpty());
        for (int i = 0; i < outPorts.size(); i++)
            ports.addItem(OUT_PORT + 1 + i, outPorts[i], true, outPorts[i] == proc.outPort);
    }
    if (which == PRESETS) {
        const int cur = proc.getCurrentProgram();
        m.addSectionHeader("ALAN M");
        for (int b = 0; b < SP_BANK_PRESETS; b += 10) {
            juce::PopupMenu sub;
            for (int i = b; i < b + 10; i++)
                sub.addItem(i + 1, proc.getProgramName(i), true, i == cur);
            m.addSubMenu(juce::String::formatted("%02d - %02d", b, b + 9), sub, true, nullptr, cur >= b && cur < b + 10);
        }
        if (proc.programCount() > SP_BANK_PRESETS)
            m.addSectionHeader("USER PATCHES");
        for (int i = SP_BANK_PRESETS; i < proc.programCount(); i++)
            m.addItem(i + 1, proc.getProgramName(i), true, i == cur);
        m.addSeparator();
        m.addItem(WRITE, "Write...");
        m.addItem(IMPORT, "Import .syx...");
        m.addItem(FOLDER, "Open the patch folder");
    }
    if (which == MASTER) {
        m.addItem(PAGE, page == FRONT ? "Edit page: every parameter" : "Front page");
        m.addSeparator();
        m.addItem(WRITE, "Write...");
        m.addItem(IMPORT, "Import .syx...");
        m.addSubMenu("Receive from the unit", receive);
        m.addSubMenu("MIDI ports", ports);
        m.addItem(FOLDER, "Open the patch folder");
        m.addSeparator();
        m.addItem(CC_MAP, "MIDI CC mapping...");
        m.addItem(PANIC, "All notes off");
    }
    if (which == RECEIVE)
        m = receive;
    if (which == PORTS)
        m = ports;
    m.setLookAndFeel(&look);
    menuOpen = which;
    juce::Component::SafePointer<Panel> self(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(screen).withMinimumWidth(200), [self](int r) {
        if (self == nullptr)
            return;
        self->menuOpen = NO_MENU;
        self->run(r);
    });
}

void Panel::run(int r)
{
    if (r > 0 && r <= proc.programCount() && r < WRITE) {
        proc.setCurrentProgram(r - 1);
        message({});
        return;
    }
    juce::Component::SafePointer<Panel> self(this);
    switch (r) {
    case WRITE: writeDialog(); return;
    case IMPORT:
        pfio::choose(*this, SpProcessor::patchFolder(), ".syx", "preset", [self] {
            if (self != nullptr)
                self->proc.rescan();
        });
        return;
    case FOLDER: pfio::open(SpProcessor::patchFolder()); return;
    case PAGE: showPage(page == FRONT ? EDIT : FRONT); return;
    case CC_MAP:
        if (lcd != nullptr)
            proc.midiCc.showAllParametersMenu(*lcd);
        return;
    case PANIC:
        cancelPerformanceDrag();
        proc.panic();
        return;
    case RECEIVE_PANEL:
    case RECEIVE_BANK:
        if (proc.request(r == RECEIVE_PANEL ? SP_PANEL : SP_BANK)) {
            message("REQUEST SENT\nWAITING FOR DUMP");
            return;
        }
        pdlg::message(*this, "RECEIVE", "Choose the unit's MIDI ports first (MIDI PORTS, on the right ear).");
        return;
    default: break;
    }
    if (r < IN_PORT)
        return;
    // a MIDI port: the other direction stays as it is
    const bool in = r < OUT_PORT;
    const int first = in ? IN_PORT : OUT_PORT;
    const juce::String chosen = (in ? inPorts : outPorts)[r - first - 1];
    const juce::String newIn = in ? chosen : proc.inPort;
    const juce::String newOut = in ? proc.outPort : chosen;
    juce::String error;
    if (!proc.openPorts(newIn, newOut, error))
        pdlg::message(*this, "MIDI PORTS", error);
}

void Panel::writeDialog()
{
    if (dialog != nullptr)
        return;
    char name[SP_NAME_LEN + 1];
    const Program cur = proc.currentProgram();
    sp_name(&cur.raw, name);
    auto *w = new juce::AlertWindow("WRITE", "Save the sound as a preset: a name of up to 13 characters, and its slot in the bank.",
                                    juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel(&look);
    w->addTextEditor("name", juce::String(name).trim(), "Name");
    w->getTextEditor("name")->setInputRestrictions(SP_NAME_LEN, SP_ALPHABET);
    juce::StringArray slots;
    for (int i = 0; i < SP_BANK_PRESETS; i++)
        slots.add(juce::String::formatted("%02d", i));
    w->addComboBox("slot", slots, "Slot");
    const int program = proc.getCurrentProgram();
    w->getComboBoxComponent("slot")->setSelectedItemIndex(program < SP_BANK_PRESETS ? program : 0);
    w->addButton("Write", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    pfio::addButtons(*w);
    dialog = w;
    pdlg::showInside(*this, w);
    juce::Component::SafePointer<Panel> self(this);
    w->enterModalState(true, juce::ModalCallbackFunction::create([self, safeW = juce::Component::SafePointer<juce::AlertWindow>(w)](int r) {
                           if (self == nullptr)
                               return;
                           const auto folder = SpProcessor::patchFolder();
                           const auto reload = [self] {
                               if (self != nullptr)
                                   self->proc.rescan();
                           };
                           if (pfio::handle(r, *self, folder, ".syx", "preset", reload) || r != 1 || safeW == nullptr)
                               return;
                           const int slot = safeW->getComboBoxComponent("slot")->getSelectedItemIndex();
                           const int k = pdlg::checked(self->proc.writeProgram(safeW->getTextEditorContents("name"), slot), *self);
                           if (k < 0)
                               return;
                           const juce::String saved = self->proc.getProgramName(k);
                           self->message("PRESET STORED\n" + saved);
                           pdlg::message(*self, "WRITE", "Saved " + folder.getChildFile(saved + ".syx").getFullPathName()
                                                             + juce::String::formatted("\nand slot %02d of ", slot)
                                                             + SpProcessor::bankFile().getFullPathName());
                       }),
                       true);
}

// -------------------------------------------------------------------------------------------------- painting
void Panel::Page::paint(juce::Graphics &g)
{
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();   // it includes the panel's transform
    if (picture.isNull() || std::abs(sc - pictureScale) > 0.001f) {
        pictureScale = sc;
        picture = juce::Image(juce::Image::RGB, juce::jmax(1, (int)std::ceil(W * sc)), juce::jmax(1, (int)std::ceil(H * sc)), false);
        juce::Graphics pg(picture);
        pg.addTransform(juce::AffineTransform::translation(EAR, 0.0f).scaled(MM * sc));
        art(pg);
        // the keys' recesses and legends: this page's keys, and the panel's on both pages
        for (const auto *parent : {static_cast<juce::Component *>(this), getParentComponent()})
            for (auto *c : parent->getChildren()) {
                const auto *k = dynamic_cast<Key *>(c);
                if (k == nullptr)
                    continue;
                drawRecess(pg, k->cap);
                const auto &l = k->legend;
                const auto lines = juce::StringArray::fromLines(l.text);
                for (int i = 0; i < lines.size(); i++)
                    drawText(pg, lines[i], {l.x, l.y + LINE2 * (float)i}, l.face, l.cap, l.colour, l.align);
            }
    }
    g.drawImageTransformed(picture, juce::AffineTransform::scale(1.0f / sc));
}

void Panel::paintShared(juce::Graphics &g) const
{
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    drawRackEar(g, {-EAR, 0.0f, EAR, TOTAL_H}, true);
    drawRackEar(g, {FACE_W, 0.0f, EAR, TOTAL_H}, false);
    drawFace(g, UPPER_H);
    drawKeyboardDeck(g, UPPER_H, TOTAL_H, PITCH_SLOT, MOD_SLOT, KB_WELL);
    for (const auto c : {juce::Point<float>(135.1f, 5.1f), {296.8f, 5.1f}, {135.1f, 127.7f}, {296.8f, 127.7f}})
        drawScrew(g, c, 5.4f);

    // the light inverted L: the title band and the display block
    juce::Path l;
    l.startNewSubPath(16.2f, 56.2f);
    l.addCentredArc(18.0f, BAND_TOP + 1.8f, 1.8f, 1.8f, 0.0f, 1.5f * PI, 2.0f * PI);
    l.addCentredArc(414.5f, BAND_TOP + 2.35f, 2.35f, 2.35f, 0.0f, 0.0f, 0.5f * PI);
    l.lineTo(416.85f, BAND_BOTTOM);
    l.lineTo(113.1f, BAND_BOTTOM);
    l.lineTo(113.1f, 59.0f);
    l.addCentredArc(19.0f, 56.2f, 2.8f, 2.8f, 0.0f, PI, 1.5f * PI);
    l.closeSubPath();
    g.setColour(col::print);
    g.fillPath(l);
    g.setColour(col::darkInk);
    g.fillRect(snapped({16.2f, 22.85f, 96.9f, 0.9f}, sc));
    drawText(g, "OpenAM-SP", {35.4f, 19.0f}, Face::title, 4.3f, col::darkInk);

    drawLcdBezel(g, LCD_BEZEL, LCD_OPENING);
}

// ------------------------------------------------------------------------------------------------ FRONT
void Panel::buildFront()
{
    auto &front = pages[FRONT];
    front.art = [this](juce::Graphics &g) {
        paintShared(g);
        drawCuts(g, {171.2f, 260.6f, 314.9f, 386.65f}, BAND_TOP);
        const std::pair<const char *, float> titles[] = {{"MODULATION", 143.0f}, {"OSCILLATORS", 216.05f}, {"FILTER", 287.7f},
                                                         {"ENVELOPE GENERATORS", 350.9f}, {"OUTPUT", 401.85f}};
        for (const auto &[t, x] : titles)
            drawText(g, t, {x, 14.75f}, Face::title, TITLE, col::darkInk);
        for (const auto &[x0, x1] : {std::pair{112.9f, 171.2f}, {171.2f, 260.5f}, {260.5f, 314.9f}, {314.9f, 386.7f}, {386.7f, 416.6f}})
            drawFrame(g, x0, x1, BAND_BOTTOM, FRAME_BOTTOM, 2.3f);

        // OSCILLATORS: the keyhole line round the knob and down the GLIDE / SYNC column, the scale, the wave icons
        juce::Path k;
        k.startNewSubPath(187.95f, 19.2f);
        k.addCentredArc(216.08f, 43.3f, 28.13f, 28.13f, 0.0f, 1.5f * PI, juce::degreesToRadians(198.2f));
        k.lineTo(207.3f, 118.7f);
        k.addCentredArc(206.3f, 118.7f, 1.0f, 1.0f, 0.0f, 0.5f * PI, PI);
        k.lineTo(200.0f, 119.7f);
        k.startNewSubPath(244.2f, 19.2f);
        k.addCentredArc(216.08f, 43.3f, 28.13f, 28.13f, 0.0f, 0.5f * PI, juce::degreesToRadians(161.8f));
        k.lineTo(224.9f, 118.7f);
        k.addCentredArc(225.9f, 118.7f, 1.0f, 1.0f, 0.0f, 1.5f * PI, PI);
        k.lineTo(232.1f, 119.7f);
        strokePrint(g, k, 0.4f, col::print);
        drawTicks(g, SECTION_KNOBS[1], 17.8f, 20.9f, 9, -120.0f, 120.0f, 0.5f, false);
        drawTicks(g, {34.95f, 104.8f}, 9.8f, 12.1f, 11, -150.0f, 150.0f, 0.4f, true);
        drawTicks(g, {401.6f, 42.3f}, 9.8f, 12.1f, 11, -150.0f, 150.0f, 0.4f, true);
        for (const auto &i : FRONT_ICONS)
            drawIcon(g, i.icon, juce::Rectangle<float>(i.w, i.h).withCentre({i.x, i.y}), col::ink);
        for (const auto &c : SECTION_KNOBS)
            drawRingBezel(g, c);

        drawBracket(g, 133.6f, 169.75f, 88.5f, 86.0f, "SOURCE", 89.5f);
        drawBracket(g, 133.3f, 169.6f, 114.3f, 112.0f, "DESTINATION", 115.0f);
        drawBracket(g, 317.6f, 383.9f, 92.4f, 90.0f, "VOLUME", 93.6f);
        drawBracket(g, 317.7f, 384.0f, 118.3f, 116.4f, "FILTER", 120.0f);
        drawFrame(g, 267.4f, 307.55f, 73.0f, 92.3f, 1.5f);
        g.setColour(col::print);
        g.fillRect(snapped({96.3f, 66.2f, 13.1f, 5.0f}, g.getInternalContext().getPhysicalPixelScaleFactor()));
        drawText(g, "STORE", {102.85f, 70.0f}, Face::label, 2.2f, col::darkInk);
        for (const auto &t : FRONT_LEGENDS)
            drawText(g, t.text, {t.x, t.y}, t.face, t.cap, t.colour, t.align);
        // 1 -> 2 over SYNC: Jost has no arrow
        drawText(g, "1", {214.6f, 115.3f}, Face::label, LABEL, col::ink, 1);
        drawText(g, "2", {217.65f, 115.3f}, Face::label, LABEL, col::ink, -1);
        juce::Path arrow;
        arrow.addTriangle(217.25f, 114.175f, 216.05f, 113.5f, 216.05f, 114.85f);
        arrow.addRectangle(214.95f, 114.005f, 1.2f, 0.34f);
        g.fillPath(arrow);
    };

    for (int s = 0; s < 4; s++)
        add<Knob>(front, *this, SECTION_KNOBS[s], KnobSize::big, [this, s] { return selected[s]; })->setComponentID("section:" + juce::String(s));
    auto *valEnc = add<Encoder>(front, *this, juce::Point<float>(64.45f, 75.2f), [this](int d) { stepPreset(d); },
                                [this] {
                                    if (!proc.midiCc.isLocked(params[P_ARP_ON]->paramID))
                                        proc.setValue(P_ARP_ON, 1 - proc.value(P_ARP_ON));
                                });
    valEnc->ccId = params[P_ARP_ON]->paramID;
    add<Knob>(front, *this, juce::Point<float>(34.95f, 104.8f), KnobSize::small, [] { return (int)P_FINE_TUNE; })
        ->setComponentID("knob:" + params[P_FINE_TUNE]->paramID);
    add<Knob>(front, *this, juce::Point<float>(401.6f, 42.3f), KnobSize::small, [] { return Panel::VOLUME; })
        ->setComponentID("knob:" + params[VOLUME]->paramID);

    for (const auto &b : BUTTONS) {
        const auto cap = juce::Rectangle<float>(CAP, CAP).withCentre({b.x, b.y});
        const int p = b.param, s = b.section;
        std::function<void()> press;
        std::function<Light()> light;
        juce::String id;
        switch (b.does) {
        case Does::select:
            press = [this, s, p] {
                selected[s] = p;
                touch(p);
            };
            light = [this, s, p] { return selected[s] == p ? Light::red : Light::off; };
            id = "select:" + juce::String(s) + ":";
            break;
        case Does::toggle:
            press = [this, p] {
                proc.setValue(p, 1 - proc.value(p));
                touch(p);
            };
            light = [this, p] { return proc.value(p) != 0 ? Light::amber : Light::off; };
            id = "key:";
            break;
        case Does::step:
            press = [this, p] {
                proc.setValue(p, (proc.value(p) + 1) % params[p]->getNumSteps());
                touch(p);
            };
            id = "key:";
            break;
        case Does::down:
        case Does::up: {
            // OCTAVE DOWN and UP: red one octave away, amber two
            const int d = b.does == Does::up ? 1 : -1;
            press = [this, d] {
                proc.setValue(P_OCTAVE, proc.value(P_OCTAVE) + d);
                touch(P_OCTAVE);
            };
            light = [this, d] {
                const Light shift[] = {Light::off, Light::red, Light::amber};
                return shift[juce::jmax(0, proc.value(P_OCTAVE) * d)];
            };
            id = "key:";
            break;
        }
        case Does::master:
        case Does::cursor: break;
        case Does::preset:
            // compare: the stored preset, then the edit again
            press = [this] {
                if (!held.empty()) {
                    int i = 0;
                    while (i < NPATCH) {
                        if (!proc.midiCc.isLocked(params[i]->paramID))
                            proc.setValue(i, held[(size_t)i]);
                        ++i;
                    }
                    if (!proc.midiCc.isLocked(params[P_HPF]->paramID))
                        proc.setValue(P_HPF, held.back());
                    held.clear();
                    return;
                }
                if (!proc.edited())
                    return;
                for (int i = 0; i < NPATCH; i++)
                    held.push_back(proc.value(i));
                held.push_back(proc.value(P_HPF));   // the revert sets HPF to 0
                proc.revertCurrentPatch();
            };
            light = [this] { return proc.edited() ? Light::amber : Light::red; };
            break;
        case Does::enter:
            press = [this] {
                if (proc.value(P_ARP_ON) == 0) {
                    writeDialog();
                    return;
                }
                if (!proc.midiCc.isLocked(params[P_ARP_LATCH]->paramID))
                    proc.setValue(P_ARP_LATCH, 1 - proc.value(P_ARP_LATCH));
            };
            break;
        }
        auto *k = add<Key>(front, *this, cap, press, light);
        k->legend = {b.label, b.x, b.y < ROW2 ? BASE1 : BASE2};
        if (b.does == Does::master || b.does == Does::cursor) {
            const int which = b.does == Does::master ? MASTER : PRESETS;
            k->onPress = [this, which, k] { menu(which, k->getScreenBounds()); };
        }
        if (b.does == Does::enter) {
            k->onMenu = [this, k](const juce::MouseEvent &) {
                if (proc.value(P_ARP_ON) != 0)
                    proc.midiCc.showMenu(params[P_ARP_LATCH]->paramID, *k);
            };
        }
        if (p < 0)
            continue;
        k->ccId = params[p]->paramID;
        k->setComponentID(id + params[p]->paramID);
    }

    for (const auto &l : LEDS) {
        const int p = l.param, v = l.value;
        // an LFO wave's LED flashes with the LFO
        const bool lfo = p == P_MOD_SRC && v <= MS_RAMP;
        add<Led>(front, juce::Point<float>(l.x, l.y), [this, p, v, lfo] {
            if (proc.value(p) != v)
                return 0.0f;
            if (!lfo)
                return 1.0f;
            return 0.25f + 0.75f * juce::jmax(0.0f, proc.lfoNow.load());
        });
    }
}

// ------------------------------------------------------------------------------------------------- EDIT
void Panel::buildEdit()
{
    auto &edit = pages[EDIT];
    edit.art = [this](juce::Graphics &g) {
        paintShared(g);
        drawCuts(g, {154.5f, 254.9f, 335.7f}, BAND_TOP);
        const std::pair<const char *, float> titles[] = {{"MODULATION", 133.7f}, {"OSCILLATORS", 204.7f}, {"FILTER", 295.3f},
                                                         {"ENVELOPE GENERATORS", 376.15f}};
        for (const auto &[t, x] : titles)
            drawText(g, t, {x, 14.75f}, Face::title, TITLE, col::darkInk);
        // the upper sections hang from the title band down to the second band
        juce::Path rules;
        for (const float x : {112.9f, 154.5f, 254.9f, 335.7f, 416.6f}) {
            rules.startNewSubPath(x, BAND_BOTTOM);
            rules.lineTo(x, 65.2f);
        }
        strokePrint(g, rules, 0.4f, col::print);
        juce::Path band;
        band.addRoundedRectangle(16.2f, 65.2f, 400.6f, 6.13f, 2.35f, 2.35f, true, true, false, false);
        g.setColour(col::print);
        g.fillPath(band);
        drawCuts(g, {148.685f, 225.71f, 284.315f}, 65.2f);
        const std::pair<const char *, float> lower[] = {{"ADVANCED PRESET", 82.5425f}, {"ARPEGGIATOR", 187.1975f},
                                                        {"UNISON", 255.0125f}, {"MASTER", 350.4575f}};
        for (const auto &[t, x] : lower)
            drawText(g, t, {x, 69.9f}, Face::title, TITLE, col::darkInk);
        for (const auto &[x0, x1] : {std::pair{16.4f, 148.685f}, {148.685f, 225.71f}, {225.71f, 284.315f}, {284.315f, 416.6f}})
            drawFrame(g, x0, x1, 71.33f, FRAME_BOTTOM, 2.3f);

        drawText(g, "HPF", {HPF_X, TA0 + LABEL_AT}, Face::label, CELL_LABEL, col::ink);
        drawSliderTrack(g, HPF_TRACK);

        for (const auto &c : CELLS) {
            const juce::Point<float> at(c.x, c.top + KNOB_AT);
            drawText(g, c.label, {c.x, c.top + LABEL_AT}, Face::label, CELL_LABEL, col::ink, 0, 17.0f);
            if (c.param == ACTIVITY_CELL) {
                for (const auto &[t, dx] : {std::pair{"LFO", -5.5f}, {"FILT", 0.0f}, {"VOL", 5.5f}})
                    drawText(g, t, {c.x + dx, at.y + 4.3f}, Face::option, OPTION, col::ink);
                continue;
            }
            if (c.param == PANIC_CELL || c.param == UNISON_ANALOG_CELL || params[c.param]->getNumSteps() == 2)
                continue;                            // a key: its recess comes with it
            const int steps = params[c.param]->getNumSteps();
            drawTicks(g, at, 5.75f, 6.6f, steps <= 12 ? steps : 11, -150.0f, 150.0f, 0.3f, false);
        }
    };

    add<Readout>(edit, *this, juce::Rectangle<float>(HPF_X - READ_W * 0.5f, TA1 + READ_AT, READ_W, READ_H), P_HPF);
    add<Slider>(edit, *this, HPF_TRACK, P_HPF)->setComponentID("knob:" + params[P_HPF]->paramID);

    for (const auto &c : CELLS) {
        const juce::Point<float> at(c.x, c.top + KNOB_AT);
        const auto cap = juce::Rectangle<float>(CELL_CAP, CELL_CAP).withCentre(at);
        const int p = c.param;
        if (p == ACTIVITY_CELL) {
            add<Led>(edit, at.translated(-5.5f, -0.6f), [this] { return proc.lfoNow.load(); });
            add<Led>(edit, at.translated(0.0f, -0.6f), [this] { return proc.filterEgNow.load(); });
            add<Led>(edit, at.translated(5.5f, -0.6f), [this] { return proc.volumeEgNow.load(); });
            continue;
        }
        if (p == PANIC_CELL) {
            add<Key>(edit, *this, cap, [this] {
                cancelPerformanceDrag();
                proc.panic();
            }, nullptr);
            continue;
        }
        if (p == UNISON_ANALOG_CELL) {
            add<Readout>(edit, *this, juce::Rectangle<float>(c.x - READ_W * 0.5f, c.top + READ_AT, READ_W, READ_H), [this] {
                const int m = proc.extendedSettings.rt.unisonModel;
                return juce::String(m == 1 ? "60%" : (m == 2 ? "FULL" : "CLASSIC"));
            });
            auto *ak = add<Key>(
                edit, *this, cap,
                [this] {
                    auto s = proc.extendedSettings;
                    s.rt.unisonModel = (s.rt.unisonModel == 1) ? 2 : ((s.rt.unisonModel == 2) ? 0 : 1);
                    proc.applyExtendedSettings(s);
                    message(s.rt.unisonModel == 1 ? "UNISON MODEL\nANALOG (60%)"
                          : s.rt.unisonModel == 2 ? "UNISON MODEL\nANALOG FULL"
                                                  : "UNISON MODEL\nCLASSIC");
                    poll();
                },
                [this] {
                    const int m = proc.extendedSettings.rt.unisonModel;
                    return m == 1 ? Light::amber : (m == 2 ? Light::red : Light::off);
                });
            ak->setComponentID("unison_analog");
            ak->setTitle("Analog Unison");
            ak->setDescription("Left-click: cycle Analog 60% / Full / Classic. Right-click: Body & Vintage");
            ak->onMenu = [this](const juce::MouseEvent &e) {
                const auto ext = proc.extendedSettings;
                juce::PopupMenu m;
                m.setLookAndFeel(&look);
                m.addSectionHeader("Analog Unison Model");
                m.addItem(1, "Analog (60% detune - Default)", true, ext.rt.unisonModel == 1);
                m.addItem(2, "Analog (100% full detune)", true, ext.rt.unisonModel == 2);
                m.addItem(3, "Classic (digital)", true, ext.rt.unisonModel == 0);
                m.addSeparator();
                m.addSectionHeader("Fundamental Body Anchor");
                m.addItem(10, "100% (Full bass lock)", true, ext.rt.unisonBody >= 0.90f);
                m.addItem(11, "75%", true, ext.rt.unisonBody >= 0.65f && ext.rt.unisonBody < 0.90f);
                m.addItem(12, "50%", true, ext.rt.unisonBody >= 0.40f && ext.rt.unisonBody < 0.65f);
                m.addItem(13, "25%", true, ext.rt.unisonBody > 0.05f && ext.rt.unisonBody < 0.40f);
                m.addItem(14, "0% (Off)", true, ext.rt.unisonBody <= 0.05f);
                m.addSeparator();
                m.addSectionHeader("Analog Card Trim & Drift");
                m.addItem(20, "100% (Calibrated vintage)", true, ext.rt.unisonVintage >= 0.75f);
                m.addItem(21, "50%", true, ext.rt.unisonVintage > 0.15f && ext.rt.unisonVintage < 0.75f);
                m.addItem(22, "0% (Clean)", true, ext.rt.unisonVintage <= 0.15f);
                const auto sp = e.getScreenPosition();
                juce::Component::SafePointer<Panel> self(this);
                m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({sp.x, sp.y, 1, 1}), [self](int choice) {
                    if (self == nullptr || choice == 0)
                        return;
                    auto cur = self->proc.extendedSettings;
                    switch (choice) {
                    case 1: cur.rt.unisonModel = 1; break;
                    case 2: cur.rt.unisonModel = 2; break;
                    case 3: cur.rt.unisonModel = 0; break;
                    case 10: cur.rt.unisonBody = 1.0f; break;
                    case 11: cur.rt.unisonBody = 0.75f; break;
                    case 12: cur.rt.unisonBody = 0.50f; break;
                    case 13: cur.rt.unisonBody = 0.25f; break;
                    case 14: cur.rt.unisonBody = 0.0f; break;
                    case 20: cur.rt.unisonVintage = 1.0f; break;
                    case 21: cur.rt.unisonVintage = 0.5f; break;
                    case 22: cur.rt.unisonVintage = 0.0f; break;
                    default: break;
                    }
                    self->proc.applyExtendedSettings(cur);
                    self->message(cur.rt.unisonModel == 1 ? "UNISON MODEL\nANALOG (60%)"
                                : cur.rt.unisonModel == 2 ? "UNISON MODEL\nANALOG FULL"
                                                          : "UNISON MODEL\nCLASSIC");
                    self->poll();
                });
            };
            continue;
        }
        add<Readout>(edit, *this, juce::Rectangle<float>(c.x - READ_W * 0.5f, c.top + READ_AT, READ_W, READ_H), p);
        const juce::String id = params[p]->paramID;
        // a two-way switch: lit while it reads ON
        if (params[p]->getNumSteps() == 2) {
            auto *k = add<Key>(edit, *this, cap, [this, p] {
                proc.setValue(p, 1 - proc.value(p));
                touch(p);
            }, [this, p] { return std::strcmp(PARAMS[p].choice[proc.value(p)], "ON") == 0 ? Light::amber : Light::off; });
            k->ccId = id;
            k->setComponentID("key:" + id);
            continue;
        }
        add<Knob>(edit, *this, at, KnobSize::cell, [p] { return p; })->setComponentID("knob:" + id);
    }
}

void Panel::timerCallback()
{
    proc.ensureTimerStarted();
    proc.pumpMessageThreadSync();
    const uint32_t pSeq = proc.patchChangeRevision();
    if (pSeq != shownPatchSeq) {
        shownPatchSeq = pSeq;
        shownParam = -1;
        msg.clear();
    }
    if (proc.dumpSeq != shownSeq) {
        shownSeq = proc.dumpSeq;
        message(proc.dumpNews);
    }
    // the compare ends with another preset or a new edit
    const int cur = proc.getCurrentProgram();
    if (cur != shownProgram || proc.edited())
        held.clear();
    shownProgram = cur;
    poll();
}

void Panel::poll()
{
    for (auto *l : live)
        l->poll();
}

void Panel::setKeyboardDeckVisible(bool visible)
{
    if (!visible)
        cancelPerformanceDrag();
    for (const char *id : {"wheel:pitch", "wheel:mod", "keyboard:phatty"})
        if (auto *c = findChildWithID(id))
            c->setVisible(visible);
}

void Panel::cancelPerformanceDrag()
{
    for (const char *id : {"wheel:pitch", "wheel:mod"})
        if (auto *w = dynamic_cast<Wheel *>(findChildWithID(id)))
            w->cancelDrag();
    if (auto *kb = dynamic_cast<PhattyKeyboard *>(findChildWithID("keyboard:phatty")))
        kb->cancelDrag();
}

// ============================================================================================= the editor
SpEditor::SpEditor(SpProcessor &p)
    : AudioProcessorEditor(&p),
      proc(p),
      panel(p),
      toolbar(
          suite::SuiteToolbar::Callbacks{
              [this] { toggleBrowser(); },
              [this] { panel.stepPreset(-1); },
              [this] { panel.stepPreset(1); },
              [this] { proc.performUndo(); },
              [this] { proc.performRedo(); },
              [this](int slot) { proc.selectAbSlot(slot); },
              [this] { proc.copyAbToOther(); },
              [this] {
                  panel.cancelPerformanceDrag();
                  proc.panic();
                  proc.clearClipIndicator();
              },
              [this](float db) { proc.setMasterVolumeDb(db); },
              [this](int mode) { proc.setLimiterMode(static_cast<suite::SafetyLimiter::Mode>(mode)); },
              [this](bool locked) { proc.setLockMasterSection(locked); },
              [this] { proc.togglePostFxBypass(); },
              [this](float scale) { applyZoomScale(scale); },
              [this] { applyKeyboardVisible(!proc.extendedSettings.keyboardVisible); },
              [this] { toggleSettings(); },
              [this] { return proc.writeCapturedWavTemp(); },
              [this] { return proc.writeArpMidiTemp(); }
          },
          true, true, true)
{
    setTitle("OpenAM-SP Synthesizer");
    setDescription("OpenAM-SP analog ladder synthesizer");
    panel.setTitle("Front Panel");
    panel.setDescription("OpenAM-SP hardware front panel");

    setLookAndFeel(&panel.getLookAndFeel());         // for the resize corner
    addAndMakeVisible(panel);                        // child 0: required by OpenAmSpShot
    addAndMakeVisible(toolbar);
    addAndMakeVisible(hoverBar);
    hoverBar.clearInfo();

    setWantsKeyboardFocus(proc.extendedSettings.qwertyCaptureEnabled);
    tooltipWindow.setEnabledState(proc.extendedSettings.tooltipsEnabled);
    currentPanelH = proc.extendedSettings.keyboardVisible ? SpPanel::H : SpPanel::H_NO_KB;
    panel.setKeyboardDeckVisible(proc.extendedSettings.keyboardVisible);
    panel.setSize(SpPanel::W, currentPanelH);
    applyTheme(proc.extendedSettings.theme);

    const double W = SpPanel::W;
    const double H = (double)currentPanelH;
    const int chromeH = kToolbarH + (proc.extendedSettings.hoverBarEnabled ? kHoverBarH : 0);

    auto area = juce::Rectangle<int>(0, 0, 1440, 900);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    const double fit = juce::jlimit(0.4, 2.0, juce::jmin((area.getWidth() - 40) / W, (area.getHeight() - 90 - chromeH) / H));
    setResizable(true, true);
    setResizeLimits((int)(W * 0.4), (int)(H * 0.4) + chromeH,
                    (int)(W * 2.0), (int)(H * 2.0) + chromeH);
    const double remembered = winsize::last("OpenAM-SP", juce::jmin(fit, 0.75)), hostSaved = (double)proc.uiScale.load();
    const double s = juce::jlimit(0.4, 2.0, proc.uiScaleSet ? hostSaved : remembered);
    sized = true;
    setSize((int)std::lround(W * s), (int)std::lround(H * s) + chromeH);
    proc.reopenPorts();

    toolbar.setZoomPercent((int)std::lround(s * 100.0));
    timerCallback();
    startTimerHz(20);
}

SpEditor::~SpEditor()
{
    stopTimer();
    fileChooser.reset();
    browserOverlay.reset();
    settingsOverlay.reset();
    setLookAndFeel(nullptr);
}

void SpEditor::applyTheme(suite::UiTheme theme)
{
    const auto pal = suite::ToolbarTheme::forTheme(theme, juce::Colour(0xffe06b24));
    toolbar.setTheme(pal);
    hoverBar.setTheme(pal);
    if (browserOverlay != nullptr)
        browserOverlay->setTheme(pal);
    if (settingsOverlay != nullptr)
        settingsOverlay->setTheme(pal);
}

void SpEditor::applyZoomScale(float scale)
{
    auto area = juce::Rectangle<int>(0, 0, 1440, 900);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    const int chromeH = kToolbarH + (proc.extendedSettings.hoverBarEnabled ? kHoverBarH : 0);
    const float fit = (float)juce::jmin((area.getWidth() - 40) / (double)SpPanel::W,
                                        (area.getHeight() - 90 - chromeH) / (double)currentPanelH);
    const float target = scale <= 0.0f ? juce::jlimit(0.4f, 2.0f, fit) : juce::jlimit(0.4f, 2.0f, scale);
    setSize((int)std::lround((double)SpPanel::W * target),
            (int)std::lround((double)currentPanelH * target) + chromeH);
    toolbar.setZoomPercent((int)std::lround(target * 100.0f));
}

void SpEditor::applyKeyboardVisible(bool visible)
{
    if (proc.extendedSettings.keyboardVisible == visible)
        return;
    proc.extendedSettings.keyboardVisible = visible;
    panel.setKeyboardDeckVisible(visible);
    currentPanelH = visible ? SpPanel::H : SpPanel::H_NO_KB;
    panel.setSize(SpPanel::W, currentPanelH);
    const int chromeH = kToolbarH + (proc.extendedSettings.hoverBarEnabled ? kHoverBarH : 0);
    const float s = (float)getWidth() / (float)SpPanel::W;
    setResizeLimits((int)(SpPanel::W * 0.4), (int)(currentPanelH * 0.4) + chromeH,
                    (int)(SpPanel::W * 2.0), (int)(currentPanelH * 2.0) + chromeH);
    setSize(getWidth(), (int)std::lround((double)currentPanelH * s) + chromeH);
    proc.markSessionStateDirty();
}

void SpEditor::toggleBrowser()
{
    if (settingsOverlay != nullptr)
        settingsOverlay->setVisible(false);
    if (browserOverlay == nullptr) {
        suite::PatchBrowserComponent::Callbacks cb;
        cb.onLoadPatch = [this](const suite::PatchRecord &r) {
            if (proc.loadPatchRecord(r)) {
                panel.message({});
                panel.poll();
                if (browserOverlay != nullptr)
                    browserOverlay->setCurrentPatchUri(proc.currentPatchUri(), false);
            }
        };
        cb.onAutoAudition = [this] { proc.triggerAuditionChord(); };
        cb.onStopAudition = [this] { proc.stopAuditionChord(); };
        cb.onSavePatch = [this](const juce::String &name, const juce::String &) {
            const auto cur = proc.currentProgramFile();
            const auto selDir = browserOverlay != nullptr ? browserOverlay->selectedUserBankFolder() : juce::File();
            const auto dir = (cur.existsAsFile() && cur.isAChildOf(SpProcessor::patchFolder()))
                                 ? cur.getParentDirectory()
                                 : selDir;
            proc.writeProgram(name.isEmpty() ? proc.activePatchDisplayName() : name, -1, dir);
            if (browserOverlay != nullptr) {
                browserOverlay->reload();
                browserOverlay->setCurrentPatchUri(proc.currentPatchUri(), false);
            }
            panel.poll();
        };
        cb.onSavePatchAs = [this](const juce::String &name, const juce::String &) {
            const auto dir = browserOverlay != nullptr ? browserOverlay->selectedUserBankFolder() : juce::File();
            proc.writeProgram(name.isEmpty() ? proc.activePatchDisplayName() : name, -1, dir);
            if (browserOverlay != nullptr) {
                browserOverlay->reload();
                browserOverlay->setCurrentPatchUri(proc.currentPatchUri(), false);
            }
            panel.poll();
        };
        cb.onRevertPatch = [this] { proc.revertCurrentPatch(); panel.message({}); panel.poll(); };
        cb.onInitPatch = [this] { proc.loadInitPatch(); panel.message({}); panel.poll(); };
        cb.onMutatePatch = [this](float amt) { proc.randomizeUnlocked(amt); panel.poll(); };
        cb.onCopyPatch = [this] { proc.copyPatchToClipboard(); };
        cb.onPastePatch = [this] { proc.pastePatchFromClipboard(); panel.message({}); panel.poll(); };
        cb.onImportFiles = [this] {
            fileChooser = std::make_unique<juce::FileChooser>("Import Presets (.syx, .zip)",
                                                              SpProcessor::patchFolder(), "*.syx;*.SYX;*.zip");
            juce::Component::SafePointer<SpEditor> safe(this);
            fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                         | juce::FileBrowserComponent::canSelectMultipleItems,
                                     [safe](const juce::FileChooser &fc) {
                                         if (safe == nullptr) return;
                                         const auto res = fc.getResults();
                                         if (res.isEmpty())
                                             return;
                                         pfio::importFiles(res, SpProcessor::patchFolder(), ".syx", true);
                                         safe->proc.rescan();
                                         if (safe->browserOverlay) safe->browserOverlay->reload();
                                     });
        };
        cb.onExportSyx = [this] {
            fileChooser = std::make_unique<juce::FileChooser>("Export Current Preset (.syx)",
                                                              SpProcessor::patchFolder().getChildFile(
                                                                  juce::File::createLegalFileName(proc.activePatchDisplayName()) + ".syx"),
                                                              "*.syx");
            juce::Component::SafePointer<SpEditor> safe(this);
            fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                     [safe](const juce::FileChooser &fc) {
                                         if (safe == nullptr) return;
                                         const auto f = fc.getResult();
                                         if (f != juce::File())
                                             safe->proc.exportCurrentPresetSyx(f);
                                     });
        };
        cb.onExportZip = [this] {
            fileChooser = std::make_unique<juce::FileChooser>("Export Patch Pack (.zip)",
                                                              SpProcessor::patchFolder().getSiblingFile("OpenAM-SP-Pack.zip"),
                                                              "*.zip");
            juce::Component::SafePointer<SpEditor> safe(this);
            fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                     [safe](const juce::FileChooser &fc) {
                                         if (safe == nullptr) return;
                                         const auto f = fc.getResult();
                                         if (f != juce::File())
                                             safe->proc.exportUserPatchesZip(f);
                                     });
        };
        cb.onCreateUserBank = [this](const juce::String &name) {
            proc.createUserBankFolder(name);
            if (browserOverlay) browserOverlay->reload();
        };
        cb.onRenameUserBank = [this](const juce::String &id, const juce::String &name) {
            proc.renameUserBankFolder(id, name);
            if (browserOverlay) browserOverlay->reload();
        };
        cb.onDuplicateUserBank = [this](const juce::String &id) {
            proc.duplicateUserBankFolder(id);
            if (browserOverlay) browserOverlay->reload();
        };
        cb.onDeleteUserBank = [this](const juce::String &id) {
            proc.deleteUserBankFolder(id);
            if (browserOverlay) browserOverlay->reload();
        };
        cb.onRescan = [this] { proc.rescan(); };
        browserOverlay = std::make_unique<suite::PatchBrowserComponent>(proc.patchBank, std::move(cb));
        addChildComponent(*browserOverlay);
        applyTheme(proc.extendedSettings.theme);
    }
    const bool show = !browserOverlay->isVisible();
    if (show) {
        proc.refreshPatchBankIndex();
        browserOverlay->reload();
        browserOverlay->setBounds(getLocalBounds().withTrimmedTop(kToolbarH).reduced(24, 16));
        browserOverlay->setVisible(true);
        browserOverlay->toFront(true);
    } else {
        browserOverlay->setVisible(false);
    }
}

void SpEditor::toggleSettings()
{
    if (browserOverlay != nullptr)
        browserOverlay->setVisible(false);
    const bool show = settingsOverlay == nullptr || !settingsOverlay->isVisible();
    if (show) {
        suite::HardwareRomInfo hw;
        hw.isHardwareEmulator = false;
        suite::ExtendedSettingsDialog::Callbacks cb;
        cb.onSettingsChanged = [this](const suite::ExtendedSettings &s) {
            const bool prevKb = proc.extendedSettings.keyboardVisible;
            const bool prevHover = proc.extendedSettings.hoverBarEnabled;
            proc.applyExtendedSettings(s);
            applyTheme(s.theme);
            setWantsKeyboardFocus(s.qwertyCaptureEnabled);
            tooltipWindow.setEnabledState(s.tooltipsEnabled);
            if (prevKb != s.keyboardVisible) {
                proc.extendedSettings.keyboardVisible = prevKb;
                applyKeyboardVisible(s.keyboardVisible);
                return;
            }
            if (prevHover != s.hoverBarEnabled)
                resized();
        };
        cb.onSaveDefaults = [this] { proc.extendedSettings.saveDefaults("OpenAM-SP"); };
        cb.onLoadScala = [this](const juce::File &f) { proc.loadScalaFile(f); };
        cb.onLoadKbm = [this](const juce::File &f) { proc.loadKbmFile(f); };
        cb.onLoadTun = [this](const juce::File &f) { proc.loadTunFile(f); };
        cb.onResetTuning = [this] { proc.resetCustomTuning(); };
        cb.onSaveCcProfile = [this](const juce::File &f) { proc.midiCc.saveProfile(f); };
        cb.onLoadCcProfile = [this](const juce::File &f) { proc.midiCc.loadProfile(f); };
        suite::ExtendedSettingsCapabilities caps;
        caps.showSafetyBuffer = false;
        caps.showTurboMidi = false;
        caps.showMulticore = false;
        caps.showOpenGl = false;
        caps.showMacros = false;
        caps.showPriorityControls = false;
        caps.showAuthenticDac = false;
        caps.hasPanelQuality = true;
        settingsOverlay = std::make_unique<suite::ExtendedSettingsDialog>(
            proc.extendedSettings, &proc.midiCc, &proc.mtsEspClient(), hw, std::move(cb), "OpenAM-SP", caps);
        addChildComponent(*settingsOverlay);
        applyTheme(proc.extendedSettings.theme);
        settingsOverlay->setBounds(getLocalBounds().withTrimmedTop(kToolbarH).reduced(24, 16));
        settingsOverlay->setVisible(true);
        settingsOverlay->toFront(true);
        return;
    }
    settingsOverlay->setVisible(false);
}

bool SpEditor::keyPressed(const juce::KeyPress &key)
{
    if (dynamic_cast<juce::TextEditor *>(juce::Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;
    if (key == juce::KeyPress::escapeKey) {
        if (proc.midiCc.isLearning()) {
            proc.midiCc.cancelLearn();
            return true;
        }
        if (browserOverlay != nullptr && browserOverlay->isVisible()) {
            browserOverlay->setVisible(false);
            return true;
        }
        if (settingsOverlay != nullptr && settingsOverlay->isVisible()) {
            settingsOverlay->setVisible(false);
            return true;
        }
    }
    if ((browserOverlay != nullptr && browserOverlay->isVisible())
        || (settingsOverlay != nullptr && settingsOverlay->isVisible()))
        return false;
    if (key.getModifiers().isCommandDown() && !key.getModifiers().isAltDown()) {
        if (key.getKeyCode() == 'z' || key.getKeyCode() == 'Z') {
            if (key.getModifiers().isShiftDown())
                return proc.performRedo();
            return proc.performUndo();
        }
        if (key.getKeyCode() == 'y' || key.getKeyCode() == 'Y')
            return proc.performRedo();
    }
    return false;
}

bool SpEditor::isInterestedInFileDrag(const juce::StringArray &files)
{
    for (const auto &f : files) {
        const juce::File file(f);
        if (file.hasFileExtension(".syx;.SYX;.zip;.scl;.kbm;.tun"))
            return true;
    }
    return false;
}

void SpEditor::filesDropped(const juce::StringArray &files, int, int)
{
    juce::Array<juce::File> patches;
    for (const auto &f : files) {
        const juce::File file(f);
        if (file.hasFileExtension(".scl")) { proc.loadScalaFile(file); continue; }
        if (file.hasFileExtension(".kbm")) { proc.loadKbmFile(file); continue; }
        if (file.hasFileExtension(".tun")) { proc.loadTunFile(file); continue; }
        if (file.hasFileExtension(".syx;.SYX;.zip"))
            patches.add(file);
    }
    if (!patches.isEmpty()) {
        pfio::importFiles(patches, SpProcessor::patchFolder(), ".syx", true);
        proc.rescan();
        if (browserOverlay != nullptr)
            browserOverlay->reload();
    }
}

void SpEditor::updateHoverBarFromMouse()
{
    if (!hoverBar.isVisible())
        return;
    if (proc.midiCc.isLearning()) {
        hoverBar.setInfo(proc.midiCc.learningDisplayName(), "", -1, false, true,
                         "Listening for incoming MIDI CC (Esc or click banner to cancel)");
        return;
    }
    const auto screenPos = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition().roundToInt();
    auto *under = juce::Desktop::getInstance().findComponentAt(screenPos);
    if (under != nullptr && (under == &panel || panel.isParentOf(under))) {
        const auto cid = under->getComponentID();
        if (cid == "unison_analog") {
            const int m = proc.extendedSettings.rt.unisonModel;
            const juce::String val = m == 1 ? "Analog (60%)" : (m == 2 ? "Analog Full" : "Classic");
            hoverBar.setInfo("Unison Model", val, -1, false, false, under->getDescription());
            return;
        }
        if (cid.startsWith("section:")) {
            const int sec = cid.fromLastOccurrenceOf(":", false, false).getIntValue();
            if (sec >= 0 && sec < 4) {
                const int pIdx = panel.selected[sec];
                if (pIdx >= 0 && pIdx <= SpPanel::VOLUME && panel.params[pIdx] != nullptr) {
                    auto *rp = panel.params[pIdx];
                    const auto fmt = rp->getText(rp->convertTo0to1(proc.midiCc.valueFor(rp->paramID)), 48);
                    hoverBar.setInfo(rp->getName(40), fmt,
                                     proc.midiCc.assignment(rp->paramID), proc.midiCc.isLocked(rp->paramID),
                                     proc.midiCc.learningParamId() == rp->paramID,
                                     "Right-click or Alt-click for Lock / MIDI CC / Value");
                    return;
                }
            }
        }
        if (cid.contains(":")) {
            const auto pid = cid.fromLastOccurrenceOf(":", false, false);
            if (auto *rp = proc.apvts.getParameter(pid)) {
                const auto fmt = rp->getText(rp->convertTo0to1(proc.midiCc.valueFor(pid)), 48);
                hoverBar.setInfo(rp->getName(40), fmt,
                                 proc.midiCc.assignment(pid), proc.midiCc.isLocked(pid),
                                 proc.midiCc.learningParamId() == pid,
                                 "Right-click or Alt-click for Lock / MIDI CC / Value");
                return;
            }
        }
    }
    const int tp = panel.lastTouchedParam();
    if (tp >= 0 && tp <= SpPanel::VOLUME && panel.params[tp] != nullptr) {
        auto *rp = panel.params[tp];
        const auto fmt = rp->getText(rp->convertTo0to1(proc.midiCc.valueFor(rp->paramID)), 48);
        hoverBar.setInfo(rp->getName(40), fmt,
                         proc.midiCc.assignment(rp->paramID), proc.midiCc.isLocked(rp->paramID),
                         proc.midiCc.learningParamId() == rp->paramID,
                         "Active panel parameter");
        return;
    }
    hoverBar.clearInfo();
}

void SpEditor::timerCallback()
{
    proc.ensureTimerStarted();
    proc.pumpMessageThreadSync();
    toolbar.setPatchDisplay(proc.activePatchDisplayName(), proc.edited());
    if (browserOverlay != nullptr && browserOverlay->isVisible())
        browserOverlay->setCurrentPatchUri(proc.currentPatchUri(), proc.edited());
    toolbar.setUndoState(proc.undoMgr.canUndo(), proc.undoMgr.canRedo());
    toolbar.setAbState(proc.abSlots.activeSlot());
    toolbar.setMasterState(proc.extendedSettings.rt.masterVolumeDb,
                           (int)proc.extendedSettings.rt.limiterMode,
                           proc.extendedSettings.rt.lockMasterSection);
    toolbar.setPostFxActive(proc.extendedSettings.rt.postFx.enabled);
    toolbar.setKeyboardVisibleState(proc.extendedSettings.keyboardVisible);
    toolbar.updateTelemetry(proc.outPeakL.load(std::memory_order_relaxed),
                            proc.outPeakR.load(std::memory_order_relaxed),
                            proc.outGrDb.load(std::memory_order_relaxed),
                            proc.outClipped.load(std::memory_order_relaxed),
                            proc.voicesNow.load(std::memory_order_relaxed),
                            proc.cpuLoadNow.load(std::memory_order_relaxed) * 100.0f);
    updateHoverBarFromMouse();
}

void SpEditor::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colour(0xff141416));
}

void SpEditor::resized()
{
    auto b = getLocalBounds();
    const int w = std::max(1, b.getWidth());
    const float barScale = std::min(1.0f, static_cast<float>(w) / 853.0f);
    b.removeFromTop(kToolbarH);
    toolbar.setBounds(0, 0, juce::roundToInt(static_cast<float>(w) / barScale), kToolbarH);
    toolbar.setTransform(juce::AffineTransform::scale(barScale));
    const bool showHover = proc.extendedSettings.hoverBarEnabled;
    hoverBar.setVisible(showHover);
    if (showHover)
        hoverBar.setBounds(b.removeFromBottom(kHoverBarH));

    const float s = juce::jmin((float)b.getWidth() / (float)SpPanel::W,
                               (float)b.getHeight() / (float)currentPanelH);
    panel.setTransform(juce::AffineTransform::scale(s).translated((float)b.getX(), (float)b.getY()));

    if (browserOverlay != nullptr && browserOverlay->isVisible())
        browserOverlay->setBounds(getLocalBounds().withTrimmedTop(kToolbarH).reduced(24, 16));
    if (settingsOverlay != nullptr && settingsOverlay->isVisible())
        settingsOverlay->setBounds(getLocalBounds().withTrimmedTop(kToolbarH).reduced(24, 16));

    toolbar.setZoomPercent((int)std::lround(s * 100.0f));
    if (!sized)
        return;
    proc.uiScale = s;
    proc.uiScaleSet = true;
    winsize::remember("OpenAM-SP", (double)s);
    proc.markSessionStateDirty();
}
