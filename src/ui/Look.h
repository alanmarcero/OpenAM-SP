/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), OpenAM-SP changes Alan Marcero */
// OpenAM-SP's look: the unit's charcoal face between black steel rack ears, lit from the top left. A light grey
// inverted L (the title band and the display block) with dark Futura-style titles, thin light frames, glossy black
// LED bezels round fluted knobs with spun aluminium caps, square rubber buttons that glow red or amber, small square
// LEDs and a cyan 16 x 2 LCD. Every function draws in the face's millimetres (x 0 is the face's left edge; the left
// ear lies at negative x) and takes the pixel density from the Graphics. The fonts are embedded (Jost, Fira Sans:
// SIL OFL, fonts/).
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace spui
{
inline constexpr float MM = 3.85f;                   // panel units a millimetre
inline constexpr float EAR = 25.4f;                  // a rack ear's width; the face starts after the left one
inline constexpr float FACE_W = 431.8f;
inline constexpr float PI = juce::MathConstants<float>::pi;

namespace col
{
const juce::Colour face{0xff222224}, print{0xffdcdcd8}, ink{0xffe2e2de}, darkInk{0xff141414};
}

enum class Face { menu, title, label, option };      // Fira Sans SemiBold; Jost Bold, Medium, and SemiBold condensed

// The fonts and textures live while an editor is open (a SharedResourcePointer in each).
struct UiResources
{
    ~UiResources();
};
// One line of print: at.x is its ink's left, centre or right (align -1, 0, 1), at.y its baseline. A line wider than
// maxWidth is squeezed to fit (0: never).
void drawText(juce::Graphics &, const juce::String &, juce::Point<float> at, Face, float capHeight, juce::Colour, int align = 0,
              float maxWidth = 0.0f);

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Font getPopupMenuFont() override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
    juce::Font getTextButtonFont(juce::TextButton &, int buttonHeight) override;
    juce::Font getComboBoxFont(juce::ComboBox &) override;
    void drawPopupMenuBackground(juce::Graphics &, int w, int h) override;
    void drawCornerResizer(juce::Graphics &, int w, int h, bool isMouseOver, bool isMouseDragging) override;
};

// r with its edges on whole pixels (sc: pixels a millimetre).
juce::Rectangle<float> snapped(juce::Rectangle<float> r, float sc);
// Lines of print: every point moves onto the pixel grid, so level and upright lines come out crisp.
void strokePrint(juce::Graphics &, const juce::Path &, float width, juce::Colour);
// A section's frame: two uprights down from top that turn into the bottom line with round corners.
void drawFrame(juce::Graphics &, float x0, float x1, float top, float bottom, float radius);
// A bracket under a row of buttons: its ends turn up to yUp, and the rule breaks for its label in the middle.
void drawBracket(juce::Graphics &, float x0, float x1, float y, float yUp, const juce::String &label, float baseline);
// A knob's scale: n ticks from a0 to a1 degrees (0 at the top, clockwise); a longer, bolder top tick when topBold.
void drawTicks(juce::Graphics &, juce::Point<float> c, float r0, float r1, int n, float a0, float a1, float width, bool topBold);

// The face plate with its end plates' edges, a rack ear (left: the one left of the face), a black screw.
void drawFace(juce::Graphics &, float height);
void drawRackEar(juce::Graphics &, juce::Rectangle<float> r, bool left);
void drawScrew(juce::Graphics &, juce::Point<float> c, float diameter);

enum class Icon { triangle, saw, ramp, square, pulse, cutoff, resonance, attack, decay, sustain, release, polarity, left, right };
// A printed symbol in r (its ink's extent).
void drawIcon(juce::Graphics &, Icon, juce::Rectangle<float> r, juce::Colour);

// A big knob's glossy black LED bezel with its 15 windows unlit, and the windows lit for a value pos 0..1.
void drawRingBezel(juce::Graphics &, juce::Point<float> c);
void drawRing(juce::Graphics &, juce::Point<float> c, float pos);

enum class KnobSize { big, small, cell };
// A knob's radii in millimetres, by KnobSize: the aluminium cap, the black shoulder round it, the fluted body, the
// skirt, and its reach (its LED ring, or its shadow).
struct KnobDims
{
    float cap, shoulder, body, skirt, reach;
};
inline constexpr KnobDims KNOBS[] = {
    {7.25f, 8.45f, 10.0f, 11.5f, 18.3f}, {6.05f, 6.75f, 8.15f, 9.45f, 12.7f}, {3.3f, 3.75f, 4.45f, 5.2f, 8.5f}};
// A knob seen from above (its shadow, fluted body and spun aluminium cap), rendered pixel by pixel at sc pixels a
// millimetre and placed on the pixel grid. Its pointer dot is drawn apart.
struct Sprite
{
    juce::Image image;
    juce::Point<int> topLeft;                        // in pixels from the panel's top left
};
Sprite renderKnob(KnobSize, juce::Point<float> c, float sc);
void drawKnobDot(juce::Graphics &, juce::Point<float> c, KnobSize, float pos);
// A vertical slider's recessed track + tick scale (static panel art) and brushed metallic cap at pos 0..1.
void drawSliderTrack(juce::Graphics &, juce::Rectangle<float> track);
void drawSliderCap(juce::Graphics &, juce::Rectangle<float> track, float pos);

// A button's black recess round its cap (with the panel), and the cap, unlit or lit. Held down, the cap moves by
// PRESS.
enum class Light { off, red, amber };
inline constexpr juce::Point<float> PRESS{0.1f, 0.18f};
void drawRecess(juce::Graphics &, juce::Rectangle<float> cap);
void drawButton(juce::Graphics &, juce::Rectangle<float> cap, Light, bool down);
// A small square LED, level 0..1.
void drawLed(juce::Graphics &, juce::Point<float> c, float level);

// The LCD: its black bezel (with the panel), and the backlit screen in the opening with two lines of 16 characters
// centred on textCentre.
void drawLcdBezel(juce::Graphics &, juce::Rectangle<float> bezel, juce::Rectangle<float> opening);
void drawLcd(juce::Graphics &, juce::Rectangle<float> opening, juce::Point<float> textCentre, const juce::String &line1,
             const juce::String &line2);
// A value in a small dark window.
void drawReadout(juce::Graphics &, juce::Rectangle<float> r, const juce::String &);
// Lower Little Phatty keyboard deck surround, glowing amber-orange backlit Moog wheels, and 37-key keybed.
void drawKeyboardDeck(juce::Graphics &, float upperH, float totalH, juce::Rectangle<float> pitchSlot,
                      juce::Rectangle<float> modSlot, juce::Rectangle<float> kbWell);
void drawPhattyWheel(juce::Graphics &, juce::Rectangle<float> slot, float value, bool isPitch, bool dragging);
} // namespace spui
