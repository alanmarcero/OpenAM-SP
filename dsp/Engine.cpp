/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP); DSP from KONSEQUENT 73 by swtdr34mz */
#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace sp
{
namespace
{
// The control rate. Chunks continue across render calls, so the block size does not change the sound.
constexpr int CHUNK = 16;
constexpr int MAX_OS = 4;
constexpr float TWO_PI = 6.28318531f;
constexpr long NO_STEP = std::numeric_limits<long>::min();
constexpr float OUTPUT_GAIN = 1.6f;
// estimate: the drift in semitones per unit of smoothed noise (about 2 cents)
constexpr float DRIFT = 2.0f;
// estimate: OVERLOAD's drive into the mixer's limiter
constexpr float PRE_DRIVE = 3.0f;
// The half-band decimators (polyphase IIR, Laurent de Soras' design): HB_4 takes 4x to 2x, HB_2 takes 2x to 1x.
const float HB_2[10] = {0.035572986325f, 0.132792135946f, 0.268223042129f, 0.415490782908f, 0.554392021337f,
                        0.674172987728f, 0.772192382352f, 0.850958174092f, 0.915586680728f, 0.972370292771f};
const float HB_4[5] = {0.043751628948f, 0.165966743828f, 0.346406252508f, 0.569034401011f, 0.837719989175f};
const float *const HB_COEFS[2] = {HB_2, HB_4};
const int HB_TAPS[2] = {10, 5};
const int BEND_SEMITONES[7] = {0, 2, 3, 4, 5, 7, 12};
// estimate: each destination's full depth: semitones for PITCH and OSC 2, octaves for FILTER, WAVE's knob range
const float MOD_DEPTH[NMODDST] = {12.0f, 5.0f, 1.0f, 12.0f};
// The unit's CALIBRATION preset is a square wave at WAVE 2880 (docs/SYSEX.md).
constexpr float SQUARE_WAVE = 2880.0f / 4095.0f;
} // namespace

// A tanh approximation that reaches +-1 at |x| = 3.
static inline float tanhApprox(float x)
{
    const float c = std::clamp(x, -3.0f, 3.0f);
    return c * (27.0f + c * c) / (27.0f + 9.0f * c * c);
}

static inline float polyBlep(float t, float dt)
{
    if (t < dt) {
        const float x = t / dt;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - dt) {
        const float x = (t - 1.0f) / dt;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

static inline float polyBlamp(float t, float dt)
{
    if (t < dt) {
        const float x = t / dt - 1.0f;
        return -x * x * x / 3.0f;
    }
    if (t > 1.0f - dt) {
        const float x = (t - 1.0f) / dt + 1.0f;
        return x * x * x / 3.0f;
    }
    return 0.0f;
}

// xorshift32, -1..1. Each voice keeps its own state, so no voice changes another voice's sound.
static inline float randomBipolar(uint32_t &s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (float)(s >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

// estimate: A4 = 440 Hz at 8'
static inline float noteHz(float note) { return 440.0f * std::exp2((note - 69.0f) / 12.0f); }

static inline float halfBandDown(float *x, float *y, const float *c, int taps, float in0, float in1)
{
    float chain[2] = {in1, in0};
    for (int i = 0; i < taps; i++) {
        float &s = chain[i & 1];
        const float out = (s - y[i]) * c[i] + x[i];
        x[i] = s;
        y[i] = out;
        s = out;
    }
    return 0.5f * (chain[0] + chain[1]);
}

// WAVE w morphs triangle (0), saw (1/3), square (SQUARE_WAVE) and a narrowing pulse.
// Wave modulation can close the pulse fully, and then the oscillator is silent.
static inline float morphWave(float ph, float dt, float w)
{
    // estimate: the pulse is 35% at CC 107 and 15% at CC 123, from one user's scope readings
    const float x = std::max(0.0f, (w - SQUARE_WAVE) / (1.0f - SQUARE_WAVE));
    const float pw = std::clamp(0.5f - x * (0.2385f + 0.1697f * x), 0.0f, 0.5f);
    const float ramp = 2.0f * ph - 1.0f - polyBlep(ph, dt);
    // An analog ramp's slight curve adds a little even-harmonic content.
    const float saw = ramp + 0.07f * (ramp * ramp - 0.3333f);
    const float fall = ph + 1.0f - pw - std::floor(ph + 1.0f - pw);
    const float square = (ph < pw ? 1.0f : -1.0f) + polyBlep(ph, dt) - polyBlep(fall, dt) - (2.0f * pw - 1.0f);
    const float half = ph + 0.5f - std::floor(ph + 0.5f);
    const float tri = 1.0f - 4.0f * std::fabs(ph - 0.5f) + 4.0f * dt * (polyBlamp(ph, dt) - polyBlamp(half, dt));
    if (w < 1.0f / 3.0f) return tri + (saw - tri) * 3.0f * w;
    if (w < SQUARE_WAVE) return saw + (0.85f * square - saw) * (w - 1.0f / 3.0f) / (SQUARE_WAVE - 1.0f / 3.0f);
    return 0.85f * square;
}

Engine::Engine()
{
    for (int p = 0; p < NPARAM; p++) P[p] = PARAMS[p].def;
    prepare(44100.0);
}

void Engine::prepare(double sr)
{
    sampleRate = (float)sr;
    std::copy(P, P + NPATCH, knob);
    chunkPos = 0;
    panic();
}

void Engine::setParam(int p, int v)
{
    const int value = std::clamp(v, PARAMS[p].lo, PARAMS[p].hi);
    if (value == P[p]) return;
    P[p] = value;
    if (p == P_VOICES) allOff();
    // The decimators' state belongs to the old oversampling factor.
    if (p == P_QUALITY)
        for (Voice &voice : voices) voice.hb[0] = voice.hb[1] = HalfBand();
    // LATCH off: the arpeggio keeps only the keys still held.
    if (p == P_ARP_LATCH && !value) narp = (int)(std::copy(keys, keys + nkeys, arpNotes) - arpNotes);
    if (p != P_ARP_ON) return;

    for (Voice &voice : voices) voice.gate = false;
    nstolen = 0;
    arpVoice = -1;
    // ARP on: the pattern starts at once with the held keys.
    if (value) {
        narp = (int)(std::copy(keys, keys + nkeys, arpNotes) - arpNotes);
        arpStep = NO_STEP;
        return;
    }

    // ARP off: the keys still held sound again.
    if (POLY_VOICES[P[P_VOICES]] == 1) {
        monoFollow(false);
        return;
    }
    Key held[NKEYS];
    const int count = nkeys;
    std::copy(keys, keys + count, held);
    nkeys = 0;
    for (int i = 0; i < count; i++) {
        noteOn(held[i].note, held[i].velocity);
        keys[nkeys - 1].sustained = held[i].sustained;
    }
}

int Engine::param(int p) const { return P[p]; }

void Engine::play(Voice &v, int note, int velocity, bool legato, int gateMode)
{
    // GATE: LEG ON keeps the EGs through a legato note. LEG OFF restarts them at their level, EGR RESET at zero.
    const bool reset = gateMode == GT_EG_RESET;
    if (reset || !legato || gateMode == GT_LEGATO_OFF) {
        for (Env &e : v.env) {
            e.stage = ST_ATTACK;
            if (reset) e.level = 0.0f;
        }
    }
    // GLIDE LEGATO glides only from a key that is still held.
    if (!P[P_GLIDE_ON] || (P[P_GLIDE_LEGATO] && !legato)) v.pitch = (float)note;
    if (P[P_LFO_KB_TRIG] == LT_ON || (P[P_LFO_KB_TRIG] == LT_AUTO && !legato)) {
        v.lfoPhase = 0.0f;
        v.held = randomBipolar(v.seed);
    }
    v.note = note;
    v.velocity = velocity;
    v.gate = true;
}

// MONO: the voice plays the held key that the priority picks.
void Engine::monoFollow(bool legato)
{
    Voice &v = voices[0];
    if (nkeys == 0) {
        v.gate = false;
        return;
    }
    const int priority = P[P_KB_PRIORITY] == PR_GLOBAL ? P[P_PRIORITY_G] + PR_LOW : P[P_KB_PRIORITY];
    const auto lower = [](const Key &a, const Key &b) { return a.note < b.note; };
    const Key *pick = keys + nkeys - 1;
    if (priority == PR_LOW) pick = std::min_element(keys, keys + nkeys, lower);
    if (priority == PR_HIGH) pick = std::max_element(keys, keys + nkeys, lower);
    if (v.gate && v.note == pick->note) return;
    play(v, pick->note, pick->velocity, legato, P[P_GATE]);
}

void Engine::noteOn(int note, int velocity)
{
    // A held key struck again plays as a new note.
    release(note);
    const bool wasHeld = nkeys > 0;
    keys[nkeys++] = {note, velocity, false};

    if (P[P_ARP_ON]) {
        // LATCH: the first key after all keys are released starts a new list.
        if (P[P_ARP_LATCH] && !wasHeld) narp = 0;
        // The pattern starts at once, and ONCE plays its pass again.
        if (narp == 0 || arpDone) arpStep = NO_STEP;
        if (std::none_of(arpNotes, arpNotes + narp, [note](const Key &k) { return k.note == note; }))
            arpNotes[narp++] = keys[nkeys - 1];
        return;
    }
    if (POLY_VOICES[P[P_VOICES]] == 1) {
        monoFollow(wasHeld);
        return;
    }

    // POLY: if the next voice still holds a key, that key waits for a free voice.
    Voice &v = voices[nextVoice];
    nextVoice = (nextVoice + 1) % POLY_VOICES[P[P_VOICES]];
    if (v.gate) stolen[nstolen++] = v.note;
    play(v, note, velocity, v.gate, P[P_GATE]);
}

void Engine::noteOff(int note)
{
    Key *key = std::find_if(keys, keys + nkeys, [note](const Key &k) { return k.note == note; });
    if (key == keys + nkeys) return;
    if (sustainOn) {
        key->sustained = true;
        return;
    }
    release(note);
}

void Engine::release(int note)
{
    const auto isNote = [note](const Key &k) { return k.note == note; };
    const int held = nkeys;
    nkeys = (int)(std::remove_if(keys, keys + nkeys, isNote) - keys);
    if (nkeys == held) return;

    if (P[P_ARP_ON]) {
        if (!P[P_ARP_LATCH]) narp = (int)(std::remove_if(arpNotes, arpNotes + narp, isNote) - arpNotes);
        return;
    }
    if (POLY_VOICES[P[P_VOICES]] == 1) {
        monoFollow(true);
        return;
    }

    // POLY: a freed voice takes the key that lost its voice last.
    const int waiting = nstolen;
    nstolen = (int)(std::remove(stolen, stolen + nstolen, note) - stolen);
    if (nstolen < waiting) return;
    Voice *v = std::find_if(voices, voices + MAX_VOICES, [note](const Voice &x) { return x.gate && x.note == note; });
    if (v == voices + MAX_VOICES) return;
    if (nstolen == 0) {
        v->gate = false;
        return;
    }
    const int replay = stolen[--nstolen];
    const Key *key = std::find_if(keys, keys + nkeys, [replay](const Key &k) { return k.note == replay; });
    play(*v, replay, key->velocity, true, P[P_GATE]);
}

void Engine::sustain(bool on)
{
    sustainOn = on;
    if (on) return;
    for (int i = nkeys - 1; i >= 0; i--)
        if (keys[i].sustained) release(keys[i].note);
}

void Engine::bend(float v) { bendAmount = v; }

void Engine::modWheel(float v) { wheel = v; }

int Engine::controller(int cc, int value)
{
    if (cc == 1) {
        wheelMsb = value;
        wheel = (float)(value << 7 | value) / 16383.0f;
        return -1;
    }
    if (cc == 33) {
        wheel = (float)(wheelMsb << 7 | value) / 16383.0f;
        return -1;
    }
    if (cc == 64) {
        sustain(value >= 64);
        return -1;
    }
    if (cc >= 123) {
        allOff();
        return -1;
    }

    // CC n + 32 carries the LSB of the knob on CC n.
    const bool isLsb = cc >= 32 && cc < 64;
    const int knobCc = isLsb ? cc - 32 : cc;
    const CcDef *def = std::find_if(CC_MAP, CC_MAP + NPARAM, [knobCc](const CcDef &d) { return d.cc == knobCc; });
    if (def == CC_MAP + NPARAM) return -1;
    const int p = (int)(def - CC_MAP);
    if (def->steps) {
        const int step = (int)(std::upper_bound(def->steps, def->steps + def->nsteps, value) - def->steps) - 1;
        setParam(p, PARAMS[p].lo + step);
        return p;
    }
    if (isLsb) {
        setParam(p, (knobMsb[knobCc] << 7 | value) >> 2);
        return p;
    }
    knobMsb[cc] = value;
    setParam(p, value << 5 | value >> 2);
    return p;
}

void Engine::allOff()
{
    nkeys = nstolen = narp = 0;
    nextVoice = 0;
    arpVoice = -1;
    for (Voice &v : voices) v.gate = false;
}

void Engine::panic()
{
    allOff();
    // Each voice has its own seed and LFO phase, so the POLY voices do not move together.
    for (int i = 0; i < MAX_VOICES; i++) {
        voices[i] = Voice();
        voices[i].seed = 0x2545F491u + 0x9E3779B9u * (uint32_t)i;
        voices[i].lfoPhase = std::fmod(0.618034f * (float)i, 1.0f);
    }
}

void Engine::host(bool playing, double ppq, double bpm)
{
    hostPlaying = playing;
    hostPpq = ppq;
    hostBpm = bpm;
    hostSamples = 0.0;
}

void Engine::render(float *L, float *R, const float *ext, int n)
{
    for (int done = 0; done < n;) {
        if (chunkPos == 0) {
            const float chunkSeconds = (float)CHUNK / sampleRate;

            // KONSEQUENT 73 smooths the knobs over 4 ms, so a CC's step does not click.
            const float smooth = 1.0f - std::exp(-chunkSeconds / 0.004f);
            for (int p = 0; p < NPATCH; p++) knob[p] += ((float)P[p] - knob[p]) * smooth;

            // ARP: INT runs at TEMPO. MIDI follows the host and runs only while the host plays.
            const double ppq = hostPpq + hostSamples * hostBpm / 60.0 / sampleRate;
            const int clock = P[P_ARP_CLOCK] == AC_GLOBAL ? P[P_ARP_CLOCK_G] : P[P_ARP_CLOCK];
            const bool hostClock = clock == AC_MIDI;
            if (P[P_ARP_ON] && arpStep == NO_STEP) {
                arpPpq = 0.0;
                arpIndex = -1;
                arpDirection = 1;
                arpDone = false;
            }
            arpRuns = P[P_ARP_ON] && narp > 0 && !arpDone && (!hostClock || hostPlaying);
            if (P[P_ARP_ON] && !arpRuns) {
                for (Voice &v : voices) v.gate = false;
                arpVoice = -1;
            }
            const int gateLength = P[P_ARP_GATE] == AG_GLOBAL ? P[P_ARP_GATE_G] : P[P_ARP_GATE];
            const double stepBeats = DIV_BEATS[P[P_ARP_DIV] == NDIV ? P[P_ARP_DIV_G] : P[P_ARP_DIV]];
            const double arpAt = hostClock ? ppq : arpPpq;
            const long step = (long)std::floor(arpAt / stepBeats);
            if (arpRuns && step != arpStep) {
                arpStep = step;
                // The notes, sorted for UP and DN, repeat across OCTAVES extra octaves.
                Key order[NKEYS];
                std::copy(arpNotes, arpNotes + narp, order);
                if (P[P_ARP_PATTERN] != AP_ORDER)
                    std::sort(order, order + narp, [](const Key &a, const Key &b) { return a.note < b.note; });
                const int total = narp * (std::abs(P[P_ARP_OCTAVES]) + 1);
                const int mode = P[P_ARP_MODE];
                // BACK/FORTH turns at the ends and does not play an end note twice.
                const int next = arpIndex + arpDirection;
                if (mode == AM_BACK_FORTH && (next < 0 || next >= total)) arpDirection = -arpDirection;
                arpIndex += mode == AM_BACK_FORTH ? arpDirection : 1;
                if (mode == AM_LOOP) arpIndex %= total;
                if (mode == AM_BACK_FORTH) arpIndex = std::clamp(arpIndex, 0, total - 1);
                arpDone = arpIndex >= total;
                // At 100% the gate ends just before the next step, so the next note starts the EGs again.
                if (gateLength == AG_100 && arpVoice >= 0) voices[arpVoice].gate = false;
                if (!arpDone) {
                    const int at = P[P_ARP_PATTERN] == AP_DOWN ? total - 1 - arpIndex : arpIndex;
                    const Key &key = order[at % narp];
                    const int octave = (P[P_ARP_OCTAVES] < 0 ? -12 : 12) * (at / narp);
                    // Past 100% the gate stays on, so only the pitch steps.
                    const int gateMode = gateLength == AG_OVER_100 ? GT_LEGATO_ON : P[P_GATE];
                    Voice &v = voices[nextVoice];
                    arpVoice = nextVoice;
                    nextVoice = (nextVoice + 1) % POLY_VOICES[P[P_VOICES]];
                    play(v, std::clamp(key.note + octave, 0, 127), key.velocity, v.gate, gateMode);
                    arpGateOff = arpAt + 0.5 * stepBeats;
                }
            }
            if (arpRuns && gateLength == AG_50 && arpVoice >= 0 && arpAt >= arpGateOff) {
                voices[arpVoice].gate = false;
                arpVoice = -1;
            }
            if (!hostClock) arpPpq += (double)P[P_TEMPO] / 60.0 * chunkSeconds;

            // LFO SYNC: a higher MOD RATE picks a shorter division. The LFO locks to the host while it plays.
            const int division = NDIV - 1 - (int)std::lround(knob[P_MOD_RATE] / 4095.0f * (float)(NDIV - 1));
            const bool lfoLocked = P[P_LFO_SYNC] && hostPlaying;
            const double cycles = ppq / DIV_BEATS[division];
            float lfoRate = lfoHz((int)std::lround(knob[P_MOD_RATE]));
            if (P[P_LFO_SYNC]) lfoRate = (float)(hostBpm / 60.0 / DIV_BEATS[division]);
            lfoStep = lfoRate / sampleRate;

            const float glideCoef = 1.0f - std::exp(-chunkSeconds / glideSeconds(P[P_GLIDE_RATE]));
            // KONSEQUENT 73 slews the velocity over 3 ms, so a legato note's new velocity does not click.
            const float velCoef = 1.0f - std::exp(-chunkSeconds / 0.003f);
            const float bendRange = (float)BEND_SEMITONES[bendAmount < 0.0f ? P[P_PB_DOWN] : P[P_PB_UP]];
            const float transpose = 12.0f * (float)P[P_OCTAVE] + (float)P[P_FINE_TUNE] / 100.0f + bendAmount * bendRange;
            const float cutoff = std::log2(cutoffHz((int)std::lround(knob[P_CUTOFF])) / 20.0f);
            // estimate: KB AMOUNT at 100% tracks an octave per octave around note 60
            const float kbTrack = knob[P_KB_AMOUNT] / 4095.0f / 12.0f;
            // estimate: EG AMOUNT reaches +-5 octaves, and FILTER VELOCITY +-2 octaves at velocity 127
            const float egOctaves = (knob[P_EG_AMOUNT] - 2048.0f) / 2048.0f * 5.0f;
            const float velOctaves = (float)P[P_FLT_SENS] / 8.0f * 2.0f;
            const float osc2Offset = osc2Semitones(P[P_OSC2_FREQ]);
            // An analog oscillator's pitch drifts slowly, below 0.6 Hz.
            const float driftCoef = TWO_PI * 0.6f * chunkSeconds;
            for (Voice &v : voices) {
                if (lfoLocked) v.lfoPhase = (float)(cycles - std::floor(cycles));
                v.running = v.gate || v.env[1].stage != ST_IDLE;
                if (!v.running) continue;

                v.pitch += ((float)v.note - v.pitch) * glideCoef;
                v.vel += ((float)v.velocity / 127.0f - v.vel) * velCoef;
                for (int which = 0; which < 2; which++) {
                    Env &e = v.env[which];
                    const int attack = which ? P_VOL_A : P_FLT_A;
                    const float sustainLevel = knob[attack + 2] / 4095.0f;
                    const float knobRelease = egSeconds(P[attack + 3]);
                    // estimate: EGR RELEASE OFF releases in about 5 ms
                    const float releaseSeconds = P[P_EG_RELEASE] ? knobRelease : 0.005f;
                    if (!v.gate && e.stage != ST_IDLE) e.stage = ST_RELEASE;
                    switch (e.stage) {
                    case ST_ATTACK:
                        // estimate: an RC charge toward 1.35 reaches 1 at about the knob's time
                        e.level += (1.35f - e.level) * (1.0f - std::exp(-chunkSeconds / (0.72f * egSeconds(P[attack]))));
                        if (e.level >= 1.0f) {
                            e.level = 1.0f;
                            e.stage = ST_DECAY;
                        }
                        break;
                    case ST_DECAY:
                        e.level = sustainLevel +
                                  (e.level - sustainLevel) * std::exp(-chunkSeconds / (0.25f * egSeconds(P[attack + 1])));
                        if (std::fabs(e.level - sustainLevel) < 0.002f) e.stage = ST_SUSTAIN;
                        break;
                    case ST_SUSTAIN:
                        e.level = sustainLevel;
                        break;
                    case ST_RELEASE:
                        e.level *= std::exp(-chunkSeconds / (0.25f * releaseSeconds));
                        if (e.level < 0.0005f) {
                            e.level = 0.0f;
                            e.stage = ST_IDLE;
                        }
                        break;
                    default:
                        break;
                    }
                }
                for (auto &d : v.drift) {
                    d[0] += (randomBipolar(v.seed) - d[0]) * driftCoef;
                    d[1] += (d[0] - d[1]) * driftCoef;
                }

                const float key = v.pitch + transpose;
                v.pitch1 = key + 12.0f * (float)(P[P_OSC1_OCT] - OCT_8) + DRIFT * v.drift[0][1];
                v.pitch2 = key + 12.0f * (float)(P[P_OSC2_OCT] - OCT_8) + osc2Offset + DRIFT * v.drift[1][1];
                v.cutFrom = v.cutTo;
                v.egFrom = v.egTo;
                v.ampFrom = v.ampTo;
                v.egTo = v.env[0].level;
                v.cutTo = cutoff + kbTrack * (v.pitch + 12.0f * (float)P[P_OCTAVE] - 60.0f) + egOctaves * v.egTo +
                          velOctaves * v.vel;
                // estimate: VOLUME VELOCITY at 15 makes the gain follow the velocity fully
                v.ampTo = v.env[1].level * (1.0f - (float)P[P_VOL_SENS] / 15.0f * (1.0f - v.vel));
            }
        }

        const int len = std::min(n - done, CHUNK - chunkPos);
        // estimate: the oversampling factors
        const int os = P[P_QUALITY] ? 4 : 2;
        const float osr = sampleRate * (float)os;
        const float odt = 1.0f / osr;
        // The oscillators' edges are a little round. The mixer's coupling makes a square sag a little.
        const float edge = 1.0f - std::exp(-TWO_PI * 15000.0f * odt);
        const float couple = 1.0f - std::exp(-TWO_PI * 9.0f * odt);
        // The mod wheel scales MOD AMOUNT (estimate: a cubic curve). DESTINATION 2 adds the same depth.
        const float amount = knob[P_MOD_AMOUNT] / 4095.0f;
        const float depth = amount * amount * amount * wheel;
        float modDepth[NMODDST] = {};
        modDepth[P[P_MOD_DST]] += depth * MOD_DEPTH[P[P_MOD_DST]];
        if (P[P_MOD_DST2]) modDepth[P[P_MOD_DST2] - 1] += depth * MOD_DEPTH[P[P_MOD_DST2] - 1];
        const float osc2Depth = modDepth[MD_PITCH] + modDepth[MD_OSC2];
        const float wave1 = knob[P_OSC1_WAVE] / 4095.0f;
        const float wave2 = knob[P_OSC2_WAVE] / 4095.0f;
        // estimate: the LEVEL knobs' curve
        const float gain1 = std::pow(knob[P_OSC1_LEVEL] / 4095.0f, 1.5f);
        const float gain2 = std::pow(knob[P_OSC2_LEVEL] / 4095.0f, 1.5f);
        const bool sync = P[P_SYNC];
        // estimate: the filter self-oscillates from 80% of RESONANCE
        const float kres = 1.25f * knob[P_RESONANCE] / 4095.0f;
        const int poles = P[P_POLES];
        const float poleGain = (1.0f + 0.55f * kres) * (poles == 0 ? 0.85f : 1.0f);
        // After the filter, OVERLOAD mixes in MULTIDRIVE's OTA stage.
        // estimate: at 100% the OTA has the drive where MULTIDRIVE's hard stage starts
        const float overload = knob[P_OVERLOAD] / 4095.0f;
        const float preGain = 1.0f + PRE_DRIVE * overload;
        const float drive = 0.45f * overload;
        const float driveGain = 1.0f + 12.0f * drive * drive;
        const float bias = 0.2f * drive;
        const float biasOut = tanhApprox(bias);
        const float driveComp = std::pow(0.6f / tanhApprox(0.6f * driveGain), 1.4f);
        const int source = P[P_MOD_SRC];
        std::fill(L + done, L + done + len, 0.0f);
        for (Voice &v : voices) {
            for (int i = 0; i < len; i++) {
                // The LFO runs in every voice, sounding or not.
                v.lfoPhase += lfoStep;
                if (v.lfoPhase >= 1.0f) {
                    v.lfoPhase -= std::floor(v.lfoPhase);
                    v.held = randomBipolar(v.seed);
                }
                switch (source) {
                case MS_TRI: v.lfo = 1.0f - 4.0f * std::fabs(v.lfoPhase - 0.5f); break;
                case MS_SQR: v.lfo = v.lfoPhase < 0.5f ? 1.0f : -1.0f; break;
                // estimate: SAW falls and RAMP rises
                case MS_SAW: v.lfo = 1.0f - 2.0f * v.lfoPhase; break;
                case MS_RAMP: v.lfo = 2.0f * v.lfoPhase - 1.0f; break;
                default: v.lfo = v.held; break;
                }
                if (!v.running) continue;

                const float t = (float)(chunkPos + i + 1) / (float)CHUNK;
                float mod = v.lfo;
                if (source == MS_FILTER_EG && !P[P_MOD_SRC5]) mod = v.egFrom + (v.egTo - v.egFrom) * t;
                if (source == MS_OSC2) mod = v.osc2Out;
                if (source == MS_OSC2 && P[P_MOD_SRC6]) {
                    // Paul Kellet's filter turns white noise pink.
                    float *b = v.pink;
                    const float white = randomBipolar(v.seed);
                    b[0] = 0.99886f * b[0] + white * 0.0555179f;
                    b[1] = 0.99332f * b[1] + white * 0.0750759f;
                    b[2] = 0.96900f * b[2] + white * 0.1538520f;
                    b[3] = 0.86650f * b[3] + white * 0.3104856f;
                    b[4] = 0.55000f * b[4] + white * 0.5329522f;
                    b[5] = -0.7616f * b[5] - white * 0.0168980f;
                    mod = (b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + white * 0.5362f) * 0.2f;
                    b[6] = white * 0.115926f;
                }

                const float dt1 = std::clamp(noteHz(v.pitch1 + mod * modDepth[MD_PITCH]), 1.0f, 0.45f * osr) * odt;
                const float dt2 = std::clamp(noteHz(v.pitch2 + mod * osc2Depth), 1.0f, 0.45f * osr) * odt;
                const float w1 = std::max(0.0f, wave1 + mod * modDepth[MD_WAVE]);
                const float w2 = std::max(0.0f, wave2 + mod * modDepth[MD_WAVE]);
                const float octaves = v.cutFrom + (v.cutTo - v.cutFrom) * t + mod * modDepth[MD_FILTER];
                const float hz = std::clamp(20.0f * std::exp2(std::clamp(octaves, -1.0f, 10.2f)), 8.0f, 0.42f * osr);
                const float g = 1.0f - std::exp(-TWO_PI * hz * odt);
                const float input = ext ? ext[done + i] : 0.0f;
                float oversampled[MAX_OS];
                for (int s = 0; s < os; s++) {
                    v.edge1 += (morphWave(v.ph1, dt1, w1) - v.edge1) * edge;
                    v.edge2 += (morphWave(v.ph2, dt2, w2) - v.edge2) * edge;
                    v.ph1 += dt1;
                    v.ph2 += dt2;
                    const bool wrapped = v.ph1 >= 1.0f;
                    if (wrapped) v.ph1 -= 1.0f;
                    // SYNC restarts OSC 2 at the point within the sample where OSC 1 wrapped.
                    if (wrapped && sync) v.ph2 = v.ph1 / dt1 * dt2;
                    v.ph2 -= std::floor(v.ph2);

                    const float mixed = v.edge1 * gain1 + v.edge2 * gain2 + input;
                    v.coupling += (mixed - v.coupling) * couple;
                    // The mixer limits softly and a little asymmetrically. OVERLOAD drives the limiter harder.
                    const float limited = (tanhApprox((mixed - v.coupling) * 0.5f * preGain + 0.07f) - 0.069886f) * 2.0f;

                    // The ladder takes its feedback from the fourth stage, and POLES picks the output stage.
                    // Part of the input goes into the feedback and keeps some of the low end that resonance takes.
                    const float feedback = 0.5f * (v.y[3] + v.fbz);
                    v.fbz = v.y[3];
                    const float in = 0.36f * limited;
                    const float u = tanhApprox(in * (1.0f + 1.2f * kres) - 4.0f * kres * (feedback - 0.22f * in));
                    for (int k = 0; k < 4; k++) {
                        v.y[k] += g * ((k == 0 ? u : v.ty[k - 1]) - v.ty[k]);
                        v.ty[k] = tanhApprox(v.y[k]);
                    }
                    const float filtered = v.y[poles] * poleGain;
                    const float clipped = (tanhApprox(filtered * driveGain + bias) - biasOut) * driveComp;
                    oversampled[s] = filtered + (clipped - filtered) * overload;
                }
                v.osc2Out = v.edge2;
                for (int m = os, stage = os / 4; m > 1; m /= 2, stage--)
                    for (int j = 0; j < m / 2; j++)
                        oversampled[j] = halfBandDown(v.hb[stage].x, v.hb[stage].y, HB_COEFS[stage], HB_TAPS[stage],
                                                      oversampled[2 * j], oversampled[2 * j + 1]);

                // The asymmetric clipping leaves DC. The VCA has its own soft ceiling.
                const float dc = oversampled[0] - v.dcx + 0.9995f * v.dcy;
                v.dcx = oversampled[0];
                v.dcy = dc;
                const float amp = v.ampFrom + (v.ampTo - v.ampFrom) * t;
                L[done + i] += tanhApprox(1.15f * dc * amp) / 1.15f * OUTPUT_GAIN;
            }
        }
        if (!P[P_OUTPUT]) std::fill(L + done, L + done + len, 0.0f);
        std::copy(L + done, L + done + len, R + done);
        chunkPos = (chunkPos + len) % CHUNK;
        hostSamples += len;
        done += len;
    }
}

int Engine::voicesSounding() const
{
    return (int)std::count_if(voices, voices + MAX_VOICES, [](const Voice &v) { return v.env[1].stage != ST_IDLE; });
}

float Engine::lfoValue() const { return voices[0].lfo; }

float Engine::envValue(int which) const { return voices[0].env[which].level; }

bool Engine::arpRunning() const { return arpRuns; }
} // namespace sp
