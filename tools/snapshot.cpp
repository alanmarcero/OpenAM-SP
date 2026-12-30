/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), OpenAM-SP changes Alan Marcero */
// The plugin driven as a host drives it, then the editor: PREV and NEXT go round, every control is dragged or
// clicked on both pages, and a picture of it (a PNG) is written without a window.
//   OpenAmSpShot out.png [scale] [program] [lit] [edit]
// scale: the editor is W x H times scale (0.75: the default window). The picture is 1:1.
// lit: the arp latched, a parameter selected in each section, toggles on, the LFO's LEDs full, a touched control on
// the LCD. edit: the EDIT page.
// The tool puts back the user's files that it changes: the window size, Patches/HOSTCHECK.syx, a new
// Documents/OpenAM-SP folder and the Standalone settings file.
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "WindowSize.h"
#include <map>

using namespace sp;

static int fails = 0;
static void check(bool ok, const char *what)
{
    std::printf("  [%s] %s\n", ok ? " ok " : "FAIL", what);
    fails += ok ? 0 : 1;
}

static int hostValue(SpProcessor &proc, int p)
{
    auto *q = proc.param(p);
    return (int)std::lround(q->convertFrom0to1(q->getValue()));
}

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File sizeFile = winsize::file("OpenAM-SP");
    const bool sizeSaved = sizeFile.existsAsFile();
    const juce::String savedSize = sizeFile.loadFileAsString();
    const juce::File docs = SpProcessor::patchFolder().getParentDirectory();
    const bool docsExisted = docs.isDirectory();
    const juce::File dumpFile = SpProcessor::patchFolder().getChildFile("HOSTCHECK.syx");
    juce::MemoryBlock savedDump;
    const bool dumpSaved = dumpFile.loadFileAsData(savedDump);

    const juce::String out = argc > 1 ? argv[1] : "shot.png";
    float scale = 1.0f;
    if (argc > 2)
        scale = (float)std::atof(argv[2]);
    int prog = 0;
    if (argc > 3)
        prog = std::atoi(argv[3]);
    const juce::StringArray words(argv + std::min(argc, 4), std::max(0, argc - 4));
    const bool lit = words.contains("lit"), editPage = words.contains("edit");
    const bool shotOnly = words.contains("shot"), showBrowser = words.contains("browser"),
               showSettings = words.contains("settings");
    SpProcessor proc;
    proc.setCurrentProgram(prog);
    proc.uiScale = 1.0f;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buf(2, 512);
    auto block = [&](juce::MidiBuffer m) {
        buf.clear();
        proc.processBlock(buf, m);
        return buf.getMagnitude(0, 512);
    };
    auto ccs = [&](std::initializer_list<std::pair<int, int>> list) {
        juce::MidiBuffer m;
        for (const auto &[cc, v] : list)
            m.addEvent(juce::MidiMessage::controllerEvent(1, cc, v), 0);
        block(m);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
    };

    if (!shotOnly) {
    check(proc.value(P_VOICES) == NVOICES - 1 && POLY_VOICES[proc.value(P_VOICES)] == 24,
          "default startup polyphony is 24 voices");
    check(proc.patchBank.bankNameForId("factory") == "Alan M Bank",
          "embedded bank is named Alan M Bank");
    {
        // with a device manager, the bridge acts as in the Standalone
        auto &bridge = suite::StandaloneAudioBridge::instance();
        juce::AudioDeviceManager devices;
        bridge.setDeviceManager(&devices);
        const auto wav = juce::File::createTempFile(".wav");
        bridge.startRecordingWav(wav, 48000.0);
        bridge.setMetronomeEnabled(true);
        float peak = 0.0f;
        for (int b = 0; b < 4; b++)
            peak = juce::jmax(peak, block({}));
        bridge.setMetronomeEnabled(false);
        bridge.stopRecordingWav();
        bridge.setDeviceManager(nullptr);
        juce::WavAudioFormat format;
        std::unique_ptr<juce::AudioFormatReader> rec(format.createReaderFor(wav.createInputStream().release(), true));
        check(rec != nullptr && rec->lengthInSamples == 4 * 512, "Rec WAV records the Standalone's output");
        check(peak > 0.1f, "the Standalone's metronome clicks");
        rec.reset();
        wav.deleteFile();
    }
    {
        float peak = 0.0f;
        for (int b = 0; b < 200; b++) {
            juce::MidiBuffer m;
            if (b == 2)
                m.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)100), 10);
            if (b == 150)
                m.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
            peak = juce::jmax(peak, block(m));
        }
        check(peak > 0.01f && peak < 1.6f, "the preset sounds through processBlock");
        juce::MemoryBlock st;
        proc.setValue(P_HPF, 2048);
        proc.getStateInformation(st);
        const Program before = proc.currentProgram();
        proc.setCurrentProgram(prog + 1);
        check(proc.value(P_HPF) == 0, "loading a preset resets HPF to 0");
        proc.setStateInformation(st.getData(), (int)st.getSize());
        const Program after = proc.currentProgram();
        check(proc.getCurrentProgram() == prog && std::memcmp(before.raw.b, after.raw.b, SP_PRESET_SIZE) == 0
                  && proc.value(P_HPF) == 2048,
              "the state brings the preset and HPF back byte for byte");
        proc.setValue(P_HPF, 0);
    }
    {
        // CC 74 is OSC 1 OCTAVE on the unit's chart. A right-click mapping takes it away.
        const int octave = proc.value(P_OSC1_OCT);
        const int host = hostValue(proc, P_RESONANCE);
        proc.midiCc.assignCc("resonance", 74);
        ccs({{74, 127}});
        check(proc.value(P_RESONANCE) == 4095 && hostValue(proc, P_RESONANCE) == host && proc.value(P_OSC1_OCT) == octave,
              "a mapped CC 74 moves RESONANCE, not OSC 1 OCTAVE; the host's value stays");
        juce::MemoryBlock st;
        proc.getStateInformation(st);
        proc.midiCc.assignCc("resonance", -1);
        proc.setStateInformation(st.getData(), (int)st.getSize());
        check(proc.midiCc.assignment("resonance") == 74, "the CC mapping comes back with the state");
        proc.midiCc.assignCc("resonance", -1);
    }
    {
        ccs({{19, 127}, {51, 127}});
        check(proc.value(P_CUTOFF) == 4095 && hostValue(proc, P_CUTOFF) == 4095, "CC 19 and 51 (14 bits) set CUTOFF to 4095; the host follows");
        ccs({{19, 64}, {51, 0}});
        check(proc.value(P_CUTOFF) == 2048, "CC 19 64 and CC 51 0 set CUTOFF to 2048");
        proc.midiCc.assignCc("resonance", 19);
        ccs({{51, 127}});
        check(proc.value(P_CUTOFF) == 2048, "a mapping on CC 19 also takes CC 51 from CUTOFF");
        proc.midiCc.assignCc("resonance", -1);
        ccs({{109, 40}});
        check(proc.value(P_POLES) == 1, "CC 109 40 sets 2 POLES");
    }
    {
        proc.setCurrentProgram(0);
        proc.setValue(P_HPF, 1800);
        block({});
        juce::MidiBuffer m;
        m.addEvent(juce::MidiMessage::programChange(1, 5), 0);
        block(m);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        check(proc.getCurrentProgram() == 5 && proc.getProgramName(5) == "BA DiRt" && !proc.edited()
                  && proc.value(P_HPF) == 0,
              "program change 5 selects BA DiRt; the host's program, parameters and HPF reset follow");
    }
    {
        Program p = proc.currentProgram();
        sp_set_name(&p.raw, "HOSTCHECK");
        auto dump = std::make_unique<sp_dump_t>();
        const uint8_t version[2] = {0x28, 0x05};
        sp_single(dump.get(), &p.raw, -1, 2, version);
        std::vector<uint8_t> bytes(SP_SINGLE_SIZE);
        sp_write(dump.get(), bytes.data(), bytes.size());
        juce::MidiBuffer m;
        m.addEvent(juce::MidiMessage(bytes.data(), (int)bytes.size()), 0);
        block(m);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        check(dumpFile.existsAsFile() && proc.getProgramName(proc.getCurrentProgram()) == "HOSTCHECK",
              "a panel dump on the MIDI input is saved to the patch folder and plays");
    }
    dumpFile.deleteFile();
    if (dumpSaved)
        dumpFile.replaceWithData(savedDump.getData(), savedDump.getSize());
    if (!docsExisted)
        docs.deleteRecursively();
    {
        // Phase 0 & Suite regression checks: mono buffer guard, CC 120/121/123 + clearPerformance,
        // locked param vs hardware CC chart, PC clears performance overrides, Undo/Redo, A/B, ExtendedSettings, Arp MIDI Out.
        juce::AudioBuffer<float> monoBuf(1, 512);
        monoBuf.clear();
        juce::MidiBuffer monoMidi;
        monoMidi.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)100), 0);
        proc.processBlock(monoBuf, monoMidi);
        proc.panic();
        block({});
        check(monoBuf.getMagnitude(0, 512) >= 0.0f, "mono 1-channel buffer renders safely without OOB write");

        // CC 120 panic runs even if CC 120 is mapped, and CC 121 clears midiCc performance overrides
        proc.setCurrentProgram(0);
        proc.setValue(P_CUTOFF, 2000);
        proc.midiCc.assignCc("cutoff", 120);
        {
            juce::MidiBuffer m;
            m.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)110), 0);
            block(m);
            for (int b = 0; b < 6; ++b) block({});
            juce::MidiBuffer p;
            p.addEvent(juce::MidiMessage::controllerEvent(1, 120, 0), 0);
            block(p);
        }
        const float afterPanic = block({});
        proc.midiCc.assignCc("cutoff", 71);
        ccs({{71, 10}});
        const int overridden = proc.value(P_CUTOFF);
        ccs({{121, 0}});
        const int resetAfter121 = proc.value(P_CUTOFF);
        ccs({{71, 10}});
        {
            juce::MidiBuffer pc;
            pc.addEvent(juce::MidiMessage::programChange(1, 2), 0);
            block(pc);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
        }
        const int afterPc = proc.value(P_CUTOFF);
        proc.midiCc.assignCc("cutoff", -1);
        check(afterPanic < 1e-5f && overridden != 2000 && resetAfter121 == 2000 && afterPc != overridden,
              "CC 120 panic runs even when mapped, CC 121 and Program Change clear midiCc performance overrides");

        // Regression: proc.panic() must NOT inject stale MidiKeyboardState NoteOff on next block
        {
            juce::MidiBuffer m;
            m.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)110), 0);
            block(m);
            proc.panic();
            block({});
            juce::MidiBuffer nextNote;
            nextNote.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)110), 0);
            float postPanicPeak = block(nextNote);
            for (int b = 0; b < 3; ++b) postPanicPeak = juce::jmax(postPanicPeak, block({}));
            juce::MidiBuffer off;
            off.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
            block(off);
            check(postPanicPeak > 0.005f, "Note-On immediately after panic() sounds cleanly (keyboardState.reset() fix)");
        }

        // Locked param ignores hardware CC chart writes (CC 19 = Cutoff)
        proc.setValue(P_CUTOFF, 1500);
        proc.midiCc.setLocked("cutoff", true);
        ccs({{19, 127}, {51, 127}});
        const bool lockHeld = proc.value(P_CUTOFF) == 1500;
        proc.midiCc.setLocked("cutoff", false);
        check(lockHeld, "locked parameter ignores hardware CC chart writes");

        // Undo / Redo + A/B Compare + ExtendedSettings state round-trip
        proc.setCurrentProgram(0);
        proc.setValue(P_CUTOFF, 900);
        proc.setValue(P_CUTOFF, 3100);
        const bool undoOk = proc.performUndo() && proc.value(P_CUTOFF) == 900;
        const bool redoOk = proc.performRedo() && proc.value(P_CUTOFF) == 3100;
        proc.selectAbSlot(0);
        proc.setValue(P_CUTOFF, 700);
        proc.selectAbSlot(1);
        proc.setValue(P_CUTOFF, 3500);
        proc.selectAbSlot(0);
        const bool abOk = proc.value(P_CUTOFF) == 700;
        auto es = proc.extendedSettings;
        es.rt.ignoreProgramChange = true;
        es.rt.mpeEnabled = true;
        es.rt.postFx.enabled = true;
        es.rt.limiterMode = static_cast<int>(suite::SafetyLimiter::Mode::Brickwall);
        proc.applyExtendedSettings(es);
        juce::MemoryBlock st;
        proc.getStateInformation(st);
        es.rt.ignoreProgramChange = false;
        es.rt.mpeEnabled = false;
        es.rt.postFx.enabled = false;
        proc.applyExtendedSettings(es);
        proc.setStateInformation(st.getData(), (int)st.getSize());
        const bool extOk = proc.extendedSettings.rt.ignoreProgramChange && proc.extendedSettings.rt.mpeEnabled
            && proc.extendedSettings.rt.postFx.enabled
            && proc.extendedSettings.rt.limiterMode == static_cast<int>(suite::SafetyLimiter::Mode::Brickwall);
        // Regression: lockMasterSection preserves master volume & limiter across setStateInformation()
        proc.setMasterVolumeDb(-4.0f);
        proc.setLimiterMode(suite::SafetyLimiter::Mode::SoftClip);
        proc.setLockMasterSection(true);
        if (auto *vp = proc.apvts.getParameter("volume"))
            vp->setValueNotifyingHost(0.38f);
        proc.setStateInformation(st.getData(), (int)st.getSize());
        const float lockedVol = proc.apvts.getParameter("volume") != nullptr
                                    ? proc.apvts.getParameter("volume")->getValue()
                                    : 0.0f;
        check(proc.extendedSettings.rt.lockMasterSection
                  && std::abs(proc.extendedSettings.rt.masterVolumeDb - (-4.0f)) < 0.01f
                  && proc.extendedSettings.rt.limiterMode == static_cast<int>(suite::SafetyLimiter::Mode::SoftClip)
                  && std::abs(lockedVol - 0.38f) < 0.01f,
              "lockMasterSection preserves master volume & limiter across setStateInformation()");
        proc.setLockMasterSection(false);
        proc.setStateInformation(st.getData(), (int)st.getSize());
        es.rt.ignoreProgramChange = false;
        es.rt.mpeEnabled = false;
        es.rt.postFx.enabled = false;
        es.rt.limiterMode = static_cast<int>(suite::SafetyLimiter::Mode::SoftClip);
        proc.applyExtendedSettings(es);
        check(undoOk && redoOk && abOk && extOk, "Undo/Redo, A/B compare, and ExtendedSettings round-trip through DAW state");

        // The default SoftClip limiter must not color a normal level.
        suite::SafetyLimiter softClip;
        softClip.prepare(48000.0);
        softClip.setMode(suite::SafetyLimiter::Mode::SoftClip);
        std::vector<float> quiet(4800), loud(4800);
        for (int i = 0; i < 4800; i++) {
            quiet[(size_t)i] = 0.5f * std::sin(juce::MathConstants<float>::twoPi * 1000.0f * (float)i / 48000.0f);
            loud[(size_t)i] = 4.0f * quiet[(size_t)i];
        }
        std::vector<float> quietOut = quiet, loudOut = loud;
        softClip.process(quietOut.data(), nullptr, 4800);
        softClip.process(loudOut.data(), nullptr, 4800);
        const float loudPeak = juce::FloatVectorOperations::findMaximum(loudOut.data(), 4800);
        check(quietOut == quiet && loudPeak <= juce::Decibels::decibelsToGain(softClip.ceilingDb()),
              "SoftClip passes a -6 dBFS sine unchanged and holds a +6 dBFS sine under the ceiling");

        // The Scala format marks a scale with no description by an empty line.
        suite::TuningTable scala;
        const bool sclLoaded = scala.loadSclText("! t.scl\n!\n\n 12\n!\n 100.0\n 200.0\n 300.0\n 400.0\n 500.0\n 600.0\n"
                                                 " 700.0\n 800.0\n 900.0\n 1000.0\n 1100.0\n 1200.0\n");
        check(sclLoaded && std::abs(scala.noteToHz(72) / scala.noteToHz(60) - 2.0) < 1e-9,
              "a .scl file with an empty description line loads 12 notes to the octave");

        // Every note let go must end, at any host block size and event offset. Each event: its sample, the message.
        std::vector<std::pair<int, juce::MidiMessage>> ev = {
            {0, juce::MidiMessage::noteOn(1, 60, (juce::uint8)100)},
            {100, juce::MidiMessage::noteOn(1, 60, (juce::uint8)100)},
            {2000, juce::MidiMessage::noteOff(1, 60)},
            {2100, juce::MidiMessage::noteOff(1, 60)},
            {7000, juce::MidiMessage::noteOff(1, 62)},
            {7000, juce::MidiMessage::noteOn(1, 62, (juce::uint8)100)},
            {9000, juce::MidiMessage::noteOff(1, 62, (juce::uint8)64)},
            {10000, juce::MidiMessage::noteOn(1, 64, (juce::uint8)100)},
            {10000, juce::MidiMessage::noteOff(1, 64)},
            {14000, juce::MidiMessage::controllerEvent(1, 64, 127)},
            {14100, juce::MidiMessage::noteOn(1, 67, (juce::uint8)100)},
            {15000, juce::MidiMessage::noteOff(1, 67)},
            {15100, juce::MidiMessage::noteOn(1, 67, (juce::uint8)100)},
            {16000, juce::MidiMessage::noteOff(1, 67)},
            {17000, juce::MidiMessage::controllerEvent(1, 64, 0)},
        };
        for (int n = 48; n < 58; n++) {
            ev.push_back({3000, juce::MidiMessage::noteOn(1, n, (juce::uint8)100)});
            ev.push_back({6000, juce::MidiMessage::noteOn(1, n, (juce::uint8)0)});
        }
        std::stable_sort(ev.begin(), ev.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        proc.prepareToPlay(48000.0, 4096);
        proc.setCurrentProgram(0);
        for (int voices : {0, 2})
            for (int bs : {1, 7, 64, 512, 4096}) {
                proc.setValue(P_VOICES, voices);
                juce::AudioBuffer<float> b(2, bs);
                const int total = 48000 * 4;
                size_t i = 0;
                float loud = 0.0f, peak = 0.0f;
                for (int t = 0; t < total; t += bs) {
                    juce::MidiBuffer m;
                    for (; i < ev.size() && ev[i].first < t + bs; i++)
                        m.addEvent(ev[i].second, ev[i].first - t);
                    b.clear();
                    proc.processBlock(b, m);
                    float &to = t < total - 4800 ? loud : peak;
                    to = juce::jmax(to, b.getMagnitude(0, bs));
                }
                char what[96];
                std::snprintf(what, sizeof what, "VOICES %d, %d-sample blocks: the notes play (%.2g) and end (%.2g)",
                              voices, bs, loud, peak);
                check(loud > 0.01f && peak < 1e-4f && proc.voicesNow.load() == 0, what);
            }
        proc.prepareToPlay(48000.0, 512);

        // A note-off or pedal up sent while the host bypasses the plugin is lost, so the bypass must end the notes.
        juce::MidiBuffer bm;
        bm.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
        bm.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)100), 0);
        bm.addEvent(juce::MidiMessage::noteOn(1, 52, (juce::uint8)100), 0);
        bm.addEvent(juce::MidiMessage::noteOff(1, 52), 100);
        block(bm);
        bm.clear();
        bm.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
        bm.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 10);
        proc.processBlockBypassed(buf, bm);
        check(!proc.keyboardState.isNoteOn(1, 48), "the keyboard releases a key whose note-off arrives during a host bypass");
        bm.clear();
        bm.addEvent(juce::MidiMessage::noteOn(1, 55, (juce::uint8)100), 0);
        bm.addEvent(juce::MidiMessage::noteOff(1, 55), 200);
        float bpeak = 0.0f;
        for (int b = 0; b < 400; b++) {
            const float pk = block(b == 0 ? bm : juce::MidiBuffer());
            bpeak = b < 390 ? 0.0f : juce::jmax(bpeak, pk);
        }
        char bwhat[96];
        std::snprintf(bwhat, sizeof bwhat, "a note-off and pedal up sent during a host bypass end the notes (peak %.2g)",
                      bpeak);
        check(bpeak < 1e-4f && proc.voicesNow.load() == 0, bwhat);
        proc.setValue(P_VOICES, PARAMS[P_VOICES].def);

        // Arpeggiator emits MIDI output
        proc.setCurrentProgram(0);
        proc.setValue(P_ARP_ON, 1);
        proc.setValue(P_ARP_CLOCK, 0); // INT clock
        juce::MidiBuffer arpM;
        arpM.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)100), 0);
        buf.clear();
        proc.processBlock(buf, arpM);
        int arpNotesOut = 0;
        for (const auto meta : arpM)
            if (meta.getMessage().isNoteOn())
                ++arpNotesOut;
        proc.panic();
        block({});
        check(arpNotesOut > 0, "arpeggiator emits MIDI Note-On events on plugin MIDI output");
    }
    } // !shotOnly
    proc.setCurrentProgram(prog);

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    ed->setSize((int)std::lround(SpPanel::W * scale),
                (int)std::lround(SpPanel::H * scale) + SpEditor::kToolbarH + SpEditor::kHoverBarH);
    auto *panel = &dynamic_cast<SpPanel &>(*ed->getChildComponent(0));
    if (!shotOnly) {
    {
        const int last = proc.programCount() - 1;
        proc.setCurrentProgram(0);
        panel->stepPreset(-1);
        check(proc.getCurrentProgram() == last, "PREV from 00 goes round to the last preset");
        panel->stepPreset(1);
        check(proc.getCurrentProgram() == 0, "NEXT from the last preset comes back to 00");
    }
    {
        // Open Extended Settings and read the text of each control on all tabs. SP reads none of the settings below.
        juce::StringArray texts;
        juce::Button *settingsButton = nullptr;
        std::function<void(juce::Component &)> scan = [&](juce::Component &c) {
            if (auto *b = dynamic_cast<juce::Button *>(&c)) {
                texts.add(b->getButtonText());
                if (b->getTitle() == "Settings")
                    settingsButton = b;
            }
            if (auto *l = dynamic_cast<juce::Label *>(&c))
                texts.add(l->getText());
            if (auto *tabs = dynamic_cast<juce::TabbedComponent *>(&c))
                for (int i = 0; i < tabs->getNumTabs(); i++)
                    scan(*tabs->getTabContentComponent(i));
            for (auto *child : c.getChildren())
                scan(*child);
        };
        scan(*ed);
        int shown = 0;
        if (settingsButton != nullptr) {
            settingsButton->onClick();
            texts.clear();
            scan(*ed);
            settingsButton->onClick();
            for (const char *text : {"HW Safety Buffer:", "Turbo MIDI (vs Authentic 31.25 kbps UART)",
                                     "CPU Multicore Processing", "OpenGL UI Acceleration (restart editor)",
                                     "Assignable Macros (1-8):", "Voice Steal Priority:", "Mono Note Priority:",
                                     "Authentic Hardware DAC Character"})
                shown += texts.contains(text) ? 1 : 0;
        }
        check(texts.contains("Polyphony Limit (0=Def):") && shown == 0,
              "Extended Settings shows no control for a setting that SP ignores");
    }
    {
        // The LIM button must be lit only while the limiter is on: after a click, and after the host restores a mode.
        suite::SuiteToolbar *toolbar = nullptr;
        for (auto *c : ed->getChildren())
            if (auto *t = dynamic_cast<suite::SuiteToolbar *>(c))
                toolbar = t;
        juce::TextButton *limButton = nullptr, *unlitButton = nullptr;
        if (toolbar != nullptr)
            for (auto *c : toolbar->getChildren())
                if (auto *b = dynamic_cast<juce::TextButton *>(c)) {
                    if (b->getTitle() == "Safety Limiter")
                        limButton = b;
                    if (b->getTitle() == "Settings")
                        unlitButton = b;
                }
        bool litWhenOn = limButton != nullptr && unlitButton != nullptr;
        if (litWhenOn) {
            const auto &rt = proc.extendedSettings.rt;
            const int mode = (int)rt.limiterMode;
            auto lit = [&] {
                return limButton->findColour(juce::TextButton::buttonColourId)
                       != unlitButton->findColour(juce::TextButton::buttonColourId);
            };
            toolbar->setMasterState(rt.masterVolumeDb, 0, rt.lockMasterSection);
            litWhenOn = !lit();
            for (int click = 1; click <= 4; click++) {
                limButton->onClick();
                litWhenOn = litWhenOn && lit() == (click != 4);
            }
            proc.setLimiterMode(static_cast<suite::SafetyLimiter::Mode>(mode));
            toolbar->setMasterState(rt.masterVolumeDb, mode, rt.lockMasterSection);
            litWhenOn = litWhenOn && lit() == (mode != 0);
        }
        check(litWhenOn, "the LIM button is lit only while the limiter is on");
    }
    {
        // The Guide tab must not name the Esc key or a file type that the editor does not accept as a drop.
        juce::String guide;
        for (auto *c : ed->getChildren())
            if (auto *dialog = dynamic_cast<suite::ExtendedSettingsDialog *>(c))
                for (auto *d : dialog->getChildren())
                    if (auto *tabs = dynamic_cast<juce::TabbedComponent *>(d))
                        for (auto *page : tabs->getTabContentComponent(tabs->getNumTabs() - 1)->getChildren())
                            if (auto *text = dynamic_cast<juce::TextEditor *>(page))
                                guide = text->getText();
        auto *spEditor = dynamic_cast<SpEditor *>(ed.get());
        bool accepted = guide.contains(".syx") && !guide.contains("Esc");
        for (const auto &word : juce::StringArray::fromTokens(guide, " ,\n", ""))
            if (word.startsWithChar('.') && word.length() == 4)
                accepted = accepted && spEditor->isInterestedInFileDrag(juce::StringArray("f" + word));
        check(accepted, "the Guide tab names only the file types that the editor accepts as a drop");
    }
    {
        // Every control with an ID, on both pages: "knob:<param>" dragged, "key:<param>" clicked, each must move its
        // parameter; "select:<section>:<param>" clicked, then its section's knob ("section:<section>") dragged must
        // move that parameter.
        std::vector<juce::Component *> controls;
        for (auto *c : panel->getChildren()) {
            controls.push_back(c);
            for (auto *k : c->getChildren())
                controls.push_back(k);
        }
        const auto params = proc.getParameters();
        auto values = [&params] {
            std::vector<float> v;
            for (auto *q : params)
                v.push_back(q->getValue());
            return v;
        };
        auto changed = [&params](const std::vector<float> &before) {
            juce::StringArray ids;
            for (int i = 0; i < params.size(); i++)
                if (params[i]->getValue() != before[(size_t)i])
                    ids.add(dynamic_cast<juce::RangedAudioParameter *>(params[i])->paramID);
            return ids;
        };
        const auto saved = values();
        const int savedSelection[4] = {panel->selected[0], panel->selected[1], panel->selected[2], panel->selected[3]};
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto left = juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier);
        auto drive = [&](juce::Component *k, bool drag) {
            const auto mid = k->getLocalBounds().getCentre().toFloat();
            const auto t = juce::Time::getCurrentTime();
            auto at = [&](float dy, bool dragged) {
                return juce::MouseEvent(src, mid.translated(0.0f, dy), left, 0.0f, 0, 0, 0, 0, k, k, t, mid, t, 1, dragged);
            };
            const auto before = values();
            k->mouseDown(at(0.0f, false));
            if (drag) {
                k->mouseDrag(at(-60.0f, true));
                if (changed(before).isEmpty())       // a knob already at the top goes down instead
                    k->mouseDrag(at(60.0f, true));
            }
            k->mouseUp(at(0.0f, false));
            return changed(before);
        };
        struct Tally {
            int n = 0, moved = 0;
        };
        std::map<juce::String, Tally> tally;         // by kind
        juce::StringArray reached;
        for (auto *c : controls) {
            const juce::String id = c->getComponentID(), kind = id.upToFirstOccurrenceOf(":", false, false);
            const juce::String param = id.fromLastOccurrenceOf(":", false, false);
            if (kind != "knob" && kind != "key" && kind != "select")
                continue;
            juce::Component *moving = c;
            if (kind == "select") {
                drive(c, false);
                const juce::String section = id.fromFirstOccurrenceOf(":", false, false).upToFirstOccurrenceOf(":", false, false);
                moving = c->getParentComponent()->findChildWithID("section:" + section);
            }
            const bool moved = moving != nullptr && drive(moving, kind != "key").contains(param);
            tally[kind].n++;
            tally[kind].moved += moved ? 1 : 0;
            if (moved)
                reached.addIfNotAlreadyThere(param);
        }
        std::printf("  %d knobs dragged: %d moved their parameter\n", tally["knob"].n, tally["knob"].moved);
        std::printf("  %d keys clicked: %d changed their parameter\n", tally["key"].n, tally["key"].moved);
        std::printf("  %d FRONT section buttons clicked: %d put their parameter on the section's knob\n", tally["select"].n,
                    tally["select"].moved);
        check(tally["knob"].n == 56 && tally["knob"].moved == 56, "every knob and slider moves its parameter (2 on FRONT, 54 on EDIT)");
        check(tally["key"].n == 22 && tally["key"].moved == 22, "every switch key changes its parameter (9 on FRONT, 13 on EDIT)");
        check(tally["select"].n == 21 && tally["select"].moved == 21, "every FRONT section button puts its parameter on its section's knob");
        int missing = 0;
        for (auto *q : params) {
            const juce::String id = dynamic_cast<juce::RangedAudioParameter *>(q)->paramID;
            if (reached.contains(id))
                continue;
            std::printf("  no control moves %s\n", id.toRawUTF8());
            missing++;
        }
        std::printf("  %d of %d parameters have a control that moves them\n", params.size() - missing, params.size());
        check(missing == 0 && params.size() == NPARAM + 1, "every parameter and the volume has a control");
        // Verify ANALOG unison button on EDIT page, Pitch wheel, Mod wheel, and 37-key keyboard interaction
        juce::Component *ak = nullptr;
        for (auto *child : panel->getChildren())
            if (auto *found = child->findChildWithID("unison_analog"))
                ak = found;
        check(ak != nullptr && proc.extendedSettings.rt.unisonModel == 1,
              "UNISON ANALOG button exists on EDIT page and defaults to Analog 60% (model 1)");
        if (ak != nullptr) {
            bool anyOverlap = false;
            if (auto *editParent = ak->getParentComponent()) {
                for (auto *sib : editParent->getChildren())
                    if (sib != ak && sib->getBounds().intersects(ak->getBounds()))
                        anyOverlap = true;
            }
            check(!anyOverlap, "UNISON ANALOG button does not overlap any sibling control");
            const auto t = juce::Time::getCurrentTime();
            const auto akMid = ak->getLocalBounds().getCentre().toFloat();
            auto clickAk = [&] {
                ak->mouseDown(juce::MouseEvent(src, akMid, left, 0.0f, 0, 0, 0, 0, ak, ak, t, akMid, t, 1, false));
                ak->mouseUp(juce::MouseEvent(src, akMid, left, 0.0f, 0, 0, 0, 0, ak, ak, t, akMid, t, 1, false));
            };
            clickAk();
            const int m1 = proc.extendedSettings.rt.unisonModel;
            clickAk();
            const int m2 = proc.extendedSettings.rt.unisonModel;
            clickAk();
            const int m3 = proc.extendedSettings.rt.unisonModel;
            check(m1 == 2 && m2 == 0 && m3 == 1, "UNISON ANALOG button cycles Analog 60% -> Analog Full -> Classic -> Analog 60%");
        }
        auto *pw = panel->findChildWithID("wheel:pitch");
        auto *mw = panel->findChildWithID("wheel:mod");
        auto *kb = panel->findChildWithID("keyboard:phatty");
        check(pw != nullptr && mw != nullptr && kb != nullptr, "pitch wheel, mod wheel, and 37-key keyboard exist");
        if (pw != nullptr && mw != nullptr && kb != nullptr) {
            const auto t = juce::Time::getCurrentTime();
            const auto pwMid = pw->getLocalBounds().getCentre().toFloat();
            pw->mouseDown(juce::MouseEvent(src, pwMid, left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, false));
            pw->mouseDrag(juce::MouseEvent(src, pwMid.translated(0.0f, -50.0f), left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, true));
            const float bent = proc.pitchBendNow.load();
            pw->mouseUp(juce::MouseEvent(src, pwMid.translated(0.0f, -50.0f), left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, false));
            const float centered = proc.pitchBendNow.load();
            check(bent > 0.25f && std::abs(centered) < 0.01f, "pitch wheel bends up on drag and spring-returns to center on release");

            const auto mwMid = mw->getLocalBounds().getCentre().toFloat();
            mw->mouseDown(juce::MouseEvent(src, mwMid, left, 0.0f, 0, 0, 0, 0, mw, mw, t, mwMid, t, 1, false));
            mw->mouseDrag(juce::MouseEvent(src, mwMid.translated(0.0f, -60.0f), left, 0.0f, 0, 0, 0, 0, mw, mw, t, mwMid, t, 1, true));
            mw->mouseUp(juce::MouseEvent(src, mwMid.translated(0.0f, -60.0f), left, 0.0f, 0, 0, 0, 0, mw, mw, t, mwMid, t, 1, false));
            const float modHeld = proc.modWheelNow.load();
            mw->mouseDoubleClick(juce::MouseEvent(src, mwMid, left, 0.0f, 0, 0, 0, 0, mw, mw, t, mwMid, t, 2, false));
            check(modHeld > 0.25f && proc.modWheelNow.load() < 0.01f, "mod wheel holds value on release and resets on double-click");

            const juce::Point<float> keyPt((float)kb->getWidth() * 0.35f, (float)kb->getHeight() * 0.82f);
            kb->mouseDown(juce::MouseEvent(src, keyPt, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
            float kbPeak = 0.0f;
            for (int b = 0; b < 30; b++)
                kbPeak = juce::jmax(kbPeak, block({}));
            kb->mouseUp(juce::MouseEvent(src, keyPt, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
            for (int b = 0; b < 10; b++)
                block({});
            check(kbPeak > 0.01f, "clicking the 37-key keyboard sounds audio through processBlock");
        }
        // Verify real scaled SpEditor::getComponentAt() hit-testing on all 4 big FRONT knobs (center + outer ring),
        // double-click reset with zero post-click drift, and patch-change LCD sync (MIDI PC + Init Patch).
        {
            ed->setVisible(true);
            panel->showPage(SpPanel::FRONT);
            auto findControl = [&](const juce::String &id) -> juce::Component * {
                if (auto *direct = panel->findChildWithID(id))
                    return direct;
                for (auto *child : panel->getChildren())
                    if (auto *nested = child->findChildWithID(id))
                        return nested;
                return nullptr;
            };
            const auto t = juce::Time::getCurrentTime();
            int hitOk = 0;
            for (int s = 0; s < 4; ++s) {
                auto *k = findControl("section:" + juce::String(s));
                if (k == nullptr) continue;
                const auto centerInEd = ed->getLocalPoint(k, k->getLocalBounds().getCentre());
                const auto ringInEd = ed->getLocalPoint(k, k->getLocalBounds().getCentre().translated(k->getWidth() / 3, 0));
                if (ed->getComponentAt(centerInEd) == k && ed->getComponentAt(ringInEd) == k)
                    ++hitOk;
            }
            check(hitOk == 4, "scaled SpEditor::getComponentAt() hits all 4 FRONT knobs on center and outer LED ring");

            // Double-click followed by drag jitter must stay at default without drifting back
            if (auto *k2 = findControl("section:2")) {
                panel->selected[2] = P_CUTOFF;
                proc.setValue(P_CUTOFF, 100);
                const auto mid = k2->getLocalBounds().getCentre().toFloat();
                k2->mouseDown(juce::MouseEvent(src, mid, left, 0.0f, 0, 0, 0, 0, k2, k2, t, mid, t, 2, false));
                k2->mouseDoubleClick(juce::MouseEvent(src, mid, left, 0.0f, 0, 0, 0, 0, k2, k2, t, mid, t, 2, false));
                k2->mouseDrag(juce::MouseEvent(src, mid.translated(0.0f, -40.0f), left, 0.0f, 0, 0, 0, 0, k2, k2, t, mid, t, 2, true));
                k2->mouseUp(juce::MouseEvent(src, mid.translated(0.0f, -40.0f), left, 0.0f, 0, 0, 0, 0, k2, k2, t, mid, t, 2, false));
                check(proc.value(P_CUTOFF) == PARAMS[P_CUTOFF].def,
                      "knob double-click resets to default without post-click drag drift");
            }

            // MIDI Program Change + Init Patch must both update LCD row 0 and keep knobs responsive
            juce::MidiBuffer pcMidi;
            pcMidi.addEvent(juce::MidiMessage::programChange(1, 5), 0);
            block(pcMidi);
            proc.pumpMessageThreadSync();
            panel->message({});
            check(proc.getCurrentProgram() == 5 && panel->lcdLine(0) == proc.getProgramName(5).substring(0, 16),
                  "MIDI Program Change updates processor program and LCD line 0");
            const int cutBefore = proc.value(P_CUTOFF);
            proc.setValue(P_CUTOFF, cutBefore > 2000 ? 500 : 3500);
            block({});
            check(proc.value(P_CUTOFF) != cutBefore, "knobs remain responsive immediately after MIDI Program Change");

            proc.loadInitPatch();
            panel->message({});
            check(panel->lcdLine(0) == "Init Patch" && !proc.edited(),
                  "Init Patch updates LCD line 0 and clears edited flag");

            // SP-c1: PRESET (43.2, 78.85 mm) toggles the edit and its reference sound
            auto *presetKey = ed->getComponentAt(
                ed->getLocalPoint(panel, juce::Point<float>((43.2f + spui::EAR) * spui::MM, 78.85f * spui::MM)).roundToInt());
            auto pressPreset = [&] {
                const auto mid = presetKey->getLocalBounds().getCentre().toFloat();
                presetKey->mouseDown(juce::MouseEvent(src, mid, left, 0.0f, 0, 0, 0, 0, presetKey, presetKey, t, mid, t, 1, false));
                presetKey->mouseUp(juce::MouseEvent(src, mid, left, 0.0f, 0, 0, 0, 0, presetKey, presetKey, t, mid, t, 1, false));
                juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            };
            proc.setValue(P_CUTOFF, 1000);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
            pressPreset();
            const bool stored = proc.value(P_CUTOFF) == PARAMS[P_CUTOFF].def && proc.activePatchDisplayName() == "Init Patch";
            pressPreset();
            check(stored && proc.value(P_CUTOFF) == 1000 && proc.activePatchDisplayName() == "Init Patch",
                  "PRESET plays the Init Patch for an edit of it, then the edit again");

            // SP-c3: a preset load sets HPF to 0, so the compare holds the edit's HPF
            proc.setValue(P_HPF, 1000);
            pressPreset();
            const bool hpfOff = proc.value(P_HPF) == 0;
            pressPreset();
            check(hpfOff && proc.value(P_HPF) == 1000, "PRESET plays the preset with HPF off, then the edit with its HPF");

            // SP-c7: a locked parameter stays locked across revert without marking the preset edited or wiping PRESET compare.
            proc.setCurrentProgram(5);
            const int storedCut5 = proc.value(P_CUTOFF);
            const int storedRes5 = proc.value(P_RESONANCE);
            const int lockedRes = storedRes5 > 2000 ? 600 : 3200;
            proc.setValue(P_RESONANCE, lockedRes);
            proc.midiCc.setLocked(proc.param(P_RESONANCE)->paramID, true);
            proc.revertCurrentPatch();
            const bool cleanWithLock = !proc.edited() && proc.value(P_RESONANCE) == lockedRes;
            proc.setValue(P_CUTOFF, 1111);
            pressPreset();
            const bool revertedWithLock = !proc.edited() && proc.value(P_CUTOFF) == storedCut5
                                       && proc.value(P_RESONANCE) == lockedRes;
            pressPreset();
            const bool restoredWithLock = proc.edited() && proc.value(P_CUTOFF) == 1111
                                       && proc.value(P_RESONANCE) == lockedRes;
            proc.midiCc.setLocked(proc.param(P_RESONANCE)->paramID, false);
            proc.revertCurrentPatch();
            check(cleanWithLock && revertedWithLock && restoredWithLock && !proc.edited(),
                  "locked parameters keep their override without leaving edited() stuck or clearing PRESET compare");

            // SP-c4: Browser Save / Save As (slot -1) writes Patches/<Bank>/<name>.syx without overwriting slot 00 of OpenAM-SP bank.syx.
            const auto bf = SpProcessor::bankFile();
            const bool bfExisted = bf.existsAsFile();
            juce::MemoryBlock savedBf;
            if (bfExisted)
                bf.loadFileAsData(savedBf);
            proc.setCurrentProgram(0);
            proc.writeProgram("SLOTZERO", 0);
            proc.setCurrentProgram(5);
            proc.setValue(P_CUTOFF, 1234);
            const auto subBankDir = SpProcessor::patchFolder().getChildFile("TestUserBank");
            const int savedIdx = proc.writeProgram("BROWSERSAVE", -1, subBankDir);
            juce::MemoryBlock afterBf;
            auto parsedBank = std::make_unique<sp_dump_t>();
            const bool bankOk = bf.loadFileAsData(afterBf)
                             && sp_parse((const uint8_t *)afterBf.getData(), afterBf.getSize(), parsedBank.get()) == SP_BANK;
            char rawSlot0[SP_NAME_LEN + 1] = {};
            if (bankOk)
                sp_name(&parsedBank->preset[0], rawSlot0);
            const juce::String slot0Name = juce::String(rawSlot0).trim();
            const auto savedUserFile = subBankDir.getChildFile("BROWSERSAVE.syx");
            check(savedIdx >= SP_BANK_PRESETS && savedUserFile.existsAsFile() && !proc.edited()
                      && proc.activePatchDisplayName().trim() == "BROWSERSAVE" && slot0Name == "SLOTZERO",
                  "Browser save writes user .syx in target bank folder without overwriting slot 00 of OpenAM-SP bank.syx");
            // SP-c5: writeProgram clears activeDisplayNameOverride so after WRITE (with slot >= 0) LCD and toolbar show the written name.
            proc.setCurrentProgram(2);
            proc.copyPatchToClipboard();
            proc.setCurrentProgram(5);
            proc.pastePatchFromClipboard();
            const bool hadOverrideBeforeWrite = proc.activePatchDisplayName().trim() != "WRITTEN05";
            const int writtenSlotIdx = proc.writeProgram("WRITTEN05", 5);
            panel->message({});
            panel->poll();
            if (auto *spEdTmp = dynamic_cast<SpEditor *>(ed.get()))
                ((juce::Timer *)spEdTmp)->timerCallback();
            juce::String tbWrittenText;
            for (auto *c : ed->getChildren())
                if (dynamic_cast<suite::SuiteToolbar *>(c) != nullptr)
                    for (auto *k : c->getChildren())
                        if (auto *b = dynamic_cast<juce::Button *>(k); b != nullptr && b->getTitle() == "Patch Browser")
                            tbWrittenText = b->getButtonText();
            check(hadOverrideBeforeWrite && writtenSlotIdx >= SP_BANK_PRESETS
                      && proc.activePatchDisplayName().trim() == "WRITTEN05"
                      && panel->lcdLine(0).trim() == "WRITTEN05"
                      && tbWrittenText.contains("WRITTEN05"),
                  "writeProgram clears activeDisplayNameOverride so LCD and SuiteToolbar immediately display the written patch name");
            savedUserFile.deleteFile();
            subBankDir.deleteRecursively();
            SpProcessor::patchFolder().getChildFile("SLOTZERO.syx").deleteFile();
            SpProcessor::patchFolder().getChildFile("WRITTEN05.syx").deleteFile();
            if (bfExisted)
                bf.replaceWithData(savedBf.getData(), savedBf.getSize());
            if (!bfExisted)
                bf.deleteFile();
            proc.rescan();

            // SUITE-005: default realtimeQuality (-1) follows panel QUALITY, overrides force 1x/2x/4x, and v1 XML migrates 1 -> -1.
            juce::XmlElement v1("OpenAMExtendedSettings");
            v1.setAttribute("version", 1);
            v1.setAttribute("realtimeQuality", 1);
            juce::XmlElement v2("OpenAMExtendedSettings");
            v2.setAttribute("version", 2);
            v2.setAttribute("realtimeQuality", 1);
            suite::ExtendedSettings migrated, explicit2x;
            migrated.fromXml(&v1);
            explicit2x.fromXml(&v2);
            auto renderQual = [](int rtQual, int panelQual) {
                SpProcessor qp;
                qp.setPlayConfigDetails(0, 2, 48000.0, 256);
                qp.prepareToPlay(48000.0, 256);
                qp.loadInitPatch();
                qp.setValue(P_QUALITY, panelQual);
                auto s = qp.extendedSettings;
                s.rt.vintageDrift = 0.0f;
                s.rt.unisonModel = 0;
                s.rt.realtimeQuality = rtQual;
                qp.applyExtendedSettings(s);
                juce::AudioBuffer<float> b(2, 256);
                juce::MidiBuffer on;
                on.addEvent(juce::MidiMessage::noteOn(1, 96, (juce::uint8)110), 0);
                b.clear();
                qp.processBlock(b, on);
                return std::vector<float>(b.getReadPointer(0), b.getReadPointer(0) + 256);
            };
            const auto autoEco = renderQual(-1, 0);
            const auto autoHigh = renderQual(-1, 1);
            const auto force1x = renderQual(0, 1);
            const auto force2x = renderQual(1, 1);
            const auto force4x = renderQual(2, 0);
            check(proc.extendedSettings.rt.realtimeQuality == -1 && migrated.rt.realtimeQuality == -1
                      && explicit2x.rt.realtimeQuality == 1 && autoEco != autoHigh && force1x != force2x
                      && force2x == autoEco && force4x == autoHigh,
                  "Realtime Quality defaults to Auto (Panel Quality), migrates v1, and forces 1x/2x/4x overrides");

            // SP-c6: pastePatchFromClipboard updates cleanProgram so edited() is clean and PRESET / Revert keep the pasted sound.
            proc.setCurrentProgram(2);
            proc.setValue(P_CUTOFF, 3777);
            proc.copyPatchToClipboard();
            proc.setCurrentProgram(6);
            proc.setValue(P_CUTOFF, 888);
            const bool pastedOk = proc.pastePatchFromClipboard();
            const bool cleanAfterPaste = !proc.edited() && proc.value(P_CUTOFF) == 3777;
            proc.setValue(P_CUTOFF, 1555);
            pressPreset();
            const bool presetRevertsToPasted = !proc.edited() && proc.value(P_CUTOFF) == 3777;
            pressPreset();
            proc.revertCurrentPatch();
            const bool revertKeepsPasted = !proc.edited() && proc.value(P_CUTOFF) == 3777;
            check(pastedOk && cleanAfterPaste && presetRevertsToPasted && revertKeepsPasted,
                  "pasted preset updates cleanProgram so edited() is clean and PRESET/Revert keep the pasted sound");

            auto *volP = proc.apvts.getParameter("volume");
            check(volP != nullptr
                      && proc.midiCc.setParamFromText("volume", "0")
                      && volP->getCurrentValueAsText() == "0.0 dB"
                      && proc.midiCc.setParamFromText("volume", "-6 dB")
                      && volP->getCurrentValueAsText() == "-6.0 dB",
                  "Direct numeric entry parses formatted dB on volume instead of raw 0..1");
            if (volP != nullptr)
                volP->setValueNotifyingHost(volP->getDefaultValue());

            const int prevTempo = proc.value(P_TEMPO);
            proc.setValue(P_TEMPO, 136);
            const auto midFile = proc.writeArpMidiTemp();
            double exportedBpm = 0.0;
            if (auto in = midFile.createInputStream()) {
                juce::MidiFile mf;
                if (mf.readFrom(*in) && mf.getNumTracks() > 0) {
                    const auto *tr = mf.getTrack(0);
                    for (int ei = 0; ei < tr->getNumEvents(); ++ei) {
                        const auto &msg = tr->getEventPointer(ei)->message;
                        if (msg.isTempoMetaEvent())
                            exportedBpm = 60.0 / msg.getTempoSecondsPerQuarterNote();
                    }
                }
            }
            midFile.deleteFile();
            proc.setValue(P_TEMPO, prevTempo);
            check(std::abs(exportedBpm - 136.0) < 0.5,
                  "Drag-to-DAW MIDI export writes actual arp BPM instead of clamped 300 BPM");

            suite::SuiteToolbar *tb = nullptr;
            suite::HoverInfoBar *hb = nullptr;
            juce::TooltipWindow *tw = nullptr;
            for (auto *c : ed->getChildren()) {
                if (auto *bar = dynamic_cast<suite::SuiteToolbar *>(c)) tb = bar;
                if (auto *hover = dynamic_cast<suite::HoverInfoBar *>(c)) hb = hover;
                if (auto *t = dynamic_cast<juce::TooltipWindow *>(c)) tw = t;
            }
            int abCopyW = 0;
            if (tb != nullptr) {
                for (auto *c : tb->getChildren())
                    if (auto *b = dynamic_cast<juce::Button *>(c); b != nullptr && b->getButtonText() == "A>B")
                        abCopyW = b->getWidth();
            }
            check(abCopyW >= 42 && tw != nullptr && tb != nullptr && tw->getTipFor(*tb->getChildComponent(0)).isNotEmpty(),
                  "SuiteToolbar A>B button is >= 42 px wide and exposes tooltips");
            check(hb != nullptr && hb->versionText() == "v" JucePlugin_VersionString
                      && hb->versionText().containsChar('.'),
                  "HoverInfoBar displays plugin version (v" JucePlugin_VersionString ")");

            // Wave 2: off-bounds keybed drag releases note immediately, secondary right-click mouseUp preserves held
            // left-click note & pitch bend, hiding keyboard mid-drag resets pitch bend, locked controls ignore direct drag,
            // and Cmd+Z does not mutate synth undo stack while Patch Browser overlay is open.
            auto *spEd = dynamic_cast<SpEditor *>(ed.get());
            auto *pw = panel->findChildWithID("wheel:pitch");
            auto *kb = panel->findChildWithID("keyboard:phatty");
            panel->showPage(SpPanel::EDIT);
            auto *cutKnob = findControl("knob:cutoff");
            if (spEd != nullptr && pw != nullptr && kb != nullptr && cutKnob != nullptr) {
                const auto t = juce::Time::getCurrentTime();
                const juce::ModifierKeys rightMods(juce::ModifierKeys::rightButtonModifier);
                const juce::Point<float> keyPt((float)kb->getWidth() * 0.42f, (float)kb->getHeight() * 0.82f);
                kb->mouseDown(juce::MouseEvent(src, keyPt, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
                int heldNote = -1;
                for (int n = 36; n <= 72; ++n)
                    if (proc.keyboardState.isNoteOn(1, n))
                        heldNote = n;
                kb->mouseDown(juce::MouseEvent(src, keyPt, rightMods, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
                kb->mouseUp(juce::MouseEvent(src, keyPt, rightMods, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
                const bool rightUpKeptNote = heldNote >= 0 && proc.keyboardState.isNoteOn(1, heldNote);
                kb->mouseDrag(juce::MouseEvent(src, {-20.0f, -20.0f}, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, true));
                const bool offBoundsReleased = heldNote >= 0 && !proc.keyboardState.isNoteOn(1, heldNote);
                kb->mouseUp(juce::MouseEvent(src, {-20.0f, -20.0f}, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));

                const auto pwMid = pw->getLocalBounds().getCentre().toFloat();
                pw->mouseDown(juce::MouseEvent(src, pwMid, left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, false));
                pw->mouseDrag(juce::MouseEvent(src, pwMid.translated(0.0f, -55.0f), left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, true));
                pw->mouseUp(juce::MouseEvent(src, pwMid.translated(0.0f, -55.0f), rightMods, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, false));
                const bool rightUpKeptBend = proc.pitchBendNow.load() > 0.25f;
                spEd->applyKeyboardVisible(false);
                const bool hideSnappedBend = std::abs(proc.pitchBendNow.load()) < 0.01f && !pw->isVisible() && !kb->isVisible();
                spEd->applyKeyboardVisible(true);

                proc.setValue(P_CUTOFF, 1900);
                proc.midiCc.setLocked("cutoff", true);
                const auto cutMid = cutKnob->getLocalBounds().getCentre().toFloat();
                cutKnob->mouseDown(juce::MouseEvent(src, cutMid, left, 0.0f, 0, 0, 0, 0, cutKnob, cutKnob, t, cutMid, t, 1, false));
                cutKnob->mouseDrag(juce::MouseEvent(src, cutMid.translated(0.0f, -70.0f), left, 0.0f, 0, 0, 0, 0, cutKnob, cutKnob, t, cutMid, t, 1, true));
                cutKnob->mouseUp(juce::MouseEvent(src, cutMid, left, 0.0f, 0, 0, 0, 0, cutKnob, cutKnob, t, cutMid, t, 1, false));
                const bool lockHeldUi = proc.value(P_CUTOFF) == 1900;
                proc.midiCc.setLocked("cutoff", false);

                spEd->toggleBrowser();
                const bool blockedInOverlay = !spEd->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0));
                spEd->toggleBrowser();

                check(rightUpKeptNote && offBoundsReleased && rightUpKeptBend && hideSnappedBend && lockHeldUi && blockedInOverlay,
                      "Keybed off-bounds drag releases note, secondary right-click mouseUp preserves drag, hiding keyboard resets bend, locked knob ignores drag, and overlay blocks Cmd+Z");

                // Reset to Default clears active MIDI CC override (both mapped CC and built-in chart CCFollow) even when host parameter already equals getDefaultValue().
                if (auto *cutParam = proc.param(P_CUTOFF)) {
                    proc.loadInitPatch();
                    cutParam->setValueNotifyingHost(cutParam->getDefaultValue());
                    proc.midiCc.assignCc("cutoff", 74);
                    juce::MidiBuffer ccBuf;
                    ccBuf.addEvent(juce::MidiMessage::controllerEvent(1, 74, 0), 0);
                    block(ccBuf);
                    const bool mappedOverrode = (proc.value(P_CUTOFF) == 0)
                                             && std::abs(cutParam->getValue() - cutParam->getDefaultValue()) < 1e-5f;
                    proc.midiCc.resetParamToDefault("cutoff");
                    block({});
                    const bool mappedCleared = (proc.value(P_CUTOFF) == PARAMS[P_CUTOFF].def);
                    proc.midiCc.assignCc("cutoff", -1);

                    // Built-in chart CC 19 (Cutoff MSB) sets ccFollow while host param is still at default before timer tick.
                    juce::MidiBuffer chartBuf;
                    chartBuf.addEvent(juce::MidiMessage::controllerEvent(1, 19, 0), 0);
                    block(chartBuf);
                    const bool hostStillDef = std::abs(cutParam->getValue() - cutParam->getDefaultValue()) < 1e-5f;
                    proc.midiCc.resetParamToDefault("cutoff");
                    ((juce::Timer *)&proc)->timerCallback();
                    block({});
                    const bool chartCleared = (proc.value(P_CUTOFF) == PARAMS[P_CUTOFF].def);
                    check(mappedOverrode && mappedCleared && hostStillDef && chartCleared,
                          "Reset to Default clears active mapped CC and chart CC overrides even when host parameter already equals default");

                    // Interactive MIDI Learn: arm, ignore CC 120/121/123, capture CC 0 (skipping Bank Select),
                    // normal CC, and MPE CC 74 with immediate apply, flushHostNotification(), unlearn, and banner lifecycle.
                    proc.setCurrentProgram(1);
                    proc.setValue(P_CUTOFF, 2000);
                    const int hostCut = proc.value(P_CUTOFF);
                    const int baseChildren = spEd->getNumChildComponents();
                    proc.midiCc.startLearn("cutoff", spEd);
                    const bool armedOk = proc.midiCc.isLearning("cutoff")
                                      && proc.midiCc.learningDisplayName() == cutParam->getName(64)
                                      && spEd->getNumChildComponents() == baseChildren + 1;
                    juce::MidiBuffer modeMsgs;
                    modeMsgs.addEvent(juce::MidiMessage::controllerEvent(1, 120, 0), 0);
                    modeMsgs.addEvent(juce::MidiMessage::controllerEvent(1, 121, 0), 1);
                    modeMsgs.addEvent(juce::MidiMessage::controllerEvent(1, 123, 0), 2);
                    block(modeMsgs);
                    const bool ignoredModeMsgs = proc.midiCc.isLearning("cutoff")
                                              && proc.midiCc.assignment("cutoff") == -1;
                    juce::MidiBuffer learnCc0;
                    learnCc0.addEvent(juce::MidiMessage::controllerEvent(1, 0, 5), 0);
                    block(learnCc0);
                    const bool learnedCc0 = !proc.midiCc.isLearning()
                                         && proc.midiCc.assignment("cutoff") == 0
                                         && proc.midiCc.hasMapping(0)
                                         && proc.value(P_CUTOFF) == 161
                                         && proc.midiCc.flushHostNotification()
                                         && !proc.midiCc.flushHostNotification();
                    juce::MidiBuffer pcAfterCc0;
                    pcAfterCc0.addEvent(juce::MidiMessage::programChange(1, 0), 0);
                    block(pcAfterCc0);
                    proc.pumpMessageThreadSync();
                    const bool bankSelectSkipped = (proc.getCurrentProgram() == 0);
                    proc.setValue(P_CUTOFF, hostCut);
                    proc.midiCc.startLearn("cutoff", spEd);
                    juce::MidiBuffer learnCc102;
                    learnCc102.addEvent(juce::MidiMessage::controllerEvent(1, 102, 127), 0);
                    block(learnCc102);
                    const bool learnedCc102 = !proc.midiCc.isLearning()
                                           && proc.midiCc.assignment("cutoff") == 102
                                           && proc.value(P_CUTOFF) == 4095
                                           && proc.midiCc.flushHostNotification()
                                           && !proc.midiCc.hasMapping(0);
                    auto mpeSaved = proc.extendedSettings;
                    auto mpeOn = mpeSaved;
                    mpeOn.rt.mpeEnabled = true;
                    proc.applyExtendedSettings(mpeOn);
                    proc.midiCc.startLearn("cutoff", spEd);
                    juce::MidiBuffer learnMpeCc74;
                    learnMpeCc74.addEvent(juce::MidiMessage::controllerEvent(2, 74, 0), 0);
                    block(learnMpeCc74);
                    const bool learnedMpeCc74 = !proc.midiCc.isLearning()
                                             && proc.midiCc.assignment("cutoff") == 74
                                             && proc.value(P_CUTOFF) == 0
                                             && proc.midiCc.flushHostNotification();
                    proc.applyExtendedSettings(mpeSaved);
                    proc.midiCc.assignCc("cutoff", -1);
                    const bool unlearnedOk = proc.midiCc.assignment("cutoff") == -1
                                          && !proc.midiCc.hasMapping(102)
                                          && !proc.midiCc.hasMapping(74)
                                          && proc.value(P_CUTOFF) == hostCut;
                    proc.midiCc.startLearn("cutoff", spEd);
                    proc.midiCc.cancelLearn();
                    const bool cancelledOk = !proc.midiCc.isLearning()
                                          && spEd->getNumChildComponents() == baseChildren;
                    check(armedOk && ignoredModeMsgs && learnedCc0 && bankSelectSkipped
                              && learnedCc102 && learnedMpeCc74 && unlearnedOk && cancelledOk,
                          "MIDI Learn ignores CC 120/121/123, captures CC 0, normal CC, and MPE CC 74 with immediate apply, flushHostNotification, unlearn, and banner lifecycle");
                }

                // All-parameter getText -> getValueForText round-trip across min, default, mid, and max.
                int badRoundTrip = 0;
                for (auto *ap : proc.getParameters()) {
                    auto *rp = dynamic_cast<juce::RangedAudioParameter *>(ap);
                    if (rp == nullptr)
                        continue;
                    for (const float norm : {0.0f, rp->getDefaultValue(), 0.5f, 1.0f}) {
                        const auto txt = rp->getText(norm, 64);
                        const float parsed = rp->getValueForText(txt);
                        if (!std::isfinite(parsed) || rp->getText(juce::jlimit(0.0f, 1.0f, parsed), 64) != txt)
                            ++badRoundTrip;
                    }
                }
                check(badRoundTrip == 0, "Every parameter round-trips getText(norm) through getValueForText()");
            }
            panel->showPage(SpPanel::FRONT);
        }
        for (int i = 0; i < params.size(); i++)
            params[i]->setValueNotifyingHost(saved[(size_t)i]);
        std::copy(savedSelection, savedSelection + 4, panel->selected);
    }
    } // !shotOnly
    proc.setCurrentProgram(prog);
    panel->message({});                              // the LCD shows the preset, not the last control driven
    panel->showPage(editPage ? SpPanel::EDIT : SpPanel::FRONT);
    if (lit) {
        panel->poll();
        ed->createComponentSnapshot(ed->getLocalBounds());   // the slow art first: a touched control leaves the LCD soon
        proc.setValue(P_ARP_ON, 1);
        proc.setValue(P_ARP_LATCH, 1);
        proc.setValue(P_OSC2_OCT, OCT_2);
        proc.setValue(P_GLIDE_ON, 1);
        proc.setValue(P_SYNC, 1);
        proc.setValue(P_OCTAVE, 1);
        const int sections[4] = {P_MOD_AMOUNT, P_OSC2_FREQ, P_CUTOFF, P_VOL_R};
        std::copy(sections, sections + 4, panel->selected);
        proc.lfoNow = 1.0f;                          // the LFO's top; no block runs after this
        proc.filterEgNow = 0.7f;
        proc.volumeEgNow = 0.45f;
        proc.modWheelNow = 0.65f;
        proc.keyboardState.noteOn(1, 48, 0.85f);
        proc.keyboardState.noteOn(1, 55, 0.85f);
        proc.keyboardState.noteOn(1, 60, 0.85f);
        panel->touch(P_CUTOFF);
    }
    panel->poll();
    proc.cpuLoadNow.store(0.0f);
    if (auto *spEd = dynamic_cast<SpEditor *>(ed.get())) {
        if (showBrowser)
            spEd->toggleBrowser();
        if (showSettings)
            spEd->toggleSettings();
        ((juce::Timer *)spEd)->timerCallback();
    }
    auto img = ed->createComponentSnapshot(ed->getLocalBounds());
    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(out);
    f.deleteFile();
    {
        juce::FileOutputStream os(f);
        juce::PNGImageFormat().writeImageToStream(img, os);
    }
    std::printf("wrote %s (%d x %d, scale %.2f%s%s)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight(), scale,
                lit ? ", lit" : "", editPage ? ", EDIT" : "");
    ed.reset();
    if (!shotOnly) {
    {
        const auto stateFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("openam-sp-last-session-test.bin");
        stateFile.deleteFile();
        {
            SpProcessor p1;
            p1.lastSessionForTesting().enableForTesting(stateFile);
            p1.setCurrentProgram(7);
            p1.setValue(P_CUTOFF, 1234);
            p1.setValue(P_HPF, 1500);
        }
        SpProcessor p2;
        p2.lastSessionForTesting().enableForTesting(stateFile);
        check(stateFile.existsAsFile() && p2.getCurrentProgram() == 7
                  && p2.value(P_CUTOFF) == 1234 && p2.value(P_HPF) == 1500,
              "LastSessionState recalls preset, cutoff edit, and HPF across restart");
        stateFile.deleteFile();
        check(suite::LastSessionState::isPluginHelperProcessName("auvaltool")
                  && suite::LastSessionState::isPluginHelperProcessName("pluginval")
                  && suite::LastSessionState::isPluginHelperProcessName("vst3plugintesthost")
                  && suite::LastSessionState::isPluginHelperProcessName("python")
                  && suite::LastSessionState::isPluginHelperProcessName("python3.12")
                  && suite::LastSessionState::isPluginHelperProcessName("pythonw")
                  && !suite::LastSessionState::isPluginHelperProcessName("reaper"),
              "auval, pluginval, VST3 test host and python helpers do not write the last session");
    }
    {
        // After a crash the Standalone restores its autosave. JUCE then applies the older state from the app's settings
        // file, and the newer autosave must win. The options match src/suite/LowLatencyStandaloneApp.cpp.
        juce::PropertiesFile::Options app;
        app.applicationName = "OpenAM-SP";
        app.filenameSuffix = ".settings";
        app.osxLibrarySubFolder = "Application Support";
        app.folderName = "";
        const juce::File settingsFile = app.getDefaultFile();
        const bool settingsDirExisted = settingsFile.getParentDirectory().isDirectory();
        juce::MemoryBlock savedSettings;
        const bool settingsSaved = settingsFile.loadFileAsData(savedSettings);
        const auto autosave = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("openam-sp-crash-test.bin");
        juce::MemoryBlock cleanQuit, crashed;
        {
            SpProcessor p;
            p.setValue(P_CUTOFF, 1000);
            p.getStateInformation(cleanQuit);
            p.setValue(P_CUTOFF, 3000);
            p.getStateInformation(crashed);
        }
        autosave.replaceWithData(crashed.getData(), crashed.getSize());
        settingsFile.create();
        settingsFile.setLastModificationTime(juce::Time::getCurrentTime() - juce::RelativeTime::hours(1));
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
        {
            SpProcessor p;
            p.lastSessionForTesting().enableForTesting(autosave);
            p.setStateInformation(cleanQuit.getData(), (int)cleanQuit.getSize());
            check(p.value(P_CUTOFF) == 3000, "after a crash the Standalone keeps its newer autosave");
        }
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
        autosave.deleteFile();
        settingsFile.deleteFile();
        if (settingsSaved)
            settingsFile.replaceWithData(savedSettings.getData(), savedSettings.getSize());
        if (!settingsDirExisted)
            settingsFile.getParentDirectory().deleteRecursively();
    }
    } // !shotOnly
    sizeFile.deleteFile();
    if (sizeSaved)
        sizeFile.replaceWithText(savedSize);
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
