/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73, FAKE5), OpenAM-SP changes Alan Marcero */
#include "PluginProcessor.h"
#include "BinaryData.h"
#include "PluginEditor.h"
#include "PanelDialog.h"
#include "PatchFolderIO.h"
#include <climits>

using namespace sp;

namespace
{
constexpr int UNSENT = INT_MIN;

const sp_dump_t &factoryDump()
{
    static const auto dump = [] {
        auto d = std::make_unique<sp_dump_t>();
        sp_parse((const uint8_t *)BinaryData::AlanM_Moog_Phatty_Rev1_syx, (size_t)BinaryData::AlanM_Moog_Phatty_Rev1_syxSize, d.get());
        return d;
    }();
    return *dump;
}

juce::String presetName(const sp_preset_t &p)
{
    char name[SP_NAME_LEN + 1];
    sp_name(&p, name);
    return juce::String(name).trim();
}

// One preset takes the file's name; more take "<file> 07 NAME".
void addFile(const juce::File &file, std::vector<SpProcessor::Entry> &list)
{
    juce::MemoryBlock mb;
    if (file.getFileName().startsWith("._") || file.getSize() > (1 << 20) || !file.loadFileAsData(mb))
        return;
    const auto *b = (const uint8_t *)mb.getData();
    const size_t n = mb.getSize();
    auto dump = std::make_unique<sp_dump_t>();
    std::vector<SpProcessor::Entry> found;
    for (size_t at = 0; at < n; at++) {
        if (b[at] != 0xF0)
            continue;
        size_t end = at;
        while (end < n && b[end] != 0xF7)
            end++;
        if (end == n)
            break;
        const int kind = sp_parse(b + at, end + 1 - at, dump.get());
        at = end;
        if (kind == SP_NONE)
            continue;
        const int count = kind == SP_BANK ? SP_BANK_PRESETS : 1;
        for (int i = 0; i < count; i++) {
            SpProcessor::Entry e{{}, {dump->preset[i]}, file, 0, {}};
            sp_unit_id(dump.get(), &e.model, e.version);
            found.push_back(e);
        }
    }
    const auto stem = file.getFileNameWithoutExtension();
    for (size_t i = 0; i < found.size(); i++) {
        found[i].name = stem;
        if (found.size() > 1)
            found[i].name << juce::String::formatted(" %02d ", (int)i) << presetName(found[i].prog.raw);
        list.push_back(found[i]);
    }
}

// Shared by every instance.
juce::PropertiesFile::Options settingsOptions()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "settings";
    o.filenameSuffix = ".xml";
    o.folderName = "OpenAM-SP";
    o.osxLibrarySubFolder = "Application Support";
    o.millisecondsBeforeSaving = 0;
    return o;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout SpProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int p = 0; p < NPARAM; p++) {
        const ParamDef &d = PARAMS[p];
        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID{d.id, 1}, d.name, d.lo, d.hi, d.def,
            juce::AudioParameterIntAttributes().withStringFromValueFunction([p](int v, int) {
                char t[32];
                paramText(p, v, t, sizeof t);
                return juce::String(t);
            })));
    }
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"volume", 1}, "Volume", juce::NormalisableRange<float>(0.0f, 1.0f), 0.7f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            if (v <= 0.0001f)
                return juce::String("-inf");
            return juce::String(20.0f * std::log10(v * v * 2.0f), 1) + " dB";
        })));
    return layout;
}

SpProcessor::SpProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Ext In", juce::AudioChannelSet::mono(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "OPENAMSP", createLayout())
{
    for (int p = 0; p < NPARAM; p++) {
        params[p] = apvts.getParameter(PARAMS[p].id);
        raw[p] = apvts.getRawParameterValue(PARAMS[p].id);
        ccFollow[(size_t)p].store(-1);
    }
    volumeParam = apvts.getParameter("volume");
    volumeRaw = apvts.getRawParameterValue("volume");
    loadPrograms();
    applyProgram(programs[0].prog, true);
    lastSession.initialize();
    startTimerHz(30);
}

SpProcessor::~SpProcessor()
{
    stopTimer();
    lastSession.shutdown();
    closePorts();
}

int SpProcessor::value(int p) const { return (int)std::lround(midiCc.valueFor(raw[p])); }

void SpProcessor::setValue(int p, int v)
{
    auto *q = params[p];
    q->beginChangeGesture();
    q->setValueNotifyingHost(q->convertTo0to1((float)juce::jlimit(PARAMS[p].lo, PARAMS[p].hi, v)));
    q->endChangeGesture();
}

int SpProcessor::getNumPrograms()
{
    if (wrapperType == wrapperType_VST3)
        return juce::jmax(HOST_PROGRAMS, programCount());
    return programCount();
}

void SpProcessor::applyProgram(const Program &p, bool toHost)
{
    Program kept = p;
    for (int i = 0; i < NPATCH; i++) {
        if (midiCc.isLocked(params[i]->paramID))
            setProgramValue(kept, i, value(i));
    }
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        pending = kept;
        live = kept;
    }
    const bool keepHpf = midiCc.isLocked(params[P_HPF]->paramID);
    pendingResetHpf.store(toHost && !keepHpf);
    pendingSet.store(true);
    if (!toHost)
        return;
    for (int i = 0; i < NPATCH; i++) {
        if (!midiCc.isLocked(params[i]->paramID))
            params[i]->setValueNotifyingHost(params[i]->convertTo0to1((float)programValue(kept, i)));
    }
    if (!keepHpf)
        params[P_HPF]->setValueNotifyingHost(0.0f);
}

void SpProcessor::setCurrentProgram(int index)
{
    if (index < 0 || index >= programCount())
        return;
    program = index;
    applyProgram(programs[(size_t)index].prog, true);
    updateHostDisplay(ChangeDetails().withProgramChanged(true).withNonParameterStateChanged(true));
    lastSession.markDirty();
}

const juce::String SpProcessor::getProgramName(int index)
{
    if (index < 0 || index >= programCount())
        return {};
    return programs[(size_t)index].name;
}

Program SpProcessor::currentProgram() const
{
    Program p;
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        p = live;
    }
    for (int i = 0; i < NPATCH; i++)
        setProgramValue(p, i, value(i));
    return p;
}

bool SpProcessor::edited() const
{
    if (program < 0 || program >= programCount())
        return false;
    const Program &s = programs[(size_t)program].prog;
    for (int i = 0; i < NPATCH; i++)
        if (value(i) != programValue(s, i))
            return true;
    return false;
}

juce::File SpProcessor::patchFolder() { return pdlg::docsOrAppData().getChildFile("OpenAM-SP").getChildFile("Patches"); }
juce::File SpProcessor::bankFile()
{
    return pdlg::docsOrAppData().getChildFile("OpenAM-SP").getChildFile("Banks").getChildFile("OpenAM-SP bank.syx");
}

void SpProcessor::loadPrograms()
{
    std::vector<Entry> list;
    const sp_dump_t &f = factoryDump();
    for (int i = 0; i < SP_BANK_PRESETS; i++) {
        Entry e{juce::String::formatted("%02d ", i) + presetName(f.preset[i]), {f.preset[i]}, {}, 0, {}};
        sp_unit_id(&f, &e.model, e.version);
        list.push_back(e);
    }
    auto files = patchFolder().findChildFiles(juce::File::findFiles, true, "*.syx;*.SYX");
    files.sort();
    for (const auto &file : files)
        addFile(file, list);
    juce::SpinLock::ScopedLockType lock(progLock);
    programs.swap(list);
}

void SpProcessor::rescan()
{
    const auto cur = getProgramName(program);
    loadPrograms();
    if (getProgramName(program) != cur)
        for (int i = programCount(); --i >= 0;)
            if (getProgramName(i) == cur) {
                program = i;
                break;
            }
    program = juce::jmin(program, programCount() - 1);
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

int SpProcessor::writeProgram(const juce::String &name, int slot)
{
    const auto clean = juce::File::createLegalFileName(name.trim()).substring(0, SP_NAME_LEN);
    if (clean.isEmpty() || slot < 0 || slot >= SP_BANK_PRESETS)
        return -1;
    Program p = currentProgram();
    sp_set_name(&p.raw, clean.toRawUTF8());
    const Entry &from = programs[(size_t)juce::jlimit(0, programCount() - 1, program)];
    auto single = std::make_unique<sp_dump_t>();
    sp_single(single.get(), &p.raw, slot, from.model, from.version);
    std::vector<uint8_t> bytes(SP_BANK_SIZE);
    const auto folder = patchFolder();
    folder.createDirectory();
    const auto file = folder.getChildFile(clean + ".syx");
    size_t len = sp_write(single.get(), bytes.data(), bytes.size());
    if (len == 0 || !file.replaceWithData(bytes.data(), len))
        return -1;

    // The bank: the last one written or received, else the factory bank.
    auto bank = std::make_unique<sp_dump_t>();
    juce::MemoryBlock old;
    const auto bf = bankFile();
    if (!bf.loadFileAsData(old) || sp_parse((const uint8_t *)old.getData(), old.getSize(), bank.get()) != SP_BANK)
        *bank = factoryDump();
    bank->preset[slot] = single->preset[0];
    len = sp_write(bank.get(), bytes.data(), bytes.size());
    bf.getParentDirectory().createDirectory();
    if (len == 0 || !bf.replaceWithData(bytes.data(), len))
        return -1;

    {
        juce::SpinLock::ScopedLockType lock(progLock);
        live = Program{single->preset[0]};
    }
    loadPrograms();
    for (int i = 0; i < programCount(); i++)
        if (programs[(size_t)i].file == file) {
            program = i;
            updateHostDisplay(ChangeDetails().withProgramChanged(true).withNonParameterStateChanged(true));
            lastSession.markDirty();
            return program;
        }
    return -1;
}

bool SpProcessor::openPorts(const juce::String &in, const juce::String &out, juce::String &error)
{
    closePorts();
    for (const auto &d : juce::MidiInput::getAvailableDevices())
        if (d.name == in)
            midiIn = juce::MidiInput::openDevice(d.identifier, this);
    for (const auto &d : juce::MidiOutput::getAvailableDevices())
        if (d.name == out)
            midiOut = juce::MidiOutput::openDevice(d.identifier);
    const juce::String busy = " could not be opened. It is not connected, or another program uses it.";
    if (in.isNotEmpty() && midiIn == nullptr)
        error = "MIDI IN " + in.quoted() + busy;
    if (out.isNotEmpty() && midiOut == nullptr)
        error = "MIDI OUT " + out.quoted() + busy;
    if (midiIn != nullptr) {
        midiIn->start();
        inPort = in;
    }
    if (midiOut != nullptr)
        outPort = out;
    juce::PropertiesFile settings(settingsOptions());
    settings.setValue("midiIn", in);
    settings.setValue("midiOut", out);
    return error.isEmpty();
}

void SpProcessor::reopenPorts()
{
    if (midiIn != nullptr || midiOut != nullptr)
        return;
    juce::PropertiesFile settings(settingsOptions());
    const juce::String in = settings.getValue("midiIn"), out = settings.getValue("midiOut");
    if (in.isEmpty() && out.isEmpty())
        return;
    juce::String error;
    openPorts(in, out, error);
}

void SpProcessor::closePorts()
{
    if (midiIn != nullptr)
        midiIn->stop();
    midiIn.reset();
    midiOut.reset();
    inPort = {};
    outPort = {};
}

bool SpProcessor::request(int kind)
{
    if (midiOut == nullptr)
        return false;
    uint8_t m[SP_REQUEST_SIZE];
    sp_request(m, kind, 0);
    midiOut->sendMessageNow(juce::MidiMessage::createSysExMessage(m + 1, SP_REQUEST_SIZE - 2));
    return true;
}

void SpProcessor::handleIncomingMidiMessage(juce::MidiInput *, const juce::MidiMessage &m)
{
    if (!m.isSysEx())
        return;
    const auto *d = m.getRawData();
    const juce::ScopedLock lock(portLock);
    portIn.emplace_back(d, d + m.getRawDataSize());
}

// A bank becomes the bank that WRITE adds to. A preset or panel also plays.
void SpProcessor::handleSysex(const uint8_t *d, size_t n)
{
    auto dump = std::make_unique<sp_dump_t>();
    const int kind = sp_parse(d, n, dump.get());
    if (kind == SP_NONE)
        return;
    auto name = presetName(dump->preset[0]);
    if (kind == SP_BANK)
        name = "Bank " + juce::Time::getCurrentTime().formatted("%Y-%m-%d %H%M");
    if (name.isEmpty())
        name = "Received";
    const auto folder = patchFolder();
    folder.createDirectory();
    pfio::Result r;
    pfio::put(folder, name + ".syx", juce::MemoryBlock(d, n), r);
    dumpSeq++;
    if (kind == SP_BANK) {
        bankFile().getParentDirectory().createDirectory();
        bankFile().replaceWithData(d, n);
        rescan();
        dumpNews = "BANK RECEIVED\n" + name;
        return;
    }
    rescan();
    for (int i = programCount(); --i >= 0;)
        if (std::memcmp(programs[(size_t)i].prog.raw.b, dump->preset[0].b, SP_PRESET_SIZE) == 0) {
            setCurrentProgram(i);
            break;
        }
    dumpNews = "RECEIVED\n" + name;
}

void SpProcessor::timerCallback()
{
    const uint32_t seq = pcSeq.load();
    const int index = pcProgram.exchange(-1);
    if (index >= 0 && index < programCount())
        setCurrentProgram(index);
    pcDone.store(seq);

    for (int p = 0; p < NPARAM; p++) {
        int v = ccFollow[(size_t)p].load();
        if (v < 0)
            continue;
        params[p]->setValueNotifyingHost(params[p]->convertTo0to1((float)v));
        ccFollow[(size_t)p].compare_exchange_strong(v, -1);
    }
    float vol = ccVolume.load();
    if (vol >= 0.0f) {
        volumeParam->setValueNotifyingHost(vol);
        ccVolume.compare_exchange_strong(vol, -1.0f);
    }

    while (sysexFifo.getNumReady() > 0) {
        const auto scope = sysexFifo.read(1);
        const Sysex &s = sysexIn[(size_t)scope.startIndex1];
        handleSysex(s.data.data(), (size_t)s.len);
    }
    std::vector<std::vector<uint8_t>> fromPort;
    {
        const juce::ScopedLock lock(portLock);
        fromPort.swap(portIn);
    }
    for (const auto &m : fromPort)
        handleSysex(m.data(), m.size());
}

bool SpProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
           && (in.isDisabled() || in == juce::AudioChannelSet::mono());
}

void SpProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    uiMidi.reset(sampleRate);
    engine.prepare(sampleRate);
    extBuf.assign((size_t)juce::jmax(samplesPerBlock, 512), 0.0f);
    const Program cur = currentProgram();
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        pending = cur;
    }
    pendingResetHpf.store(false);
    pendingSet.store(true);
    for (int i = NPATCH; i < NPARAM; i++)
        sent[i] = UNSENT;
    lastGain = -1.0f;
}

void SpProcessor::setEngineProgram(const Program &p, bool resetHpf)
{
    if (resetHpf) {
        engine.setPatch(p);
        for (int i = 0; i < NPATCH; i++)
            sent[i] = programValue(p, i);
        if (midiCc.isLocked(params[P_HPF]->paramID)) {
            const int hpf = value(P_HPF);
            engine.setParam(P_HPF, hpf);
            sent[P_HPF] = hpf;
        } else {
            sent[P_HPF] = 0;
        }
    }
    if (!resetHpf) {
        for (int i = 0; i < NPATCH; i++) {
            sent[i] = programValue(p, i);
            engine.setParam(i, sent[i]);
        }
    }
    if (value(P_PRESET_MWHL) == 0)
        return;
    // Loading the mod wheel from w89 is a guess (docs/SYSEX.md).
    const int w89 = ~(p.raw.b[89] << 4 | p.raw.b[90] >> 4) & 0xFFF;
    const float mw = (float)w89 / 4095.0f;
    engine.modWheel(mw);
    modWheelNow.store(mw, std::memory_order_relaxed);
}

void SpProcessor::sendParams()
{
    const bool pcWaiting = pcSeq.load() != pcDone.load();
    for (int i = pcWaiting ? NPATCH : 0; i < NPARAM; i++) {
        if (pcWaiting && i == P_HPF)
            continue;
        if (ccFollow[(size_t)i].load(std::memory_order_relaxed) >= 0)
            continue;
        const int v = value(i);
        if (v == sent[i])
            continue;
        engine.setParam(i, v);
        sent[i] = v;
    }
}

void SpProcessor::programChange(int pc)
{
    const int index = (bankMsb * 128 + bankLsb) * 128 + pc;
    Program p;
    {
        juce::SpinLock::ScopedTryLockType lock(progLock);
        if (!lock.isLocked() || index >= (int)programs.size())
            return;
        p = programs[(size_t)index].prog;
    }
    for (int i = 0; i < NPATCH; i++) {
        if (midiCc.isLocked(params[i]->paramID))
            setProgramValue(p, i, value(i));
    }
    setEngineProgram(p, true);
    pcProgram.store(index);
    pcSeq.fetch_add(1);
}

void SpProcessor::queueSysex(const juce::MidiMessage &m)
{
    const int len = m.getRawDataSize();
    if (len > SP_BANK_SIZE)
        return;
    const auto scope = sysexFifo.write(1);
    if (scope.blockSize1 == 0)
        return;
    Sysex &s = sysexIn[(size_t)scope.startIndex1];
    std::memcpy(s.data.data(), m.getRawData(), (size_t)len);
    s.len = len;
}

void SpProcessor::handleMidi(const juce::MidiMessage &m)
{
    if (m.isNoteOn()) {
        engine.noteOn(m.getNoteNumber(), m.getVelocity());
        return;
    }
    if (m.isNoteOff()) {
        engine.noteOff(m.getNoteNumber());
        return;
    }
    if (m.isPitchWheel()) {
        const float bend = (float)(m.getPitchWheelValue() - 8192) / 8192.0f;
        engine.bend(bend);
        pitchBendNow.store(bend, std::memory_order_relaxed);
        return;
    }
    if (m.isProgramChange()) {
        programChange(m.getProgramChangeNumber());
        return;
    }
    if (m.isSysEx()) {
        queueSysex(m);
        return;
    }
    if (!m.isController())
        return;
    const int cc = m.getControllerNumber(), v = m.getControllerValue();
    if (midiCc.applyCc(cc, v)) {
        sendParams();
        return;
    }
    switch (cc) {
    case 0: bankMsb = v; return;
    case 32: bankLsb = v; return;
    case 7: ccVolume.store((float)v / 127.0f); return;
    default: break;
    }
    // A mapping on CC n also takes its LSB, CC n + 32, from the chart.
    if (cc >= 32 && cc < 64 && midiCc.hasMapping(cc - 32))
        return;
    if (cc == 1) {
        modWheelMsb = v;
        modWheelNow.store((float)(v << 7 | v) / 16383.0f, std::memory_order_relaxed);
    }
    if (cc == 33)
        modWheelNow.store((float)(modWheelMsb << 7 | v) / 16383.0f, std::memory_order_relaxed);
    const int p = engine.controller(cc, v);
    if (p < 0)
        return;
    sent[p] = engine.param(p);
    ccFollow[(size_t)p].store(sent[p]);
}

void SpProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const bool extOn = getTotalNumInputChannels() > 0;
    float *L = buffer.getWritePointer(0);
    float *R = buffer.getWritePointer(1);

    if (pendingSet.exchange(false)) {
        const bool resetHpf = pendingResetHpf.exchange(false);
        Program p;
        {
            juce::SpinLock::ScopedLockType lock(progLock);
            p = pending;
        }
        setEngineProgram(p, resetHpf);
    }
    sendParams();
    if (panicNow.exchange(false)) {
        engine.panic();
        keyboardState.allNotesOff(0);
    }

    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (auto *ph = getPlayHead())
        if (auto pos = ph->getPosition()) {
            bpm = pos->getBpm().orFallback(120.0);
            ppq = pos->getPpqPosition().orFallback(0.0);
            playing = pos->getIsPlaying();
        }
    engine.host(playing, ppq, bpm);

    uiMidi.removeNextBlockOfMessages(midi, n);
    keyboardState.processNextMidiBuffer(midi, 0, n, true);

    // Channel 0 holds the external input, so the engine gets a copy.
    int done = 0;
    const auto renderTo = [&](int at) {
        while (done < at) {
            const int len = juce::jmin(at - done, (int)extBuf.size());
            const float *ext = nullptr;
            if (extOn) {
                std::copy(L + done, L + done + len, extBuf.begin());
                ext = extBuf.data();
            }
            engine.render(L + done, R + done, ext, len);
            done += len;
        }
    };
    for (const auto meta : midi) {
        renderTo(juce::jlimit(0, n, meta.samplePosition));
        handleMidi(meta.getMessage());
    }
    renderTo(n);

    voicesNow.store(engine.voicesSounding(), std::memory_order_relaxed);
    lfoNow.store(engine.lfoValue(), std::memory_order_relaxed);
    filterEgNow.store(engine.envValue(0), std::memory_order_relaxed);
    volumeEgNow.store(engine.envValue(1), std::memory_order_relaxed);
    arpNow.store(engine.arpRunning(), std::memory_order_relaxed);

    float vol = ccVolume.load(std::memory_order_relaxed);
    if (vol < 0.0f)
        vol = midiCc.valueFor(volumeRaw);
    const float gain = vol * vol * 2.0f;
    if (lastGain < 0.0f)
        lastGain = gain;
    buffer.applyGainRamp(0, n, lastGain, gain);
    lastGain = gain;
}

void SpProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = apvts.copyState();
    state.setProperty("program", program, nullptr);
    state.setProperty("uiScale", (double)uiScale.load(), nullptr);
    state.setProperty("uiScaleSet", uiScaleSet.load(), nullptr);
    midiCc.writeState(state);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    const Program p = currentProgram();
    xml->createNewChildElement("PRESET")->setAttribute("data", juce::String::toHexString(p.raw.b, SP_PRESET_SIZE, 0));
    copyXmlToBinary(*xml, destData);
}

void SpProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    if (lastSession.shouldIgnoreIncomingState())
        return;

    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName(apvts.state.getType()))
        return;

    {
        auto suppressDirty = lastSession.suppressMarkingDirty();

        juce::MemoryBlock mb;
        if (auto *pe = xml->getChildByName("PRESET")) {
            mb.loadFromHexString(pe->getStringAttribute("data"));
            xml->removeChildElement(pe, true);
        }
        auto state = juce::ValueTree::fromXml(*xml);
        midiCc.restoreState(state);
        state.removeChild(state.getChildWithName("MidiCcMappings"), nullptr);
        state.removeChild(state.getChildWithName("LockedParams"), nullptr);
        program = juce::jlimit(0, juce::jmax(0, programCount() - 1), (int)state.getProperty("program", 0));
        uiScale = (float)(double)state.getProperty("uiScale", 0.75);
        uiScaleSet = (bool)state.getProperty("uiScaleSet", false);
        apvts.replaceState(state);
        if (mb.getSize() == SP_PRESET_SIZE) {
            // The preset adds the name and the bits that no parameter holds.
            Program p;
            std::memcpy(p.raw.b, mb.getData(), SP_PRESET_SIZE);
            for (int i = 0; i < NPATCH; i++)
                setProgramValue(p, i, value(i));
            applyProgram(p, false);
        }
    }

    lastSession.onExternalStateRestored();
}

juce::AudioProcessorEditor *SpProcessor::createEditor() { return new SpEditor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new SpProcessor(); }
