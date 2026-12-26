/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73, FAKE5), OpenAM-SP changes Alan Marcero */
// Programs: the factory bank (0-99), then the presets in Documents/OpenAM-SP/Patches.
// VST3 hosts drop SysEx, so dumps also arrive on the unit's own MIDI ports.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <memory>
#include "Engine.h"
#include "suite/AbSlots.h"
#include "suite/ExtendedSettings.h"
#include "suite/LastSessionState.h"
#include "suite/LockFreeQueue.h"
#include "suite/MidiCcMapping.h"
#include "suite/ParameterUndo.h"
#include "suite/PatchBankManager.h"
#include "suite/PostFxRack.h"
#include "suite/SafetyLimiter.h"
#include "suite/StandaloneAudioBridge.h"
#include "suite/WavDragButton.h"

class SpProcessor : public juce::AudioProcessor, private juce::Timer, private juce::MidiInputCallback
{
public:
    SpProcessor();
    ~SpProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    void processBlockBypassed(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "OpenAM-SP"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    // VOL release to -60 dB at 10 s (17.9 s), plus the Post-FX delay at 1.9 s and 0.88 feedback to -60 dB (91.7 s).
    double getTailLengthSeconds() const override { return 110.0; }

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
    float volumeValue() const noexcept;
    void setValue(int p, int v);                     // one gesture, from the editor
    void ensureTimerStarted();
    void pumpMessageThreadSync();
    juce::String activePatchDisplayName() const;
    uint32_t patchChangeRevision() const noexcept { return patchChangeSeq.load(std::memory_order_acquire); }
    juce::String currentPatchUri() const;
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
        juce::String group = {};
    };
    static juce::File patchFolder();
    static juce::File bankFile();                    // the bank that WRITE adds to; not in the list
    void rescan();
    // WRITE: saves <targetDir or Patches>/<name>.syx, and when slot >= 0 also updates bankFile(). Returns the program, or -1.
    int writeProgram(const juce::String &name, int slot = -1, const juce::File &targetDir = {});
    juce::File currentProgramFile() const;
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

    // Suite workflow
    suite::ExtendedSettings extendedSettings;
    suite::PatchBankManager patchBank{"OpenAM-SP"};
    suite::StateUndoManager undoMgr;
    suite::AbCompareSlots abSlots;

    void applyExtendedSettings(const suite::ExtendedSettings &s);
    const suite::MtsEspClient &mtsEspClient() const noexcept { return mtsClient; }
    void loadScalaFile(const juce::File &f);
    void loadKbmFile(const juce::File &f);
    void loadTunFile(const juce::File &f);
    void resetCustomTuning();
    void refreshPatchBankIndex();
    bool loadPatchRecord(const suite::PatchRecord &r);
    void loadInitPatch();
    void revertCurrentPatch();
    void randomizeUnlocked(float amount01);
    void copyPatchToClipboard();
    bool pastePatchFromClipboard();
    void triggerAuditionChord();
    void stopAuditionChord();
    void captureUndoSnapshot(const juce::String &tag = {});
    bool performUndo();
    bool performRedo();
    void selectAbSlot(int slot);
    void copyAbToOther();
    void setMasterVolumeDb(float db);
    void setLimiterMode(suite::SafetyLimiter::Mode m);
    void setLockMasterSection(bool locked);
    void togglePostFxBypass();
    void clearClipIndicator() noexcept { clearClipPending.store(true, std::memory_order_relaxed); }
    juce::File writeCapturedWavTemp();
    juce::File writeArpMidiTemp();
    bool exportCurrentPresetSyx(const juce::File &dest) const;
    bool exportUserPatchesZip(const juce::File &dest) const;
    void createUserBankFolder(const juce::String &bankName);
    void renameUserBankFolder(const juce::String &bankId, const juce::String &newName);
    void duplicateUserBankFolder(const juce::String &bankId);
    void deleteUserBankFolder(const juce::String &bankId);

    std::atomic<float> outPeakL{0.0f}, outPeakR{0.0f}, outGrDb{0.0f}, cpuLoadNow{0.0f};
    std::atomic<bool> outClipped{false};

private:
    struct PendingPatch {
        sp::Program prog;
        bool resetHpf = false;
    };
    struct TuningSnapshot {
        float cents[128] = {};
        float masterCents = 0.0f;
        bool custom = false;
    };
    sp::Engine engine;
    juce::RangedAudioParameter *params[sp::NPARAM] = {};
    std::atomic<float> *raw[sp::NPARAM] = {};
    const MidiCcMapping::Entry *ccEntries[sp::NPARAM] = {};
    juce::RangedAudioParameter *volumeParam = nullptr;
    std::atomic<float> *volumeRaw = nullptr;
    const MidiCcMapping::Entry *ccVolumeEntry = nullptr;
    int sent[sp::NPARAM] = {};
    int program = 0;
    juce::String activeDisplayNameOverride;
    juce::String activePatchUriOverride;
    std::atomic<uint32_t> patchChangeSeq{0};
    struct LinearGainRamp {
        float cur = -1.0f, target = 0.0f, step = 0.0f;
        int len = 240, left = 0;
        void prepare(double sr, float sec = 0.005f) noexcept {
            len = juce::jmax(1, (int)std::lround(juce::jmax(1.0, sr) * (double)sec));
            cur = -1.0f;
            left = 0;
        }
        void snap() noexcept { cur = -1.0f; left = 0; }
        float next(float to) noexcept {
            if (cur < 0.0f) {
                cur = target = to;
                left = 0;
            } else if (std::fabs(to - target) > 0.0f) {
                target = to;
                step = (target - cur) / (float)len;
                left = len;
            }
            if (left > 0)
                cur = (--left > 0) ? (cur + step) : target;
            return cur;
        }
    };
    LinearGainRamp masterGainRamp;
    std::vector<float> extBuf = std::vector<float>(512);
    std::vector<float> monoScratchR = std::vector<float>(4096);
    std::atomic<bool> panicNow{false};

    // Lock-free UI <-> Audio program state (zero SpinLock in processBlock)
    std::vector<Entry> programs;
    std::vector<std::unique_ptr<std::vector<sp::Program>>> bankSnapshots;
    std::atomic<const std::vector<sp::Program> *> rtPrograms{nullptr};
    std::atomic<int> totalPrograms{0};
    sp::Program live;
    sp::Program cleanProgram;
    suite::SpscRing<PendingPatch, 8> pendingProgFifo;
    // A program change sets the engine at once; the host follows on the message thread.
    std::atomic<int> pcProgram{-1};
    std::atomic<uint32_t> pcSeq{0}, pcDone{0};
    int bankMsb = 0, bankLsb = 0, modWheelMsb = 0;
    // A chart CC's value until the host parameter has it; -1: none.
    std::array<std::atomic<int>, sp::NPARAM> ccFollow;
    std::atomic<float> ccVolume{-1.0f};

    suite::TripleBuffer<suite::RtSettings> rtSettingsBuf;
    suite::TripleBuffer<TuningSnapshot> rtTuningBuf;
    suite::TuningTable tuningTable;
    suite::MtsEspClient mtsClient;
    suite::SafetyLimiter safetyLimiter;
    suite::PostFxRack postFxRack;
    std::atomic<bool> clearClipPending{false};
    std::atomic<bool> auditionPending{false};
    std::atomic<bool> stopAuditionPending{false};
    int auditionSamplesLeft = 0;
    bool auditionActive = false;
    bool bypassed = false;
    int lastMidiFilter = 0;
    int lastScaleType = 0;
    int lastScaleRoot = 0;
    bool lastMpeEnabled = false;
    bool lastSustainInv = false;
    double currentSampleRate = 48000.0;
    juce::AudioBuffer<float> captureRing;
    std::atomic<int> captureWritePos{0};
    bool applyingState = false;
    juce::String patchClipboardHex;
    void publishRtSettings();
    void updateTuningSnapshot();
    juce::MemoryBlock captureFullStateBlob() const;
    void applyFullStateBlob(const juce::MemoryBlock &mb);
    static uint64_t computePresetHash(const sp::Program &p);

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
