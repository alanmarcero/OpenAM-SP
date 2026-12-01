/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* KONSEQUENT 73 as a plugin (VST3, AU on the Mac, LV2 and VST3 on Linux) and a standalone app: the engine
 * (dsp/konsequent.h), its parameters for the host (automation, saved with the project), the factory sounds as the
 * host's programs, MIDI in, the sequence saved with the project, the user's own presets. */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include "konsequent.h"
#include "presets.h"
#include "SwtdRemote.h"

class KsProcessor : public juce::AudioProcessor
{
public:
    KsProcessor();
    ~KsProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "KONSEQUENT 73"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return KS_NPRESETS + (int)userPresets.size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}

    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    /* the user's own sounds (SAVE): files in Documents/KONSEQUENT 73/Presets, after the factory ones */
    struct UserPreset { juce::String name; std::vector<float> v; };
    std::vector<UserPreset> userPresets;
    static juce::File presetFolder();
    void loadUserPresets();
    int savePreset(const juce::String &name);

    juce::AudioProcessorValueTreeState apvts;
    static juce::String paramId(int i) { return "p" + juce::String(i); }
    juce::RangedAudioParameter *param(int i) const { return params[(size_t)i]; }
    float value(int i) const { auto *p = params[(size_t)i]; return p->convertFrom0to1(p->getValue()); }

    /* from the editor (the audio thread picks them up) */
    std::atomic<int> restRequest{0}, tieRequest{0}, clearRequest{0}, panicRequest{0};
    std::atomic<float> uiScale{-1.0f};        /* the window's size (the panel's scale), saved with the project; -1: never set */
    static float lastScale();                 /* the size last used (a new instance opens at it) */
    static void rememberScale(float s);
    juce::MidiKeyboardState keyboardState;    /* (the standalone's keys, from the computer keyboard) */

    /* for the panel (written each block) */
    std::atomic<int> note1{-1}, note2{-1}, seqLen{0}, seqPos{-1};
    std::atomic<float> envF{0}, envA{0}, lfo1{0}, lfo2{0};
    static constexpr int SCOPE = 4096;
    float scope[SCOPE] = {};
    std::atomic<int> scopeW{0};

private:
    ks_t *engine = nullptr;
    std::vector<juce::RangedAudioParameter *> params;
    std::vector<std::atomic<float> *> raw;
    float sent[KS_NPARAM];
    int program = 0;
    juce::CriticalSection stateLock;          /* the sequence: the audio thread and the state */
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleMidi(const juce::MidiMessage &m);
    void sendParams(bool all);

public:
    /* the phone remote (swtd-remote/): the main controls from a phone on the Wi-Fi */
    swtd::remote::Remote remote{"KONSEQUENT 73", juce::Colour(0xffe8382f), this};

private:
    void setupRemote();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KsProcessor)
};
