/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP); DSP from KONSEQUENT 73 by swtdr34mz */
// POLY: each note goes to the next of 4 to 24 whole mono voices, as in the unit's POLY chain.
// Each parameter holds the value that the unit stores (Params.h). Call every function from the audio thread.
#pragma once
#include "Params.h"
#include "AnalogUnison.h"

namespace sp
{
class Engine
{
public:
    Engine();
    void prepare(double sampleRate);
    void setParam(int p, int v);
    void setPatch(const Program &p);
    int param(int p) const;

    void noteOn(int note, int velocity);             // velocity 1..127
    void noteOff(int note);
    void noteOnMpe(int note, int velocity, int channel);
    void noteOffMpe(int note, int channel);
    void bend(float v);                              // -1..1
    void modWheel(float v);                          // 0..1
    void channelPressure(float v);                   // 0..1
    void polyPressure(int note, float v);            // 0..1
    void mpePitchBend(int channel, float v);         // -1..1
    void mpeSlide(int channel, float v);             // 0..1
    void mpePressure(int channel, float v);          // 0..1
    void setMpeConfig(bool enabled, int pbSemis) { mpeEnabled = enabled; mpePbRange = pbSemis > 0 ? pbSemis : 48; }
    void sustain(bool on);
    void resetControllers();
    static int controllerParamForCc(int cc);
    // Applies a MIDI CC: the chart (CC_MAP, 14 bits for CCs 1-31), the mod wheel, sustain and all notes off.
    // Returns the parameter that it sets, or -1.
    int controller(int cc, int value);
    void allOff();                                   // releases every note
    void panic();                                    // silences every voice at once
    // ppq: the host's position in quarter notes.
    void host(bool playing, double ppq, double bpm);

    void setAnalogUnison(int model, float vintage, float body);
    void setVintageDriftScale(float s) { vintageDriftScale = s < 0.0f ? 0.0f : (s > 2.0f ? 2.0f : s); }
    void setStereoVoiceSpread(float s) { stereoVoiceSpread = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s); }
    void setBendRangeOverride(int semis) { bendRangeOverride = semis < 0 ? 0 : (semis > 48 ? 48 : semis); }
    void setPolyLimitOverride(int lim) { polyLimitOverride = lim < 0 ? 0 : (lim > MAX_VOICES ? MAX_VOICES : lim); }
    void setQualityOverride(int q) { qualityOverride = q; } // -1 = APVTS, 0 = 1x, 1 = 2x, 2 = 4x
    void setMicrotuning(const float *cents128, float masterCents, bool custom);

    struct MidiOutEvent {
        uint8_t status = 0, d1 = 0, d2 = 0;
        int sampleOffset = 0;
    };
    static constexpr int MAX_MIDI_OUT = 128;
    int drainMidiOut(MidiOutEvent *dst, int maxCount);

    // ext: the mono external input into the filter, or nullptr.
    void render(float *L, float *R, const float *ext, int n);

    int voicesSounding() const;
    float lfoValue() const;                          // -1..1, voice 1's LFO
    float envValue(int which) const;                 // 0 the filter EG, 1 the volume EG (voice 1), 0..1
    bool arpRunning() const;

private:
    static constexpr int MAX_VOICES = 24;
    static constexpr int VOICE_POOL = 96;
    static constexpr int NKEYS = 128;
    enum Stage { ST_IDLE, ST_ATTACK, ST_DECAY, ST_SUSTAIN, ST_RELEASE };
    struct Env {
        int stage = ST_IDLE;
        float level = 0.0f;
    };
    struct HalfBand {
        float x[10] = {}, y[10] = {};
    };
    struct Key {
        int note, velocity;
        bool sustained;                              // released while the sustain pedal is down
        int channel = 0;                             // the MPE member channel, or 0
    };
    struct Voice {
        int note = 60, velocity = 0;
        int mpeChannel = 0;
        float polyPress = 0.0f;
        int uniSlot = 0, uniCount = 1;
        bool oscStarted = false, retiring = false;
        float join = 1.0f;
        uint64_t idleSamples = 0;
        openam_unison::Body body;
        openam_unison::Transition transition;
        uint32_t groupId = 0;
        bool gate = false, running = false;
        float pitch = 60.0f;                         // after glide
        float vel = 0.0f;                            // 0..1, slewed
        Env env[2];                                  // the filter EG, the volume EG
        // render() sets these at each chunk and interpolates from the previous chunk's values.
        float pitch1 = 0.0f, pitch2 = 0.0f;
        float cutFrom = 0.0f, cutTo = 0.0f, egFrom = 0.0f, egTo = 0.0f, ampFrom = 0.0f, ampTo = 0.0f;
        float gainLFrom = 1.0f, gainLTo = 1.0f, gainRFrom = 1.0f, gainRTo = 1.0f;
        float lfoPhase = 0.0f, lfo = 0.0f, held = 0.0f; // held: the S-H value
        uint32_t seed = 1;
        float drift[2][2] = {};
        float ph1 = 0.0f, ph2 = 0.0f, edge1 = 0.0f, edge2 = 0.0f, coupling = 0.0f, osc2Out = 0.0f, syncBlep = 0.0f;
        bool syncSkipBlep = false;
        float pink[7] = {};
        float y[4] = {}, ty[4] = {}, fbz = 0.0f;     // the ladder filter
        HalfBand hb[2];
        float dcx = 0.0f, dcy = 0.0f;
        float hpfIc1 = 0.0f, hpfIc2 = 0.0f;          // 12 dB/oct Butterworth SVF HPF
    };

    openam_unison::Settings unison;
    openam_unison::SumStage sumStage;
    void assignUnison(int count, const int *indices, int note, bool legato, int keep = 0);
    void play(Voice &v, int note, int velocity, bool legato, int gateMode);
    void release(int note);
    void monoFollow(bool legato);
    bool isMonoMode() const;
    int polyUnisonMaxNotes() const;
    int countGatedGroups() const;
    uint32_t oldestGroup(bool gatedOnly) const;
    void stealGroup(uint32_t gid, bool recordStolen, int *slots, bool *wasGated, int &found, int needed);
    uint32_t startPolyUnisonNote(int note, int velocity, bool legato, int gateMode);
    void startMonoUnisonStack(int note, int velocity, bool legato, int gateMode);
    void resizeMonoUnison(int newU);
    void releaseGroup(uint32_t gid);

    float sampleRate = 44100.0f;
    int P[NPARAM];
    float knob[NPATCH];                              // P, smoothed
    float hpfSmooth = 0.0f, unisonDetuneSmooth = 11.0f, unisonSpreadSmooth = 0.0f;
    bool hpfActive = false;
    float hpfA1 = 0.0f, hpfA2 = 0.0f, hpfA3 = 0.0f, hpfMix = 0.0f;
    Voice voices[VOICE_POOL];
    Key keys[NKEYS];                                 // in the order played
    int nkeys = 0;
    int stolen[NKEYS];                               // POLY: held keys without a voice, the latest last
    int nstolen = 0;
    Key arpNotes[NKEYS];                             // in the order played
    int narp = 0;
    bool sustainOn = false;
    int nextVoice = 0;
    uint32_t nextGroupId = 0, arpGroup = 0;
    float bendAmount = 0.0f, wheel = 0.0f;
    int wheelMsb = 0;
    int knobMsb[32] = {};
    bool hostPlaying = false;
    double hostPpq = 0.0, hostBpm = 0.0, hostSamples = 0.0;
    float lfoStep = 0.0f;                            // the LFO's phase step per sample
    int arpIndex = -1, arpDirection = 1, arpVoice = -1, arpNoteOut = -1;
    long arpStep = 0;
    double arpPpq = 0.0, arpGateOff = 0.0;
    bool arpDone = false, arpRuns = false;
    int chunkPos = 0;

    float vintageDriftScale = 1.0f;
    float stereoVoiceSpread = 0.0f;
    int bendRangeOverride = 0;
    int polyLimitOverride = 0;
    int qualityOverride = -1;
    float masterTuneCents = 0.0f;
    bool useCustomTuning = false;
    float tuningCents[128] = {};
    float chanPressure = 0.0f;
    bool mpeEnabled = false;
    int mpePbRange = 48;
    int pendingMpeChannel = 0;
    float mpeBend[17] = {};
    float mpeSlideCh[17] = {};
    float mpePressCh[17] = {};
    MidiOutEvent midiOutBuf[MAX_MIDI_OUT] = {};
    int midiOutCount = 0;
    void pushMidiOut(uint8_t status, uint8_t d1, uint8_t d2, int sampleOffset)
    {
        if (midiOutCount < MAX_MIDI_OUT)
            midiOutBuf[midiOutCount++] = {status, d1, d2, sampleOffset};
    }
    int effectivePolyVoices() const
    {
        const int base = POLY_VOICES[P[P_VOICES]];
        if (polyLimitOverride > 0 && polyLimitOverride < base)
            return polyLimitOverride;
        return base;
    }
    float tuneOffsetSemis(float midiNote) const;
};
} // namespace sp
