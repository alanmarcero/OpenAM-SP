/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

/* ------------------------------------------------------------------------------- parameters --- */
juce::String ksValueText(int i, float v)
{
    char t[32];
    ks_value_text(i, v, t, (int)sizeof t);
    return juce::String(t);
}

juce::AudioProcessorValueTreeState::ParameterLayout KsProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    float def[KS_NPARAM];
    ks_preset_values(0, def);
    for (int i = 0; i < KS_NPARAM; i++) {
        const ks_param_t *d = ks_param_info(i);
        juce::ParameterID id{ paramId(i), 1 };
        if (d->kind == PK_CHOICE) {
            juce::StringArray ch;
            for (int k = 0; k < d->count; k++) ch.add(d->choice[k]);
            layout.add(std::make_unique<juce::AudioParameterChoice>(id, d->name, ch, (int)def[i]));
        } else if (d->kind == PK_SWITCH) {
            layout.add(std::make_unique<juce::AudioParameterChoice>(id, d->name, juce::StringArray{ "OFF", "ON" }, def[i] > 0.5f ? 1 : 0));
        } else {
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                id, d->name, juce::NormalisableRange<float>(0.0f, 1.0f), def[i],
                juce::AudioParameterFloatAttributes().withStringFromValueFunction([i](float v, int) { return ksValueText(i, v); })));
        }
    }
    return layout;
}

KsProcessor::KsProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "KONSEQUENT37", createLayout())
{
    for (int i = 0; i < KS_NPARAM; i++) {
        params.push_back(apvts.getParameter(paramId(i)));
        raw.push_back(apvts.getRawParameterValue(paramId(i)));
        sent[i] = -1.0f;
    }
    engine = ks_new(44100.0f);
    uiScale.store(lastScale());
    loadUserPresets();
    setupRemote();
}

/* the phone remote: the filter, both envelopes, the mixer, glide, the arpeggiator, reverb, PANIC and the presets
 * (< >) */
void KsProcessor::setupRemote()
{
    using K = swtd::remote::Kind;
    for (auto [p, label] : {std::pair{(int)P_CUTOFF, "Cutoff"}, {(int)P_RES, "Resonance"}, {(int)P_DRIVE, "Drive"}, {(int)P_EGAMT, "EG Amount"},
                            {(int)P_KBTRACK, "Kbd Track"}, {(int)P_MX_FB, "Feedback"}})
        remote.addParam(paramId(p), label, "FILTER");
    for (auto [p, label] : {std::pair{(int)EF(E_A), "F Attack"}, {(int)EF(E_D), "F Decay"}, {(int)EF(E_S), "F Sustain"}, {(int)EF(E_R), "F Release"},
                            {(int)EA(E_A), "A Attack"}, {(int)EA(E_D), "A Decay"}, {(int)EA(E_S), "A Sustain"}, {(int)EA(E_R), "A Release"}})
        remote.addParam(paramId(p), label, "ENVELOPES");
    for (auto [p, label] : {std::pair{(int)P_MX_O1, "Osc 1"}, {(int)P_MX_SUB, "Sub"}, {(int)P_MX_O2, "Osc 2"}, {(int)P_MX_NOISE, "Noise"},
                            {(int)P_O2_BEAT, "Beat"}, {(int)P_VOLUME, "Volume"}})
        remote.addParam(paramId(p), label, "MIXER", K::fader);
    remote.addParam(paramId(P_AR_ON), "Arp", "PERFORM", K::toggle);
    remote.addParam(paramId(P_AR_LATCH), "Latch", "PERFORM", K::toggle);
    remote.addParam(paramId(P_GL_ON), "Glide", "PERFORM", K::toggle);
    remote.addParam(paramId(P_DUO), "Duo", "PERFORM", K::toggle);
    remote.addParam(paramId(P_AR_RATE), "Arp Rate", "PERFORM");
    remote.addParam(paramId(P_GL_TIME), "Glide Time", "PERFORM");
    remote.addParam(paramId(P_RV_MIX), "Reverb", "PERFORM");
    remote.addAction("panic", "Panic", "PERFORM", [this] { panicRequest = 1; }, K::pad);
    remote.setPresetHooks([this](int d) {
                              const int n = getNumPrograms();
                              if (n > 0)
                                  setCurrentProgram((juce::jlimit(0, n - 1, program) + d + n) % n);
                          },
                          [this] { return getProgramName(program); });
    remote.start();
}


/* the user's folder, Documents/KONSEQUENT 73 (the presets, the settings); the first time, what was saved under the
 * old name (Documents/KONSEQUENT 37) is copied over, so nobody's sounds go missing with the new name */
static juce::File userFolder()
{
    auto docs = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    auto now = docs.getChildFile("KONSEQUENT 73"), old = docs.getChildFile("KONSEQUENT 37");
    if (!now.exists() && old.isDirectory()) old.copyDirectoryTo(now);
    return now;
}
/* the size last used, in settings.xml (beside the presets): a new instance opens at it */
static juce::File settingsFile() { return userFolder().getChildFile("settings.xml"); }
float KsProcessor::lastScale()
{
    if (auto xml = juce::XmlDocument::parse(settingsFile()))
        if (xml->hasAttribute("uiScale"))
            return (float)juce::jlimit(0.4, 1.5, xml->getDoubleAttribute("uiScale"));
    return -1.0f;                        /* (never set: the editor makes it as large as the screen allows) */
}
void KsProcessor::rememberScale(float s)
{
    juce::XmlElement xml("K37SETTINGS");
    if (auto old = juce::XmlDocument::parse(settingsFile())) xml = *old;
    xml.setAttribute("uiScale", (double)juce::jlimit(0.4f, 1.5f, s));
    settingsFile().getParentDirectory().createDirectory();
    xml.writeTo(settingsFile());
}

KsProcessor::~KsProcessor() { ks_free(engine); }

bool KsProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() ||
           layouts.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

void KsProcessor::prepareToPlay(double sampleRate, int)
{
    const juce::ScopedLock sl(stateLock);
    ks_set_rate(engine, (float)sampleRate);
    for (int i = 0; i < KS_NPARAM; i++) sent[i] = -1.0f;
    sendParams(true);
    keyboardState.reset();
}

void KsProcessor::sendParams(bool all)
{
    for (int i = 0; i < KS_NPARAM; i++) {
        float v = raw[(size_t)i]->load();
        if (all || v != sent[i]) { ks_param(engine, i, v); sent[i] = v; }
    }
}

/* ------------------------------------------------------------------------------------ MIDI --- */
void KsProcessor::handleMidi(const juce::MidiMessage &m)
{
    if (m.isNoteOn()) ks_note_on(engine, m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff()) ks_note_off(engine, m.getNoteNumber());
    else if (m.isPitchWheel()) ks_bend(engine, (float)(m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isChannelPressure()) ks_pressure(engine, (float)m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch()) ks_pressure(engine, (float)m.getAfterTouchValue() / 127.0f);
    else if (m.isController()) {
        int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (cc == 1) ks_modwheel(engine, (float)v / 127.0f);
        else if (cc == 64) ks_sustain(engine, v >= 64);
        else if (cc == 120 || cc == 123) ks_all_off(engine);
    } else if (m.isAllNotesOff()) ks_all_off(engine);
}

void KsProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::ScopedTryLock sl(stateLock);
    int n = buffer.getNumSamples();
    if (!sl.isLocked()) { buffer.clear(); return; }
    keyboardState.processNextMidiBuffer(midi, 0, n, true);
    sendParams(false);
    ks_offline(engine, isNonRealtime() ? 1 : 0);
    {
        float bpm = 0.0f; double ppq = 0.0; bool playing = false;
        if (auto *ph = getPlayHead())
            if (auto pos = ph->getPosition()) {
                if (auto b = pos->getBpm()) bpm = (float)*b;
                if (auto q = pos->getPpqPosition()) ppq = *q;
                playing = pos->getIsPlaying();
            }
        ks_transport(engine, bpm, ppq, playing ? 1 : 0);
    }
    if (restRequest.exchange(0)) ks_seq_rest(engine);
    if (tieRequest.exchange(0)) ks_seq_tie(engine);
    if (clearRequest.exchange(0)) ks_seq_clear(engine);
    if (panicRequest.exchange(0)) ks_all_off(engine);

    float *l = buffer.getWritePointer(0);
    float *r = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    std::vector<float> tmp;
    if (!r) { tmp.resize((size_t)n); r = tmp.data(); }
    int pos = 0;
    for (const auto meta : midi) {
        int at = juce::jlimit(0, n, meta.samplePosition);
        if (at > pos) { ks_render(engine, l + pos, r + pos, at - pos); pos = at; }
        handleMidi(meta.getMessage());
    }
    if (pos < n) ks_render(engine, l + pos, r + pos, n - pos);
    for (int c = 2; c < buffer.getNumChannels(); c++) buffer.clear(c, 0, n);
    int a, b;
    bool sounding = ks_notes(engine, &a, &b) != 0;
    note1.store(sounding ? a : -1);
    note2.store(sounding ? b : -1);
    envF.store(ks_env(engine, 0)); envA.store(ks_env(engine, 1));
    lfo1.store(ks_lfo(engine, 0)); lfo2.store(ks_lfo(engine, 1));
    seqLen.store(ks_seq_length(engine)); seqPos.store(ks_seq_pos(engine));
    int w = scopeW.load();
    for (int i = 0; i < n; i++) { scope[w] = l[i]; w = (w + 1) & (SCOPE - 1); }
    scopeW.store(w);
}

/* -------------------------------------------------------------------------------- programs --- */
static bool keptOnProgramChange(int i) { return i == P_QUALITY || i == P_VOLUME; }   /* (settings, not sound) */

void KsProcessor::setCurrentProgram(int index)
{
    if (index < 0 || index >= getNumPrograms()) return;
    program = index;
    std::vector<float> v((size_t)KS_NPARAM);
    if (index < KS_NPRESETS) ks_preset_values(index, v.data());
    else v = userPresets[(size_t)(index - KS_NPRESETS)].v;
    for (int i = 0; i < KS_NPARAM; i++) {
        if (keptOnProgramChange(i)) continue;
        auto *p = params[(size_t)i];
        p->setValueNotifyingHost(p->convertTo0to1(v[(size_t)i]));
    }
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

const juce::String KsProcessor::getProgramName(int index)
{
    if (index >= 0 && index < KS_NPRESETS) return KS_PRESETS[index].name;
    if (index >= KS_NPRESETS && index < getNumPrograms()) return userPresets[(size_t)(index - KS_NPRESETS)].name;
    return {};
}

juce::File KsProcessor::presetFolder()
{
    return userFolder().getChildFile("Presets");
}

void KsProcessor::loadUserPresets()
{
    userPresets.clear();
    auto files = presetFolder().findChildFiles(juce::File::findFiles, false, "*.k37");
    files.sort();
    float def[KS_NPARAM];
    ks_preset_values(0, def);
    for (auto &f : files)
        if (auto xml = juce::XmlDocument::parse(f)) {
            if (!xml->hasTagName("K37PRESET")) continue;
            UserPreset u;
            u.name = xml->getStringAttribute("name", f.getFileNameWithoutExtension());
            u.v.resize((size_t)KS_NPARAM);
            for (int i = 0; i < KS_NPARAM; i++)
                u.v[(size_t)i] = juce::jlimit(0.0f, ks_param_max(i), (float)xml->getDoubleAttribute("p" + juce::String(i), def[i]));
            userPresets.push_back(std::move(u));
        }
}

int KsProcessor::savePreset(const juce::String &name)
{
    auto clean = name.trim().toUpperCase().substring(0, 20);
    if (clean.isEmpty()) return -1;
    juce::XmlElement xml("K37PRESET");
    xml.setAttribute("name", clean);
    xml.setAttribute("version", 1);
    for (int i = 0; i < KS_NPARAM; i++) xml.setAttribute("p" + juce::String(i), (double)value(i));
    auto folder = presetFolder();
    folder.createDirectory();
    if (!xml.writeTo(folder.getChildFile(juce::File::createLegalFileName(clean) + ".k37"))) return -1;
    loadUserPresets();
    for (size_t i = 0; i < userPresets.size(); i++)
        if (userPresets[i].name == clean) {
            program = KS_NPRESETS + (int)i;
            updateHostDisplay(ChangeDetails().withProgramChanged(true));
            return program;
        }
    return -1;
}

/* ----------------------------------------------------------------------------------- state --- */
void KsProcessor::getStateInformation(juce::MemoryBlock &dest)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("program", program);
    xml->setAttribute("uiScale", (double)uiScale.load());
    {
        const juce::ScopedLock sl(stateLock);
        int n = ks_seq_length(engine);
        xml->setAttribute("seq", juce::Base64::toBase64(ks_seq_steps(engine), sizeof(ks_step_t) * (size_t)n));
    }
    copyXmlToBinary(*xml, dest);
}

void KsProcessor::setStateInformation(const void *data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (!xml || !xml->hasTagName(apvts.state.getType())) return;
    program = juce::jlimit(0, getNumPrograms() - 1, xml->getIntAttribute("program", 0));
    {
        double v = xml->getDoubleAttribute("uiScale", (double)lastScale());
        uiScale.store(v > 0.0 ? (float)juce::jlimit(0.4, 1.5, v) : -1.0f);   /* (-1: never set) */
    }
    juce::MemoryOutputStream blob;
    if (juce::Base64::convertFromBase64(blob, xml->getStringAttribute("seq"))) {
        const juce::ScopedLock sl(stateLock);
        ks_seq_set(engine, (const ks_step_t *)blob.getData(), (int)(blob.getDataSize() / sizeof(ks_step_t)));
    }
    apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor *KsProcessor::createEditor() { return new KsEditor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new KsProcessor(); }
