/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP); DSP from KONSEQUENT 73 by swtdr34mz */
#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

namespace sp
{
namespace
{
// The control rate. Chunks continue across render calls, so the block size does not change the sound.
constexpr int CHUNK = 16;
constexpr int MAX_OS = 4;
constexpr float PI = 3.14159265f;
constexpr float TWO_PI = 6.28318531f;
constexpr float SQRT2 = 1.41421356f;
constexpr float HPF_K = SQRT2;
constexpr float HPF_BLEND_END = 80.0f;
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

// Smooth chord gain tanhApprox(x) / x in (0, 1], with no division-by-zero at x = 0.
static inline float tanhGain(float x)
{
    const float ax = std::fabs(x);
    if (ax >= 3.0f) return 1.0f / ax;
    const float x2 = ax * ax;
    return (27.0f + x2) / (27.0f + 9.0f * x2);
}

static inline float flushDenorm(float x) { return std::fabs(x) < 1e-20f ? 0.0f : x; }

static inline float polyBlep(float t, float dt, bool skipPost = false, float maxLook = 1.0f)
{
    if (dt <= 0.0f) return 0.0f;
    if (t < dt) {
        if (skipPost) return 0.0f;
        const float x = t / dt;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - dt) {
        const float ahead = (1.0f - t) / dt;
        if (ahead > maxLook) return 0.0f;
        const float x = -ahead;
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

static inline float unisonDetuneOffset(int slot, int count)
{
    if (count <= 1) return 0.0f;
    return 2.0f * (float)slot / (float)(count - 1) - 1.0f;
}

static inline float unisonPanPosition(int slot, int count)
{
    if (count <= 1) return 0.0f;
    if ((count & 1) && slot == count / 2) return 0.0f;
    const int half = count / 2;
    const bool rightHalf = slot >= count - half;
    const int k = rightHalf ? (count - 1 - slot) : slot;
    const float mag = count <= 3 ? 1.0f : 1.0f - (float)k / (float)half;
    const float baseSign = rightHalf ? 1.0f : -1.0f;
    return ((k & 1) ? -baseSign : baseSign) * mag;
}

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

static inline float naiveMorphWave(float ph, float w)
{
    if (w >= SQUARE_WAVE) {
        const float x = (w - SQUARE_WAVE) / (1.0f - SQUARE_WAVE);
        const float pw = std::clamp(0.5f - x * (0.2385f + 0.1697f * x), 0.0f, 0.5f);
        return 0.85f * ((ph < pw ? 1.0f : -1.0f) - (2.0f * pw - 1.0f));
    }
    const float ramp = 2.0f * ph - 1.0f;
    const float saw = ramp + 0.07f * (ramp * ramp - 0.3333f);
    if (w < 1.0f / 3.0f) {
        const float tri = 1.0f - 4.0f * std::fabs(ph - 0.5f);
        return tri + (saw - tri) * 3.0f * w;
    }
    const float square = ph < 0.5f ? 1.0f : -1.0f;
    return saw + (0.85f * square - saw) * (w - 1.0f / 3.0f) / (SQUARE_WAVE - 1.0f / 3.0f);
}

// WAVE w morphs triangle (0), saw (1/3), square (SQUARE_WAVE) and a narrowing pulse.
// Wave modulation can close the pulse fully, and then the oscillator is silent.
static inline float morphWave(float ph, float dt, float w, bool skipPostZero = false, float maxLook = 1.0f)
{
    if (w >= SQUARE_WAVE) {
        // estimate: the pulse is 35% at CC 107 and 15% at CC 123, from one user's scope readings
        const float x = (w - SQUARE_WAVE) / (1.0f - SQUARE_WAVE);
        const float pw = std::clamp(0.5f - x * (0.2385f + 0.1697f * x), 0.0f, 0.5f);
        float fall = ph + 1.0f - pw;
        if (fall >= 1.0f) fall -= 1.0f;
        const float square = (ph < pw ? 1.0f : -1.0f)
            + polyBlep(ph, dt, skipPostZero, maxLook) - polyBlep(fall, dt, false, maxLook) - (2.0f * pw - 1.0f);
        return 0.85f * square;
    }
    const float ramp = 2.0f * ph - 1.0f - polyBlep(ph, dt, skipPostZero, maxLook);
    // An analog ramp's slight curve adds a little even-harmonic content.
    const float saw = ramp + 0.07f * (ramp * ramp - 0.3333f);
    if (w < 1.0f / 3.0f) {
        if (w <= 0.0f) {
            float half = ph + 0.5f;
            if (half >= 1.0f) half -= 1.0f;
            return 1.0f - 4.0f * std::fabs(ph - 0.5f) + 4.0f * dt * (polyBlamp(ph, dt) - polyBlamp(half, dt));
        }
        float half = ph + 0.5f;
        if (half >= 1.0f) half -= 1.0f;
        const float tri = 1.0f - 4.0f * std::fabs(ph - 0.5f) + 4.0f * dt * (polyBlamp(ph, dt) - polyBlamp(half, dt));
        return tri + (saw - tri) * 3.0f * w;
    }
    float half = ph + 0.5f;
    if (half >= 1.0f) half -= 1.0f;
    const float square = (ph < 0.5f ? 1.0f : -1.0f)
        + polyBlep(ph, dt, skipPostZero, maxLook) - polyBlep(half, dt, false, maxLook);
    return saw + (0.85f * square - saw) * (w - 1.0f / 3.0f) / (SQUARE_WAVE - 1.0f / 3.0f);
}

Engine::Engine()
{
    for (int p = 0; p < NPARAM; p++) P[p] = PARAMS[p].def;
    prepare(44100.0);
}

void Engine::prepare(double sr)
{
    sampleRate = sr > 1.0 ? (float)sr : 44100.0f;
    std::copy(P, P + NPATCH, knob);
    hpfSmooth = (float)P[P_HPF];
    unisonDetuneSmooth = (float)P[P_UNISON_DETUNE];
    unisonSpreadSmooth = (float)P[P_UNISON_SPREAD];
    chunkPos = 0;
    arpStep = NO_STEP;
    arpDone = false;
    arpPpq = 0.0;
    hostSamples = 0.0;
    panic();
}

void Engine::setQualityOverride(int q)
{
    if (q == qualityOverride) return;
    qualityOverride = q;
    std::for_each(std::begin(voices), std::end(voices), [](Voice &voice) { voice.hb[0] = voice.hb[1] = HalfBand(); });
}

void Engine::setPatch(const Program &p)
{
    for (int i = 0; i < NPATCH; i++) setParam(i, programValue(p, i));
    setParam(P_HPF, 0);
}

void Engine::setParam(int p, int v)
{
    if (p < 0 || p >= NPARAM) return;
    const int value = std::clamp(v, PARAMS[p].lo, PARAMS[p].hi);
    if (value == P[p]) return;
    P[p] = value;
    if (p == P_VOICES && P[P_UNISON] != UN_MONO) allOff();
    if (p == P_UNISON) allOff();
    if (p == P_UNISON_VOICES && P[P_UNISON] == UN_MONO) resizeMonoUnison(value);
    // The decimators' state belongs to the old oversampling factor.
    if (p == P_QUALITY)
        for (Voice &voice : voices) voice.hb[0] = voice.hb[1] = HalfBand();
    // LATCH off: the arpeggio keeps only the keys still held.
    if (p == P_ARP_LATCH && !value) narp = (int)(std::copy(keys, keys + nkeys, arpNotes) - arpNotes);
    if (p != P_ARP_ON) return;

    for (Voice &voice : voices) voice.gate = false;
    nstolen = 0;
    arpVoice = -1;
    arpGroup = 0;
    // ARP on: the pattern starts at once with the held keys.
    if (value) {
        narp = (int)(std::copy(keys, keys + nkeys, arpNotes) - arpNotes);
        arpStep = NO_STEP;
        return;
    }

    // ARP off: the keys still held sound again.
    if (isMonoMode()) {
        monoFollow(false);
        return;
    }
    Key held[NKEYS];
    const int count = nkeys;
    std::copy(keys, keys + count, held);
    nkeys = 0;
    for (int i = 0; i < count; i++) {
        noteOnMpe(held[i].note, held[i].velocity, held[i].channel);
        if (nkeys > 0) keys[nkeys - 1].sustained = held[i].sustained;
    }
}

int Engine::param(int p) const { return P[p]; }

void Engine::play(Voice &v, int note, int velocity, bool legato, int gateMode)
{
    // GATE: LEG ON keeps the EGs through a legato note. LEG OFF restarts them at their level, EGR RESET at zero.
    v.retiring = false;
    v.join = 1.0f;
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
    v.mpeChannel = pendingMpeChannel;
    v.polyPress = 0.0f;
    v.gate = true;
}

bool Engine::isMonoMode() const
{
    if (P[P_UNISON] == UN_MONO) return true;
    return P[P_UNISON] == UN_OFF && effectivePolyVoices() == 1;
}

int Engine::polyUnisonMaxNotes() const
{
    const int u = P[P_UNISON_VOICES];
    const int polyCap = effectivePolyVoices() > 1 ? effectivePolyVoices() : MAX_VOICES;
    return std::max(1, std::min(polyCap, VOICE_POOL / u));
}

int Engine::countGatedGroups() const
{
    int count = 0;
    for (int i = 0; i < VOICE_POOL; i++) {
        const uint32_t gid = voices[i].groupId;
        if (!voices[i].gate || gid == 0) continue;
        bool seen = false;
        for (int j = 0; j < i; j++)
            if (voices[j].gate && voices[j].groupId == gid) seen = true;
        if (!seen) count++;
    }
    return count;
}

uint32_t Engine::oldestGroup(bool gatedOnly) const
{
    uint32_t oldest = 0;
    for (const Voice &v : voices) {
        if (v.groupId == 0) continue;
        if (gatedOnly && !v.gate) continue;
        if (!gatedOnly && (v.gate || v.env[1].stage == ST_IDLE)) continue;
        if (oldest == 0 || v.groupId < oldest) oldest = v.groupId;
    }
    return oldest;
}

void Engine::stealGroup(uint32_t gid, bool recordStolen, int *slots, bool *wasGated, int &found, int needed)
{
    bool recorded = false;
    for (int i = 0; i < VOICE_POOL; i++) {
        Voice &v = voices[i];
        if (v.groupId != gid) continue;
        const bool gated = v.gate;
        if (recordStolen && gated && !recorded && nstolen < NKEYS) {
            stolen[nstolen++] = v.note;
            recorded = true;
        }
        v.gate = false;
        v.groupId = 0;
        if (found < needed) {
            slots[found] = i;
            wasGated[found] = gated;
            found++;
        }
    }
}

void Engine::releaseGroup(uint32_t gid)
{
    if (gid == 0) return;
    for (Voice &v : voices)
        if (v.groupId == gid) v.gate = false;
}

void Engine::setAnalogUnison(int model, float vintage, float body)
{
    unison = {model, std::clamp(vintage, 0.0f, 1.0f), std::clamp(body, 0.0f, 1.0f)};
}

void Engine::assignUnison(int count, const int *indices, int note, bool legato, int keep)
{
    const bool analog = unison.model && count >= 4;
    const bool sameStack = analog && legato && !indices && voices[0].uniCount == count;
    const bool second = P[P_OSC2_LEVEL] > P[P_OSC1_LEVEL];
    const int quiet = std::min(P[P_OSC1_LEVEL], P[P_OSC2_LEVEL]);
    const int loud = std::max(P[P_OSC1_LEVEL], P[P_OSC2_LEVEL]);
    bool select = analog && !legato && !keep && !P[P_SYNC] && !P[P_GLIDE_ON] && quiet * 2 < loud;
    int roles[MAX_VOICES];
    float phases[MAX_VOICES];
    for (int j = 0; j < count; ++j) {
        const int idx = indices ? indices[j] : j;
        Voice &v = voices[idx];
        roles[j] = sameStack ? v.uniSlot : j;
        v.uniCount = count;
        const bool idle = v.env[1].stage == ST_IDLE;
        if (j < keep || !idle || count <= 1) {
            select = false;
            continue;
        }
        v.body = {};
        if (!analog) {
            if (!legato || indices) {
                v.ph1 = std::fmod(0.618034f * (float)j, 1.0f);
                v.ph2 = std::fmod(0.381966f * (float)j, 1.0f);
            }
            continue;
        }
        const auto card = static_cast<uint32_t>(idx);
        if (!v.oscStarted) {
            v.ph1 = 0.5f + 0.5f * openam_unison::trim(card, 12);
            v.ph2 = 0.5f + 0.5f * openam_unison::trim(card, 13);
        }
        const double seconds = static_cast<double>(v.idleSamples) / sampleRate;
        const double p1 = v.ph1 + seconds * noteHz(v.oscStarted ? v.pitch1 : (float)note);
        const double p2 = v.ph2 + seconds * noteHz(v.oscStarted ? v.pitch2 : (float)note);
        v.ph1 = static_cast<float>(p1 - std::floor(p1));
        v.ph2 = static_cast<float>(p2 - std::floor(p2));
        v.idleSamples = 0;
        phases[j] = second ? v.ph2 : v.ph1;
    }
    if (select) {
        const int octave = second ? P_OSC2_OCT : P_OSC1_OCT;
        const float hz = noteHz((float)(note + 12 * (P[octave] - OCT_8 + P[P_OCTAVE])));
        openam_unison::chooseSlots(roles, phases, count, hz, unisonDetuneSmooth, unison, nextGroupId + 1);
    }
    for (int j = 0; j < count; ++j)
        voices[indices ? indices[j] : j].uniSlot = roles[j];
}

void Engine::startMonoUnisonStack(int note, int velocity, bool legato, int gateMode)
{
    const int u = P[P_UNISON_VOICES];
    const uint32_t gid = ++nextGroupId;
    assignUnison(u, nullptr, note, legato);
    for (int s = 0; s < u; s++) {
        Voice &v = voices[s];
        v.groupId = gid;
        play(v, note, velocity, legato, gateMode);
    }
    for (int s = u; s < MAX_VOICES; s++) voices[s].gate = false;
}

void Engine::resizeMonoUnison(int newU)
{
    if (nkeys == 0 || !voices[0].gate) return;
    const Voice &lead = voices[0];
    const int oldU = std::clamp(lead.uniCount, 1, MAX_VOICES);
    const bool crossfade = unison.model && std::max(oldU, newU) >= 4;
    assignUnison(newU, nullptr, lead.note, false, oldU);
    for (int s = 0; s < newU; s++) {
        Voice &v = voices[s];
        if (s < oldU) continue;
        const bool wasIdle = v.env[1].stage == ST_IDLE;
        v.retiring = false;
        v.join = crossfade && wasIdle ? 0.0f : 1.0f;
        v.note = lead.note;
        v.velocity = lead.velocity;
        v.gate = true;
        v.groupId = lead.groupId;
        v.pitch = lead.pitch;
        v.vel = lead.vel;
        v.env[0] = lead.env[0];
        v.env[1] = lead.env[1];
        v.cutFrom = lead.cutFrom;
        v.cutTo = lead.cutTo;
        v.egFrom = lead.egFrom;
        v.egTo = lead.egTo;
        v.ampFrom = lead.ampFrom;
        v.ampTo = lead.ampTo;
        if (!wasIdle) continue;
        v.dcx = v.dcy = v.hpfIc1 = v.hpfIc2 = v.syncBlep = 0.0f;
        v.syncSkipBlep = false;
        for (int k = 0; k < 4; k++) v.y[k] = v.ty[k] = 0.0f;
        v.fbz = 0.0f;
        v.hb[0] = v.hb[1] = HalfBand();
    }
    for (int s = newU; s < MAX_VOICES; s++) {
        if (crossfade && voices[s].gate)
            voices[s].retiring = true;
        voices[s].gate = false;
    }
}

uint32_t Engine::startPolyUnisonNote(int note, int velocity, bool legato, int gateMode)
{
    const int u = P[P_UNISON_VOICES];
    const int maxNotes = polyUnisonMaxNotes();
    int slots[MAX_VOICES];
    bool wasGated[MAX_VOICES];
    int found = 0;

    while (countGatedGroups() >= maxNotes) {
        const uint32_t gid = oldestGroup(true);
        if (gid == 0) break;
        stealGroup(gid, true, slots, wasGated, found, u);
    }
    auto taken = [&](int idx) { return std::find(slots, slots + found, idx) != slots + found; };
    for (int i = 0; i < VOICE_POOL && found < u; i++) {
        if (voices[i].gate || voices[i].env[1].stage != ST_IDLE || taken(i)) continue;
        slots[found] = i;
        wasGated[found] = false;
        found++;
    }
    while (found < u) {
        const uint32_t rel = oldestGroup(false);
        if (rel != 0) {
            stealGroup(rel, false, slots, wasGated, found, u);
            continue;
        }
        int loose = -1;
        for (int i = 0; i < VOICE_POOL; i++) {
            if (voices[i].gate || voices[i].env[1].stage == ST_IDLE || taken(i)) continue;
            if (loose < 0 || voices[i].env[1].level < voices[loose].env[1].level) loose = i;
        }
        if (loose >= 0) {
            slots[found] = loose;
            wasGated[found] = false;
            found++;
            continue;
        }
        const uint32_t gated = oldestGroup(true);
        if (gated == 0) break;
        stealGroup(gated, true, slots, wasGated, found, u);
    }

    const uint32_t gid = ++nextGroupId;
    assignUnison(found, slots, note, legato);
    for (int s = 0; s < found; s++) {
        Voice &v = voices[slots[s]];
        v.groupId = gid;
        play(v, note, velocity, legato || wasGated[s], gateMode);
    }
    return gid;
}

// MONO: the voice (or unison stack) plays the held key that the priority picks.
void Engine::monoFollow(bool legato)
{
    if (nkeys == 0) {
        for (int s = 0; s < MAX_VOICES; s++) voices[s].gate = false;
        return;
    }
    const int priority = P[P_KB_PRIORITY] == PR_GLOBAL ? P[P_PRIORITY_G] + PR_LOW : P[P_KB_PRIORITY];
    const auto lower = [](const Key &a, const Key &b) { return a.note < b.note; };
    const Key *pick = keys + nkeys - 1;
    if (priority == PR_LOW) pick = std::min_element(keys, keys + nkeys, lower);
    if (priority == PR_HIGH) pick = std::max_element(keys, keys + nkeys, lower);
    if (P[P_UNISON] == UN_MONO) {
        if (voices[0].gate && voices[0].note == pick->note && voices[0].uniCount == P[P_UNISON_VOICES]) return;
        startMonoUnisonStack(pick->note, pick->velocity, legato, P[P_GATE]);
        return;
    }
    Voice &v = voices[0];
    if (v.gate && v.note == pick->note) return;
    v.uniSlot = 0;
    v.uniCount = 1;
    v.groupId = 0;
    play(v, pick->note, pick->velocity, legato, P[P_GATE]);
}

void Engine::noteOn(int note, int velocity)
{
    note = std::clamp(note, 0, 127);
    velocity = std::clamp(velocity, 1, 127);
    // A held key struck again plays as a new note.
    release(note);
    const bool wasHeld = nkeys > 0;
    if (nkeys < NKEYS) keys[nkeys++] = {note, velocity, false, pendingMpeChannel};

    if (P[P_ARP_ON]) {
        // LATCH: the first key after all keys are released starts a new list.
        if (P[P_ARP_LATCH] && !wasHeld) narp = 0;
        // The pattern starts at once, and ONCE plays its pass again.
        if (narp == 0 || arpDone) arpStep = NO_STEP;
        if (narp < NKEYS && std::none_of(arpNotes, arpNotes + narp, [note](const Key &k) { return k.note == note; }))
            arpNotes[narp++] = {note, velocity, false};
        return;
    }
    if (isMonoMode()) {
        monoFollow(wasHeld);
        return;
    }
    if (P[P_UNISON] == UN_POLY) {
        startPolyUnisonNote(note, velocity, false, P[P_GATE]);
        return;
    }

    // POLY: if the next voice still holds a key, that key waits for a free voice.
    const int cap = effectivePolyVoices();
    nextVoice %= cap;
    Voice &v = voices[nextVoice];
    nextVoice = (nextVoice + 1) % cap;
    if (v.gate) stolen[nstolen++] = v.note;
    v.uniSlot = 0;
    v.uniCount = 1;
    v.groupId = 0;
    play(v, note, velocity, v.gate, P[P_GATE]);
}

void Engine::noteOnMpe(int note, int velocity, int channel)
{
    pendingMpeChannel = (channel >= 1 && channel <= 16) ? channel : 0;
    noteOn(note, velocity);
    pendingMpeChannel = 0;
}

void Engine::noteOffMpe(int note, int channel)
{
    // A note struck again on another channel moves its key to that channel. Then a note-off from the old channel
    // does nothing.
    const auto isKey = [note, channel](const Key &k) { return k.note == note && k.channel == channel; };
    if (std::none_of(keys, keys + nkeys, isKey)) return;
    noteOff(note);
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
    if (isMonoMode()) {
        monoFollow(true);
        return;
    }

    // POLY / POLY UNISON: a freed voice (or unison group) takes the key that lost its voice last.
    const int waiting = nstolen;
    nstolen = (int)(std::remove(stolen, stolen + nstolen, note) - stolen);
    if (nstolen < waiting) return;
    if (P[P_UNISON] == UN_POLY) {
        int matched[MAX_VOICES];
        int nmatch = 0;
        for (int i = 0; i < VOICE_POOL; i++)
            if (voices[i].gate && voices[i].note == note && nmatch < MAX_VOICES) matched[nmatch++] = i;
        if (nmatch == 0) return;
        if (nstolen == 0) {
            for (int i = 0; i < nmatch; i++) voices[matched[i]].gate = false;
            return;
        }
        const int replay = stolen[--nstolen];
        const Key *key = std::find_if(keys, keys + nkeys, [replay](const Key &k) { return k.note == replay; });
        if (key == keys + nkeys) {
            for (int i = 0; i < nmatch; i++) voices[matched[i]].gate = false;
            return;
        }
        if (nmatch == P[P_UNISON_VOICES]) {
            const uint32_t gid = ++nextGroupId;
            for (int s = 0; s < nmatch; s++) {
                Voice &v = voices[matched[s]];
                if (!unison.model || nmatch < 4)
                    v.uniSlot = s;
                v.uniCount = nmatch;
                v.groupId = gid;
                play(v, replay, key->velocity, true, P[P_GATE]);
            }
            return;
        }
        for (int i = 0; i < nmatch; i++) {
            voices[matched[i]].gate = false;
            voices[matched[i]].groupId = 0;
        }
        startPolyUnisonNote(replay, key->velocity, true, P[P_GATE]);
        return;
    }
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

void Engine::channelPressure(float v) { chanPressure = std::clamp(v, 0.0f, 1.0f); }

void Engine::polyPressure(int note, float v)
{
    const float pv = std::clamp(v, 0.0f, 1.0f);
    for (Voice &vo : voices)
        if (vo.note == note && (vo.gate || vo.running))
            vo.polyPress = pv;
}

void Engine::mpePitchBend(int channel, float v)
{
    if (channel >= 1 && channel <= 16)
        mpeBend[channel] = std::clamp(v, -1.0f, 1.0f);
}

void Engine::mpeSlide(int channel, float v)
{
    if (channel >= 1 && channel <= 16)
        mpeSlideCh[channel] = std::clamp(v, 0.0f, 1.0f);
}

void Engine::mpePressure(int channel, float v)
{
    if (channel >= 1 && channel <= 16)
        mpePressCh[channel] = std::clamp(v, 0.0f, 1.0f);
}

void Engine::resetControllers()
{
    bendAmount = 0.0f;
    wheel = 0.0f;
    wheelMsb = 0;
    chanPressure = 0.0f;
    sustain(false);
    for (int ch = 0; ch <= 16; ++ch) {
        mpeBend[ch] = 0.0f;
        mpeSlideCh[ch] = 0.0f;
        mpePressCh[ch] = 0.0f;
    }
    for (Voice &vo : voices)
        vo.polyPress = 0.0f;
}

void Engine::setMicrotuning(const float *cents128, float masterCents, bool custom)
{
    masterTuneCents = masterCents;
    useCustomTuning = custom && cents128 != nullptr;
    if (useCustomTuning)
        std::copy(cents128, cents128 + 128, tuningCents);
}

float Engine::tuneOffsetSemis(float midiNote) const
{
    float semis = masterTuneCents * 0.01f;
    if (!useCustomTuning)
        return semis;
    const int lo = std::clamp((int)std::floor(midiNote), 0, 127);
    const int hi = std::min(127, lo + 1);
    const float frac = std::clamp(midiNote - (float)lo, 0.0f, 1.0f);
    const float c = tuningCents[lo] + (tuningCents[hi] - tuningCents[lo]) * frac;
    // The custom table already includes the master tune.
    return (c - midiNote * 100.0f) * 0.01f;
}

int Engine::drainMidiOut(MidiOutEvent *dst, int maxCount)
{
    const int n = std::min(midiOutCount, maxCount);
    for (int i = 0; i < n; ++i)
        dst[i] = midiOutBuf[i];
    midiOutCount = 0;
    return n;
}

int Engine::controllerParamForCc(int cc)
{
    if (cc == 1 || cc == 33 || cc == 64 || cc >= 120)
        return -1;
    if (cc == 103)
        return P_MOD_RATE;
    const bool isLsb = cc >= 32 && cc < 64;
    const int knobCc = isLsb ? cc - 32 : cc;
    const CcDef *def = std::find_if(CC_MAP, CC_MAP + NPARAM, [knobCc](const CcDef &d) { return d.cc == knobCc; });
    if (def == CC_MAP + NPARAM)
        return -1;
    return (int)(def - CC_MAP);
}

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
    if (cc == 120) {
        panic();
        return -1;
    }
    if (cc == 121) {
        resetControllers();
        return -1;
    }
    if (cc >= 123) {
        allOff();
        return -1;
    }
    // CC 103 sets the LFO clock division. MOD RATE selects the division only while LFO SYNC is on.
    if (cc == 103) {
        if (!P[P_LFO_SYNC]) return -1;
        const int division = std::min(value / 6, NDIV - 1);
        setParam(P_MOD_RATE, (NDIV - 1 - division) * 4095 / (NDIV - 1));
        return P_MOD_RATE;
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
    if (arpNoteOut >= 0) {
        pushMidiOut(0x80, (uint8_t)arpNoteOut, 0, 0);
        arpNoteOut = -1;
    }
    nkeys = nstolen = narp = 0;
    nextVoice = 0;
    arpVoice = -1;
    arpGroup = 0;
    for (Voice &v : voices) v.gate = false;
}

void Engine::panic()
{
    allOff();
    nextGroupId = 0;
    sumStage = {};
    // Each voice has its own seed and LFO phase, so the POLY voices do not move together.
    for (int i = 0; i < VOICE_POOL; i++) {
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
            hpfSmooth += ((float)P[P_HPF] - hpfSmooth) * smooth;
            unisonDetuneSmooth += ((float)P[P_UNISON_DETUNE] - unisonDetuneSmooth) * smooth;
            unisonSpreadSmooth += ((float)P[P_UNISON_SPREAD] - unisonSpreadSmooth) * smooth;
            hpfActive = P[P_HPF] > 0 || hpfSmooth >= 1e-4f;
            if (hpfActive) {
                const float fc = std::min(20.0f * std::pow(200.0f, hpfSmooth / 4095.0f), 0.45f * sampleRate);
                const float gHpf = std::tan(PI * fc / sampleRate);
                hpfA1 = 1.0f / (1.0f + gHpf * (gHpf + HPF_K));
                hpfA2 = gHpf * hpfA1;
                hpfA3 = gHpf * hpfA2;
                hpfMix = std::min(1.0f, hpfSmooth / HPF_BLEND_END);
            }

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
                if (arpNoteOut >= 0) {
                    pushMidiOut(0x80, (uint8_t)arpNoteOut, 0, done);
                    arpNoteOut = -1;
                }
                for (Voice &v : voices) v.gate = false;
                arpVoice = -1;
                arpGroup = 0;
            }
            const int gateLength = P[P_ARP_GATE] == AG_GLOBAL ? P[P_ARP_GATE_G] : P[P_ARP_GATE];
            const double stepBeats = DIV_BEATS[P[P_ARP_DIV] == NDIV ? P[P_ARP_DIV_G] : P[P_ARP_DIV]];
            const double arpAt = hostClock ? ppq : arpPpq;
            const long step = (long)std::floor(arpAt / stepBeats);
            // An immediate key-down within half a step of the host beat already played that beat.
            if (arpRuns && hostClock && step == arpStep + 1 && (double)step * stepBeats <= arpGateOff)
                arpStep = step;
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
                if (gateLength == AG_100) {
                    if (arpNoteOut >= 0) {
                        pushMidiOut(0x80, (uint8_t)arpNoteOut, 0, done);
                        arpNoteOut = -1;
                    }
                    if (P[P_UNISON] == UN_OFF && arpVoice >= 0) voices[arpVoice].gate = false;
                    if (P[P_UNISON] != UN_OFF) releaseGroup(arpGroup);
                }
                if (!arpDone) {
                    const int at = P[P_ARP_PATTERN] == AP_DOWN ? total - 1 - arpIndex : arpIndex;
                    const Key &key = order[at % narp];
                    const int octave = (P[P_ARP_OCTAVES] < 0 ? -12 : 12) * (at / narp);
                    // Past 100% the gate stays on, so only the pitch steps.
                    const int gateMode = gateLength == AG_OVER_100 ? GT_LEGATO_ON : P[P_GATE];
                    const int arpNote = std::clamp(key.note + octave, 0, 127);
                    if (arpNoteOut >= 0)
                        pushMidiOut(0x80, (uint8_t)arpNoteOut, 0, done);
                    if (P[P_UNISON] == UN_OFF) {
                        const int previous = arpVoice;
                        const int cap = effectivePolyVoices();
                        nextVoice %= cap;
                        Voice &v = voices[nextVoice];
                        arpVoice = nextVoice;
                        nextVoice = (nextVoice + 1) % cap;
                        v.uniSlot = 0;
                        v.uniCount = 1;
                        v.groupId = 0;
                        play(v, arpNote, key.velocity, v.gate, gateMode);
                        // In POLY a gate past 100% holds the previous step's voice only until this step starts.
                        if (previous >= 0 && previous != arpVoice) voices[previous].gate = false;
                    }
                    if (P[P_UNISON] == UN_MONO) {
                        startMonoUnisonStack(arpNote, key.velocity, voices[0].gate, gateMode);
                        arpGroup = voices[0].groupId;
                    }
                    if (P[P_UNISON] == UN_POLY) {
                        const uint32_t previous = arpGroup;
                        arpGroup = startPolyUnisonNote(arpNote, key.velocity, false, gateMode);
                        releaseGroup(previous);
                    }
                    arpNoteOut = arpNote;
                    pushMidiOut(0x90, (uint8_t)arpNote, (uint8_t)std::clamp(key.velocity, 1, 127), done);
                    arpGateOff = arpAt + 0.5 * stepBeats;
                }
            }
            if (arpRuns && gateLength == AG_50 && arpAt >= arpGateOff) {
                if (arpNoteOut >= 0) {
                    pushMidiOut(0x80, (uint8_t)arpNoteOut, 0, done);
                    arpNoteOut = -1;
                }
                if (P[P_UNISON] == UN_OFF && arpVoice >= 0) {
                    voices[arpVoice].gate = false;
                    arpVoice = -1;
                }
                if (P[P_UNISON] != UN_OFF && arpGroup != 0) {
                    releaseGroup(arpGroup);
                    arpGroup = 0;
                }
            }
            if (!hostClock) arpPpq += (double)P[P_TEMPO] / 60.0 * chunkSeconds;

            // LFO SYNC: a higher MOD RATE picks a shorter division. The LFO locks to the host while it plays.
            const int division = NDIV - 1 - (int)std::lround(knob[P_MOD_RATE] / 4095.0f * (float)(NDIV - 1));
            const bool lfoLocked = P[P_LFO_SYNC] && hostPlaying;
            const double cycles = ppq / DIV_BEATS[division];
            float lfoRate = lfoHz(knob[P_MOD_RATE]);
            if (P[P_LFO_SYNC]) lfoRate = (float)(hostBpm / 60.0 / DIV_BEATS[division]);
            lfoStep = lfoRate / sampleRate;

            const float glideCoef = 1.0f - std::exp(-chunkSeconds / glideSeconds(knob[P_GLIDE_RATE]));
            // KONSEQUENT 73 slews the velocity over 3 ms, so a legato note's new velocity does not click.
            const float velCoef = 1.0f - std::exp(-chunkSeconds / 0.003f);
            const float bendRange = bendRangeOverride > 0
                ? (float)bendRangeOverride
                : (float)BEND_SEMITONES[bendAmount < 0.0f ? P[P_PB_DOWN] : P[P_PB_UP]];
            const float transpose = 12.0f * (float)P[P_OCTAVE] + (float)P[P_FINE_TUNE] / 100.0f + bendAmount * bendRange;
            const float cutoff = std::log2(cutoffHz(knob[P_CUTOFF]) / 20.0f);
            // estimate: KB AMOUNT at 100% tracks an octave per octave around note 60
            const float kbTrack = knob[P_KB_AMOUNT] / 4095.0f / 12.0f;
            // estimate: EG AMOUNT reaches +-5 octaves, and FILTER VELOCITY +-2 octaves at velocity 127
            const float egOctaves = (knob[P_EG_AMOUNT] - 2048.0f) / 2048.0f * 5.0f;
            const float velOctaves = (float)P[P_FLT_SENS] / 8.0f * 2.0f;
            const float osc2Offset = osc2Semitones(knob[P_OSC2_FREQ]);
            // An analog oscillator's pitch drifts slowly, below 0.6 Hz.
            const float driftCoef = TWO_PI * 0.6f * chunkSeconds;
            const float spread = unisonSpreadSmooth * 0.01f;
            const auto stepRelease = [chunkSeconds](Env &e, float releaseSeconds, float floor = 1.5e-5f) {
                e.level *= std::exp(-chunkSeconds / (0.25f * releaseSeconds));
                if (e.level < floor) {
                    e.level = 0.0f;
                    e.stage = ST_IDLE;
                }
            };
            for (int idx = 0; idx < VOICE_POOL; idx++) {
                Voice &v = voices[idx];
                if (lfoLocked) v.lfoPhase = (float)(cycles - std::floor(cycles));
                const bool wasRunning = v.running;
                v.running = v.gate || v.env[1].stage != ST_IDLE;
                if (!v.running) {
                    v.idleSamples += CHUNK;
                    if (v.env[0].stage != ST_IDLE) {
                        v.env[0].stage = ST_RELEASE;
                        stepRelease(v.env[0], P[P_EG_RELEASE] ? egSeconds(knob[P_FLT_R]) : 0.005f, 1e-4f);
                    }
                    if (idx > 0 && !lfoLocked) {
                        v.lfoPhase += lfoStep * (float)CHUNK;
                        if (v.lfoPhase >= 1.0f) {
                            v.lfoPhase -= std::floor(v.lfoPhase);
                            v.held = randomBipolar(v.seed);
                        }
                    }
                    if (!hpfActive) v.hpfIc1 = v.hpfIc2 = 0.0f;
                    continue;
                }

                v.idleSamples = 0;
                v.oscStarted = true;
                const bool analog = unison.model && v.uniCount >= 4;
                const float vintage = analog ? unison.vintage : 0.0f;
                const auto trim = [vintage, idx](uint32_t lane) {
                    if (vintage <= 0.0f)
                        return 0.0f;
                    return vintage * openam_unison::trim(static_cast<uint32_t>(idx), lane);
                };
                v.pitch += ((float)v.note - v.pitch) * glideCoef;
                v.vel += ((float)v.velocity / 127.0f - v.vel) * velCoef;
                for (int which = 0; which < 2; which++) {
                    Env &e = v.env[which];
                    const int attack = which ? P_VOL_A : P_FLT_A;
                    const float timing = 1.0f + 0.035f * trim(5u + static_cast<uint32_t>(which));
                    const float sustainLevel = knob[attack + 2] / 4095.0f;
                    const float knobRelease = egSeconds(knob[attack + 3]);
                    // estimate: EGR RELEASE OFF releases in about 5 ms
                    const float releaseSeconds = P[P_EG_RELEASE] && !v.retiring ? knobRelease : 0.005f;
                    if (!v.gate && e.stage != ST_IDLE) e.stage = ST_RELEASE;
                    switch (e.stage) {
                    case ST_ATTACK:
                        // estimate: an RC charge toward 1.35 reaches 1 at about the knob's time
                        e.level += (1.35f - e.level) * (1.0f - std::exp(-chunkSeconds / (0.72f * timing * egSeconds(knob[attack]))));
                        if (e.level >= 1.0f) {
                            e.level = 1.0f;
                            e.stage = ST_DECAY;
                        }
                        break;
                    case ST_DECAY:
                        e.level = sustainLevel +
                                  (e.level - sustainLevel) * std::exp(-chunkSeconds / (0.25f * timing * egSeconds(knob[attack + 1])));
                        if (std::fabs(e.level - sustainLevel) < 1.5e-5f) e.stage = ST_SUSTAIN;
                        break;
                    case ST_SUSTAIN:
                        e.level = sustainLevel;
                        break;
                    case ST_RELEASE:
                        stepRelease(e, releaseSeconds * timing);
                        break;
                    default:
                        break;
                    }
                }
                for (auto &d : v.drift) {
                    d[0] += (randomBipolar(v.seed) - d[0]) * driftCoef;
                    d[1] += (d[0] - d[1]) * driftCoef;
                }

                const float position = analog ? unison.detune(v.uniSlot, v.uniCount) : unisonDetuneOffset(v.uniSlot, v.uniCount);
                const float uniDetune = position * unisonDetuneSmooth * 0.01f;
                const float mpePb = (mpeEnabled && v.mpeChannel >= 1 && v.mpeChannel <= 16)
                    ? mpeBend[v.mpeChannel] * (float)mpePbRange : 0.0f;
                const float mpeSld = (mpeEnabled && v.mpeChannel >= 1 && v.mpeChannel <= 16)
                    ? mpeSlideCh[v.mpeChannel] : 0.0f;
                const float mpePrs = (mpeEnabled && v.mpeChannel >= 1 && v.mpeChannel <= 16)
                    ? mpePressCh[v.mpeChannel] : 0.0f;
                const float exprPress = std::max(std::max(chanPressure, v.polyPress), mpePrs);
                const float key = v.pitch + tuneOffsetSemis(v.pitch) + transpose + uniDetune + mpePb;
                const float effDrift = DRIFT * vintageDriftScale;
                v.pitch1 = key + 12.0f * (float)(P[P_OSC1_OCT] - OCT_8) + effDrift * v.drift[0][1];
                v.pitch2 = key + 12.0f * (float)(P[P_OSC2_OCT] - OCT_8) + osc2Offset + effDrift * v.drift[1][1];
                if (analog) {
                    const float tracking = 0.002f * (v.pitch - 60.0f) / 12.0f * trim(2);
                    v.pitch1 += tracking + 0.012f * trim(0);
                    v.pitch2 += tracking + 0.012f * trim(1);
                }
                if (analog || std::fabs(v.body.gain) > 1e-5f) {
                    const auto focus = openam_unison::Focus::forPair(v.pitch1, v.pitch2, knob[P_OSC1_LEVEL],
                                                                     knob[P_OSC2_LEVEL], unison.body);
                    const float strength = !analog || P[P_SYNC] ? 0.0f : focus.amount;
                    v.body.tune(noteHz(focus.pitch - uniDetune) / sampleRate, v.uniSlot, v.uniCount, strength,
                                wasRunning ? 1.0f / (0.004f * sampleRate) : 1.0f);
                }
                v.cutFrom = v.cutTo;
                v.egFrom = v.egTo;
                v.ampFrom = v.ampTo;
                v.egTo = v.env[0].level;
                v.cutTo = cutoff + kbTrack * (v.pitch + 12.0f * (float)P[P_OCTAVE] - 60.0f) + egOctaves * v.egTo +
                          velOctaves * v.vel + exprPress * 2.5f + mpeSld * 3.0f + 0.022f * trim(3);
                // estimate: VOLUME VELOCITY at 15 makes the gain follow the velocity fully
                v.ampTo = v.env[1].level * (1.0f - (float)P[P_VOL_SENS] / 15.0f * (1.0f - v.vel));

                const float rms = v.uniCount > 1 ? (1.0f + 0.046f * trim(4)) / std::sqrt((float)v.uniCount) : 1.0f;
                const float placement = analog ? openam_unison::pan(v.uniSlot, v.uniCount) : unisonPanPosition(v.uniSlot, v.uniCount);
                const float width = analog ? spread + (1.0f - spread) * stereoVoiceSpread : spread;
                const float basePan = v.uniCount > 1
                    ? placement * width
                    : (stereoVoiceSpread > 0.0f ? (((idx & 1) ? 1.0f : -1.0f) * (0.35f + 0.65f * (float)(idx % 4) / 3.0f) * stereoVoiceSpread) : 0.0f);
                const float pan = std::clamp(basePan, -1.0f, 1.0f);
                const float angle = 0.25f * PI * (1.0f + pan);
                const bool usePan = (v.uniCount > 1) || (stereoVoiceSpread > 0.0f);
                const float gL = usePan ? SQRT2 * std::cos(angle) * rms : 1.0f;
                const float gR = usePan ? SQRT2 * std::sin(angle) * rms : 1.0f;
                v.gainLFrom = wasRunning ? v.gainLTo : gL;
                v.gainRFrom = wasRunning ? v.gainRTo : gR;
                const float ramp = v.transition.advance(analog ? v.uniCount : 0, chunkSeconds, !wasRunning);
                v.gainLTo = ramp < 1.0f ? v.gainLFrom + ramp * (gL - v.gainLFrom) : gL;
                v.gainRTo = ramp < 1.0f ? v.gainRFrom + ramp * (gR - v.gainRFrom) : gR;
                if (!wasRunning || !hpfActive) v.hpfIc1 = v.hpfIc2 = 0.0f;
            }
        }

        const int len = std::min(n - done, CHUNK - chunkPos);
        // estimate: the oversampling factors (qualityOverride: -1 = APVTS, 0 = 1x, 1 = 2x, 2 = 4x)
        const int os = qualityOverride == 0 ? 1 : (qualityOverride == 1 ? 2 : (qualityOverride == 2 ? 4 : (P[P_QUALITY] ? 4 : 2)));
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
        const bool hasOverload = overload > 1e-5f;
        const float preGain = 1.0f + PRE_DRIVE * overload;
        const float drive = 0.45f * overload;
        const float driveGain = 1.0f + 12.0f * drive * drive;
        const float bias = 0.2f * drive;
        const float biasOut = hasOverload ? tanhApprox(bias) : 0.0f;
        const float driveComp = hasOverload ? std::pow(0.6f / tanhApprox(0.6f * driveGain), 1.4f) : 1.0f;
        const float dcCoef = std::exp(-TWO_PI * 3.5f / sampleRate);
        const int source = P[P_MOD_SRC];
        bool analogBus = false;
        std::fill(L + done, L + done + len, 0.0f);
        std::fill(R + done, R + done + len, 0.0f);
        const float fourK = 4.0f * kres;
        const float inScale = 0.36f * (1.0f + 1.2f * kres + 0.22f * fourK);
        const bool pitch1Fixed = (modDepth[MD_PITCH] == 0.0f);
        const bool pitch2Fixed = (osc2Depth == 0.0f);
        const bool filtModFixed = (modDepth[MD_FILTER] == 0.0f);
        for (int idx = 0; idx < VOICE_POOL; idx++) {
            Voice &v = voices[idx];
            if (!v.running && idx > 0) continue;
            const bool analog = unison.model && v.uniCount >= 4 && v.running;
            analogBus |= analog;
            const bool shapeBody = v.body.target != 0.0f || std::fabs(v.body.gain) > 1e-5f;
            const float fixedDt1 = (v.running && pitch1Fixed) ? (std::clamp(noteHz(v.pitch1), 1.0f, 0.45f * osr) * odt) : 0.0f;
            const float fixedDt2 = (v.running && pitch2Fixed) ? (std::clamp(noteHz(v.pitch2), 1.0f, 0.45f * osr) * odt) : 0.0f;
            const bool gFixed = v.running && filtModFixed && (v.cutFrom == v.cutTo);
            const float fixedG = gFixed
                ? std::tan(std::min(PI * std::clamp(20.0f * std::exp2(std::clamp(v.cutFrom, -1.0f, 10.2f)), 8.0f, 0.42f * osr) * odt, 1.38f))
                : 0.0f;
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

                const float dt1 = pitch1Fixed ? fixedDt1 : (std::clamp(noteHz(v.pitch1 + mod * modDepth[MD_PITCH]), 1.0f, 0.45f * osr) * odt);
                const float dt2 = pitch2Fixed ? fixedDt2 : (std::clamp(noteHz(v.pitch2 + mod * osc2Depth), 1.0f, 0.45f * osr) * odt);
                const float w1 = std::max(0.0f, wave1 + mod * modDepth[MD_WAVE]);
                const float w2 = std::max(0.0f, wave2 + mod * modDepth[MD_WAVE]);
                float g = fixedG;
                if (!gFixed) {
                    const float octaves = v.cutFrom + (v.cutTo - v.cutFrom) * t + mod * modDepth[MD_FILTER];
                    const float hz = std::clamp(20.0f * std::exp2(std::clamp(octaves, -1.0f, 10.2f)), 8.0f, 0.42f * osr);
                    g = std::tan(std::min(PI * hz * odt, 1.38f));
                }
                const float input = ext ? ext[done + i] : 0.0f;
                float oversampled[MAX_OS];
                for (int s = 0; s < os; s++) {
                    const float raw1 = morphWave(v.ph1, dt1, w1);
                    const float nextPh1 = v.ph1 + dt1;
                    const bool wrapped = nextPh1 >= 1.0f;
                    const float postPh1 = wrapped ? (nextPh1 - 1.0f) : nextPh1;
                    const bool willSync = wrapped && sync;
                    const float dSync = (willSync && dt1 > 1e-12f) ? std::clamp(postPh1 / dt1, 0.0f, 1.0f) : 0.0f;
                    const float alphaSync = 1.0f - dSync;
                    float raw2 = morphWave(v.ph2, dt2, w2, v.syncSkipBlep, willSync ? alphaSync : 1.0f) + v.syncBlep;
                    v.syncBlep = 0.0f;
                    v.syncSkipBlep = false;
                    const float old2 = v.ph2;
                    v.ph1 = postPh1;
                    v.ph2 += dt2;
                    // SYNC restarts OSC 2 at the point within the sample where OSC 1 wrapped, with 2-point PolyBLEP.
                    if (willSync) {
                        const float endPh2 = old2 + dt2 * alphaSync;
                        float ph2Before = endPh2 - std::floor(endPh2);
                        const float jump = naiveMorphWave(0.0f, w2) - naiveMorphWave(ph2Before, w2);
                        raw2 += 0.5f * jump * dSync * dSync;
                        float postCorr = -0.5f * jump * alphaSync * alphaSync;
                        if (dt2 > 1e-12f) {
                            auto addEdge = [&](float edge, float dir) noexcept {
                                const float ePos = (edge > old2) ? edge : (edge + 1.0f);
                                if (ePos <= endPh2) {
                                    const float u = (ePos - old2) / dt2;
                                    if (u < 1.0f) postCorr -= dir * u * u;
                                }
                            };
                            if (w2 >= SQUARE_WAVE) {
                                const float x = (w2 - SQUARE_WAVE) / (1.0f - SQUARE_WAVE);
                                const float pw = std::clamp(0.5f - x * (0.2385f + 0.1697f * x), 0.0f, 0.5f);
                                addEdge(0.0f, +0.85f);
                                addEdge(pw, -0.85f);
                            } else if (w2 < 1.0f / 3.0f) {
                                addEdge(0.0f, -3.0f * w2);
                            } else {
                                const float m = (w2 - 1.0f / 3.0f) / (SQUARE_WAVE - 1.0f / 3.0f);
                                addEdge(0.0f, -(1.0f - m) + 0.85f * m);
                                addEdge(0.5f, -0.85f * m);
                            }
                        }
                        v.syncBlep = postCorr;
                        v.syncSkipBlep = true;
                        v.ph2 = dSync * dt2;
                    }
                    if (v.ph2 >= 1.0f) v.ph2 -= std::floor(v.ph2);
                    v.edge1 += (raw1 - v.edge1) * edge;
                    v.edge2 += (raw2 - v.edge2) * edge;

                    const float mixed = v.edge1 * gain1 + v.edge2 * gain2 + input;
                    v.coupling += (mixed - v.coupling) * couple;
                    // The mixer limits softly and a little asymmetrically. OVERLOAD drives the limiter harder.
                    const float limited = (tanhApprox((mixed - v.coupling) * 0.5f * preGain + 0.07f) - 0.0698986f) * 2.0f;

                    // Zero-delay-feedback (TPT trapezoidal) nonlinear 4-pole 24 dB ladder via 2-pass pivotal chord gains.
                    const float inDrive = limited * inScale + 2e-6f * randomBipolar(v.seed);
                    float p0 = v.ty[0], p1 = v.ty[1], p2 = v.ty[2], p3 = v.ty[3];
                    float y0 = 0.0f, y1 = 0.0f, y2 = 0.0f, y3 = 0.0f;
                    for (int iter = 0; iter < 2; iter++) {
                        const float t0 = tanhGain(inDrive - fourK * p3);
                        const float t1 = tanhGain(p0);
                        const float t2 = tanhGain(p1);
                        const float t3 = tanhGain(p2);
                        const float t4 = tanhGain(p3);
                        const float r0 = 1.0f / (1.0f + g * t1);
                        const float r1 = 1.0f / (1.0f + g * t2);
                        const float r2 = 1.0f / (1.0f + g * t3);
                        const float r3 = 1.0f / (1.0f + g * t4);
                        const float a0 = g * t0 * r0, b0 = v.y[0] * r0;
                        const float a1 = g * t1 * r1, b1 = v.y[1] * r1;
                        const float a2 = g * t2 * r2, b2 = v.y[2] * r2;
                        const float a3 = g * t3 * r3, b3 = v.y[3] * r3;
                        const float G4 = a0 * a1 * a2 * a3;
                        const float S4 = a3 * (a2 * (a1 * b0 + b1) + b2) + b3;
                        y3 = (G4 * inDrive + S4) / (1.0f + fourK * G4);
                        const float u0 = inDrive - fourK * y3;
                        y0 = a0 * u0 + b0;
                        y1 = a1 * y0 + b1;
                        y2 = a2 * y1 + b2;
                        p0 = y0;
                        p1 = y1;
                        p2 = y2;
                        p3 = y3;
                    }
                    v.y[0] = 2.0f * y0 - v.y[0];
                    v.y[1] = 2.0f * y1 - v.y[1];
                    v.y[2] = 2.0f * y2 - v.y[2];
                    v.y[3] = 2.0f * y3 - v.y[3];
                    v.ty[0] = y0;
                    v.ty[1] = y1;
                    v.ty[2] = y2;
                    v.ty[3] = y3;
                    v.fbz = y3;
                    const float tap = poles == 0 ? y0 : (poles == 1 ? y1 : (poles == 2 ? y2 : y3));
                    const float filtered = tap * poleGain;
                    if (hasOverload) {
                        const float clipped = (tanhApprox(filtered * driveGain + bias) - biasOut) * driveComp;
                        oversampled[s] = filtered + (clipped - filtered) * overload;
                    } else {
                        oversampled[s] = filtered;
                    }
                }
                v.osc2Out = v.edge2;
                for (int m = os, stage = os / 4; m > 1; m /= 2, stage--)
                    for (int j = 0; j < m / 2; j++)
                        oversampled[j] = halfBandDown(v.hb[stage].x, v.hb[stage].y, HB_COEFS[stage], HB_TAPS[stage],
                                                      oversampled[2 * j], oversampled[2 * j + 1]);

                // The asymmetric clipping leaves DC. The VCA has its own soft ceiling.
                const float dc = oversampled[0] - v.dcx + dcCoef * v.dcy;
                v.dcx = oversampled[0];
                v.dcy = dc;
                float sig = dc;
                if (hpfActive) {
                    const float v3 = sig - v.hpfIc2;
                    const float v1 = hpfA1 * v.hpfIc1 + hpfA2 * v3;
                    const float v2 = v.hpfIc2 + hpfA2 * v.hpfIc1 + hpfA3 * v3;
                    v.hpfIc1 = 2.0f * v1 - v.hpfIc1;
                    v.hpfIc2 = 2.0f * v2 - v.hpfIc2;
                    if (std::fabs(v.hpfIc1) < 1e-20f) v.hpfIc1 = 0.0f;
                    if (std::fabs(v.hpfIc2) < 1e-20f) v.hpfIc2 = 0.0f;
                    const float hp = sig - HPF_K * v1 - v2;
                    sig += (hp - sig) * hpfMix;
                }
                const float amp = v.ampFrom + (v.ampTo - v.ampFrom) * t;
                float out = tanhApprox(1.15f * sig * amp) / 1.15f * OUTPUT_GAIN;
                if (shapeBody) {
                    // Keep the VCA's soft ceiling ahead of the spectral weighting.
                    const float normalized = out / std::max(0.001f, amp);
                    out += amp * (v.body.process(normalized) - normalized);
                }
                if (v.join < 1.0f) {
                    v.join = std::min(1.0f, v.join + 1.0f / (0.0045f * sampleRate));
                    out *= v.join * v.join * (3.0f - 2.0f * v.join);
                }
                const float gL = v.gainLFrom + (v.gainLTo - v.gainLFrom) * t;
                const float gR = v.gainRFrom + (v.gainRTo - v.gainRFrom) * t;
                L[done + i] += out * gL;
                R[done + i] += out * gR;
            }
            if (v.running) {
                for (int k = 0; k < 4; k++) {
                    v.y[k] = flushDenorm(v.y[k]);
                    v.ty[k] = flushDenorm(v.ty[k]);
                }
                v.fbz = flushDenorm(v.fbz);
                v.dcy = flushDenorm(v.dcy);
                v.coupling = flushDenorm(v.coupling);
                v.edge1 = flushDenorm(v.edge1);
                v.edge2 = flushDenorm(v.edge2);
                for (int st = 0; st < 2; st++)
                    for (int k = 0; k < HB_TAPS[st]; k++) {
                        v.hb[st].x[k] = flushDenorm(v.hb[st].x[k]);
                        v.hb[st].y[k] = flushDenorm(v.hb[st].y[k]);
                    }
            }
        }
        if (analogBus || sumStage.drive > 0.0f)
            for (int i = done; i < done + len; ++i)
                sumStage.process(L[i], R[i], analogBus, sampleRate);
        if (!P[P_OUTPUT]) {
            std::fill(L + done, L + done + len, 0.0f);
            std::fill(R + done, R + done + len, 0.0f);
        }
        chunkPos = (chunkPos + len) % CHUNK;
        hostSamples += len;
        done += len;
    }
}

int Engine::voicesSounding() const
{
    return (int)std::count_if(voices, voices + VOICE_POOL, [](const Voice &v) { return v.env[1].stage != ST_IDLE; });
}

float Engine::lfoValue() const { return voices[0].lfo; }

float Engine::envValue(int which) const { return voices[0].env[which].level; }

bool Engine::arpRunning() const { return arpRuns; }
} // namespace sp
