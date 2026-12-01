/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* The panel's materials, drawn once and kept as images (at 2x, sharp when the window is scaled up): brushed and
 * anodised aluminium, knurled knobs with spun-aluminium caps, fader caps, screws, the displays' glass. The light
 * comes from the top left. */
#pragma once
#include <juce_graphics/juce_graphics.h>

namespace ks_art {

constexpr float SCALE = 2.0f;            /* the images' pixels per panel unit */
/* the knob as rendered (in its radius): the grip's radius, the top's height; seen 26 degrees from straight on, the top
 * sits higher by its height x KNOB_SIN and is a circle squashed by KNOB_COS (the pointer is drawn on it) */
constexpr float KNOB_GRIP = 0.76f, KNOB_TOP = 0.62f, KNOB_SIN = 0.4384f, KNOB_COS = 0.8988f;

juce::Image panel(int w, int h);         /* the face: graphite brushed aluminium, lit from the top left */
juce::Image sidePlate(int w, int h, bool right);
juce::Image woodCheek(int w, int h, bool right);   /* the side: oiled teak */
juce::Image knob(float diameter, juce::uint32 variant = 0, int cap = 0);   /* cap: 0 black, 1 cream, 2 red, 3 blue, 4 grey */   /* the knob without its pointer; each variant its own wear */
juce::Image grime(int w, int h, float scale, juce::uint32 seed);   /* dust, smudges, scratches: laid over the panel */
juce::Image faderCap();
void releaseCaches();                    /* (the last editor closed) */                  /* 24 x 14 */
void toggleMount(juce::Graphics &g, juce::Point<float> c, float nut, juce::uint32 variant);   /* a chrome toggle's nut and washer */
void toggleBat(juce::Graphics &g, juce::Point<float> c, juce::Point<float> tilt, float length, juce::uint32 variant);   /* its lever */
void jewelLamp(juce::Graphics &g, juce::Point<float> c, float r, juce::Colour col, float on, juce::uint32 variant);
void pushButton(juce::Graphics &g, juce::Rectangle<float> r, bool down, juce::uint32 variant);
void handle(juce::Graphics &g, juce::Rectangle<float> rail, float y0, float y1);
void namePlate(juce::Graphics &g, juce::Rectangle<float> pl, juce::uint32 variant);
void screw(juce::Graphics &g, juce::Point<float> c, float r, float angle);
void bezel(juce::Graphics &g, juce::Rectangle<float> r);        /* a display's recess and its black glass */
void glass(juce::Graphics &g, juce::Rectangle<float> r);        /* the reflection over a display */
void glowText(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, juce::Colour c,
              juce::Justification j, float glow);

} // namespace ks_art
