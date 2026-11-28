// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 swtdr34mz (KONSEQUENT 37)
//
// KONSEQUENT 37 for the MPC: the same engine as the VST3 (dsp/), hosted by the MPC Plugin SDK's framework
// (mpc_plugin.h). mpc/build.py copies the engine beside this file (its C as C++) and generates params_data.cpp.
//
// Parameters (their ids never change; new ones only at the end):
//   0        VOLUME (the host nudges parameter 0 on every prepare: harmless, it glides)
//   1..      every other parameter of the engine, in the engine's order (dsp/konsequent.h), ids "p<engine index>"
//   then     INIT (a press: the INIT sound; QUALITY and VOLUME stay), REST, TIE, CLEAR (presses: the sequencer's,
//            while PATTERN is on REC), SEQ STEP (shown: the step the sequencer plays, 1..64, or 0) and SEQ LEN (shown:
//            the sequence's length, 0..64)
//
// The sequence goes with the project (the framework's extra state). MIDI in: notes and velocity, pitch bend, channel
// and poly pressure, CC 1 mod wheel, CC 64 sustain, CC 120 / 123 all off, CC 121 reset controllers. Tempo and
// position: the MPC's (the arpeggiator, the synced LFOs and envelopes).

#include "mpc_plugin.h"

extern "C" {
#include "konsequent.h"
#include "presets.h"
}

#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

inline int mpcIndex(int p) { return p == P_VOLUME ? 0 : p < P_VOLUME ? p + 1 : p; }
inline int engineIndex(int i) { return i == 0 ? P_VOLUME : i <= P_VOLUME ? i - 1 : i; }
constexpr int kInit = KS_NPARAM, kRest = KS_NPARAM + 1, kTie = KS_NPARAM + 2, kClear = KS_NPARAM + 3,
              kSeqStep = KS_NPARAM + 4, kSeqLen = KS_NPARAM + 5, kNumParams = KS_NPARAM + 6;

class KonsequentMpc : public mpc::Plugin
{
public:
    KonsequentMpc() : mpc::Plugin(makeInfo())
    {
        for (int i = 0; i < KS_NPARAM; i++) {
            int p = engineIndex(i);
            const ks_param_t *d = ks_param_info(p);
            char name[32];
            ks_param_short(p, name, (int)sizeof name);
            std::string id = p == P_VOLUME ? std::string("vol") : "p" + std::to_string(p);
            float def = defaultOf(p);
            if (d->kind == PK_CHOICE) {
                std::vector<std::string> ch;
                for (int k = 0; k < d->count; k++) ch.push_back(d->choice[k]);
                addParam(mpc::choiceParam(id.c_str(), name, ch, (int)def));
            } else if (d->kind == PK_SWITCH) {
                addParam(mpc::boolParam(id.c_str(), name, def > 0.5f));
            } else {
                addParam(mpc::floatParam(id.c_str(), name, 0.0f, 1.0f, def, "", 2));
            }
        }
        addParam(mpc::boolParam("init", "Init", false));
        addParam(mpc::boolParam("rest", "Rest", false));
        addParam(mpc::boolParam("tie", "Tie", false));
        addParam(mpc::boolParam("clear", "Clear", false));
        addParam(mpc::intParam("seqstep", "Seq Step", 0, KS_SEQ_MAX, 0));
        addParam(mpc::intParam("seqlen", "Seq Len", 0, KS_SEQ_MAX, 0));

        /* the factory sounds as the MPC's programs (QUALITY and VOLUME as they start) */
        for (int k = 0; k < KS_NPRESETS; k++) {
            float v[KS_NPARAM];
            ks_preset_values(k, v);
            std::vector<float> pv((size_t)kNumParams, 0.0f);
            for (int p = 0; p < KS_NPARAM; p++) pv[(size_t)mpcIndex(p)] = keptOnProgram(p) ? defaultOf(p) : v[p];
            addProgram(KS_PRESETS[k].name, pv);
        }
        engine = ks_new(44100.0f);
        rate = 44100.0;
        for (int p = 0; p < KS_NPARAM; p++) sent[p] = -1.0f;
    }
    ~KonsequentMpc() override { ks_free(engine); }

    /* the presses: the action now (the sequencer's on the audio thread), the key back to off in the next block */
    void parameterChanged(int index, float plain) override
    {
        if (plain < 0.5f || busy) return;
        if (index == kRest) restRequest.store(true);
        else if (index == kTie) tieRequest.store(true);
        else if (index == kClear) clearRequest.store(true);
        else if (index == kInit) {
            busy = true;
            float v[KS_NPARAM];
            ks_preset_values(0, v);
            for (int p = 0; p < KS_NPARAM; p++)
                if (!keptOnProgram(p)) setAndTell(mpcIndex(p), v[p]);
            busy = false;
        }
    }

    void prepare(double sampleRate, int) override
    {
        if (sampleRate != rate) {
            ks_set_rate(engine, (float)sampleRate);
            rate = sampleRate;
        }
        for (int p = 0; p < KS_NPARAM; p++) sent[p] = -1.0f;
    }

    void reset() override
    {
        ks_all_off(engine);
        if (stagedReady.exchange(false))
            ks_seq_set(engine, (const ks_step_t *)staged.data(), (int)(staged.size() / sizeof(ks_step_t)));
        for (int p = 0; p < KS_NPARAM; p++) sent[p] = -1.0f;
    }

    void process(mpc::ProcessContext &ctx) override
    {
        const int n = ctx.numFrames;
        float *L = ctx.outputs[0], *R = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        for (int p = 0; p < KS_NPARAM; p++) {
            float v = get(mpcIndex(p));
            if (v != sent[p]) { ks_param(engine, p, v); sent[p] = v; }
        }
        if (restRequest.exchange(false)) ks_seq_rest(engine);
        if (tieRequest.exchange(false)) ks_seq_tie(engine);
        if (clearRequest.exchange(false)) ks_seq_clear(engine);
        for (int k : { kInit, kRest, kTie, kClear })
            if (getBool(k)) { busy = true; set(k, 0.0f); busy = false; notifyHostParameterChanged(k); }
        const auto &t = ctx.transport;
        ks_transport(engine, t.valid && t.tempoValid ? (float)t.bpm : 120.0f, t.valid && t.ppqValid ? t.ppqPos : 0.0,
                     t.valid && t.playing && t.ppqValid ? 1 : 0);
        int done = 0;
        for (int i = 0; i < ctx.numMidiEvents; i++) {
            const mpc::MidiEvent &e = ctx.midi[i];
            int at = mpc::clamp(e.sampleOffset, 0, n);
            if (at > done) { render(L, R, done, at - done); done = at; }
            midi(e);
        }
        if (n > done) render(L, R, done, n - done);
        /* the sequencer's step and length, for the ARP page (told only when they change) */
        int pos = ks_seq_pos(engine), len = ks_seq_length(engine);
        float st = pos < 0 ? 0.0f : (float)(pos + 1), ln = (float)len;
        if (get(kSeqStep) != st) { busy = true; set(kSeqStep, st); busy = false; notifyHostParameterChanged(kSeqStep); }
        if (get(kSeqLen) != ln) { busy = true; set(kSeqLen, ln); busy = false; notifyHostParameterChanged(kSeqLen); }
    }

    bool formatValue(int index, float plain, std::string &out) override
    {
        if (index >= KS_NPARAM) return false;
        char t[32];
        ks_value_text(engineIndex(index), plain, t, (int)sizeof t);
        out = t;
        return true;
    }

    void saveExtraState(std::vector<uint8_t> &out) override
    {
        int n = ks_seq_length(engine);
        out.resize(sizeof(ks_step_t) * (size_t)n);
        if (n) std::memcpy(out.data(), ks_seq_steps(engine), out.size());
    }
    void loadExtraState(const uint8_t *data, size_t size) override
    {
        staged.assign(data, data + size);  /* (swapped in by reset(), on the audio thread) */
        stagedReady.store(true);
    }

private:
    static float defaultOf(int p)
    {
        if (p == P_QUALITY) {
#if defined(__arm__)                     /* the 32-bit MPCs: ECO to start with */
            return (float)Q_ECO;
#else
            return (float)Q_HIGH;
#endif
        }
        return ks_param_info(p)->def;
    }
    static bool keptOnProgram(int p) { return p == P_QUALITY || p == P_VOLUME; }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "KONSEQUENT 37";
        i.vendor = "swtdr34mz";
        i.uniqueId = MPC_FOURCC('K', '3', '7', 'x');
        i.version = 1000;
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 44100 * 10;
        return i;
    }

    void setAndTell(int i, float plain) { set(i, plain); notifyHostParameterChanged(i); }

    void render(float *L, float *R, int at, int count)
    {
        if (R == L) {
            float tmp[256];
            while (count > 0) {
                int m = count < 256 ? count : 256;
                ks_render(engine, L + at, tmp, m);
                at += m; count -= m;
            }
            return;
        }
        ks_render(engine, L + at, R + at, count);
    }

    void midi(const mpc::MidiEvent &e)
    {
        const uint8_t st = e.status();
        if (e.isNoteOn()) ks_note_on(engine, e.note(), (float)e.velocity() / 127.0f);
        else if (e.isNoteOff()) ks_note_off(engine, e.note());
        else if (e.isPitchBend()) ks_bend(engine, (float)e.pitchBend() / 8192.0f);
        else if (st == 0xA0) ks_pressure(engine, (float)e.data[2] / 127.0f);
        else if (e.isAftertouch()) ks_pressure(engine, (float)e.data[1] / 127.0f);
        else if (e.isController()) {
            int cc = e.controller(), v = e.controllerValue();
            if (cc == 1) ks_modwheel(engine, (float)v / 127.0f);
            else if (cc == 64) ks_sustain(engine, v >= 64);
            else if (cc == 120 || cc == 123) ks_all_off(engine);
            else if (cc == 121) { ks_bend(engine, 0); ks_modwheel(engine, 0); ks_sustain(engine, 0); ks_pressure(engine, 0); }
        }
    }

    ks_t *engine = nullptr;
    double rate = 0.0;
    float sent[KS_NPARAM];
    bool busy = false;
    std::atomic<bool> restRequest{false}, tieRequest{false}, clearRequest{false}, stagedReady{false};
    std::vector<uint8_t> staged;
};

} // namespace

MPC_PLUGIN_ENTRY(KonsequentMpc)
