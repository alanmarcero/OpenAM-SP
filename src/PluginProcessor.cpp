/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73, FAKE5), OpenAM-SP changes Alan Marcero */
#include "PluginProcessor.h"
#include "BinaryData.h"
#include "PluginEditor.h"
#include "PanelDialog.h"
#include "PatchFolderIO.h"
#include <algorithm>
#include <climits>

using namespace sp;

namespace
{
constexpr int UNSENT = INT_MIN;

suite::SafetyLimiter::Mode effectiveLimiterMode(const suite::RtSettings &rt) noexcept
{
    return suite::SafetyLimiter::effectiveMode(rt.limiterMode, rt.zeroLatencyMode);
}

const sp_dump_t &factoryDump()
{
    static const auto dump = [] {
        auto d = std::make_unique<sp_dump_t>();
        sp_parse((const uint8_t *)BinaryData::AlanM_Slim_Phatty_Rev1_syx, (size_t)BinaryData::AlanM_Slim_Phatty_Rev1_syxSize, d.get());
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

// Multi-preset bank dumps use each preset's stored name; single-preset files strip any leading bank/slot opener.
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
    const auto stem = file.getFileNameWithoutExtension().trim();
    for (size_t i = 0; i < found.size(); i++) {
        const auto inner = presetName(found[i].prog.raw);
        if (found.size() > 1) {
            const auto fallback = juce::String::formatted("Preset %02d", (int)i);
            found[i].name = inner.isNotEmpty() ? inner : fallback;
            list.push_back(found[i]);
            continue;
        }
        const bool stemHasOpener = inner.isNotEmpty() && stem.endsWithIgnoreCase(inner);
        found[i].name = stemHasOpener ? inner : stem;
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
    auto patchGroup = std::make_unique<juce::AudioProcessorParameterGroup>("patch", "Patch", " | ");
    auto globalGroup = std::make_unique<juce::AudioProcessorParameterGroup>("global", "Global", " | ");
    for (int p = 0; p < NPARAM; p++) {
        const ParamDef &d = PARAMS[p];
        auto fmt = [p](int v) {
            char t[32];
            paramText(p, v, t, sizeof t);
            return juce::String(t);
        };
        auto param = std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID{d.id, 1}, d.name, d.lo, d.hi, d.def,
            juce::AudioParameterIntAttributes()
                .withStringFromValueFunction([fmt](int v, int) { return fmt(v); })
                .withValueFromStringFunction([lo = d.lo, hi = d.hi, def = d.def, fmt](const juce::String &s) {
                    return MidiCcMapping::parseFormattedIntParam(lo, hi, def, fmt, s);
                }));
        (p < NPATCH ? patchGroup : globalGroup)->addChild(std::move(param));
    }
    globalGroup->addChild(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"volume", 1}, "Volume", juce::NormalisableRange<float>(0.0f, 1.0f), 0.7f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float v, int) {
                if (v <= 0.0001f)
                    return juce::String("-inf");
                const float db = 20.0f * std::log10(v * v * 2.0f);
                return juce::String(std::abs(db) < 0.05f ? 0.0f : db, 1) + " dB";
            })
            .withValueFromStringFunction([](const juce::String &s) {
                const auto t = s.trim();
                if (t.startsWithIgnoreCase("-inf"))
                    return 0.0f;
                const double db = static_cast<double>(t.getFloatValue());
                if (db <= -140.0)
                    return 0.0f;
                return juce::jlimit(0.0f, 1.0f, static_cast<float>(std::sqrt(0.5 * std::pow(10.0, db / 20.0))));
            })));
    layout.add(std::move(patchGroup));
    layout.add(std::move(globalGroup));
    return layout;
}

SpProcessor::SpProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Ext In", juce::AudioChannelSet::mono(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "OPENAMSP", createLayout())
{
    suite::StandaloneAudioBridge::instance();
    extendedSettings.loadDefaults("OpenAM-SP");
    for (int p = 0; p < NPARAM; p++) {
        params[p] = apvts.getParameter(PARAMS[p].id);
        raw[p] = apvts.getRawParameterValue(PARAMS[p].id);
        ccEntries[p] = midiCc.findEntry(raw[p]);
        ccFollow[(size_t)p].store(-1);
    }
    volumeParam = apvts.getParameter("volume");
    volumeRaw = apvts.getRawParameterValue("volume");
    ccVolumeEntry = midiCc.findEntry(volumeRaw);
    midiCc.setOverrideClearedHook([](void *ctx, const juce::RangedAudioParameter *param) noexcept {
        auto *self = static_cast<SpProcessor *>(ctx);
        if (param == nullptr) {
            for (auto &f : self->ccFollow)
                f.store(-1, std::memory_order_relaxed);
            self->ccVolume.store(-1.0f, std::memory_order_relaxed);
            return;
        }
        if (param == self->volumeParam) {
            self->ccVolume.store(-1.0f, std::memory_order_relaxed);
            return;
        }
        for (int p = 0; p < NPARAM; ++p) {
            if (self->params[p] == param) {
                self->ccFollow[(size_t)p].store(-1, std::memory_order_relaxed);
                return;
            }
        }
    }, this);
    if (wrapperType != wrapperType_Undefined)
        patchBank.loadDatabase();
    loadPrograms();
    applyProgram(programs[0].prog, true);
    cleanProgram = currentProgram();
    publishRtSettings();
    updateTuningSnapshot();
    undoMgr.reset(captureFullStateBlob());
    abSlots.captureCurrentIntoActive(captureFullStateBlob());
    lastSession.initialize();
    ensureTimerStarted();
}

SpProcessor::~SpProcessor()
{
    stopTimer();
    lastSession.shutdown();
    closePorts();
}

void SpProcessor::ensureTimerStarted()
{
    if (!isTimerRunning() && juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        startTimerHz(30);
}

int SpProcessor::value(int p) const
{
    return (int)std::lround(MidiCcMapping::valueForEntry(ccEntries[p], raw[p]));
}

float SpProcessor::volumeValue() const noexcept
{
    return MidiCcMapping::valueForEntry(ccVolumeEntry, volumeRaw);
}

juce::String SpProcessor::activePatchDisplayName() const
{
    if (activeDisplayNameOverride.isNotEmpty())
        return activeDisplayNameOverride;
    if (program >= 0 && program < programCount())
        return programs[(size_t)program].name;
    return {};
}

juce::String SpProcessor::currentPatchUri() const
{
    if (activePatchUriOverride.isNotEmpty())
        return activePatchUriOverride;
    if (program >= 0 && program < SP_BANK_PRESETS)
        return "factory::" + juce::String(program);
    if (program >= SP_BANK_PRESETS && program < programCount()) {
        const auto &e = programs[(size_t)program];
        const auto key = e.group.isEmpty() ? juce::String("User Patches") : e.group;
        return "user:" + key + "::" + juce::String(program);
    }
    return {};
}

void SpProcessor::setValue(int p, int v)
{
    auto *q = params[p];
    q->beginChangeGesture();
    q->setValueNotifyingHost(q->convertTo0to1((float)juce::jlimit(PARAMS[p].lo, PARAMS[p].hi, v)));
    q->endChangeGesture();
    captureUndoSnapshot();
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
    live = kept;
    const bool keepHpf = midiCc.isLocked(params[P_HPF]->paramID);
    const PendingPatch patch{kept, toHost && !keepHpf};
    if (!pendingProgFifo.push(patch)) {
        PendingPatch dropped;
        pendingProgFifo.pop(dropped);
        pendingProgFifo.push(patch);
    }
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
    activeDisplayNameOverride.clear();
    activePatchUriOverride.clear();
    midiCc.clearPerformance();
    applyProgram(programs[(size_t)index].prog, true);
    cleanProgram = currentProgram();
    patchChangeSeq.fetch_add(1, std::memory_order_release);
    if (!applyingState)
        captureUndoSnapshot();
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
    Program p = live;
    for (int i = 0; i < NPATCH; i++)
        setProgramValue(p, i, value(i));
    return p;
}

bool SpProcessor::edited() const
{
    if (program < 0 || program >= programCount())
        return false;
    const Program &s = activeDisplayNameOverride.isNotEmpty() ? cleanProgram : programs[(size_t)program].prog;
    int i = 0;
    while (i < NPATCH) {
        if (!midiCc.isLocked(params[i]->paramID) && value(i) != programValue(s, i))
            return true;
        ++i;
    }
    return false;
}

juce::File SpProcessor::currentProgramFile() const
{
    if (activeDisplayNameOverride.isNotEmpty() || program < 0 || program >= programCount())
        return {};
    return programs[(size_t)program].file;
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
        const auto inner = presetName(f.preset[i]);
        const auto fallback = juce::String::formatted("Preset %02d", i);
        Entry e{inner.isNotEmpty() ? inner : fallback, {f.preset[i]}, {}, 0, {}};
        sp_unit_id(&f, &e.model, e.version);
        list.push_back(e);
    }
    const auto root = patchFolder();
    const auto zipCache = patchBank.zipCacheDirectory();
    auto addFromFiles = [&](const std::vector<juce::File> &files, const juce::String &fallbackGroup) {
        for (const auto &file : files) {
            const size_t before = list.size();
            addFile(file, list);
            juce::String grp;
            if (file.isAChildOf(root)) {
                const auto dir = file.getParentDirectory();
                grp = (dir == root) ? juce::String() : dir.getRelativePathFrom(root);
            } else {
                grp = fallbackGroup;
            }
            for (size_t k = before; k < list.size(); ++k)
                list[k].group = grp;
        }
    };
    if (root.isDirectory()) {
        const bool skipCache = (zipCache != juce::File() && zipCache.isAChildOf(root));
        addFromFiles(suite::PatchBankManager::collectPatchFiles(root, ".syx", juce::File(), false), {});
        for (const auto &f : root.findChildFiles(juce::File::findFiles, false)) {
            if (!f.isSymbolicLink() && f.hasFileExtension(".zip"))
                addFromFiles(suite::PatchBankManager::collectPatchFiles(f, ".syx", zipCache, false),
                             f.getFileNameWithoutExtension());
        }
        for (const auto &sub : root.findChildFiles(juce::File::findDirectories, false)) {
            if (sub.isSymbolicLink() || (skipCache && (sub == zipCache || sub.isAChildOf(zipCache))))
                continue;
            addFromFiles(suite::PatchBankManager::collectPatchFiles(sub, ".syx", zipCache, true),
                         sub.getFileName());
        }
    }
    if (list.size() > (size_t)SP_BANK_PRESETS) {
        std::stable_sort(list.begin() + SP_BANK_PRESETS, list.end(), [](const Entry &a, const Entry &b) {
            return a.file.getFullPathName().compareNatural(b.file.getFullPathName()) < 0;
        });
    }
    programs.swap(list);
    auto snap = std::make_unique<std::vector<sp::Program>>();
    snap->reserve(programs.size());
    for (const auto &e : programs)
        snap->push_back(e.prog);
    const auto *ptr = snap.get();
    bankSnapshots.push_back(std::move(snap));
    rtPrograms.store(ptr, std::memory_order_release);
    totalPrograms.store((int)programs.size(), std::memory_order_release);
    refreshPatchBankIndex();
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

int SpProcessor::writeProgram(const juce::String &name, int slot, const juce::File &targetDir)
{
    const auto clean = juce::File::createLegalFileName(name.trim()).substring(0, SP_NAME_LEN);
    if (clean.isEmpty() || slot < -1 || slot >= SP_BANK_PRESETS)
        return -1;
    Program p = currentProgram();
    sp_set_name(&p.raw, clean.toRawUTF8());
    const Entry &from = programs[(size_t)juce::jlimit(0, programCount() - 1, program)];
    auto single = std::make_unique<sp_dump_t>();
    sp_single(single.get(), &p.raw, slot, from.model, from.version);
    std::vector<uint8_t> bytes(SP_BANK_SIZE);
    const auto folder = (targetDir != juce::File()) ? targetDir : patchFolder();
    folder.createDirectory();
    const auto file = folder.getChildFile(clean + ".syx");
    size_t len = sp_write(single.get(), bytes.data(), bytes.size());
    if (len == 0 || !file.replaceWithData(bytes.data(), len))
        return -1;

    if (slot >= 0) {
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
    }

    activeDisplayNameOverride.clear();
    activePatchUriOverride.clear();
    live = Program{single->preset[0]};
    cleanProgram = live;
    loadPrograms();
    int i = 0;
    while (i < programCount()) {
        if (programs[(size_t)i].file == file) {
            program = i;
            patchChangeSeq.fetch_add(1, std::memory_order_release);
            updateHostDisplay(ChangeDetails().withProgramChanged(true).withNonParameterStateChanged(true));
            lastSession.markDirty();
            return program;
        }
        ++i;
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

void SpProcessor::pumpMessageThreadSync()
{
    const int wantedLat = safetyLimiter.latencySamples();
    if (getLatencySamples() != wantedLat)
        setLatencySamples(wantedLat);

    const uint32_t seq = pcSeq.load(std::memory_order_acquire);
    const int index = pcProgram.exchange(-1, std::memory_order_acq_rel);
    if (index >= 0 && index < programCount())
        setCurrentProgram(index);
    pcDone.store(seq, std::memory_order_release);

    for (int p = 0; p < NPARAM; p++) {
        int v = ccFollow[(size_t)p].load(std::memory_order_relaxed);
        if (v < 0)
            continue;
        params[p]->setValueNotifyingHost(params[p]->convertTo0to1((float)v));
        ccFollow[(size_t)p].compare_exchange_strong(v, -1);
    }
    float vol = ccVolume.load(std::memory_order_relaxed);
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

void SpProcessor::timerCallback()
{
    pumpMessageThreadSync();
}

bool SpProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    const bool outOk = (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
    const bool inOk = (in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
    return outOk && inOk;
}

void SpProcessor::reset()
{
    engine.panic();
    engine.bend(0.0f);
    pitchBendNow.store(0.0f, std::memory_order_relaxed);
    auditionPending.store(false, std::memory_order_relaxed);
    stopAuditionPending.store(false, std::memory_order_relaxed);
    auditionActive = false;
    auditionSamplesLeft = 0;
    keyboardState.reset();
    safetyLimiter.reset();
    postFxRack.reset();
    masterGainRamp.snap();
}

void SpProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 8000.0 ? sampleRate : 48000.0;
    uiMidi.reset(currentSampleRate);
    engine.prepare(currentSampleRate);
    safetyLimiter.prepare(currentSampleRate);
    safetyLimiter.setMode(effectiveLimiterMode(extendedSettings.rt));
    postFxRack.prepare(currentSampleRate);
    captureRing.setSize(2, (int)(currentSampleRate * 8.0), false, true, true);
    captureWritePos.store(0, std::memory_order_relaxed);
    extBuf.assign((size_t)juce::jmax(samplesPerBlock, 512), 0.0f);
    monoScratchR.assign((size_t)juce::jmax(samplesPerBlock, 4096), 0.0f);
    const PendingPatch patch{currentProgram(), false};
    if (!pendingProgFifo.push(patch)) {
        PendingPatch dropped;
        pendingProgFifo.pop(dropped);
        pendingProgFifo.push(patch);
    }
    for (int i = NPATCH; i < NPARAM; i++)
        sent[i] = UNSENT;
    masterGainRamp.prepare(currentSampleRate);
    setLatencySamples(safetyLimiter.latencySamples());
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
    if (rtSettingsBuf.read().ignoreProgramChange)
        return;
    const int index = (bankMsb * 128 + bankLsb) * 128 + pc;
    const auto *list = rtPrograms.load(std::memory_order_acquire);
    if (list == nullptr || index < 0 || index >= (int)list->size())
        return;
    Program p = (*list)[(size_t)index];
    midiCc.clearPerformance();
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
    const auto &rt = rtSettingsBuf.read();
    const int ch = m.getChannel();
    const bool mpeMember = rt.mpeEnabled
        && (rt.mpeLowerZone ? (ch >= 2 && ch <= 1 + rt.mpeMemberChannels)
                            : (ch <= 15 && ch >= 16 - rt.mpeMemberChannels));
    if (!m.isSysEx() && !rt.mpeEnabled && rt.midiChannelFilter > 0 && ch > 0 && ch != rt.midiChannelFilter)
        return;

    if (m.isNoteOn()) {
        int note = m.getNoteNumber();
        if (rt.scaleLockType != 0)
            note = suite::applyScaleLock(note, rt.scaleLockRoot, static_cast<suite::ScaleLockType>(rt.scaleLockType));
        const int vel = rt.velocityCurve == 0.0f ? m.getVelocity()
                                                 : suite::shapeVelocity127(m.getVelocity(), rt.velocityCurve);
        if (mpeMember)
            engine.noteOnMpe(note, vel, ch);
        else
            engine.noteOn(note, vel);
        return;
    }
    if (m.isNoteOff()) {
        int note = m.getNoteNumber();
        if (rt.scaleLockType != 0)
            note = suite::applyScaleLock(note, rt.scaleLockRoot, static_cast<suite::ScaleLockType>(rt.scaleLockType));
        if (mpeMember)
            engine.noteOffMpe(note, ch);
        else
            engine.noteOff(note);
        return;
    }
    if (m.isPitchWheel()) {
        const float bend = (float)(m.getPitchWheelValue() - 8192) / 8192.0f;
        if (mpeMember) {
            engine.mpePitchBend(ch, bend);
        } else {
            engine.bend(bend);
            pitchBendNow.store(bend, std::memory_order_relaxed);
        }
        return;
    }
    if (m.isChannelPressure()) {
        const float p = suite::shapeCurve01((float)m.getChannelPressureValue() / 127.0f, rt.aftertouchCurve);
        if (mpeMember)
            engine.mpePressure(ch, p);
        else
            engine.channelPressure(p);
        return;
    }
    if (m.isAftertouch()) {
        const float p = suite::shapeCurve01((float)m.getAfterTouchValue() / 127.0f, rt.aftertouchCurve);
        engine.polyPressure(m.getNoteNumber(), p);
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
    if (cc == 120) {
        engine.panic();
        keyboardState.reset();
        safetyLimiter.reset();
        postFxRack.reset();
        return;
    }
    if (cc == 123) {
        engine.allOff();
        return;
    }
    if (cc == 121) {
        engine.resetControllers();
        pitchBendNow.store(0.0f, std::memory_order_relaxed);
        modWheelNow.store(0.0f, std::memory_order_relaxed);
        ccVolume.store(-1.0f, std::memory_order_relaxed);
        midiCc.clearPerformance();
        return;
    }
    if (mpeMember && cc == 74) {
        engine.mpeSlide(ch, (float)v / 127.0f);
        return;
    }
    if (midiCc.applyCc(cc, v)) {
        sendParams();
        return;
    }
    switch (cc) {
    case 0: bankMsb = v; return;
    case 32: bankLsb = v; return;
    case 7: ccVolume.store((float)v / 127.0f); return;
    case 64: {
        const bool down = v >= 64;
        engine.sustain(rt.sustainInverted ? !down : down);
        return;
    }
    default: break;
    }
    // A mapping on CC n also takes its LSB, CC n + 32, from the chart.
    if (cc >= 32 && cc < 64 && midiCc.hasMapping(cc - 32))
        return;
    // Respect locked parameters before applying hardware CC chart writes.
    const int chartTarget = Engine::controllerParamForCc(cc);
    if (chartTarget >= 0 && midiCc.isLocked(params[chartTarget]->paramID))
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

// JUCE's default ignores MIDI while bypassed, so a note-off or pedal up sent then is lost.
void SpProcessor::processBlockBypassed(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    if (!bypassed) {
        engine.resetControllers();
        engine.allOff();
        bypassed = true;
    }
    // The on-screen keyboard follows the MIDI input while bypassed, so a key released then goes up.
    keyboardState.processNextMidiBuffer(midi, 0, buffer.getNumSamples(), false);
    buffer.clear();
}

void SpProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    bypassed = false;
    const double tStartMs = juce::Time::getMillisecondCounterHiRes();
    const int n = buffer.getNumSamples();
    if (n <= 0 || buffer.getNumChannels() == 0)
        return;
    const bool extOn = getTotalNumInputChannels() > 0;
    const bool monoOut = (getMainBusNumOutputChannels() == 1 || buffer.getNumChannels() == 1);
    const int maxSlice = monoOut ? juce::jmax(1, (int)monoScratchR.size()) : n;

    const auto rt = rtSettingsBuf.read();
    // Release held notes and pedal when MIDI routing settings change so note-offs are never stranded.
    if (rt.midiChannelFilter != lastMidiFilter || rt.scaleLockType != lastScaleType
        || rt.scaleLockRoot != lastScaleRoot || rt.mpeEnabled != lastMpeEnabled
        || rt.sustainInverted != lastSustainInv) {
        lastMidiFilter = rt.midiChannelFilter;
        lastScaleType = rt.scaleLockType;
        lastScaleRoot = rt.scaleLockRoot;
        lastMpeEnabled = rt.mpeEnabled;
        lastSustainInv = rt.sustainInverted;
        engine.resetControllers();
        engine.allOff();
    }
    const auto ts = rtTuningBuf.read();
    engine.setMicrotuning(ts.cents, ts.masterCents, ts.custom);
    engine.setVintageDriftScale(rt.vintageDrift * 2.0f);
    engine.setAnalogUnison(rt.unisonModel, rt.unisonVintage, rt.unisonBody);
    engine.setStereoVoiceSpread(rt.voiceSpread);
    engine.setBendRangeOverride(rt.pitchBendRangeOverride);
    engine.setPolyLimitOverride(rt.polyphonyLimit);
    engine.setMpeConfig(rt.mpeEnabled, rt.mpePitchBendRange);
    const int qSetting = isNonRealtime() ? rt.offlineQuality : rt.realtimeQuality;
    engine.setQualityOverride(qSetting == 0 ? 0 : (qSetting == 1 ? 1 : (qSetting == 2 ? 2 : -1)));

    PendingPatch latestPatch;
    bool gotPatch = false;
    while (pendingProgFifo.pop(latestPatch))
        gotPatch = true;
    if (gotPatch)
        setEngineProgram(latestPatch.prog, latestPatch.resetHpf);

    sendParams();
    if (panicNow.exchange(false)) {
        engine.panic();
        engine.bend(0.0f);
        pitchBendNow.store(0.0f, std::memory_order_relaxed);
        auditionPending.store(false, std::memory_order_relaxed);
        stopAuditionPending.store(false, std::memory_order_relaxed);
        auditionActive = false;
        auditionSamplesLeft = 0;
        safetyLimiter.reset();
        postFxRack.reset();
        keyboardState.reset();
    }
    if (stopAuditionPending.exchange(false, std::memory_order_acq_rel)) {
        auditionPending.store(false, std::memory_order_relaxed);
        if (auditionActive) {
            engine.noteOff(48);
            engine.noteOff(55);
            engine.noteOff(60);
            auditionActive = false;
        }
        auditionSamplesLeft = 0;
    }
    if (auditionPending.exchange(false, std::memory_order_acq_rel)) {
        if (auditionActive) {
            engine.noteOff(48);
            engine.noteOff(55);
            engine.noteOff(60);
        }
        engine.noteOn(48, 100);
        engine.noteOn(55, 92);
        engine.noteOn(60, 92);
        auditionActive = true;
        auditionSamplesLeft = (int)(currentSampleRate * 0.45);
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

    juce::MidiBuffer midiOut;
    sp::Engine::MidiOutEvent outEv[sp::Engine::MAX_MIDI_OUT];
    auto flushMidiOut = [&](int baseSample) {
        const int cnt = engine.drainMidiOut(outEv, sp::Engine::MAX_MIDI_OUT);
        for (int i = 0; i < cnt; ++i) {
            const uint8_t bytes[3] = {outEv[i].status, outEv[i].d1, outEv[i].d2};
            midiOut.addEvent(bytes, 3, juce::jlimit(0, juce::jmax(0, n - 1), baseSample + outEv[i].sampleOffset));
        }
    };

    float vol = ccVolume.load(std::memory_order_relaxed);
    if (vol < 0.0f)
        vol = volumeValue();
    const float gain = vol * vol * 2.0f;

    if (clearClipPending.exchange(false, std::memory_order_relaxed))
        safetyLimiter.clearClip();
    safetyLimiter.setMode(effectiveLimiterMode(rt));
    safetyLimiter.setMasterVolumeDb(rt.masterVolumeDb);
    safetyLimiter.setCeilingDb(rt.limiterCeilingDb);

    const int ringLen = captureRing.getNumSamples();
    float blkPeakL = 0.0f, blkPeakR = 0.0f, blkGrDb = 0.0f;
    bool blkClipped = false;
    auto midiIt = midi.cbegin();
    const auto midiEnd = midi.cend();

    // Channel 0 holds the external input, so the engine gets a copy.
    // Slice mono blocks to monoScratchR.size() so R never aliases L and input channel 1 stays intact.
    for (int sliceStart = 0; sliceStart < n; sliceStart += maxSlice) {
        const int sliceLen = juce::jmin(maxSlice, n - sliceStart);
        const int sliceEnd = sliceStart + sliceLen;
        float *L = buffer.getWritePointer(0) + sliceStart;
        float *R = monoOut ? monoScratchR.data() : (buffer.getWritePointer(1) + sliceStart);
        const float *inR = (extOn && getTotalNumInputChannels() > 1 && buffer.getNumChannels() > 1)
                               ? (buffer.getReadPointer(1) + sliceStart)
                               : nullptr;

        int done = 0;
        const auto renderTo = [&](int at) {
            const int segStart = done;
            while (done < at) {
                const int len = juce::jmin(at - done, (int)extBuf.size());
                const float *ext = nullptr;
                if (extOn) {
                    if (inR != nullptr) {
                        for (int i = 0; i < len; ++i)
                            extBuf[(size_t)i] = 0.5f * (L[done + i] + inR[done + i]);
                    } else {
                        std::copy(L + done, L + done + len, extBuf.begin());
                    }
                    ext = extBuf.data();
                }
                engine.render(L + done, R + done, ext, len);
                done += len;
            }
            flushMidiOut(sliceStart + segStart);
        };
        while (midiIt != midiEnd) {
            const auto meta = *midiIt;
            const int pos = juce::jlimit(0, n, meta.samplePosition);
            if (pos >= sliceEnd && sliceEnd < n)
                break;
            renderTo(juce::jlimit(0, sliceLen, pos - sliceStart));
            handleMidi(meta.getMessage());
            ++midiIt;
        }
        renderTo(sliceLen);

        for (int i = 0; i < sliceLen; ++i) {
            const float g = masterGainRamp.next(gain);
            L[i] *= g;
            R[i] *= g;
        }

        /* Optional Post-FX Rack (bypassed by default) + Safety Limiter */
        postFxRack.process(L, R, sliceLen, rt.postFx, (float)bpm);
        safetyLimiter.process(L, R, sliceLen);
        if (monoOut) {
            for (int i = 0; i < sliceLen; ++i)
                L[i] = 0.5f * (L[i] + R[i]);
        }

        auto &bridge = suite::StandaloneAudioBridge::instance();
        bridge.mixMetronomeIfEnabled(L, monoOut ? nullptr : R, sliceLen, currentSampleRate);
        const float *tapPtrs[2] = {L, monoOut ? L : R};
        bridge.tapAudioBlock(tapPtrs, 2, sliceLen);

        blkPeakL = juce::jmax(blkPeakL, safetyLimiter.peakL());
        blkPeakR = juce::jmax(blkPeakR, safetyLimiter.peakR());
        blkGrDb = juce::jmax(blkGrDb, safetyLimiter.gainReductionDb());
        blkClipped = blkClipped || safetyLimiter.clipped();

        /* Capture ring for Drag-to-DAW WAV */
        if (ringLen > 0) {
            int wp = captureWritePos.load(std::memory_order_relaxed);
            float *cL = captureRing.getWritePointer(0);
            float *cR = captureRing.getWritePointer(1);
            for (int i = 0; i < sliceLen; ++i) {
                cL[wp] = L[i];
                cR[wp] = monoOut ? L[i] : R[i];
                if (++wp >= ringLen) wp = 0;
            }
            captureWritePos.store(wp, std::memory_order_relaxed);
        }
    }

    if (auditionActive) {
        auditionSamplesLeft -= n;
        if (auditionSamplesLeft <= 0) {
            engine.noteOff(48);
            engine.noteOff(55);
            engine.noteOff(60);
            auditionActive = false;
        }
    }

    voicesNow.store(engine.voicesSounding(), std::memory_order_relaxed);
    lfoNow.store(engine.lfoValue(), std::memory_order_relaxed);
    filterEgNow.store(engine.envValue(0), std::memory_order_relaxed);
    volumeEgNow.store(engine.envValue(1), std::memory_order_relaxed);
    arpNow.store(engine.arpRunning(), std::memory_order_relaxed);

    outPeakL.store(blkPeakL, std::memory_order_relaxed);
    outPeakR.store(blkPeakR, std::memory_order_relaxed);
    outGrDb.store(blkGrDb, std::memory_order_relaxed);
    outClipped.store(blkClipped, std::memory_order_relaxed);

    midi.swapWith(midiOut);

    const double blockBudgetMs = 1000.0 * (double)n / currentSampleRate;
    const float load = blockBudgetMs > 0.0 ? (float)((juce::Time::getMillisecondCounterHiRes() - tStartMs) / blockBudgetMs) : 0.0f;
    cpuLoadNow.store(cpuLoadNow.load(std::memory_order_relaxed) * 0.85f + load * 0.15f, std::memory_order_relaxed);
}

void SpProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = apvts.copyState();
    state.setProperty("program", program, nullptr);
    if (activeDisplayNameOverride.isNotEmpty())
        state.setProperty("activeDisplayName", activeDisplayNameOverride, nullptr);
    if (activePatchUriOverride.isNotEmpty())
        state.setProperty("activePatchUri", activePatchUriOverride, nullptr);
    state.setProperty("uiScale", (double)uiScale.load(), nullptr);
    state.setProperty("uiScaleSet", uiScaleSet.load(), nullptr);
    midiCc.writeState(state);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    const Program p = currentProgram();
    xml->createNewChildElement("PRESET")->setAttribute("data", juce::String::toHexString(p.raw.b, SP_PRESET_SIZE, 0));
    if (auto extXml = extendedSettings.toXml())
        xml->addChildElement(extXml.release());
    if (auto abXml = abSlots.toXml())
        xml->addChildElement(abXml.release());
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
        applyingState = true;

        const bool prevLock = extendedSettings.rt.lockMasterSection;
        const float prevMasterDb = extendedSettings.rt.masterVolumeDb;
        const int prevLimiterMode = extendedSettings.rt.limiterMode;
        const float prevCeilingDb = extendedSettings.rt.limiterCeilingDb;
        const float prevVolNorm = volumeParam != nullptr ? volumeParam->getValue() : 0.7f;

        juce::MemoryBlock mb;
        if (auto *pe = xml->getChildByName("PRESET")) {
            mb.loadFromHexString(pe->getStringAttribute("data"));
            xml->removeChildElement(pe, true);
        }
        if (auto *extXml = xml->getChildByName("OpenAMExtendedSettings")) {
            suite::ExtendedSettings restored;
            restored.fromXml(extXml);
            if (prevLock) {
                restored.rt.masterVolumeDb = prevMasterDb;
                restored.rt.limiterMode = prevLimiterMode;
                restored.rt.limiterCeilingDb = prevCeilingDb;
                restored.rt.lockMasterSection = true;
            }
            extendedSettings = restored;
            publishRtSettings();
            updateTuningSnapshot();
            xml->removeChildElement(extXml, true);
        } else {
            extendedSettings.rt.unisonModel = 0;
            extendedSettings.rt.unisonVintage = 1.0f;
            extendedSettings.rt.unisonBody = 1.0f;
            publishRtSettings();
        }
        if (auto *abXml = xml->getChildByName("OpenAMAbCompare")) {
            abSlots.fromXml(abXml);
            xml->removeChildElement(abXml, true);
        }
        auto state = juce::ValueTree::fromXml(*xml);
        midiCc.restoreState(state);
        state.removeChild(state.getChildWithName("MidiCcMappings"), nullptr);
        state.removeChild(state.getChildWithName("LockedParams"), nullptr);
        program = juce::jlimit(0, juce::jmax(0, programCount() - 1), (int)state.getProperty("program", 0));
        activeDisplayNameOverride = state.getProperty("activeDisplayName", "").toString();
        activePatchUriOverride = state.getProperty("activePatchUri", "").toString();
        uiScale = (float)(double)state.getProperty("uiScale", 0.75);
        uiScaleSet = (bool)state.getProperty("uiScaleSet", false);
        apvts.replaceState(state);
        if (prevLock && volumeParam != nullptr)
            volumeParam->setValueNotifyingHost(prevVolNorm);
        if (mb.getSize() == SP_PRESET_SIZE) {
            // The preset adds the name and the bits that no parameter holds.
            Program p;
            std::memcpy(p.raw.b, mb.getData(), SP_PRESET_SIZE);
            const auto inner = presetName(p.raw);
            if (inner.isNotEmpty() && activeDisplayNameOverride.endsWithIgnoreCase(inner))
                activeDisplayNameOverride = inner;
            for (int i = 0; i < NPATCH; i++)
                setProgramValue(p, i, value(i));
            applyProgram(p, false);
        }
        cleanProgram = currentProgram();
        patchChangeSeq.fetch_add(1, std::memory_order_release);
        applyingState = false;
    }

    lastSession.onExternalStateRestored();
}

void SpProcessor::publishRtSettings()
{
    rtSettingsBuf.publish(extendedSettings.rt);
    const auto mode = effectiveLimiterMode(extendedSettings.rt);
    safetyLimiter.setMode(mode);
    const int lat = (mode == suite::SafetyLimiter::Mode::Lookahead)
                        ? suite::SafetyLimiter::kLookaheadSamples
                        : 0;
    if (auto *mm = juce::MessageManager::getInstanceWithoutCreating(); mm == nullptr || mm->isThisTheMessageThread()) {
        if (getLatencySamples() != lat)
            setLatencySamples(lat);
    }
}

void SpProcessor::updateTuningSnapshot()
{
    TuningSnapshot ts{};
    const double a4 = juce::jlimit(415.0, 466.0, (double)extendedSettings.rt.masterTuneA4Hz);
    ts.masterCents = extendedSettings.rt.masterTuneCents + (float)(1200.0 * std::log2(a4 / 440.0));
    tuningTable.resetTo12Tet(a4, (double)extendedSettings.rt.masterTuneCents);
    bool loadedCustom = false;
    if (extendedSettings.sclFilePath.isNotEmpty()) {
        const juce::File f(extendedSettings.sclFilePath);
        if (f.existsAsFile()) {
            std::string kbmText;
            if (extendedSettings.kbmFilePath.isNotEmpty()) {
                const juce::File kf(extendedSettings.kbmFilePath);
                if (kf.existsAsFile())
                    kbmText = kf.loadFileAsString().toStdString();
            }
            loadedCustom = tuningTable.loadSclText(f.loadFileAsString().toStdString(), kbmText);
        }
    } else if (extendedSettings.tunFilePath.isNotEmpty()) {
        const juce::File f(extendedSettings.tunFilePath);
        if (f.existsAsFile())
            loadedCustom = tuningTable.loadTunText(f.loadFileAsString().toStdString());
    }
    const bool hasMts = mtsClient.hasMaster();
    ts.custom = loadedCustom || hasMts;
    for (int n = 0; n < 128; ++n) {
        const double hz = tuningTable.noteToHz(n, hasMts ? &mtsClient : nullptr);
        ts.cents[n] = (float)(1200.0 * std::log2(juce::jmax(1.0, hz) / 440.0) + 6900.0);
    }
    rtTuningBuf.publish(ts);
}

void SpProcessor::applyExtendedSettings(const suite::ExtendedSettings &s)
{
    extendedSettings = s;
    publishRtSettings();
    updateTuningSnapshot();
    lastSession.markDirty();
}

void SpProcessor::loadScalaFile(const juce::File &f)
{
    extendedSettings.sclFilePath = f.getFullPathName();
    extendedSettings.tunFilePath.clear();
    updateTuningSnapshot();
    lastSession.markDirty();
}

void SpProcessor::loadKbmFile(const juce::File &f)
{
    extendedSettings.kbmFilePath = f.getFullPathName();
    updateTuningSnapshot();
    lastSession.markDirty();
}

void SpProcessor::loadTunFile(const juce::File &f)
{
    extendedSettings.tunFilePath = f.getFullPathName();
    extendedSettings.sclFilePath.clear();
    extendedSettings.kbmFilePath.clear();
    updateTuningSnapshot();
    lastSession.markDirty();
}

void SpProcessor::resetCustomTuning()
{
    extendedSettings.sclFilePath.clear();
    extendedSettings.kbmFilePath.clear();
    extendedSettings.tunFilePath.clear();
    updateTuningSnapshot();
    lastSession.markDirty();
}

uint64_t SpProcessor::computePresetHash(const sp::Program &p)
{
    return suite::fnv1a64(p.raw.b, SP_PRESET_SIZE);
}

void SpProcessor::refreshPatchBankIndex()
{
    std::vector<suite::BankRecord> banks;
    suite::BankRecord fb;
    fb.id = "factory";
    fb.name = "Factory Bank (00-99)";
    fb.kind = suite::BankKind::Factory;
    fb.readOnly = true;
    fb.originalIndex = 0;

    std::map<juce::String, int> userBanks;
    auto ensureUserBank = [&](const juce::String &name, const juce::File &dir) -> suite::BankRecord & {
        const auto key = name.isEmpty() ? juce::String("User Patches") : name;
        auto it = userBanks.find(key);
        if (it != userBanks.end())
            return banks[(size_t)it->second];
        suite::BankRecord ub;
        ub.id = "user:" + key;
        ub.name = key;
        ub.kind = suite::BankKind::User;
        ub.readOnly = false;
        ub.originalIndex = (int)banks.size();
        ub.folderPath = dir;
        const int idx = (int)banks.size();
        banks.push_back(std::move(ub));
        userBanks[key] = idx;
        return banks[(size_t)idx];
    };

    for (int i = 0; i < (int)programs.size(); ++i) {
        const auto &e = programs[(size_t)i];
        if (e.file == juce::File()) {
            suite::PatchRecord r;
            r.uri = "factory::" + juce::String(i);
            r.bankId = fb.id;
            r.bankIndex = 0;
            r.slotIndex = i;
            r.name = e.name;
            r.stdCategory = suite::mapNativeCategoryToStandard({}, r.name);
            r.contentHash = computePresetHash(e.prog);
            r.readOnly = true;
            fb.patches.push_back(std::move(r));
        }
    }
    banks.push_back(std::move(fb));
    ensureUserBank({}, patchFolder());

    for (int i = 0; i < (int)programs.size(); ++i) {
        const auto &e = programs[(size_t)i];
        if (e.file == juce::File())
            continue;
        auto &ub = ensureUserBank(e.group, e.file.getParentDirectory());
        suite::PatchRecord r;
        r.uri = ub.id + "::" + juce::String(i);
        r.bankId = ub.id;
        r.bankIndex = ub.originalIndex;
        r.slotIndex = i;
        r.name = e.name;
        r.stdCategory = suite::mapNativeCategoryToStandard({}, r.name);
        r.contentHash = computePresetHash(e.prog);
        r.readOnly = false;
        r.sourceFile = e.file;
        ub.patches.push_back(std::move(r));
    }
    for (const auto &src : patchBank.externalSources()) {
        if (!src.enabled)
            continue;
        const juce::File target(src.path);
        if (!target.exists())
            continue;
        const auto files = suite::PatchBankManager::collectPatchFiles(
            target, ".syx", patchBank.zipCacheDirectory(), true);
        suite::BankRecord eb;
        eb.id = "ext_" + src.id;
        eb.name = target.getFileNameWithoutExtension();
        eb.kind = suite::BankKind::User;
        eb.readOnly = true;
        eb.originalIndex = (int)banks.size();
        eb.folderPath = target;
        int bankSlot = 0;
        for (size_t fi = 0; fi < files.size(); ++fi) {
            std::vector<Entry> found;
            addFile(files[fi], found);
            for (size_t pi = 0; pi < found.size(); ++pi) {
                suite::PatchRecord r;
                r.uri = eb.id + "::" + juce::String((int)fi) + "::" + juce::String((int)pi);
                r.bankId = eb.id;
                r.bankIndex = eb.originalIndex;
                r.slotIndex = bankSlot++;
                r.name = found[pi].name;
                r.stdCategory = suite::mapNativeCategoryToStandard({}, r.name);
                r.contentHash = computePresetHash(found[pi].prog);
                r.readOnly = true;
                r.sourceFile = files[fi];
                eb.patches.push_back(std::move(r));
            }
        }
        banks.push_back(std::move(eb));
    }
    patchBank.setBanks(std::move(banks));
}

bool SpProcessor::loadPatchRecord(const suite::PatchRecord &r)
{
    if (r.bankId.startsWith("ext_") && r.sourceFile.existsAsFile()) {
        std::vector<Entry> found;
        addFile(r.sourceFile, found);
        if (!found.empty()) {
            const size_t idx = (size_t)juce::jlimit(0, (int)found.size() - 1,
                                                    r.uri.fromLastOccurrenceOf("::", false, false).getIntValue());
            midiCc.clearPerformance();
            activeDisplayNameOverride = found[idx].name.isNotEmpty() ? found[idx].name : r.name;
            activePatchUriOverride = r.uri;
            applyProgram(found[idx].prog, true);
            cleanProgram = currentProgram();
            patchChangeSeq.fetch_add(1, std::memory_order_release);
            patchBank.recordRecent(r.uri);
            captureUndoSnapshot();
            updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
            lastSession.markDirty();
            return true;
        }
        return false;
    }
    if (r.slotIndex >= 0 && r.slotIndex < programCount()) {
        setCurrentProgram(r.slotIndex);
        patchBank.recordRecent(r.uri);
        return true;
    }
    return false;
}

void SpProcessor::loadInitPatch()
{
    Program p = programs[0].prog;
    sp_set_name(&p.raw, "Init Patch");
    for (int i = 0; i < NPATCH; ++i)
        setProgramValue(p, i, PARAMS[i].def);
    midiCc.clearPerformance();
    activeDisplayNameOverride = "Init Patch";
    activePatchUriOverride.clear();
    applyProgram(p, true);
    cleanProgram = currentProgram();
    patchChangeSeq.fetch_add(1, std::memory_order_release);
    captureUndoSnapshot();
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    lastSession.markDirty();
}

void SpProcessor::revertCurrentPatch()
{
    // Restore the sound that edited() compares with
    applyProgram(activeDisplayNameOverride.isNotEmpty() ? cleanProgram : programs[(size_t)program].prog, true);
    patchChangeSeq.fetch_add(1, std::memory_order_release);
    captureUndoSnapshot();
    lastSession.markDirty();
}

void SpProcessor::randomizeUnlocked(float amount01)
{
    suite::PatchBankManager::mutateApvtsParameters(
        apvts, amount01,
        [this](const juce::String &id) { return midiCc.isLocked(id); },
        [](const juce::String &id) {
            return id == "volume" || id == "output" || id == "voices" || id == "quality" || id == "octave" || id == "fine_tune";
        },
        (uint32_t)juce::Time::getMillisecondCounter());
    captureUndoSnapshot();
    lastSession.markDirty();
}

void SpProcessor::copyPatchToClipboard()
{
    const Program p = currentProgram();
    patchClipboardHex = "OPENAMSP:" + juce::String::toHexString(p.raw.b, SP_PRESET_SIZE, 0);
    juce::SystemClipboard::copyTextToClipboard(patchClipboardHex);
}

bool SpProcessor::pastePatchFromClipboard()
{
    auto text = juce::SystemClipboard::getTextFromClipboard().trim();
    if (!text.startsWith("OPENAMSP:"))
        text = patchClipboardHex;
    if (!text.startsWith("OPENAMSP:"))
        return false;
    juce::MemoryBlock mb;
    mb.loadFromHexString(text.fromFirstOccurrenceOf("OPENAMSP:", false, false));
    if (mb.getSize() != SP_PRESET_SIZE)
        return false;
    Program p;
    std::memcpy(p.raw.b, mb.getData(), SP_PRESET_SIZE);
    const auto pastedName = presetName(p.raw);
    midiCc.clearPerformance();
    activeDisplayNameOverride = pastedName.isNotEmpty() ? pastedName : juce::String("Pasted Patch");
    activePatchUriOverride.clear();
    applyProgram(p, true);
    cleanProgram = currentProgram();
    patchChangeSeq.fetch_add(1, std::memory_order_release);
    captureUndoSnapshot();
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    lastSession.markDirty();
    return true;
}

void SpProcessor::triggerAuditionChord()
{
    stopAuditionPending.store(false, std::memory_order_relaxed);
    auditionPending.store(true, std::memory_order_release);
}

void SpProcessor::stopAuditionChord()
{
    auditionPending.store(false, std::memory_order_relaxed);
    stopAuditionPending.store(true, std::memory_order_release);
}

juce::MemoryBlock SpProcessor::captureFullStateBlob() const
{
    juce::MemoryBlock mb;
    const_cast<SpProcessor *>(this)->getStateInformation(mb);
    return mb;
}

void SpProcessor::applyFullStateBlob(const juce::MemoryBlock &mb)
{
    if (!mb.isEmpty())
        setStateInformation(mb.getData(), (int)mb.getSize());
}

void SpProcessor::captureUndoSnapshot(const juce::String &tag)
{
    if (applyingState)
        return;
    undoMgr.pushSnapshot(captureFullStateBlob(), tag);
}

bool SpProcessor::performUndo()
{
    juce::MemoryBlock mb;
    if (!undoMgr.undo(mb))
        return false;
    applyFullStateBlob(mb);
    return true;
}

bool SpProcessor::performRedo()
{
    juce::MemoryBlock mb;
    if (!undoMgr.redo(mb))
        return false;
    applyFullStateBlob(mb);
    return true;
}

void SpProcessor::selectAbSlot(int slot)
{
    abSlots.selectSlot(slot, [this] { return captureFullStateBlob(); },
                       [this](const juce::MemoryBlock &mb) { applyFullStateBlob(mb); });
}

void SpProcessor::copyAbToOther()
{
    abSlots.copyActiveToOther([this] { return captureFullStateBlob(); });
}

void SpProcessor::setMasterVolumeDb(float db)
{
    extendedSettings.rt.masterVolumeDb = juce::jlimit(-24.0f, 12.0f, db);
    publishRtSettings();
    lastSession.markDirty();
}

void SpProcessor::setLimiterMode(suite::SafetyLimiter::Mode m)
{
    extendedSettings.rt.limiterMode = static_cast<int>(m);
    publishRtSettings();
    lastSession.markDirty();
}

void SpProcessor::setLockMasterSection(bool locked)
{
    extendedSettings.rt.lockMasterSection = locked;
    publishRtSettings();
    lastSession.markDirty();
}

void SpProcessor::togglePostFxBypass()
{
    extendedSettings.rt.postFx.enabled = !extendedSettings.rt.postFx.enabled;
    publishRtSettings();
    lastSession.markDirty();
}

juce::File SpProcessor::writeCapturedWavTemp()
{
    const int ringLen = captureRing.getNumSamples();
    if (ringLen <= 0)
        return {};
    const int copyLen = juce::jmin(ringLen, (int)(currentSampleRate * 4.0));
    juce::AudioBuffer<float> out(2, copyLen);
    const int wp = captureWritePos.load(std::memory_order_relaxed);
    int rp = (wp - copyLen + ringLen) % ringLen;
    for (int i = 0; i < copyLen; ++i) {
        out.setSample(0, i, captureRing.getSample(0, rp));
        out.setSample(1, i, captureRing.getSample(1, rp));
        if (++rp >= ringLen) rp = 0;
    }
    return suite::WavDragButton::writeTempWav("OpenAM-SP_" + activePatchDisplayName(), out, currentSampleRate);
}

juce::File SpProcessor::writeArpMidiTemp()
{
    juce::MidiMessageSequence seq;
    constexpr int tpq = 480;
    constexpr int stepTicks = tpq / 4;
    const int octs = juce::jlimit(0, 3, std::abs(value(P_ARP_OCTAVES)));
    static constexpr int baseNotes[4] = {48, 55, 60, 64};
    int idx = 0;
    for (int o = 0; o <= octs; ++o) {
        for (int n : baseNotes) {
            const int note = juce::jlimit(0, 127, n + o * 12);
            const double t0 = (double)(idx * stepTicks);
            seq.addEvent(juce::MidiMessage::noteOn(1, note, (juce::uint8)104), t0);
            seq.addEvent(juce::MidiMessage::noteOff(1, note), t0 + stepTicks * 0.75);
            ++idx;
        }
    }
    seq.updateMatchedPairs();
    return suite::MidiDragButton::writeTempMidi("OpenAM-SP_Arp_" + activePatchDisplayName(), seq,
                                                static_cast<double>(value(P_TEMPO)), tpq);
}

bool SpProcessor::exportCurrentPresetSyx(const juce::File &dest) const
{
    const Program p = currentProgram();
    const Entry &from = programs[(size_t)juce::jlimit(0, programCount() - 1, program)];
    auto single = std::make_unique<sp_dump_t>();
    sp_single(single.get(), &p.raw, -1, from.model, from.version);
    std::vector<uint8_t> bytes(SP_BANK_SIZE);
    const size_t len = sp_write(single.get(), bytes.data(), bytes.size());
    return len > 0 && dest.replaceWithData(bytes.data(), len);
}

bool SpProcessor::exportUserPatchesZip(const juce::File &dest) const
{
    auto files = patchFolder().findChildFiles(juce::File::findFiles, true, "*.syx;*.SYX");
    std::vector<juce::File> vec;
    for (const auto &f : files)
        vec.push_back(f);
    if (vec.empty()) {
        auto tmp = juce::File::createTempFile(".syx");
        exportCurrentPresetSyx(tmp);
        vec.push_back(tmp);
        const bool ok = suite::PatchBankManager::exportFilesToZip(dest, vec);
        tmp.deleteFile();
        return ok;
    }
    return suite::PatchBankManager::exportFilesToZip(dest, vec);
}

void SpProcessor::createUserBankFolder(const juce::String &bankName)
{
    const auto clean = juce::File::createLegalFileName(bankName.trim());
    if (clean.isEmpty())
        return;
    patchFolder().getChildFile(clean).createDirectory();
    rescan();
}

void SpProcessor::renameUserBankFolder(const juce::String &bankId, const juce::String &newName)
{
    const auto clean = juce::File::createLegalFileName(newName.trim());
    if (clean.isEmpty() || !bankId.startsWith("user:"))
        return;
    const auto oldRel = bankId.fromFirstOccurrenceOf("user:", false, false);
    if (oldRel == "User Patches")
        return;
    auto oldDir = patchFolder().getChildFile(oldRel);
    if (oldDir.isDirectory()) {
        oldDir.moveFileTo(oldDir.getSiblingFile(clean));
        rescan();
    }
}

void SpProcessor::duplicateUserBankFolder(const juce::String &bankId)
{
    if (!bankId.startsWith("user:"))
        return;
    const auto oldRel = bankId.fromFirstOccurrenceOf("user:", false, false);
    if (oldRel == "User Patches")
        return;
    auto oldDir = patchFolder().getChildFile(oldRel);
    if (oldDir.isDirectory()) {
        auto dest = oldDir.getNonexistentSibling();
        oldDir.copyDirectoryTo(dest);
        rescan();
    }
}

void SpProcessor::deleteUserBankFolder(const juce::String &bankId)
{
    if (!bankId.startsWith("user:"))
        return;
    const auto oldRel = bankId.fromFirstOccurrenceOf("user:", false, false);
    if (oldRel == "User Patches")
        return;
    auto oldDir = patchFolder().getChildFile(oldRel);
    if (oldDir.isDirectory()) {
        oldDir.deleteRecursively();
        rescan();
    }
}

juce::AudioProcessorEditor *SpProcessor::createEditor()
{
    ensureTimerStarted();
    return new SpEditor(*this);
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new SpProcessor(); }
