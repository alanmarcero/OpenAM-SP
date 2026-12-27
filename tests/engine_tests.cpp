/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP) */
// Tests the engine against the owner's bank, without JUCE.
//   cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Release && cmake --build build-tests
//   build-tests/engine_tests presets/Alan-M_Slim_Phatty_Rev1.syx
#include "Engine.h"
#include "UnisonAudio.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using namespace sp;

static int failures;
#define CHECK(cond, ...)                                                                                      \
    do {                                                                                                      \
        if (!(cond)) { failures++; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

constexpr float SR = 48000.0f;
constexpr int MS = (int)SR / 1000;
constexpr int STEP = 6000;                           // samples in an arp step: 1/8 at 240 BPM

static std::pair<std::vector<float>, std::vector<float>> playStereo(Engine &engine, int samples)
{
    std::vector<float> left(samples), right(samples);
    for (int done = 0; done < samples; done += 64)
        engine.render(left.data() + done, right.data() + done, nullptr, std::min(64, samples - done));
    return {left, right};
}

static std::vector<float> play(Engine &engine, int samples)
{
    return playStereo(engine, samples).first;
}

static float rmsIn(const std::vector<float> &signal, int from, int to)
{
    double sum = 0.0;
    for (int i = from; i < to; i++) sum += (double)signal[i] * (double)signal[i];
    return (float)std::sqrt(sum / (double)std::max(1, to - from));
}

// The MIDI note from the rising zero crossings in [from, to), or -1 for silence.
static float noteIn(const std::vector<float> &signal, int from, int to)
{
    double first = -1.0, last = -1.0;
    int crossings = 0;
    for (int i = from + 1; i < to; i++) {
        if (signal[i - 1] >= 0.0f || signal[i] < 0.0f) continue;
        const double at = i - 1 + signal[i - 1] / (signal[i - 1] - signal[i]);
        if (first < 0.0) first = at;
        last = at;
        crossings++;
    }
    if (crossings < 3) return -1.0f;
    return 69.0f + 12.0f * std::log2((float)((crossings - 1) / (last - first) * SR) / 440.0f);
}

// A triangle and a fast volume EG make the pitch easy to measure.
static void cleanTone(Engine &engine)
{
    engine.setParam(P_OSC1_WAVE, 0);
    engine.setParam(P_VOL_R, 0);
    engine.prepare(SR);
}

static void testPresetsRender(const sp_dump_t &bank)
{
    // Each preset plays at 44.1, 48, and 96 kHz with mod wheel down and up separately, checking both L & R.
    for (int index = 0; index < SP_BANK_PRESETS; index++) {
        const Program preset{bank.preset[index]};
        for (float sampleRate : {44100.0f, 48000.0f, 96000.0f}) {
            for (float wheel : {0.0f, 1.0f}) {
                Engine engine;
                for (int param = 0; param < NPATCH; param++) engine.setParam(param, programValue(preset, param));
                engine.prepare(sampleRate);
                engine.modWheel(wheel);

                auto renderHold = [&](int note, float sec) {
                    engine.noteOn(note, 100);
                    auto held = playStereo(engine, (int)(sec * sampleRate));
                    engine.noteOff(note);
                    auto tail = playStereo(engine, (int)(0.1f * sampleRate));
                    held.first.insert(held.first.end(), tail.first.begin(), tail.first.end());
                    held.second.insert(held.second.end(), tail.second.begin(), tail.second.end());
                    return held;
                };

                float peakL = 0.0f, peakR = 0.0f;
                bool finite = true;
                double sumL = 0.0, sumR = 0.0;
                size_t totalFrames = 0;
                for (int note : {36, 48, 60, 72}) {
                    const auto [L, R] = renderHold(note, 0.5f);
                    totalFrames += L.size();
                    for (size_t i = 0; i < L.size(); i++) {
                        if (!std::isfinite(L[i]) || !std::isfinite(R[i])) finite = false;
                        peakL = std::max(peakL, std::fabs(L[i]));
                        peakR = std::max(peakR, std::fabs(R[i]));
                        sumL += (double)L[i] * (double)L[i];
                        sumR += (double)R[i] * (double)R[i];
                    }
                }
                if (peakL < 0.002f || peakR < 0.002f) {
                    const auto [L, R] = renderHold(60, 1.5f);
                    totalFrames += L.size();
                    for (size_t i = 0; i < L.size(); i++) {
                        if (!std::isfinite(L[i]) || !std::isfinite(R[i])) finite = false;
                        peakL = std::max(peakL, std::fabs(L[i]));
                        peakR = std::max(peakR, std::fabs(R[i]));
                        sumL += (double)L[i] * (double)L[i];
                        sumR += (double)R[i] * (double)R[i];
                    }
                }
                const float rmsL = (float)std::sqrt(sumL / (double)std::max<size_t>(1, totalFrames));
                const float rmsR = (float)std::sqrt(sumR / (double)std::max<size_t>(1, totalFrames));
                CHECK(finite && peakL < 1.5f && peakR < 1.5f,
                      "preset %d @%.0f Hz mw=%.0f: finite %d, peakL %.3f, peakR %.3f",
                      index + 1, sampleRate, wheel, finite, peakL, peakR);
                CHECK(rmsL > 1e-4f && rmsR > 1e-4f && peakL > 0.002f && peakR > 0.002f,
                      "preset %d @%.0f Hz mw=%.0f: silent/quiet rmsL=%.5f rmsR=%.5f peakL=%.4f peakR=%.4f",
                      index + 1, sampleRate, wheel, rmsL, rmsR, peakL, peakR);
            }
        }
    }
}

static void testPriorityLow()
{
    Engine engine;
    engine.setParam(P_VOICES, 0);
    engine.setParam(P_KB_PRIORITY, PR_LOW);
    cleanTone(engine);

    engine.noteOn(60, 100);
    engine.noteOn(55, 100);
    engine.noteOn(64, 100);
    const float held = noteIn(play(engine, 100 * MS), 30 * MS, 100 * MS);
    engine.noteOff(55);
    const float after = noteIn(play(engine, 100 * MS), 30 * MS, 100 * MS);

    CHECK(std::fabs(held - 55.0f) < 0.3f, "LOW: keys 60, 55, 64 play %.2f, not 55", held);
    CHECK(std::fabs(after - 60.0f) < 0.3f, "LOW: letting 55 go plays %.2f, not 60", after);
}

static void testPriorityHigh()
{
    Engine engine;
    engine.setParam(P_VOICES, 0);
    engine.setParam(P_KB_PRIORITY, PR_HIGH);
    cleanTone(engine);

    engine.noteOn(60, 100);
    engine.noteOn(64, 100);
    engine.noteOn(55, 100);
    const float held = noteIn(play(engine, 100 * MS), 30 * MS, 100 * MS);
    engine.noteOff(64);
    const float after = noteIn(play(engine, 100 * MS), 30 * MS, 100 * MS);

    CHECK(std::fabs(held - 64.0f) < 0.3f, "HIGH: keys 60, 64, 55 play %.2f, not 64", held);
    CHECK(std::fabs(after - 60.0f) < 0.3f, "HIGH: letting 64 go plays %.2f, not 60", after);
}

// The default is KB PRIORITY GLOB with the global priority LAST.
static void testPriorityLast()
{
    Engine engine;
    engine.setParam(P_VOICES, 0);
    cleanTone(engine);

    engine.noteOn(60, 100);
    engine.noteOn(64, 100);
    engine.noteOn(55, 100);
    const float held = noteIn(play(engine, 100 * MS), 30 * MS, 100 * MS);
    engine.noteOff(55);
    const float after = noteIn(play(engine, 100 * MS), 30 * MS, 100 * MS);

    CHECK(std::fabs(held - 55.0f) < 0.3f, "LAST: keys 60, 64, 55 play %.2f, not 55", held);
    CHECK(std::fabs(after - 64.0f) < 0.3f, "LAST: letting 55 go plays %.2f, not 64", after);
}

// A 0.2 s attack (2356) and a half sustain show where the EG starts again after a legato note.
static std::pair<float, float> envAroundLegatoNote(int gate)
{
    Engine engine;
    engine.setParam(P_VOICES, 0);
    cleanTone(engine);
    engine.setParam(P_GATE, gate);
    engine.setParam(P_VOL_A, 2356);
    engine.setParam(P_VOL_D, 0);
    engine.setParam(P_VOL_S, 2048);
    engine.noteOn(60, 100);
    play(engine, 1500 * MS);
    const float before = engine.envValue(1);
    engine.noteOn(64, 100);
    play(engine, 2 * MS);
    return {before, engine.envValue(1)};
}

static void testGateLegatoOn()
{
    const auto [before, after] = envAroundLegatoNote(GT_LEGATO_ON);
    CHECK(std::fabs(before - 0.5f) < 0.01f && std::fabs(after - before) < 0.002f,
          "LEG ON: a legato note moves the EG from %.3f to %.3f", before, after);
}

static void testGateLegatoOff()
{
    const auto [before, after] = envAroundLegatoNote(GT_LEGATO_OFF);
    CHECK(after > before + 0.005f && after < before + 0.1f,
          "LEG OFF: a legato note does not restart the EG from its level: %.3f, then %.3f", before, after);
}

static void testGateEgReset()
{
    const auto [before, after] = envAroundLegatoNote(GT_EG_RESET);
    CHECK(after < 0.05f, "EGR RESET: a legato note does not restart the EG from zero: %.3f, then %.3f", before, after);
}

// GLIDE RATE 3228 is a 0.2 s lag, so the pitch still moves 45 ms after key 72.
static float noteAfterSecondKey(int glide, int legatoOnly, bool overlap)
{
    Engine engine;
    engine.setParam(P_VOICES, 0);
    engine.setParam(P_GLIDE_ON, glide);
    engine.setParam(P_GLIDE_LEGATO, legatoOnly);
    engine.setParam(P_GLIDE_RATE, 3228);
    cleanTone(engine);
    engine.noteOn(48, 100);
    play(engine, 300 * MS);
    if (!overlap) engine.noteOff(48);
    engine.noteOn(72, 100);
    return noteIn(play(engine, 50 * MS), 5 * MS, 45 * MS);
}

static void testGlideOn()
{
    const float note = noteAfterSecondKey(1, 0, true);
    CHECK(note > 49.0f && note < 60.0f, "glide on: 48 then 72 plays %.2f at first, not a note on the way", note);
}

static void testGlideOff()
{
    const float note = noteAfterSecondKey(0, 0, true);
    CHECK(std::fabs(note - 72.0f) < 0.3f, "glide off: 48 then 72 plays %.2f at first, not 72", note);
}

static void testGlideLegatoOnly()
{
    const float apart = noteAfterSecondKey(1, 1, false);
    const float legato = noteAfterSecondKey(1, 1, true);
    CHECK(std::fabs(apart - 72.0f) < 0.3f, "glide LEGATO: a detached 72 plays %.2f at first, not 72", apart);
    CHECK(legato > 49.0f && legato < 60.0f, "glide LEGATO: a legato 72 plays %.2f at first, not a note on the way", legato);
}

static void testSelfOscillation()
{
    const float cutoffNote = 69.0f + 12.0f * std::log2(cutoffHz(2048) / 440.0f);
    for (int poles = 0; poles < 4; poles++) {
        Engine engine;
        engine.setParam(P_OSC1_LEVEL, 0);
        engine.setParam(P_RESONANCE, 4095);
        engine.setParam(P_POLES, poles);
        engine.setParam(P_CUTOFF, 2048);
        engine.prepare(SR);

        engine.noteOn(60, 100);
        const std::vector<float> output = play(engine, 1500 * MS);

        const float early = *std::max_element(output.begin() + 500 * MS, output.begin() + 1000 * MS);
        const float late = *std::max_element(output.begin() + 1000 * MS, output.end());
        const float offset = noteIn(output, 1000 * MS, 1500 * MS) - cutoffNote;
        CHECK(late > 0.1f && std::fabs(late - early) < 0.02f * late, "%d poles: no steady tone (peaks %.3f, then %.3f)",
              poles + 1, early, late);
        CHECK(std::fabs(offset) < 1.0f, "%d poles: the tone is %.2f semitones from the cutoff", poles + 1, offset);
    }
}

// The same events land on the same samples, between blocks of `block` samples.
static std::vector<float> renderInBlocks(int block)
{
    Engine engine;
    engine.setParam(P_GLIDE_ON, 1);
    engine.setParam(P_MOD_AMOUNT, 3500);
    engine.setParam(P_MOD_DST2, MD_FILTER + 1);
    engine.setParam(P_LFO_KB_TRIG, LT_ON);
    engine.setParam(P_OSC2_LEVEL, 3000);
    engine.setParam(P_SYNC, 1);
    engine.setParam(P_RESONANCE, 3000);
    engine.setParam(P_CUTOFF, 2500);
    engine.setParam(P_OVERLOAD, 2000);
    engine.setParam(P_POLES, 1);
    engine.prepare(SR);
    struct Event {
        int at;
        void (*apply)(Engine &);
    };
    const Event events[] = {
        {0, [](Engine &target) { target.noteOn(48, 100); }},
        {3001, [](Engine &target) { target.noteOn(55, 100); }},
        {9000, [](Engine &target) { target.controller(1, 100); }},
        {15013, [](Engine &target) { target.noteOff(55); }},
        {20000, [](Engine &target) { target.noteOff(48); }},
        {30000, [](Engine &) {}},
    };
    std::vector<float> left(30000), right(30000), input(30000);
    for (size_t i = 0; i < input.size(); i++) input[i] = 0.3f * std::sin(0.05f * (float)i);
    int pos = 0;
    for (const Event &event : events) {
        while (pos < event.at) {
            const int len = std::min(block, event.at - pos);
            engine.render(left.data() + pos, right.data() + pos, input.data() + pos, len);
            pos += len;
        }
        event.apply(engine);
    }
    return left;
}

static void testBlockSizeIndependence()
{
    const std::vector<float> reference = renderInBlocks(512);
    CHECK(renderInBlocks(1) == reference, "blocks of 1 sample change the output");
    CHECK(renderInBlocks(7) == reference, "blocks of 7 samples change the output");
    CHECK(renderInBlocks(64) == reference, "blocks of 64 samples change the output");
}

static void testCcKnob7Bit()
{
    Engine engine;
    const int param = engine.controller(CC_MAP[P_CUTOFF].cc, 64);
    CHECK(param == P_CUTOFF && engine.param(P_CUTOFF) == 2064, "CUTOFF's CC at 64: parameter %d, value %d, not 2064",
          param, engine.param(P_CUTOFF));
}

static void testCcKnob14Bit()
{
    Engine engine;
    engine.controller(CC_MAP[P_CUTOFF].cc, 64);
    const int param = engine.controller(CC_MAP[P_CUTOFF].cc + 32, 100);
    CHECK(param == P_CUTOFF && engine.param(P_CUTOFF) == 2073,
          "CUTOFF's MSB 64 and LSB 100: parameter %d, value %d, not 2073", param, engine.param(P_CUTOFF));
}

static void testCcSwitch()
{
    Engine engine;
    const int param = engine.controller(CC_MAP[P_POLES].cc, 70);
    CHECK(param == P_POLES && engine.param(P_POLES) == 2, "POLES' CC at 70: parameter %d, value %d, not 2 (3 poles)",
          param, engine.param(P_POLES));
}

static void testCcArpOctaves()
{
    Engine engine;
    const int cc = CC_MAP[P_ARP_OCTAVES].cc;
    engine.controller(cc, 0);
    const int lowest = engine.param(P_ARP_OCTAVES);
    engine.controller(cc, 71);
    const int plusOne = engine.param(P_ARP_OCTAVES);
    engine.controller(cc, 127);
    const int highest = engine.param(P_ARP_OCTAVES);
    CHECK(lowest == -3 && plusOne == 1 && highest == 3, "ARP OCTAVES' CC at 0, 71, 127: %d, %d, %d, not -3, 1, 3",
          lowest, plusOne, highest);
}

// CC 103 (OS 3.1 chart) picks the LFO clock division in steps of 6: 0 is 1/32 T, 54 is 1/4, 126 is 4 WH.
static void testCcLfoClockDivision()
{
    Engine engine;
    engine.prepare(SR);
    engine.host(false, 0.0, 120.0);
    const int unsynced = engine.controller(103, 54);
    const int freeRate = engine.param(P_MOD_RATE);
    engine.setParam(P_LFO_SYNC, 1);
    const int synced = engine.controller(103, 54);

    // The LFO's rising zero crossings give its period. A 1/4 note at 120 BPM is 24000 samples.
    std::vector<int> rising;
    std::vector<float> left(16), right(16);
    float previous = engine.lfoValue();
    for (int at = 16; at <= 3 * 24000; at += 16) {
        engine.render(left.data(), right.data(), nullptr, 16);
        if (previous < 0.0f && engine.lfoValue() >= 0.0f) rising.push_back(at);
        previous = engine.lfoValue();
    }
    const int period = rising.size() >= 2 ? rising[1] - rising[0] : 0;
    engine.controller(103, 0);
    const int shortest = engine.param(P_MOD_RATE);
    engine.controller(103, 126);
    const int longest = engine.param(P_MOD_RATE);

    CHECK(unsynced == -1 && freeRate == PARAMS[P_MOD_RATE].def && synced == P_MOD_RATE
              && Engine::controllerParamForCc(103) == P_MOD_RATE,
          "CC 103: %d with LFO SYNC off (MOD RATE %d), %d with it on, not -1 and MOD RATE", unsynced, freeRate, synced);
    CHECK(std::abs(period - 24000) <= 32, "CC 103 at 54 (1/4 at 120 BPM) gives an LFO period of %d samples, not 24000",
          period);
    CHECK(shortest == PARAMS[P_MOD_RATE].hi && longest == PARAMS[P_MOD_RATE].lo,
          "CC 103 at 0 and 126 set MOD RATE to %d and %d, not its top and bottom", shortest, longest);
}

// Full MOD AMOUNT on pitch at 6 Hz (MOD RATE 1780).
static std::vector<float> wheelNote(void (*setWheel)(Engine &))
{
    Engine engine;
    engine.setParam(P_MOD_AMOUNT, 4095);
    engine.setParam(P_MOD_RATE, 1780);
    cleanTone(engine);
    setWheel(engine);
    engine.noteOn(60, 100);
    return play(engine, 200 * MS);
}

static void testCcModWheel()
{
    Engine engine;
    const int msb = engine.controller(1, 127);
    const int lsb = engine.controller(33, 0);
    const std::vector<float> full = wheelNote([](Engine &target) { target.modWheel(1.0f); });
    const std::vector<float> half = wheelNote([](Engine &target) { target.modWheel(8192.0f / 16383.0f); });

    CHECK(msb == -1 && lsb == -1, "the mod wheel CCs return parameters %d and %d", msb, lsb);
    CHECK(wheelNote([](Engine &target) { target.controller(1, 127); }) == full, "CC 1 at 127 is not the full mod wheel");
    CHECK(wheelNote([](Engine &target) {
              target.controller(1, 64);
              target.controller(33, 0);
          }) == half,
          "CC 1 at 64 with CC 33 at 0 is not the mod wheel at 8192 / 16383");
}

static void testModWheelZero()
{
    const std::vector<float> wheelDown = wheelNote([](Engine &) {});
    const std::vector<float> noAmount = wheelNote([](Engine &target) { target.setParam(P_MOD_AMOUNT, 0); });
    const std::vector<float> wheelUp = wheelNote([](Engine &target) { target.modWheel(1.0f); });
    CHECK(wheelDown == noAmount, "full MOD AMOUNT with the mod wheel at 0 modulates");
    CHECK(wheelUp != noAmount, "full MOD AMOUNT with the mod wheel up does not modulate");
}

static void testDefaultPolyphony24()
{
    Engine engine;
    cleanTone(engine);
    CHECK(engine.param(P_VOICES) == NVOICES - 1 && POLY_VOICES[engine.param(P_VOICES)] == 24,
          "default startup polyphony is index %d (%d voices), not 24 voices",
          engine.param(P_VOICES), POLY_VOICES[engine.param(P_VOICES)]);

    int note = 36;
    while (note < 60) {
        engine.noteOn(note, 100);
        note++;
    }
    play(engine, 20 * MS);
    const int full = engine.voicesSounding();
    engine.noteOn(60, 100);
    play(engine, 20 * MS);
    CHECK(full == 24 && engine.voicesSounding() == 24,
          "default 24-voice polyphony sounded %d then %d voices, not 24", full, engine.voicesSounding());
}

// VOLUME VELOCITY 15 makes velocity 1 almost silent, so the loud notes' pitch shows.
static void polyTone(Engine &engine)
{
    engine.setParam(P_VOICES, 1);
    engine.setParam(P_VOL_SENS, 15);
    cleanTone(engine);
}

static void testPolyRoundRobin()
{
    Engine engine;
    polyTone(engine);

    engine.noteOn(48, 127);
    engine.noteOn(50, 1);
    engine.noteOn(52, 1);
    engine.noteOn(53, 1);
    play(engine, 20 * MS);
    const int fourKeys = engine.voicesSounding();
    engine.noteOn(60, 127);
    const float fifth = noteIn(play(engine, 100 * MS), 30 * MS, 100 * MS);

    CHECK(fourKeys == 4 && engine.voicesSounding() == 4, "four keys sound %d voices, five keys %d, not 4", fourKeys,
          engine.voicesSounding());
    CHECK(std::fabs(fifth - 60.0f) < 0.3f, "the fifth key does not take over the first key's voice: %.2f", fifth);
}

static void testPolyStolenReplay()
{
    Engine engine;
    polyTone(engine);
    engine.noteOn(48, 127);
    engine.noteOn(50, 1);
    engine.noteOn(52, 1);
    engine.noteOn(53, 1);
    engine.noteOn(60, 127);
    play(engine, 20 * MS);

    engine.noteOff(60);
    const float replayed = noteIn(play(engine, 100 * MS), 30 * MS, 100 * MS);

    CHECK(std::fabs(replayed - 48.0f) < 0.3f && engine.voicesSounding() == 4,
          "letting the fifth key go does not give its voice back to key 48: %.2f, %d voices", replayed,
          engine.voicesSounding());
}

static void testAllNotesOffResetsRoundRobin()
{
    Engine engine;
    polyTone(engine);
    engine.noteOn(48, 1);
    engine.noteOn(50, 1);
    play(engine, 20 * MS);

    engine.controller(123, 0);
    engine.noteOn(60, 127);
    play(engine, 20 * MS);

    CHECK(engine.envValue(1) > 0.9f, "after CC 123 the next key does not play voice 1 (its EG is at %.2f)",
          engine.envValue(1));
}

// The processor sends a custom table (.scl, .tun or MTS-ESP) in absolute cents, with the master tune in it.
static void testCustomTuningMasterTuneOnce()
{
    const float masterCents = 1200.0f * std::log2(442.0f / 440.0f);
    float cents[128];
    for (int n = 0; n < 128; n++) cents[n] = 100.0f * (float)n + masterCents;
    Engine engine;
    cleanTone(engine);
    engine.setVintageDriftScale(0.0f);
    engine.setMicrotuning(cents, masterCents, true);
    engine.noteOn(69, 100);
    const float note = noteIn(play(engine, 500 * MS), 100 * MS, 500 * MS);
    const float hz = 440.0f * std::exp2((note - 69.0f) / 12.0f);
    CHECK(std::fabs(hz - 442.0f) < 0.05f, "A4 = 442 Hz with a custom 12-note equal table plays %.2f Hz, not 442", hz);
}

// A grid controller can play one note on two MPE channels. A note-off on the first channel must not end the second.
static void testMpeNoteOffChannel()
{
    Engine engine;
    engine.setParam(P_VOICES, 2);
    cleanTone(engine);
    engine.setMpeConfig(true, 48);
    engine.noteOnMpe(60, 100, 2);
    play(engine, 100 * MS);
    engine.noteOnMpe(60, 100, 3);
    const float held = rmsIn(play(engine, 200 * MS), 100 * MS, 200 * MS);
    engine.noteOffMpe(60, 2);
    const float after = rmsIn(play(engine, 200 * MS), 100 * MS, 200 * MS);
    CHECK(after > 0.5f * held, "MPE: the note-off on channel 2 ends note 60 held on channel 3 (RMS %.3f, was %.3f)",
          after, held);
    engine.noteOffMpe(60, 3);
    play(engine, 200 * MS);
    CHECK(engine.voicesSounding() == 0, "MPE: note 60 still sounds after its note-off on channel 3");
}

static void testEgReleaseOff()
{
    Engine engine;
    cleanTone(engine);
    engine.setParam(P_VOL_R, 4095);
    engine.setParam(P_EG_RELEASE, 0);

    engine.noteOn(60, 100);
    play(engine, 200 * MS);
    engine.noteOff(60);
    play(engine, 30 * MS);

    CHECK(engine.voicesSounding() == 0, "EGR RELEASE OFF: a 10 s release still sounds 30 ms after the key");
}

static void testSustainPedal()
{
    Engine engine;
    cleanTone(engine);
    engine.noteOn(60, 100);
    engine.controller(64, 127);
    engine.noteOff(60);
    play(engine, 100 * MS);
    const int held = engine.voicesSounding();
    engine.controller(64, 0);
    play(engine, 30 * MS);
    CHECK(held == 1 && engine.voicesSounding() == 0, "sustain: %d voices with the pedal down and %d after it, not 1 and 0",
          held, engine.voicesSounding());
}

// The arpeggiator on its internal clock: 1/8 steps at 240 BPM, a 50% gate, no extra octaves.
static void arpTone(Engine &engine)
{
    cleanTone(engine);
    engine.setParam(P_ARP_CLOCK, AC_INTERNAL);
    engine.setParam(P_TEMPO, 240);
    engine.setParam(P_ARP_DIV, 6);
    engine.setParam(P_ARP_GATE, AG_50);
    engine.setParam(P_ARP_OCTAVES, 0);
    engine.setParam(P_ARP_ON, 1);
}

// The notes of the next steps, measured in each gate's first 50 ms.
static std::vector<int> arpSteps(Engine &engine, int steps)
{
    const std::vector<float> output = play(engine, steps * STEP);
    std::vector<int> notes;
    for (int step = 0; step < steps; step++) {
        const float note = noteIn(output, step * STEP + 5 * MS, step * STEP + 55 * MS);
        const int rounded = (int)std::lround(note);
        notes.push_back(note < 0.0f ? -1 : rounded);
    }
    return notes;
}

static std::string joined(const std::vector<int> &notes)
{
    std::string text;
    for (int note : notes) text += std::to_string(note) + " ";
    return text;
}

static void testArpHostStart(double ppq)
{
    Engine engine;
    arpTone(engine);
    engine.setParam(P_ARP_CLOCK, AC_MIDI);
    engine.host(true, ppq, 120.0);
    engine.noteOn(60, 100);
    Engine::MidiOutEvent events[8];
    play(engine, 150 * MS);
    CHECK(engine.drainMidiOut(events, 8) == 2 && events[0].status == 0x90 && events[1].status == 0x80,
          "host clock repeated the first note at the nearby edge");
    play(engine, 240 * MS);
    CHECK(engine.drainMidiOut(events, 8) == 1 && events[0].status == 0x90,
          "host clock missed the following eighth note");
}

static void testArpUp()
{
    Engine engine;
    arpTone(engine);
    engine.noteOn(64, 100);
    engine.noteOn(60, 100);
    engine.noteOn(67, 100);
    const std::vector<int> notes = arpSteps(engine, 6);
    CHECK(notes == std::vector<int>({60, 64, 67, 60, 64, 67}), "UP LOOP plays %s", joined(notes).c_str());
}

static void testArpDown()
{
    Engine engine;
    arpTone(engine);
    engine.setParam(P_ARP_PATTERN, AP_DOWN);
    engine.noteOn(64, 100);
    engine.noteOn(60, 100);
    engine.noteOn(67, 100);
    const std::vector<int> notes = arpSteps(engine, 6);
    CHECK(notes == std::vector<int>({67, 64, 60, 67, 64, 60}), "DN plays %s", joined(notes).c_str());
}

static void testArpOrder()
{
    Engine engine;
    arpTone(engine);
    engine.setParam(P_ARP_PATTERN, AP_ORDER);
    engine.noteOn(64, 100);
    engine.noteOn(60, 100);
    engine.noteOn(67, 100);
    const std::vector<int> notes = arpSteps(engine, 6);
    CHECK(notes == std::vector<int>({64, 60, 67, 64, 60, 67}), "ORDER plays %s", joined(notes).c_str());
}

static void testArpBackForth()
{
    Engine engine;
    arpTone(engine);
    engine.setParam(P_ARP_MODE, AM_BACK_FORTH);
    engine.noteOn(64, 100);
    engine.noteOn(60, 100);
    engine.noteOn(67, 100);
    const std::vector<int> notes = arpSteps(engine, 7);
    CHECK(notes == std::vector<int>({60, 64, 67, 64, 60, 64, 67}), "BACK/FORTH plays %s", joined(notes).c_str());
}

static void testArpOnce()
{
    Engine engine;
    arpTone(engine);
    engine.setParam(P_ARP_MODE, AM_ONCE);
    engine.noteOn(64, 100);
    engine.noteOn(60, 100);
    engine.noteOn(67, 100);
    const std::vector<int> pass = arpSteps(engine, 5);
    engine.noteOn(72, 100);
    const std::vector<int> again = arpSteps(engine, 5);
    CHECK(pass == std::vector<int>({60, 64, 67, -1, -1}), "ONCE plays %s", joined(pass).c_str());
    CHECK(again == std::vector<int>({60, 64, 67, 72, -1}), "ONCE after a new key plays %s", joined(again).c_str());
}

static void testArpOctaves()
{
    Engine up, down;
    arpTone(up);
    arpTone(down);
    up.setParam(P_ARP_OCTAVES, 1);
    down.setParam(P_ARP_OCTAVES, -1);
    up.noteOn(60, 100);
    up.noteOn(64, 100);
    down.noteOn(60, 100);
    down.noteOn(64, 100);
    const std::vector<int> upNotes = arpSteps(up, 5);
    const std::vector<int> downNotes = arpSteps(down, 5);
    CHECK(upNotes == std::vector<int>({60, 64, 72, 76, 60}), "OCTAVES +1 plays %s", joined(upNotes).c_str());
    CHECK(downNotes == std::vector<int>({60, 64, 48, 52, 60}), "OCTAVES -1 plays %s", joined(downNotes).c_str());
}

static void testArpLatch()
{
    Engine engine;
    arpTone(engine);
    engine.setParam(P_ARP_LATCH, 1);
    engine.noteOn(60, 100);
    engine.noteOn(64, 100);
    const std::vector<int> held = arpSteps(engine, 2);
    engine.noteOff(60);
    engine.noteOff(64);
    const std::vector<int> latched = arpSteps(engine, 2);
    engine.noteOn(67, 100);
    const std::vector<int> fresh = arpSteps(engine, 2);
    CHECK(held == std::vector<int>({60, 64}) && latched == held, "LATCH: held %s, let go %s", joined(held).c_str(),
          joined(latched).c_str());
    CHECK(fresh == std::vector<int>({67, 67}), "LATCH: a key after all were let go plays %s, not a new list",
          joined(fresh).c_str());
}

// The volume EG decays to 0 within a step (VOLUME DECAY 1739 is 50 ms), so an EG restart shows.
static std::pair<int, float> arpGateAt(int gateLength, int samples)
{
    Engine engine;
    engine.setParam(P_VOICES, 0);
    arpTone(engine);
    engine.setParam(P_ARP_GATE, gateLength);
    engine.setParam(P_VOL_D, 1739);
    engine.setParam(P_VOL_S, 0);
    engine.noteOn(60, 100);
    play(engine, samples);
    return {engine.voicesSounding(), engine.envValue(1)};
}

static void testArpGateHalf()
{
    const int half = arpGateAt(AG_50, 3 * STEP / 4).first;
    const int full = arpGateAt(AG_100, 3 * STEP / 4).first;
    CHECK(half == 0 && full == 1, "3/4 into a step, gate 50%% sounds %d voices and gate 100%% %d, not 0 and 1", half,
          full);
}

static void testArpGateLegato()
{
    const float restarted = arpGateAt(AG_100, STEP + 5 * MS).second;
    const float legato = arpGateAt(AG_OVER_100, STEP + 5 * MS).second;
    CHECK(restarted > 0.3f && legato < 0.05f, "5 ms into the second step the EG is at %.2f for gate 100%% and %.2f past 100%%",
          restarted, legato);
}

// POLY 8 at gate >100% with keys C-E-G, 3/4 into the sixth step.
static int arpOverlapVoices(int unison)
{
    Engine engine;
    engine.setParam(P_VOICES, 2);
    engine.setParam(P_UNISON, unison);
    engine.setParam(P_UNISON_VOICES, 2);
    arpTone(engine);
    engine.setParam(P_ARP_GATE, AG_OVER_100);
    engine.noteOn(60, 100);
    engine.noteOn(64, 100);
    engine.noteOn(67, 100);
    play(engine, 5 * STEP + 3 * STEP / 4);
    return engine.voicesSounding();
}

static void testArpGatePolyOverlap()
{
    const int poly = arpOverlapVoices(UN_OFF);
    const int polyUnison = arpOverlapVoices(UN_POLY);
    CHECK(poly == 1 && polyUnison == 2,
          "past 100%% in POLY each step must end: %d voices sound in POLY and %d in POLY UNISON x2, not 1 and 2", poly,
          polyUnison);
}

static void testArpOffKeepsHeldNotes()
{
    Engine engine;
    arpTone(engine);
    engine.noteOn(60, 100);
    play(engine, STEP);
    engine.setParam(P_ARP_ON, 0);
    const float note = noteIn(play(engine, 100 * MS), 30 * MS, 100 * MS);
    CHECK(std::fabs(note - 60.0f) < 0.3f, "ARP off with key 60 held plays %.2f, not 60", note);
}

static void testUnisonMonoVoicesAndLiveChange()
{
    Engine engine;
    engine.setParam(P_UNISON, UN_MONO);
    engine.setParam(P_UNISON_VOICES, 2);
    engine.setParam(P_UNISON_DETUNE, 15);
    cleanTone(engine);

    engine.noteOn(60, 100);
    play(engine, 30 * MS);
    const int v2 = engine.voicesSounding();

    engine.setParam(P_UNISON_VOICES, 8);
    play(engine, 30 * MS);
    const int v8 = engine.voicesSounding();

    engine.setParam(P_UNISON_VOICES, 24);
    const std::vector<float> big = play(engine, 60 * MS);
    const int v24 = engine.voicesSounding();
    const auto [lo, hi] = std::minmax_element(big.begin(), big.end());
    const float peak24 = std::max(-*lo, *hi);

    engine.setParam(P_UNISON_VOICES, 4);
    play(engine, 50 * MS);
    const int v4 = engine.voicesSounding();

    engine.noteOff(60);
    play(engine, 50 * MS);
    const int v0 = engine.voicesSounding();

    CHECK(v2 == 2 && v8 == 8 && v24 == 24 && v4 == 4 && v0 == 0,
          "mono unison live voice counts: %d, %d, %d, %d, %d (expected 2, 8, 24, 4, 0)", v2, v8, v24, v4, v0);
    CHECK(std::isfinite(peak24) && peak24 > 0.1f && peak24 < 3.0f, "24-voice unison peak %.2f out of bounds", peak24);
}

static void testUnisonDetuneEffect()
{
    CHECK(openam_unison::Settings{}.model == 1, "AnalogUnison default model should be 1 (Analog 60%%)");
    {
        const double p0 = openam_unison::pan(0, 2);
        const double p1 = openam_unison::pan(1, 2);
        CHECK(std::fabs(p0 + 0.70710678) < 1e-6 && std::fabs(p1 - 0.70710678) < 1e-6
                  && std::fabs((p0 * p0 + p1 * p1) * 0.5 - 0.5) < 1e-6,
              "Analog 2-voice pan should be +/-0.70710678 (meanSq=0.500)");
    }
    const auto heldClassic = [](bool resize) {
        Engine synth;
        synth.setAnalogUnison(0, 1.0f, 1.0f);
        synth.setParam(P_UNISON, UN_MONO);
        synth.setParam(P_UNISON_VOICES, 8);
        cleanTone(synth);
        synth.noteOn(60, 100);
        play(synth, 100 * MS);
        if (resize) {
            synth.setParam(P_UNISON_VOICES, 3);
            synth.setParam(P_UNISON_VOICES, 8);
        }
        return playStereo(synth, 20 * MS);
    };
    CHECK(heldClassic(true) == heldClassic(false), "Resizing Classic between samples restarted active oscillators");

    const auto renderStack = [](int model, float body, bool pair, bool poly) {
        Engine synth;
        synth.setParam(P_UNISON, poly ? UN_POLY : UN_MONO);
        synth.setParam(P_UNISON_VOICES, 8);
        synth.setParam(P_OSC2_LEVEL, pair ? 4095 : 0);
        synth.setParam(P_OSC2_FREQ, 2062);
        synth.setAnalogUnison(model, 1.0f, body);
        synth.prepare(SR);
        synth.noteOn(60, 100);
        return play(synth, 2000 * MS);
    };
    const auto analog = renderStack(1, 1, false, false);
    const auto classic = renderStack(0, 1, false, false);
    CHECK(rmsIn(analog, 10 * MS, 50 * MS) > rmsIn(classic, 10 * MS, 50 * MS), "weak mono unison attack");
    CHECK(unison_test::dipDb(analog) > -7.0, "analog SP dip %.2f", unison_test::dipDb(analog));
    CHECK(unison_test::dipDb(renderStack(1, 1, false, true)) > -7.0, "weak analog poly unison");
    CHECK(renderStack(1, 1, true, false) == renderStack(1, 0, true, false), "Body changed balanced VCO beating");

    Engine held;
    held.setAnalogUnison(1, 1, 1);
    held.setParam(P_UNISON, UN_MONO);
    held.setParam(P_UNISON_VOICES, 4);
    held.setParam(P_EG_RELEASE, 1);
    held.setParam(P_VOL_R, 4095);
    held.prepare(SR);
    held.noteOn(60, 100);
    play(held, 100 * MS);
    held.setParam(P_UNISON_VOICES, 16);
    play(held, 20 * MS);
    CHECK(held.voicesSounding() == 16, "Analog expansion while held");
    held.setParam(P_UNISON_VOICES, 4);
    play(held, 20 * MS);
    CHECK(held.voicesSounding() == 4, "Remove voices independently of release");
    held.noteOff(60);
    play(held, 50 * MS);
    CHECK(held.voicesSounding() == 4, "A real note-off still uses the patch release");

    auto renderDetune = [](int detune) {
        Engine engine;
        engine.setParam(P_UNISON, UN_MONO);
        engine.setParam(P_UNISON_VOICES, 4);
        engine.setParam(P_UNISON_DETUNE, detune);
        cleanTone(engine);
        engine.noteOn(60, 100);
        return play(engine, 250 * MS);
    };
    const std::vector<float> zero = renderDetune(0);
    const std::vector<float> wide = renderDetune(25);
    double diff = 0.0;
    for (size_t i = 0; i < zero.size(); i++) {
        const double d = (double)zero[i] - (double)wide[i];
        diff += d * d;
    }
    const float rmsDiff = (float)std::sqrt(diff / (double)zero.size());
    CHECK(rmsDiff > 0.05f, "unison detune 0 vs 25 ct RMS diff is %.4f (expected > 0.05)", rmsDiff);
}

static void testUnisonPolyChordsAndPartialRelease()
{
    Engine engine;
    // Leave P_VOICES at MONO (0) to verify POLY unison still plays chords immediately.
    engine.setParam(P_VOICES, 0);
    engine.setParam(P_UNISON, UN_POLY);
    engine.setParam(P_UNISON_VOICES, 4);
    engine.setParam(P_UNISON_DETUNE, 12);
    cleanTone(engine);

    engine.noteOn(60, 100);
    engine.noteOn(64, 100);
    engine.noteOn(67, 100);
    play(engine, 30 * MS);
    const int chord = engine.voicesSounding();

    engine.noteOff(64);
    play(engine, 50 * MS);
    const int partial = engine.voicesSounding();

    engine.noteOff(60);
    engine.noteOff(67);
    play(engine, 50 * MS);
    const int done = engine.voicesSounding();

    CHECK(chord == 12 && partial == 8 && done == 0,
          "poly unison chord/partial/release: %d, %d, %d (expected 12, 8, 0)", chord, partial, done);
}

static void testUnisonPolyStealingAt24Voices()
{
    Engine engine;
    engine.setParam(P_VOICES, 0);
    engine.setParam(P_UNISON, UN_POLY);
    engine.setParam(P_UNISON_VOICES, 24);
    cleanTone(engine);

    for (int note : {48, 52, 55, 60}) engine.noteOn(note, 100);
    play(engine, 20 * MS);
    const int fourNotes = engine.voicesSounding();

    engine.noteOn(64, 100);
    play(engine, 20 * MS);
    const int fiveNotes = engine.voicesSounding();

    engine.noteOff(64);
    play(engine, 40 * MS);
    const int replayed = engine.voicesSounding();

    for (int note : {48, 52, 55, 60}) engine.noteOff(note);
    play(engine, 50 * MS);
    const int done = engine.voicesSounding();

    CHECK(fourNotes == 96 && fiveNotes == 96 && replayed == 96 && done == 0,
          "24v poly unison stealing: %d, %d, %d, %d (expected 96, 96, 96, 0)", fourNotes, fiveNotes, replayed, done);
}

static void testUnisonPolySustainHold()
{
    Engine engine;
    engine.setParam(P_UNISON, UN_POLY);
    engine.setParam(P_UNISON_VOICES, 6);
    cleanTone(engine);

    engine.controller(64, 127);
    engine.noteOn(60, 100);
    engine.noteOn(64, 100);
    engine.noteOff(60);
    engine.noteOff(64);
    play(engine, 50 * MS);
    const int held = engine.voicesSounding();

    engine.controller(64, 0);
    play(engine, 50 * MS);
    const int after = engine.voicesSounding();

    CHECK(held == 12 && after == 0, "poly unison sustain: %d held, %d after (expected 12, 0)", held, after);
}

static void testUnisonStereoSpread()
{
    auto renderSpread = [](int spread, int model = 0, float globalSpread = 0.0f) {
        Engine engine;
        engine.setParam(P_UNISON, UN_MONO);
        engine.setParam(P_UNISON_VOICES, 6);
        engine.setParam(P_UNISON_DETUNE, 20);
        engine.setParam(P_UNISON_SPREAD, spread);
        cleanTone(engine);
        engine.setAnalogUnison(model, 1, 1);
        engine.setStereoVoiceSpread(globalSpread);
        engine.noteOn(60, 100);
        return playStereo(engine, 200 * MS);
    };

    const auto [mL, mR] = renderSpread(0);
    float maxMonoDiff = 0.0f;
    for (size_t i = 0; i < mL.size(); i++) maxMonoDiff = std::max(maxMonoDiff, std::fabs(mL[i] - mR[i]));
    CHECK(maxMonoDiff < 1e-6f, "unison spread 0%% is not mono (max |L-R| = %.6f)", maxMonoDiff);

    const auto global = renderSpread(0, 1, 1);
    CHECK(global.first != global.second && global == renderSpread(100, 1), "Global spread should widen the Analog stack");

    const auto [sL, sR] = renderSpread(100);
    std::vector<float> mid(sL.size()), side(sL.size());
    for (size_t i = 0; i < sL.size(); i++) {
        mid[i] = 0.5f * (sL[i] + sR[i]);
        side[i] = 0.5f * (sL[i] - sR[i]);
    }
    const float rmsL = rmsIn(sL, 20 * MS, 200 * MS);
    const float rmsR = rmsIn(sR, 20 * MS, 200 * MS);
    const float rmsMid = rmsIn(mid, 20 * MS, 200 * MS);
    const float rmsSide = rmsIn(side, 20 * MS, 200 * MS);
    CHECK(rmsSide > 0.2f * rmsMid, "unison spread 100%% is not wide stereo (side %.4f, mid %.4f)", rmsSide, rmsMid);
    CHECK(std::fabs(rmsL - rmsR) < 0.25f * std::max(rmsL, rmsR),
          "unison spread 100%% L/R imbalanced (L %.4f, R %.4f)", rmsL, rmsR);
}

static void testHpfAttenuationAndReset(const sp_dump_t &bank)
{
    auto renderNoteWithHpf = [](int note, int hpf) {
        Engine engine;
        engine.setParam(P_HPF, hpf);
        cleanTone(engine);
        engine.noteOn(note, 100);
        const std::vector<float> out = play(engine, 200 * MS);
        return rmsIn(out, 50 * MS, 200 * MS);
    };
    const float lowDry = renderNoteWithHpf(36, 0);
    const float lowCut = renderNoteWithHpf(36, 3200);
    CHECK(lowDry > 0.1f && lowCut < 0.12f * lowDry, "HPF low-end cut: dry %.4f, cut %.4f", lowDry, lowCut);

    const float highDry = renderNoteWithHpf(84, 0);
    const float highPass = renderNoteWithHpf(84, 1000);
    CHECK(highDry > 0.1f && highPass > 0.9f * highDry, "HPF high-end pass: dry %.4f, passed %.4f", highDry, highPass);

    Engine engine;
    engine.setParam(P_HPF, 2500);
    CHECK(engine.param(P_HPF) == 2500, "HPF param did not set to 2500");
    engine.setPatch(Program{bank.preset[1]});
    CHECK(engine.param(P_HPF) == 0, "setPatch did not reset HPF to 0 (got %d)", engine.param(P_HPF));
}

static void testFilterEgDecaysWhenVolumeEgIdle()
{
    auto renderSilence = [](Engine &engine, int totalSamples) {
        float L[256], R[256];
        for (int done = 0; done < totalSamples; done += 256)
            engine.render(L, R, nullptr, std::min(256, totalSamples - done));
    };

    for (int gate : {GT_LEGATO_OFF, GT_LEGATO_ON}) {
        Engine engine;
        engine.setParam(P_VOICES, 0);
        cleanTone(engine);
        engine.setParam(P_FLT_A, 2356);
        engine.setParam(P_FLT_D, 0);
        engine.setParam(P_FLT_S, 4095);
        engine.setParam(P_FLT_R, 4095);
        engine.setParam(P_VOL_A, 0);
        engine.setParam(P_VOL_D, 0);
        engine.setParam(P_VOL_S, 4095);
        engine.setParam(P_VOL_R, 0);
        engine.setParam(P_EG_AMOUNT, 4095);
        engine.setParam(P_EG_RELEASE, 1);
        engine.setParam(P_GATE, gate);
        engine.prepare(SR);

        engine.noteOn(60, 100);
        renderSilence(engine, 1500 * MS);
        const float held = engine.envValue(0);
        engine.noteOff(60);
        renderSilence(engine, 25 * (int)SR);
        const float afterSilence = engine.envValue(0);
        CHECK(held > 0.99f && engine.voicesSounding() == 0 && afterSilence == 0.0f,
              "SP-001 gate=%d: filter EG did not decay to 0 during silence (held=%.3f, after=%.4f, sounding=%d)",
              gate, held, afterSilence, engine.voicesSounding());

        engine.noteOn(60, 100);
        renderSilence(engine, 2 * MS);
        CHECK(engine.envValue(0) < 0.05f,
              "SP-001 gate=%d: detached retrigger started from stale filter EG %.4f", gate, engine.envValue(0));
    }

    // Rapid retrigger in LEG OFF preserves partial analog capacitor decay.
    Engine rapid;
    rapid.setParam(P_VOICES, 0);
    cleanTone(rapid);
    rapid.setParam(P_FLT_A, 2356);
    rapid.setParam(P_FLT_D, 0);
    rapid.setParam(P_FLT_S, 4095);
    rapid.setParam(P_FLT_R, 4095);
    rapid.setParam(P_VOL_A, 0);
    rapid.setParam(P_VOL_D, 0);
    rapid.setParam(P_VOL_S, 4095);
    rapid.setParam(P_VOL_R, 0);
    rapid.setParam(P_EG_AMOUNT, 4095);
    rapid.setParam(P_EG_RELEASE, 1);
    rapid.setParam(P_GATE, GT_LEGATO_OFF);
    rapid.prepare(SR);
    rapid.noteOn(60, 100);
    renderSilence(rapid, 1500 * MS);
    rapid.noteOff(60);
    renderSilence(rapid, 20 * MS);
    const float decayed = rapid.envValue(0);
    rapid.noteOn(60, 100);
    renderSilence(rapid, 2 * MS);
    CHECK(decayed > 0.95f && rapid.envValue(0) > 0.95f,
          "SP-001 rapid LEG OFF retrigger zeroed filter EG (decayed=%.4f, after=%.4f)", decayed, rapid.envValue(0));

    // EGR RELEASE OFF still releases filter EG in ~5 ms after volume EG finishes.
    Engine relOff;
    relOff.setParam(P_VOICES, 0);
    cleanTone(relOff);
    relOff.setParam(P_FLT_A, 0);
    relOff.setParam(P_FLT_D, 0);
    relOff.setParam(P_FLT_S, 4095);
    relOff.setParam(P_FLT_R, 4095);
    relOff.setParam(P_VOL_A, 0);
    relOff.setParam(P_VOL_D, 0);
    relOff.setParam(P_VOL_S, 4095);
    relOff.setParam(P_VOL_R, 0);
    relOff.setParam(P_EG_RELEASE, 0);
    relOff.prepare(SR);
    relOff.noteOn(60, 100);
    renderSilence(relOff, 50 * MS);
    relOff.noteOff(60);
    renderSilence(relOff, 20 * MS);
    CHECK(relOff.envValue(0) == 0.0f, "SP-001 EGR RELEASE OFF kept filter EG at %.4f", relOff.envValue(0));
}

static void testOsc2FreqSmoothing()
{
    auto freqIn = [](const std::vector<float> &sig, int from, int to) {
        double first = -1.0, last = -1.0;
        int crossings = 0;
        for (int i = from + 1; i < to; i++) {
            if (sig[i - 1] >= 0.0f || sig[i] < 0.0f) continue;
            const double at = i - 1 + sig[i - 1] / (sig[i - 1] - sig[i]);
            if (first < 0.0) first = at;
            last = at;
            crossings++;
        }
        return crossings >= 2 ? (double)(crossings - 1) * SR / (last - first) : 0.0;
    };

    Engine e;
    e.setParam(P_OSC1_LEVEL, 0);
    e.setParam(P_OSC2_LEVEL, 4095);
    e.setParam(P_OSC2_WAVE, 0);
    e.setParam(P_OSC2_FREQ, 2048);
    e.setParam(P_CUTOFF, 4095);
    e.setParam(P_RESONANCE, 0);
    e.setParam(P_VOL_A, 0);
    e.setParam(P_VOL_S, 4095);
    e.prepare(SR);
    e.noteOn(84, 127);
    const std::vector<float> warm = play(e, 30 * MS);
    const double fBase = freqIn(warm, 10 * MS, 30 * MS);

    e.setParam(P_OSC2_FREQ, 2600);
    const std::vector<float> sweep = play(e, 40 * MS);
    const double fEarly = freqIn(sweep, 0, 2 * MS);
    const double fSettled = freqIn(sweep, 25 * MS, 40 * MS);
    const double totalCents = 1200.0 * std::log2(fSettled / fBase);
    const double earlyCents = 1200.0 * std::log2(fEarly / fBase);
    const double expectedCents = 1200.0 * (osc2Semitones(2600) - osc2Semitones(2048)) / 12.0;
    CHECK(totalCents > 100.0 && std::fabs(totalCents - expectedCents) < 10.0,
          "SP-004 OSC2 settled jump unexpected: %.1f ct (expected %.1f ct)", totalCents, expectedCents);
    CHECK(earlyCents > 0.05 * totalCents && earlyCents < 0.45 * totalCents,
          "SP-004 OSC2 freq jumped instead of smoothing over 4ms: early=%.1f ct, settled=%.1f ct",
          earlyCents, totalCents);

    // Hard-sync sweep: smoothing keeps the first chunk close to baseline instead of stepping immediately.
    auto makeSync = []() {
        Engine eng;
        eng.setParam(P_OSC1_LEVEL, 0);
        eng.setParam(P_OSC2_LEVEL, 4095);
        eng.setParam(P_OSC1_OCT, OCT_8);
        eng.setParam(P_OSC2_OCT, OCT_4);
        eng.setParam(P_OSC2_WAVE, 1365);
        eng.setParam(P_OSC2_FREQ, 2048);
        eng.setParam(P_SYNC, 1);
        eng.setParam(P_CUTOFF, 4095);
        eng.setParam(P_RESONANCE, 0);
        eng.setParam(P_VOL_A, 0);
        eng.setParam(P_VOL_S, 4095);
        eng.setVintageDriftScale(0.0f);
        eng.prepare(SR);
        eng.noteOn(60, 127);
        play(eng, 20 * MS);
        return eng;
    };
    Engine refSync = makeSync();
    Engine stepSync = makeSync();
    stepSync.setParam(P_OSC2_FREQ, 2400);
    const std::vector<float> refOut = play(refSync, 20 * MS);
    const std::vector<float> stepOut = play(stepSync, 20 * MS);
    auto diffRms = [&](int from, int to) {
        double sum = 0.0;
        for (int i = from; i < to; i++) {
            const double d = (double)stepOut[i] - (double)refOut[i];
            sum += d * d;
        }
        return std::sqrt(sum / std::max(1, to - from));
    };
    const double dFirst = diffRms(16, 32);
    const double dLate = diffRms(15 * MS, 20 * MS);
    CHECK(dLate > 0.05 && dFirst < 0.35 * dLate,
          "SP-004 hard-sync OSC2 step not smoothed: chunk1 diff=%.4f, late diff=%.4f", dFirst, dLate);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "../presets/Alan-M_Slim_Phatty_Rev1.syx";
    static uint8_t file[SP_BANK_SIZE + 1];
    static sp_dump_t bank;
    FILE *f = std::fopen(path, "rb");
    if (!f) {
        std::printf("cannot open %s\n", path);
        return 2;
    }
    const size_t len = std::fread(file, 1, sizeof file, f);
    std::fclose(f);
    if (sp_parse(file, len, &bank) != SP_BANK) {
        std::printf("%s is not a bank dump\n", path);
        return 2;
    }

    testPresetsRender(bank);
    testPriorityLow();
    testPriorityHigh();
    testPriorityLast();
    testGateLegatoOn();
    testGateLegatoOff();
    testGateEgReset();
    testGlideOn();
    testGlideOff();
    testGlideLegatoOnly();
    testSelfOscillation();
    testBlockSizeIndependence();
    testCcKnob7Bit();
    testCcKnob14Bit();
    testCcSwitch();
    testCcArpOctaves();
    testCcLfoClockDivision();
    testCcModWheel();
    testModWheelZero();
    testDefaultPolyphony24();
    testPolyRoundRobin();
    testPolyStolenReplay();
    testAllNotesOffResetsRoundRobin();
    testCustomTuningMasterTuneOnce();
    testMpeNoteOffChannel();
    testEgReleaseOff();
    testSustainPedal();
    testArpHostStart(0.45); // 25 ms before the next eighth note
    testArpHostStart(0.25); // exactly halfway
    testArpUp();
    testArpDown();
    testArpOrder();
    testArpBackForth();
    testArpOnce();
    testArpOctaves();
    testArpLatch();
    testArpGateHalf();
    testArpGateLegato();
    testArpGatePolyOverlap();
    testArpOffKeepsHeldNotes();
    testUnisonMonoVoicesAndLiveChange();
    testUnisonDetuneEffect();
    testUnisonPolyChordsAndPartialRelease();
    testUnisonPolyStealingAt24Voices();
    testUnisonPolySustainHold();
    testUnisonStereoSpread();
    testHpfAttenuationAndReset(bank);
    testFilterEgDecaysWhenVolumeEgIdle();
    testOsc2FreqSmoothing();
    {
        // Regression: ZDF 24 dB ladder self-oscillates cleanly and stays in tune across 1x/2x/4x OS at high cutoff
        auto measureOsc = [](int q, int cut, int res, int totalSamples, int measureFrom, float &peakOut) {
            Engine e;
            e.prepare(44100.0);
            e.setQualityOverride(q);
            e.setParam(P_OSC1_LEVEL, 0);
            e.setParam(P_OSC2_LEVEL, 0);
            e.setParam(P_RESONANCE, res);
            e.setParam(P_CUTOFF, cut);
            e.setParam(P_POLES, 3);
            e.setParam(P_VOL_A, 0);
            e.setParam(P_VOL_S, 4095);
            e.setParam(P_KB_AMOUNT, 0);
            e.setParam(P_EG_AMOUNT, 2048);
            e.noteOn(60, 127);
            std::vector<float> L(totalSamples), R(totalSamples);
            e.render(L.data(), R.data(), nullptr, totalSamples);
            peakOut = 0.0f;
            std::vector<double> zc;
            for (int i = measureFrom + 1; i < totalSamples; i++) {
                if (!std::isfinite(L[i])) return 0.0;
                peakOut = std::max(peakOut, std::fabs(L[i]));
                if (L[i - 1] <= 0.0f && L[i] > 0.0f)
                    zc.push_back((double)(i - 1) - (double)L[i - 1] / (double)(L[i] - L[i - 1]));
            }
            return zc.size() >= 4 ? (double)(zc.size() - 1) * 44100.0 / (zc.back() - zc.front()) : 0.0;
        };
        float pk1 = 0, pk2 = 0, pk4 = 0;
        const double f1 = measureOsc(0, 3200, 3900, 44100, 22050, pk1);
        const double f2 = measureOsc(1, 3200, 3900, 44100, 22050, pk2);
        const double f4 = measureOsc(2, 3200, 3900, 44100, 22050, pk4);
        CHECK(pk1 > 0.2f && pk2 > 0.2f && pk4 > 0.2f,
              "ZDF self-osc amplitude @ cut=3200: 1x=%.3f 2x=%.3f 4x=%.3f", pk1, pk2, pk4);
        CHECK(f1 > 0.0 && f4 > 0.0 && std::fabs(1200.0 * std::log2(f2 / f4)) < 10.0 &&
                  std::fabs(1200.0 * std::log2(f1 / f4)) < 10.0,
              "ZDF self-osc drift @ cut=3200: 1x=%.1f 2x=%.1f 4x=%.1f", f1, f2, f4);

        // SP-002: sweep cutoff 100 Hz..15 kHz at 44.1 kHz, RES=4095, 4x OS flat within 10 ct and 1x/2x/4x @ 4 kHz within 10 ct
        const float sweepHz[] = {100.0f, 1000.0f, 4000.0f, 8000.0f, 12000.0f, 15000.0f};
        double minCt4 = 1e9, maxCt4 = -1e9;
        for (float targetHz : sweepHz) {
            const int cut = std::clamp((int)std::lround(4095.0 * std::log2(targetHz / 20.0) / std::log2(800.0)), 0, 4095);
            const double refHz = cutoffHz(cut);
            const int total = targetHz <= 200.0f ? 88200 : 44100;
            const int from = targetHz <= 200.0f ? 44100 : 22050;
            float pk = 0.0f;
            const double freq4 = measureOsc(2, cut, 4095, total, from, pk);
            const double ct4 = freq4 > 0.0 ? 1200.0 * std::log2(freq4 / refHz) : 1e9;
            minCt4 = std::min(minCt4, ct4);
            maxCt4 = std::max(maxCt4, ct4);
            CHECK(pk > 0.2f && freq4 > 0.0, "SP-002 4x self-osc @ %.0f Hz failed (pk=%.3f f=%.1f)", targetHz, pk, freq4);
            if (targetHz == 4000.0f) {
                float p1 = 0.0f, p2 = 0.0f;
                const double fq1 = measureOsc(0, cut, 4095, total, from, p1);
                const double fq2 = measureOsc(1, cut, 4095, total, from, p2);
                const double ct1 = fq1 > 0.0 ? 1200.0 * std::log2(fq1 / refHz) : 1e9;
                const double ct2 = fq2 > 0.0 ? 1200.0 * std::log2(fq2 / refHz) : 1e9;
                const double osSpread = std::max({ct1, ct2, ct4}) - std::min({ct1, ct2, ct4});
                CHECK(p1 > 0.2f && p2 > 0.2f && osSpread < 10.0,
                      "SP-002 OS spread @ 4 kHz too wide: 1x=%.2f 2x=%.2f 4x=%.2f ct (spread=%.2f)",
                      ct1, ct2, ct4, osSpread);
            }
        }
        CHECK(maxCt4 - minCt4 < 10.0,
              "SP-002 4x self-osc drift across 100 Hz..15 kHz too wide: min=%.2f max=%.2f spread=%.2f ct",
              minCt4, maxCt4, maxCt4 - minCt4);

        // Regression: out-of-range parameters, notes, sampleRate=0, and >128 noteOn calls never crash or produce NaN
        Engine eb;
        eb.prepare(0.0);
        eb.setParam(-1, 0);
        eb.setParam(9999, 0);
        eb.noteOn(-5, 0);
        eb.noteOn(200, 999);
        for (int n = 0; n < 200; n++) eb.noteOn(n % 128, 100);
        std::vector<float> L(256), R(256);
        eb.render(L.data(), R.data(), nullptr, 256);
        bool finite = true;
        for (float v : L) if (!std::isfinite(v)) finite = false;
        CHECK(finite, "OOB setParam/noteOn/prepare(0) produced non-finite output");

        // Regression: hard sync at +19 st (os=2x) suppresses dangling pre-BLEP / missing pre-reset post-BLEP
        auto syncAsrDb = [](int wave2) {
            constexpr int kWarm = 4096, kN = 16384;
            constexpr double kPi = 3.14159265358979323846;
            Engine e;
            e.setQualityOverride(1);
            e.setParam(P_OSC1_LEVEL, 0); e.setParam(P_OSC2_LEVEL, 4095);
            e.setParam(P_OSC1_OCT, 1); e.setParam(P_OSC2_OCT, 2);
            e.setParam(P_OSC2_FREQ, 4095); e.setParam(P_OSC2_WAVE, wave2);
            e.setParam(P_SYNC, 1); e.setParam(P_CUTOFF, 4095);
            e.setParam(P_RESONANCE, 0); e.setParam(P_OVERLOAD, 0);
            e.setParam(P_VOL_A, 0); e.setParam(P_VOL_S, 4095);
            e.prepare(SR);
            e.noteOn(81, 100);
            const std::vector<float> sig = play(e, kWarm + kN);
            std::vector<double> re(kN), im(kN, 0.0);
            for (int i = 0; i < kN; ++i)
                re[i] = double(sig[kWarm + i]) * 0.5 * (1.0 - std::cos(2.0 * kPi * i / (kN - 1)));
            for (int i = 1, j = 0; i < kN; ++i) {
                int bit = kN >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit;
                if (i < j) std::swap(re[i], re[j]);
            }
            for (int len = 2; len <= kN; len <<= 1) {
                const double ang = -2.0 * kPi / len, wr = std::cos(ang), wi = std::sin(ang);
                for (int i = 0; i < kN; i += len) {
                    double ur = 1.0, ui = 0.0;
                    for (int j = 0; j < len / 2; ++j) {
                        const double vr = re[i + j + len / 2] * ur - im[i + j + len / 2] * ui;
                        const double vi = re[i + j + len / 2] * ui + im[i + j + len / 2] * ur;
                        re[i + j + len / 2] = re[i + j] - vr; im[i + j + len / 2] = im[i + j] - vi;
                        re[i + j] += vr; im[i + j] += vi;
                        const double nr = ur * wr - ui * wi; ui = ur * wi + ui * wr; ur = nr;
                    }
                }
            }
            double sigP = 0.0, alP = 0.0;
            for (int k = 1; k < kN / 2; ++k) {
                const double f = k * double(SR) / kN;
                if (f < 200.0 || f > 20000.0) continue;
                const double pwr = re[k] * re[k] + im[k] * im[k];
                const double near = std::round(f / 880.0) * 880.0;
                if (near >= 880.0 && std::abs(f - near) < 25.0) sigP += pwr; else alP += pwr;
            }
            return 10.0 * std::log10(alP / std::max(sigP, 1e-18));
        };
        const double asrSaw = syncAsrDb(1365), asrSq = syncAsrDb(2730);
        CHECK(asrSaw < -50.0 && asrSq < -55.0, "Hard-sync +19st 2x ASR too high: saw=%.2f sq=%.2f dB", asrSaw, asrSq);

        // Smooth release tail across 10 ms windows at 48 kHz: no abrupt cliff, reaches deep tail < -66 dB, then idle.
        {
            constexpr int kWin = 480;
            Engine e;
            e.setParam(P_OSC1_WAVE, 1365);
            e.setParam(P_OSC1_LEVEL, 4095);
            e.setParam(P_OSC2_LEVEL, 0);
            e.setParam(P_CUTOFF, 4095);
            e.setParam(P_RESONANCE, 0);
            e.setParam(P_VOL_A, 0);
            e.setParam(P_VOL_D, 0);
            e.setParam(P_VOL_S, 4095);
            e.setParam(P_VOL_R, 2600);
            e.setParam(P_EG_RELEASE, 1);
            e.prepare(SR);
            e.noteOn(60, 110);
            play(e, 250 * MS);
            std::vector<float> wL(kWin), wR(kWin);
            auto nextWinRms = [&]() {
                e.render(wL.data(), wR.data(), nullptr, kWin);
                double acc = 0.0;
                int idx = 0;
                while (idx < kWin) {
                    acc += (double)wL[(size_t)idx] * (double)wL[(size_t)idx];
                    idx++;
                }
                return (float)std::sqrt(acc / (double)kWin);
            };
            float prevRms = nextWinRms();
            CHECK(prevRms > 0.05f, "SP smooth release sustained RMS too low: %.5f", prevRms);
            e.noteOff(60);
            bool cliff = false;
            bool steepStep = false;
            bool sawDeepTail = false;
            int w = 0;
            while (w < 200) {
                const float curRms = nextWinRms();
                if (prevRms > 0.012589f && curRms < 3.1623e-5f)
                    cliff = true;
                if (prevRms > 1e-3f && curRms < prevRms * 0.316f)
                    steepStep = true;
                if (curRms > 0.0f && curRms < 5e-4f)
                    sawDeepTail = true;
                prevRms = curRms;
                w++;
            }
            CHECK(!cliff && !steepStep, "SP abrupt release cliff=%d steep=%d", (int)cliff, (int)steepStep);
            CHECK(sawDeepTail, "SP release missed smooth deep tail (0 < rms < 5e-4)");
            CHECK(e.voicesSounding() == 0 && prevRms == 0.0f,
                  "SP release did not reach exact idle silence (voices=%d endRms=%.3e)",
                  e.voicesSounding(), prevRms);
        }
    }
    std::printf(failures ? "%d FAILED\n" : "engine: all passed\n", failures);
    return failures ? 1 : 0;
}
