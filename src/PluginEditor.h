/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), OpenAM-SP changes Alan Marcero */
// The editor: the unit's face with its rack ears, drawn in panel units and scaled to the window (drag the corner).
// Two pages share the title band, the display block and the ears:
// - FRONT works like the unit. A section's button picks the parameter that its knob edits, and the knob's LED ring
//   shows the value. SOURCE, DESTINATION and the OCTAVE buttons step their switch; their LEDs show it. VALUE steps
//   the presets and, pushed, turns the arp on or off. PRESET compares the stored preset with the edit. ENTER (STORE)
//   writes the preset, or with the arp on toggles LATCH. MASTER opens the plugin's menu.
// - EDIT has a control for every parameter, grouped as the unit groups them.
// PREV and NEXT flank the LCD. A click on the LCD lists every preset; the wheel over it steps through them. The left
// ear holds WRITE and IMPORT, the right ear RECEIVE and MIDI PORTS. A right click on a control maps a MIDI CC to it.
#pragma once
#include "PluginProcessor.h"
#include "ui/Look.h"
#include "suite/ExtendedSettingsDialog.h"
#include "suite/PatchBrowserComponent.h"
#include "suite/SuiteToolbar.h"

class SpPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1858, H = 790, H_NO_KB = 512;          // the face, ears and lower Little Phatty keyboard deck (spui::MM a mm)
    static constexpr int VOLUME = sp::NPARAM;        // the "volume" parameter, after the others
    enum { FRONT, EDIT };
    // Menu results, and the menus (RECEIVE and PORTS light their key while open)
    enum { WRITE = 100000, IMPORT, FOLDER, PAGE, PANIC, CC_MAP, RECEIVE_PANEL, RECEIVE_BANK, IN_PORT = 200000, OUT_PORT = 300000 };
    enum { NO_MENU, PRESETS, MASTER, RECEIVE, PORTS };

    explicit SpPanel(SpProcessor &);
    ~SpPanel() override;

    SpProcessor &proc;
    juce::RangedAudioParameter *params[sp::NPARAM + 1] = {};
    struct Live {
        virtual ~Live() = default;
        virtual void poll() = 0;
    };

    float position(int p) const;                     // p's value 0..1 (a mapped CC's while it holds the parameter)
    void touch(int p);                               // a control in hand: its value on the LCD for a moment
    void message(const juce::String &lines);         // up to two lines on the LCD for a few seconds
    juce::String lcdLine(int row) const;
    void stepPreset(int d);                          // PREV, NEXT, VALUE: the next preset, round at both ends
    void showPage(int index);
    void menu(int which, juce::Rectangle<int> screen);
    void run(int result);
    void writeDialog();
    void poll();                                     // every part up to date (the timer does it 30 times a second)
    void setKeyboardDeckVisible(bool visible);
    void cancelPerformanceDrag();

    int page = FRONT;
    int selected[4] = {sp::P_MOD_RATE, sp::P_OSC1_WAVE, sp::P_CUTOFF, sp::P_VOL_A};   // what each FRONT knob edits
    int menuOpen = NO_MENU;
    int lastTouchedParam() const noexcept { return shownParam; }
    juce::Component::SafePointer<juce::AlertWindow> dialog;

private:
    // A page's static art, cached at the pixel density it is shown at
    struct Page : juce::Component {
        std::function<void(juce::Graphics &)> art;
        juce::Image picture;
        float pictureScale = 0.0f;
        void paint(juce::Graphics &) override;
    };

    void timerCallback() override;
    void buildFront();
    void buildEdit();
    void paintShared(juce::Graphics &) const;
    template <class T, class... A> T *add(juce::Component &parent, A &&...a);

    spui::Look look;
    Page pages[2];
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Live *> live;                        // the parts that poll() brings up to date
    std::vector<int> held;                           // PRESET's compare: the edit while the stored preset plays
    juce::StringArray inPorts, outPorts;             // the MIDI PORTS menu's devices
    juce::Component *lcd = nullptr;
    int shownParam = -1, shownProgram = -1, shownSeq = 0;
    uint32_t shownPatchSeq = 0;
    double shownAt = -10.0;
    juce::String msg;
};

class SpEditor : public juce::AudioProcessorEditor,
                 public juce::FileDragAndDropTarget,
                 private juce::Timer
{
public:
    static constexpr int kToolbarH = suite::SuiteToolbar::kBarHeight;
    static constexpr int kHoverBarH = suite::HoverInfoBar::kBarHeight;

    explicit SpEditor(SpProcessor &);
    ~SpEditor() override;
    void paint(juce::Graphics &g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress &key) override;
    bool isInterestedInFileDrag(const juce::StringArray &files) override;
    void filesDropped(const juce::StringArray &files, int x, int y) override;
    void applyKeyboardVisible(bool visible);
    void toggleBrowser();
    void toggleSettings();

private:
    void timerCallback() override;
    void applyZoomScale(float scale);
    void applyTheme(suite::UiTheme theme);
    void updateHoverBarFromMouse();

    struct EditorTooltipWindow final : juce::TooltipWindow
    {
        using juce::TooltipWindow::TooltipWindow;
        void setEnabledState(bool on)
        {
            enabled_ = on;
            if (!enabled_)
                hideTip();
        }
        juce::String getTipFor(juce::Component &c) override
        {
            if (!enabled_ || juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
                return {};
            for (auto *comp = &c; comp != nullptr; comp = comp->getParentComponent()) {
                if (comp->isCurrentlyBlockedByAnotherModalComponent())
                    return {};
                const auto tip = comp->getPeer() != nullptr ? juce::TooltipWindow::getTipFor(*comp)
                                                            : (dynamic_cast<juce::TooltipClient *>(comp) != nullptr
                                                                   ? dynamic_cast<juce::TooltipClient *>(comp)->getTooltip()
                                                                   : juce::String());
                if (tip.isNotEmpty())
                    return tip;
            }
            return {};
        }
        bool enabled_ = true;
    };

    SpProcessor &proc;
    juce::SharedResourcePointer<spui::UiResources> resources;   // before the panel, so it is freed after it
    SpPanel panel;
    suite::SuiteToolbar toolbar;
    suite::HoverInfoBar hoverBar;
    std::unique_ptr<suite::PatchBrowserComponent> browserOverlay;
    std::unique_ptr<suite::ExtendedSettingsDialog> settingsOverlay;
    std::unique_ptr<juce::FileChooser> fileChooser;
    EditorTooltipWindow tooltipWindow{this, 450};
    int currentPanelH = SpPanel::H;
    bool sized = false;                              // the constructor's first resizes are not remembered
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpEditor)
};
