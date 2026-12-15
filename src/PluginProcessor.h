/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73, FAKE5), OpenAM-SP changes Alan Marcero */
// Programs: the factory bank (0-99), then the presets in Documents/OpenAM-SP/Patches.
// VST3 hosts drop SysEx, so dumps also arrive on the unit's own MIDI ports.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include "Engine.h"
#include "suite/LastSessionState.h"
#include "suite/MidiCcMapping.h"

class SpProcessor : public juce::AudioProcessor, private juce::Timer, private juce::MidiInputCallback
{
public:
    SpProcessor();
    ~SpProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "OpenAM-SP"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    // A VST3 host reads the program count once.
    static constexpr int HOST_PROGRAMS = 1024;
    int getNumPrograms() override;
    int programCount() const { return (int)programs.size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    MidiCcMapping midiCc{apvts};
    juce::RangedAudioParameter *param(int p) const { return params[p]; }
    int value(int p) const;                          // a mapped CC's value, else the host's
    void setValue(int p, int v);                     // one gesture, from the editor
    void panic() { panicNow.store(true); }
    void markSessionStateDirty() noexcept { lastSession.markDirty(); }
    suite::LastSessionState &lastSessionForTesting() noexcept { return lastSession; }

    std::atomic<int> voicesNow{0};
    std::atomic<float> lfoNow{0.0f}, filterEgNow{0.0f}, volumeEgNow{0.0f};
    std::atomic<float> pitchBendNow{0.0f}, modWheelNow{0.0f};
    std::atomic<bool> arpNow{false};
    juce::MidiKeyboardState keyboardState;
    juce::MidiMessageCollector uiMidi;
    std::atomic<float> uiScale{0.75f};
    std::atomic<bool> uiScaleSet{false};

    struct Entry {
        juce::String name;
        sp::Program prog;
        juce::File file;                             // none for the factory bank
        uint8_t model, version[2];                   // the dump's; WRITE uses them
    };
    static juce::File patchFolder();
    static juce::File bankFile();                    // the bank that WRITE adds to; not in the list
    void rescan();
    // WRITE: saves Patches/<name>.syx and sets the slot in bankFile(). Returns the program, or -1.
    int writeProgram(const juce::String &name, int slot);
    sp::Program currentProgram() const;
    bool edited() const;

    // The editor opens the ports, so a plugin scan opens none.
    juce::String inPort, outPort;
    bool openPorts(const juce::String &in, const juce::String &out, juce::String &error);
    void reopenPorts();
    void closePorts();
    bool request(int kind);                          // RECEIVE: SP_PANEL or SP_BANK; false without an output port
    // The last dump, two LCD lines, for the editor; the message thread sets both.
    juce::String dumpNews;
    int dumpSeq = 0;

private:
    sp::Engine engine;
    juce::RangedAudioParameter *params[sp::NPARAM] = {};
    std::atomic<float> *raw[sp::NPARAM] = {};
    juce::RangedAudioParameter *volumeParam = nullptr;
    std::atomic<float> *volumeRaw = nullptr;
    int sent[sp::NPARAM] = {};
    int program = 0;
    float lastGain = -1.0f;
    std::vector<float> extBuf = std::vector<float>(512);
    std::atomic<bool> panicNow{false};

    mutable juce::SpinLock progLock;
    std::vector<Entry> programs;                     // swapped under progLock: a program change reads it
    sp::Program pending, live;
    std::atomic<bool> pendingSet{false}, pendingResetHpf{false};
    // A program change sets the engine at once; the host follows on the message thread.
    std::atomic<int> pcProgram{-1};
    std::atomic<uint32_t> pcSeq{0}, pcDone{0};
    int bankMsb = 0, bankLsb = 0, modWheelMsb = 0;
    // A chart CC's value until the host parameter has it; -1: none.
    std::array<std::atomic<int>, sp::NPARAM> ccFollow;
    std::atomic<float> ccVolume{-1.0f};

    // SysEx from the audio thread and from a MIDI thread, read on the message thread
    struct Sysex {
        int len = 0;
        std::array<uint8_t, SP_BANK_SIZE> data;
    };
    static constexpr int NSYSEX = 4;
    juce::AbstractFifo sysexFifo{NSYSEX};
    std::array<Sysex, NSYSEX> sysexIn;
    juce::CriticalSection portLock;
    std::vector<std::vector<uint8_t>> portIn;
    std::unique_ptr<juce::MidiInput> midiIn;
    std::unique_ptr<juce::MidiOutput> midiOut;

    void loadPrograms();
    void applyProgram(const sp::Program &p, bool toHost);
    void setEngineProgram(const sp::Program &p, bool resetHpf);
    void sendParams();
    void programChange(int pc);
    void handleMidi(const juce::MidiMessage &m);
    void queueSysex(const juce::MidiMessage &m);
    void handleSysex(const uint8_t *d, size_t n);
    void timerCallback() override;
    void handleIncomingMidiMessage(juce::MidiInput *, const juce::MidiMessage &m) override;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    suite::LastSessionState lastSession{*this, "OpenAM-SP"};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpProcessor)
};
