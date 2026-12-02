/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), OpenAM-SP changes Alan Marcero */
// The plugin driven as a host drives it, then a picture of the editor (a PNG) without a window.
//   OpenAmSpShot out.png [scale] [program]
// scale: the editor is W x H times scale (0.75: the default window). The picture is 1:1.
// The tool puts back the user's files that it changes: the window size, Patches/HOSTCHECK.syx and a new
// Documents/OpenAM-SP folder.
#include "PluginProcessor.h"
#include "WindowSize.h"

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
        proc.getStateInformation(st);
        const Program before = proc.currentProgram();
        proc.setCurrentProgram(prog + 1);
        proc.setStateInformation(st.getData(), (int)st.getSize());
        const Program after = proc.currentProgram();
        check(proc.getCurrentProgram() == prog && std::memcmp(before.raw.b, after.raw.b, SP_PRESET_SIZE) == 0,
              "the state brings the preset back byte for byte");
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
        ccs({{109, 40}});
        check(proc.value(P_POLES) == 1, "CC 109 40 sets 2 POLES");
    }
    {
        proc.setCurrentProgram(0);
        block({});
        juce::MidiBuffer m;
        m.addEvent(juce::MidiMessage::programChange(1, 5), 0);
        block(m);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        check(proc.getCurrentProgram() == 5 && proc.getProgramName(5).startsWith("05 ") && !proc.edited(),
              "program change 5 selects preset 05; the host's program and parameters follow");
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
    proc.setCurrentProgram(prog);

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    auto img = ed->createComponentSnapshot(ed->getLocalBounds());
    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(out);
    f.deleteFile();
    {
        juce::FileOutputStream os(f);
        juce::PNGImageFormat().writeImageToStream(img, os);
    }
    std::printf("wrote %s (%d x %d, scale %.2f)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight(), scale);
    ed.reset();
    if (sizeSaved)
        sizeFile.replaceWithText(savedSize);
    else
        sizeFile.deleteFile();
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
