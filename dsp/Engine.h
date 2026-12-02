/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP); DSP from KONSEQUENT 73 by swtdr34mz */
// POLY: each note goes to the next of 4 to 24 whole mono voices, as in the unit's POLY chain.
// Each parameter holds the value that the unit stores (Params.h). Call every function from the audio thread.
#pragma once
#include "Params.h"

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
    void bend(float v);                              // -1..1
    void modWheel(float v);                          // 0..1
    void sustain(bool on);
    // Applies a MIDI CC: the chart (CC_MAP, 14 bits for CCs 1-31), the mod wheel, sustain and all notes off.
    // Returns the parameter that it sets, or -1.
    int controller(int cc, int value);
    void allOff();                                   // releases every note
    void panic();                                    // silences every voice at once
    // ppq: the host's position in quarter notes.
    void host(bool playing, double ppq, double bpm);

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
    };
    struct Voice {
        int note = 60, velocity = 0;
        int uniSlot = 0, uniCount = 1;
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
        float ph1 = 0.0f, ph2 = 0.0f, edge1 = 0.0f, edge2 = 0.0f, coupling = 0.0f, osc2Out = 0.0f;
        float pink[7] = {};
        float y[4] = {}, ty[4] = {}, fbz = 0.0f;     // the ladder filter
        HalfBand hb[2];
        float dcx = 0.0f, dcy = 0.0f;
        float hpfIc1 = 0.0f, hpfIc2 = 0.0f;          // 12 dB/oct Butterworth SVF HPF
    };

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
    int arpIndex = -1, arpDirection = 1, arpVoice = -1;
    long arpStep = 0;
    double arpPpq = 0.0, arpGateOff = 0.0;
    bool arpDone = false, arpRuns = false;
    int chunkPos = 0;
};
} // namespace sp
