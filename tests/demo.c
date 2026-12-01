/* KONSEQUENT 73: the engine's tests, a CPU check and the demo sounds (WAV files).
 *   cc -O2 demo.c ../dsp/konsequent.c ../dsp/params.c ../dsp/params_data.c ../dsp/presets.c ../dsp/fx.c -lm && ./demo */
#include "../dsp/konsequent.h"
#include "../dsp/presets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SR 48000
static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } else printf("ok:   %s\n", msg); } while (0)

typedef struct { float t, dur; int note; float vel; } ev_t;

static void wav(const char *path, const float *l, int n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    int bytes = n * 4;
    fwrite("RIFF", 1, 4, f); int x = 36 + bytes; fwrite(&x, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    x = 16; fwrite(&x, 4, 1, f); short s = 1; fwrite(&s, 2, 1, f); s = 2; fwrite(&s, 2, 1, f);
    x = SR; fwrite(&x, 4, 1, f); x = SR * 4; fwrite(&x, 4, 1, f); s = 4; fwrite(&s, 2, 1, f); s = 16; fwrite(&s, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (int i = 0; i < n; i++) {
        short o = (short)lrintf(fmaxf(-1, fminf(1, l[i])) * 32000);
        short o2[2] = { o, o };
        fwrite(o2, 2, 2, f);
    }
    fclose(f);
}

/* plays the events (with a host clock at bpm), returns the peak; writes the wav if path */
static float play(ks_t *k, const ev_t *ev, int nev, float secs, const char *path, int *bad, float *rms)
{
    int n = (int)(secs * SR);
    float *l = malloc(sizeof(float) * n), *r = malloc(sizeof(float) * n);
    int on[64] = { 0 };
    float peak = 0; double sq = 0;
    for (int pos = 0; pos < n; pos += 64) {
        float t = (float)pos / SR;
        for (int e = 0; e < nev; e++) {
            if (!on[e] && t >= ev[e].t) { ks_note_on(k, ev[e].note, ev[e].vel); on[e] = 1; }
            if (on[e] == 1 && t >= ev[e].t + ev[e].dur) { ks_note_off(k, ev[e].note); on[e] = 2; }
        }
        int m = n - pos < 64 ? n - pos : 64;
        ks_transport(k, 120.0f, t * 2.0, 1);
        ks_render(k, l + pos, r + pos, m);
    }
    for (int i = 0; i < n; i++) {
        if (!isfinite(l[i])) { (*bad)++; l[i] = 0; }
        peak = fmaxf(peak, fabsf(l[i]));
        sq += (double)l[i] * l[i];
    }
    if (rms) *rms = (float)sqrt(sq / n);
    if (path) {
        float g = peak > 0 ? 0.89f / peak : 1;
        for (int i = 0; i < n; i++) l[i] *= g;
        wav(path, l, n);
    }
    free(l); free(r);
    return peak;
}

static void load(ks_t *k, int preset)
{
    float v[KS_NPARAM];
    ks_preset_values(preset, v);
    for (int p = 0; p < KS_NPARAM; p++) ks_param(k, p, v[p]);
    ks_all_off(k);
}
static int find(const char *name)
{
    for (int i = 0; i < KS_NPRESETS; i++) if (!strcmp(KS_PRESETS[i].name, name)) return i;
    return 0;
}

int main(void)
{
    ks_t *k = ks_new(SR);
    int bad = 0;
    float rms;
    /* every factory sound: a phrase, finite, not silent, not clipping wildly */
    static const ev_t phrase[] = { { 0.0f, 0.4f, 36, 0.9f }, { 0.5f, 0.4f, 43, 0.7f }, { 1.0f, 0.4f, 48, 1.0f },
                                   { 1.5f, 0.8f, 39, 0.8f }, { 1.6f, 0.6f, 46, 0.8f } };
    for (int i = 0; i < KS_NPRESETS; i++) {
        load(k, i);
        int b = 0;
        float pk = play(k, phrase, 5, 3.0f, 0, &b, &rms);
        char msg[128];
        snprintf(msg, sizeof msg, "%-14s peak %.2f rms %.3f", KS_PRESETS[i].name, pk, rms);
        CHECK(b == 0 && pk > 0.01f && pk < 4.0f, msg);
    }
    /* the demo sounds */
    {
        static const ev_t bass[] = { { 0.0f, 0.2f, 36, 1 }, { 0.25f, 0.2f, 36, 0.7f }, { 0.5f, 0.2f, 48, 1 }, { 0.75f, 0.2f, 36, 0.6f },
                                     { 1.0f, 0.2f, 39, 1 }, { 1.25f, 0.2f, 36, 0.6f }, { 1.5f, 0.4f, 43, 1 }, { 2.0f, 0.2f, 34, 1 },
                                     { 2.25f, 0.2f, 34, 0.7f }, { 2.5f, 0.2f, 46, 1 }, { 2.75f, 0.2f, 34, 0.6f }, { 3.0f, 0.8f, 41, 1 } };
        load(k, find("FOUNDATION")); play(k, bass, 12, 4.5f, "out/foundation.wav", &bad, 0);
        load(k, find("GROWL")); play(k, bass, 12, 4.5f, "out/growl.wav", &bad, 0);
        load(k, find("ACID LINE")); play(k, bass, 12, 4.5f, "out/acid.wav", &bad, 0);
        static const ev_t lead[] = { { 0.0f, 0.6f, 60, 0.9f }, { 0.5f, 0.6f, 63, 0.9f }, { 1.0f, 0.4f, 67, 1 }, { 1.4f, 1.2f, 70, 1 },
                                     { 2.6f, 0.4f, 67, 0.8f }, { 3.0f, 1.4f, 72, 1 } };
        load(k, find("SOLO LEAD")); ks_modwheel(k, 0.4f); play(k, lead, 6, 5.0f, "out/sololead.wav", &bad, 0); ks_modwheel(k, 0);
        load(k, find("SYNC SCREAM")); play(k, lead, 6, 5.0f, "out/syncscream.wav", &bad, 0);
        static const ev_t duo[] = { { 0.0f, 1.8f, 48, 0.9f }, { 0.0f, 1.8f, 55, 0.9f }, { 2.0f, 1.8f, 50, 0.9f }, { 2.0f, 1.8f, 58, 0.9f } };
        load(k, find("DUO FIFTHS")); play(k, duo, 4, 4.5f, "out/duo.wav", &bad, 0);
        static const ev_t pad[] = { { 0.0f, 4.0f, 48, 0.8f }, { 0.0f, 4.0f, 55, 0.8f } };
        load(k, find("SLOW BLOOM")); play(k, pad, 2, 6.0f, "out/slowbloom.wav", &bad, 0);
        static const ev_t arp[] = { { 0.0f, 0.3f, 48, 0.9f }, { 0.0f, 0.3f, 51, 0.9f }, { 0.0f, 0.3f, 55, 0.9f } };
        load(k, find("ARP PULSE")); play(k, arp, 3, 5.0f, "out/arp.wav", &bad, 0);
        load(k, find("BOUNCE")); play(k, arp, 3, 5.0f, "out/bounce.wav", &bad, 0);
        load(k, find("WOBBLE 1/4")); play(k, pad, 1, 4.0f, "out/wobble.wav", &bad, 0);
        /* (E2 to E3: where a bass line sits) */
        static const ev_t riff[] = { { 0.0f, 0.18f, 40, 1 }, { 0.25f, 0.18f, 40, 0.6f }, { 0.5f, 0.18f, 52, 0.9f }, { 0.75f, 0.18f, 40, 0.6f },
                                     { 1.0f, 0.18f, 43, 1 }, { 1.25f, 0.18f, 40, 0.6f }, { 1.5f, 0.4f, 47, 1 }, { 2.0f, 0.18f, 38, 1 },
                                     { 2.25f, 0.18f, 38, 0.7f }, { 2.5f, 0.18f, 50, 1 }, { 2.75f, 0.18f, 38, 0.6f }, { 3.0f, 0.8f, 45, 1 } };
        load(k, find("FETTES BRETT")); play(k, riff, 12, 4.5f, "out/moogfat.wav", &bad, 0);
        load(k, find("SUB PRESSURE")); play(k, riff, 12, 4.5f, "out/subpressure.wav", &bad, 0);
        load(k, find("PUNCH FUNK")); play(k, riff, 12, 4.5f, "out/punchfunk.wav", &bad, 0);
        load(k, find("DIRTY GROWL")); play(k, riff, 12, 4.5f, "out/dirtygrowl.wav", &bad, 0);
        load(k, find("DUB BASS")); play(k, riff, 12, 5.5f, "out/dubbass.wav", &bad, 0);
        load(k, find("SPACE LEAD")); play(k, lead, 6, 7.0f, "out/spacelead.wav", &bad, 0);
        load(k, find("SHIMMER")); play(k, duo, 4, 9.0f, "out/shimmer.wav", &bad, 0);
        CHECK(bad == 0, "the demo sounds are finite");
    }
    /* the sequencer: REC writes steps, SEQ plays them transposed */
    {
        load(k, 0);
        ks_param(k, P_AR_PATTERN, AP_REC);
        ks_seq_clear(k);
        ks_note_on(k, 60, 1); ks_note_off(k, 60);
        ks_seq_rest(k);
        ks_note_on(k, 63, 1); ks_note_off(k, 63);
        ks_seq_tie(k);
        CHECK(ks_seq_length(k) == 4, "REC: 4 steps (note, rest, note, tie)");
        ks_param(k, P_AR_PATTERN, AP_SEQ); ks_param(k, P_AR_ON, 1); ks_param(k, P_AR_LATCH, 1);
        static const ev_t key[] = { { 0.0f, 0.2f, 62, 1 } };
        int b = 0;
        float pk = play(k, key, 1, 2.0f, "out/seq.wav", &b, 0);
        CHECK(pk > 0.01f && b == 0, "SEQ plays");
    }
    /* the slopes: each passes sound; the 24 dB is darker than the 6 dB */
    {
        float r6, r24;
        static const ev_t note[] = { { 0.0f, 1.0f, 60, 1 } };
        load(k, 0); ks_param(k, P_CUTOFF, 0.2f); ks_param(k, P_SLOPE, SL_6); play(k, note, 1, 1.0f, 0, &bad, &r6);
        load(k, 0); ks_param(k, P_CUTOFF, 0.2f); ks_param(k, P_SLOPE, SL_24); play(k, note, 1, 1.0f, 0, &bad, &r24);
        CHECK(r6 > r24 * 1.2f, "the 6 dB slope lets more through than the 24 dB");
        float ro;
        load(k, 0); ks_param(k, P_MX_O1, 0); ks_param(k, P_RES, 0.95f); ks_param(k, P_CUTOFF, 0.5f);
        play(k, note, 1, 1.0f, "out/selfosc.wav", &bad, &ro);
        CHECK(ro > 0.02f, "the filter self-oscillates (RESONANCE 9.5, no oscillators)");
    }
    /* legato notes of different velocities (held by the pedal): the VCA's gain glides, no click */
    {
        load(k, 0); ks_param(k, EA(E_VEL), 1.0f); ks_param(k, P_CUTOFF, 0.3f); ks_param(k, P_RES, 0.7f);
        ks_sustain(k, 1);
        float buf[2][64], prev = 0, prev2 = 0, worst = 0, typ = 0; long cnt = 0;
        for (int b = 0; b < SR / 64; b++) {
            if (b % 94 == 10) { int nn = 40 + (b / 94) % 7; ks_note_on(k, nn, (b / 94) % 2 ? 0.25f : 0.95f); ks_note_off(k, nn); }
            ks_render(k, buf[0], buf[1], 64);
            for (int i = 0; i < 64; i++) {
                float d = fabsf(buf[0][i] - 2 * prev + prev2);
                if (b > 20) { if (b % 94 >= 10 && b % 94 <= 12) worst = fmaxf(worst, d); else { typ += d; cnt++; } }
                prev2 = prev; prev = buf[0][i];
            }
        }
        ks_sustain(k, 0);
        char m[96]; snprintf(m, sizeof m, "legato velocity change: no click (%.5f, the wave's own %.5f)", worst, typ / cnt);
        CHECK(worst < 0.004f, m);
    }
    /* the reverb: both spaces decay to silence; HOLD keeps the tail; nothing runs away at any setting */
    {
        static const ev_t hit[] = { { 0.0f, 0.3f, 48, 1 } };
        float r1, r2;
        for (int sp = 0; sp < 2; sp++) {
            load(k, 0); ks_param(k, P_RV_ON, 1); ks_param(k, P_RV_TYPE, (float)sp); ks_param(k, P_RV_DECAY, 0.3f); ks_param(k, P_RV_MIX, 0.6f);
            int b = 0;
            play(k, hit, 1, 1.0f, 0, &b, &r1);
            play(k, hit, 0, 8.0f, 0, &b, &r2);
            char m[96]; snprintf(m, sizeof m, "REVERB %s: a tail (rms %.4f), then silence (%.6f)", sp ? "CATHEDRAL" : "PLATE", r1, r2);
            CHECK(b == 0 && r1 > 0.01f && r2 < 0.002f, m);
        }
        load(k, 0); ks_param(k, P_RV_ON, 1); ks_param(k, P_RV_DECAY, 1.0f); ks_param(k, P_RV_MIX, 0.6f);
        int b = 0;
        play(k, hit, 1, 1.0f, 0, &b, &r1);
        play(k, hit, 0, 6.0f, 0, &b, &r2);
        CHECK(b == 0 && r2 > 0.2f * r1, "REVERB HOLD: the tail stays");
        float worst = 0;
        for (int t = 0; t < 40; t++) {        /* every corner of both effects */
            load(k, 0);
            uint32_t s = 0x9E3779B9u * (uint32_t)(t + 1);
            for (int p = P_RV_ON; p < KS_NPARAM; p++) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; ks_param(k, p, (float)(s % 1000) / 999.0f * ks_param_max(p)); }
            ks_param(k, P_RV_ON, 1);
            float pk = play(k, phrase, 5, 4.0f, 0, &b, 0);
            worst = fmaxf(worst, pk);
        }
        char m[64]; snprintf(m, sizeof m, "40 random reverb settings: finite, peak %.2f", worst);
        CHECK(b == 0 && worst < 6.0f, m);
    }
    /* CPU: one minute of a busy sound at each quality */
    {
        static const char *q[] = { "ECO 1X", "HIGH 2X", "ULTRA 4X", "MAX 8X" };
        for (int qi = 0; qi < 4; qi++) {
            load(k, find("GROWL"));
            ks_param(k, P_QUALITY, (float)qi);
            ks_set_rate(k, 44100);
            ks_note_on(k, 40, 1);
            float buf[2][256];
            clock_t c0 = clock();
            for (int i = 0; i < 44100 * 20 / 256; i++) ks_render(k, buf[0], buf[1], 256);
            double s = (double)(clock() - c0) / CLOCKS_PER_SEC;
            printf("cpu:  %-9s %.2f %% of a core\n", q[qi], s / 20.0 * 100.0);
            ks_set_rate(k, SR);
        }
    }
    printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    ks_free(k);
    return fails ? 1 : 0;
}
