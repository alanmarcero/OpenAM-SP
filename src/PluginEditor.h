/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* KONSEQUENT 73's panel: graphite brushed aluminium between teak cheeks, rendered phenolic knobs with coloured caps
 * (each section its colour), rotary switches, backlit ice blue buttons, a display. The main panel holds what you play with; the band below
 * it (EDIT) holds what a hardware synth hides in its menus, and at its right the REVERB. Over it all the life of an
 * instrument that gets played: dust, smudges, scratches, every knob a little different. Drawn at 1880 x 940 and
 * scaled to the window. */
#pragma once
#include "TipsText.h"
#include "PluginProcessor.h"
#include "SectionZoom.h"

juce::String ksValueText(int i, float v);

namespace ks_ui {
juce::Colour sectionColour(const juce::String &title);
int sectionCap(const juce::String &title);

struct Fonts {
    juce::Typeface::Ptr semi, bold, mono;
    static Fonts &get();
    static void release();
    juce::Font label(float h) const;
    juce::Font heading(float h) const;
    juce::Font oled(float h) const;
    /* the print's size: the desktop panel prints its small legends larger than set, readable at the window's usual
     * size (the widely spaced titles a little less); the MPC skin's pictures keep 1 */
    static inline float printScale = 1.0f, headingScale = 1.0f;
};

class Panel;

struct UiResources {
    UiResources() = default;
    ~UiResources();
};

/* a control on the panel: a parameter; with an alternative (KNOB SHIFT) it shows that one while shift is on */
class Control : public juce::Component
{
public:
    Control(Panel &p, int param, juce::String label);
    int index() const;
    float value() const;
    void setValue(float v);
    void begin();
    void end();
    bool changed();
    juce::String label, altLabel;
    int alt = -1;
    juce::String shownLabel() const;
protected:
    bool hostMenu(const juce::MouseEvent &e);
    bool menuClick = false;
    Panel &panel;
    int param;
    float drawn = -100.0f;
    int drawnIndex = -1;
};

class Knob : public Control
{
public:
    Knob(Panel &p, int param, juce::String label, int size = 0);   /* size: 0 small, 1 big, 2 the cutoff */
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    int size;
    int cap = 0;                         /* its cap's colour: 0 black, 1 cream, 2 red, 3 blue, 4 grey */
    float diameter() const { return size == 2 ? 70.0f : size == 1 ? 50.0f : 38.0f; }
    std::vector<juce::String> stepLabels;    /* a rotary switch: the names around it */
    juce::String minText, maxText;           /* a scale's ends ("0" "10", "-5" "+5") */
private:
    float startV = 0;
};

/* a backlit button: a switch, one value of a choice (radio), a choice stepped through (cycle), or an action */
class Button : public Control
{
public:
    enum Kind { SWITCH, RADIO, CYCLE, ACTION };
    Button(Panel &p, Kind k, int param, juce::String label, int radioValue = 0);
    std::function<void()> onPress;
    std::function<bool()> lit;
    std::function<bool()> blink;
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    bool isLit() const;
    bool showValue = true;                   /* CYCLE: the value under it */
    Kind kind;
    int radioValue;
};

/* a choice as a row of LEDs with their names over them (SLOPE 6 12 18 24); a click on one picks it */
class LedRow : public Control
{
public:
    LedRow(Panel &p, int param, std::vector<juce::String> names);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    std::vector<juce::String> names;
};

class Display : public juce::Component
{
public:
    explicit Display(Panel &p) : panel(p) { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;    /* the preset list: by category, then the user's own */
private:
    Panel &panel;
};

/* the sequence: its steps as cells (a note, a rest, a tie), the step playing lit */
class SeqScreen : public juce::Component
{
public:
    explicit SeqScreen(Panel &p) : panel(p) {}
    void paint(juce::Graphics &) override;
private:
    Panel &panel;
};

/* the dust, the smudges and the scratches, over everything (no mouse: the controls under it take it) */
class Grime : public juce::Component
{
public:
    Grime() { setInterceptsMouseClicks(false, false); }
    void paint(juce::Graphics &) override;
    juce::Image img;
};

void paintOled(juce::Graphics &g, juce::Rectangle<float> r);

struct Module {
    juce::String title;
    int x, y, w, h;
    bool edit = false;                       /* in the EDIT band */
};

class Panel : public juce::Component, private juce::Timer
{
public:
    std::unique_ptr<juce::Component> phone;   /* PHONE: the phone remote's QR code */
    explicit Panel(KsProcessor &p);
    void paint(juce::Graphics &) override;
    void touched(int index);
    KsProcessor &proc;
    juce::Colour amber{ 0xff6cc8ff };      /* (the buttons' ice blue light; the name kept) */
    int lastTouched = -1;
    juce::uint32 touchedAt = 0;
    juce::uint32 blinkPhase = 0;
    bool shift = false;                      /* KNOB SHIFT: the EG knobs are DELAY, HOLD, VEL AMT, KB TRACK */
    static constexpr int W = 1880, H = 940, CHEEK = 44;
    std::vector<szoom::Section> zoomSections() const;   /* (the section zoom: each module and its name) */
private:
    void timerCallback() override;
    std::vector<std::unique_ptr<Control>> controls;
    std::vector<Module> modules;
    std::vector<Knob *> knobs;
    std::vector<std::pair<juce::Point<float>, juce::String>> texts;   /* small printed labels */
    Display display{ *this };
    SeqScreen seqScreen{ *this };
    Grime grime;
    juce::Image tag, face, cheekL, cheekR;
    void paintKnob(juce::Graphics &, Knob &);
    Knob *knob(int param, const char *label, int x, int y, int size = 0);
    Button *button(Button::Kind k, int param, const char *label, int x, int y, int radio = 0);
    Button *action(const char *label, int x, int y, std::function<void()> f, std::function<bool()> lit = {});
    void build();
    int shownSeq = -2, shownLen = -1;
    bool shownShift = false;
};

} // namespace ks_ui

class KsEditor : public juce::AudioProcessorEditor
{
public:
    explicit KsEditor(KsProcessor &);
    ~KsEditor() override;
    void resized() override;
    void paint(juce::Graphics &g) override { g.fillAll(juce::Colour(0xff0a0a0b)); }
    ks_ui::Panel &getPanel() { return panel; }
private:
    KsProcessor &proc;
    juce::SharedResourcePointer<ks_ui::UiResources> resources;
    ks_ui::Panel panel;
    szoom::Driver zoom{*this, panel, (float)ks_ui::Panel::W, (float)ks_ui::Panel::H, juce::Colour(0xffffa424), juce::Colour(0xffeceded)};   /* (the section zoom) */
    bool ready = false;
    /* tooltips (the control under the mouse: its name and the manual's line) and the ? button (SwtdHelp.h) */
    swtd::Tips tips { this, "konsequent-37", kTips };
    swtd::HelpButton help { "konsequent-37" };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KsEditor)
};
