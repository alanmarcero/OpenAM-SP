/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* KONSEQUENT 73's engine (see konsequent.h). One voice, two pitches (DUO): the oscillators, the sub, the noise, the
 * mixer and its feedback, the ladder and MULTIDRIVE run oversampled; the envelopes, the LFOs, glide, the arpeggiator
 * and the sequencer run once a sample at the output rate. */
#include "konsequent.h"
#include "fx.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI_F 3.14159265f
#define MAXOS 8
#define NHELD 16

/* ------------------------------------------------------------------ helpers --- */
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float tanh_f(float x)      /* a cheap tanh (to +-1 by |x| = 3) */
{
    x = clampf(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
static inline float blep(float t, float dt)   /* PolyBLEP: the step's correction at phase t */
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
static inline float blamp(float t, float dt)  /* PolyBLAMP: the kink's correction (the triangle's corners) */
{
    if (t < dt) { t = t / dt - 1.0f; return -t * t * t / 3.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt + 1.0f; return t * t * t / 3.0f; }
    return 0.0f;
}
static inline uint32_t rnd(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
static inline float rndf(uint32_t *s) { return (float)(rnd(s) >> 8) * (2.0f / 16777216.0f) - 1.0f; }   /* -1..1 */
static inline float mtof(float n) { return 440.0f * exp2f((n - 69.0f) / 12.0f); }
static inline float ktime(float v) { return 0.001f * powf(10000.0f, v); }          /* 1 ms .. 10 s */
static inline float bip(float v) { return (v - 0.5f) * 2.0f; }                    /* -1..1 */
static inline float curve2(float e) { return e * fabsf(e); }                       /* fine near the middle */

/* the clock divisions in quarter notes */
static const float DIVQ[NDV] = { 16, 8, 4, 3, 8.0f / 3.0f, 1.5f, 1, 2.0f / 3.0f, 0.75f, 0.5f, 1.0f / 3.0f,
                                 0.375f, 0.25f, 1.0f / 6.0f, 0.125f, 1.0f / 12.0f };

/* the half-band decimators (polyphase IIR, Laurent de Soras' design), 2 to 1: 2x, 4x and 8x to the stage below */
static const float HB_2[10] = { 0.035572986325f, 0.132792135946f, 0.268223042129f, 0.415490782908f, 0.554392021337f,
                                0.674172987728f, 0.772192382352f, 0.850958174092f, 0.915586680728f, 0.972370292771f };
static const float HB_4[5] = { 0.043751628948f, 0.165966743828f, 0.346406252508f, 0.569034401011f, 0.837719989175f };
static const float HB_8[5] = { 0.034100817257f, 0.133628508836f, 0.293150164894f, 0.512380466010f, 0.808321839639f };
static const float *const HB_C[3] = { HB_2, HB_4, HB_8 };
static const int HB_N[3] = { 10, 5, 5 };
typedef struct { float x[10], y[10]; } hb_t;
static inline float hb_down(hb_t *h, const float *c, int nc, float in0, float in1)
{
    float a = in1, b = in0;
    int i = 0;
    for (; i + 1 < nc; i += 2) {
        float t = (a - h->y[i]) * c[i] + h->x[i]; h->x[i] = a; h->y[i] = t; a = t;
        t = (b - h->y[i + 1]) * c[i + 1] + h->x[i + 1]; h->x[i + 1] = b; h->y[i + 1] = t; b = t;
    }
    if (i < nc) { float t = (a - h->y[i]) * c[i] + h->x[i]; h->x[i] = a; h->y[i] = t; a = t; }
    return 0.5f * (a + b);
}

/* ---------------------------------------------------------------- the parts --- */
enum { ST_IDLE, ST_DELAY, ST_ATTACK, ST_HOLD, ST_DECAY, ST_SUSTAIN, ST_RELEASE };
typedef struct { int stage; float lvl, t, start; } env_t;
typedef struct { float ph, sh, val, prev; int wrapped; } lfo_t;

struct ks {
    float sr, osr;
    int os, quality, offline;
    float p[KS_NPARAM], ps[KS_NPARAM];   /* the parameters, and the knobs smoothed */
    float smooth;
    /* the keys */
    int held[NHELD], nheld;              /* in the order played */
    float hvel[NHELD];
    int sus, sustained[128];
    int latched[NHELD], nlatched;        /* the arpeggiator's notes */
    int latch_fresh;                     /* LATCH: the next key starts a new chord */
    /* the voice */
    int gate, n1, n2;                    /* the gate; the notes OSC 1 and OSC 2 play */
    float vel, vels, t1, t2, c1, c2, r1, r2;   /* (vels: the velocity as the audio sees it, a few ms slewed) */
    float velk;   /* glide: targets, current pitches, LCT's rates */
    int legato;                          /* the note now came while another was held */
    float bendv, mw, at;
    float ph1, ph2, phs, sub_sign;       /* the oscillators */
    float pk[7];                         /* pink noise */
    float white;
    uint32_t seed;
    float y[4], ty[4], fbz;              /* the ladder */
    float mixfb, fblp, dcx, dcy;
    hb_t hb[3];
    env_t fe, ae;
    lfo_t lfo[2];
    float pgm_rand;
    /* the clock */
    float host_bpm;
    double host_ppq, ppq;                /* where the clock is, in quarter notes */
    int host_playing, run;               /* run: the free clock runs (from the first key) */
    double eg_last[2];
    int lfo_sync_last[2];
    /* the arpeggiator / sequencer */
    long arp_step;
    int arp_idx, arp_dir, arp_note, arp_note2, arp_gate_on;
    double arp_off_at;
    int arp_first;
    ks_step_t seq[KS_SEQ_MAX];
    int seq_len, seq_pos, seq_base;
    float out_gain;
    /* the analog parts */
    float drift[2][2];                   /* each oscillator's slow wander (two smoothing stages) */
    float o1lp, o2lp, mxhp;              /* the oscillators' edges, the mixer's coupling */
    fx_t *fx;
    int fx_trig;                         /* an attack (for the reverb's SWELL) */
};

/* ------------------------------------------------------------------ parameters --- */
static void set_os(ks_t *k)
{
    int q = (int)k->p[P_QUALITY];
    int os = q == Q_ECO ? 1 : q == Q_HIGH ? 2 : q == Q_ULTRA ? 4 : q == Q_MAX ? 8 : (k->offline ? 8 : 4);
    if (os != k->os) {
        k->os = os;
        k->osr = k->sr * (float)os;
        memset(k->hb, 0, sizeof k->hb);
    }
}

void ks_param(ks_t *k, int p, float v)
{
    if (p < 0 || p >= KS_NPARAM) return;
    v = clampf(v, 0.0f, ks_param_max(p));
    k->p[p] = v;
    if (KS_PARAMS[p].kind == PK_CHOICE || KS_PARAMS[p].kind == PK_SWITCH) k->ps[p] = v;
    if (p == P_QUALITY) set_os(k);
    if (p == EF(E_LATCH) && v > 0.5f && k->fe.stage == ST_IDLE) { k->fe.stage = ST_ATTACK; k->fe.start = k->fe.lvl; k->fe.t = 0; }
    if (p == EA(E_LATCH) && v > 0.5f && k->ae.stage == ST_IDLE) { k->ae.stage = ST_ATTACK; k->ae.start = k->ae.lvl; k->ae.t = 0; }
}
float ks_get(const ks_t *k, int p) { return p >= 0 && p < KS_NPARAM ? k->p[p] : 0.0f; }

void ks_defaults(ks_t *k)
{
    for (int i = 0; i < KS_NPARAM; i++) { k->p[i] = KS_PARAMS[i].def; k->ps[i] = k->p[i]; }
    set_os(k);
}

ks_t *ks_new(float sr)
{
    ks_t *k = (ks_t *)calloc(1, sizeof(ks_t));
    if (!k) return 0;
    k->seed = 0x2545F491u;
    k->sub_sign = 1.0f;
    k->vel = k->vels = 1.0f;
    k->arp_note = k->arp_note2 = -1;
    k->seq_pos = -1;
    k->n1 = k->n2 = 48;
    k->c1 = k->c2 = k->t1 = k->t2 = 48.0f;
    k->ph2 = 0.37f;                      /* (the two oscillators free-running, not starting in step) */
    k->host_bpm = 0;
    k->fx = fx_new(sr > 1000.0f ? sr : 44100.0f);
    ks_set_rate(k, sr);
    ks_defaults(k);
    return k;
}
void ks_free(ks_t *k) { if (k) { fx_free(k->fx); free(k); } }

void ks_set_rate(ks_t *k, float sr)
{
    k->sr = sr > 1000.0f ? sr : 44100.0f;
    k->os = 0;
    set_os(k);
    k->smooth = 1.0f - expf(-1.0f / (0.004f * k->sr));
    k->velk = 1.0f - expf(-1.0f / (0.003f * k->sr));
    if (k->fx) fx_set_rate(k->fx, k->sr);
    ks_all_off(k);
}

/* ---------------------------------------------------------------------- the keys --- */
static int arp_active(const ks_t *k) { return k->p[P_AR_ON] > 0.5f && (int)k->p[P_AR_PATTERN] != AP_REC; }

static void env_trigger(ks_t *k, env_t *e, int which)
{
    const float *E = &k->p[which ? P_AEG : P_FEG];
    int reset = E[E_RESET] > 0.5f;
    e->start = reset ? 0.0f : e->lvl;
    if (reset) e->lvl = 0.0f;
    e->t = 0;
    int delay = E[E_DELAY] > 0.001f && (!which || E[E_LOOP] > 0.5f);   /* (the amp EG's delay: only when it loops) */
    if (which) k->fx_trig = 1;
    e->stage = delay ? ST_DELAY : ST_ATTACK;
}

/* the notes the oscillators play, from the keys held (or the arpeggiator's note) */
static void assign(ks_t *k, int retrig, float vel)
{
    int notes[NHELD], n = 0;
    if (arp_active(k)) { if (k->arp_note >= 0) notes[n++] = k->arp_note; if (k->arp_note >= 0 && k->arp_note2 >= 0) notes[n++] = k->arp_note2; }
    else for (int i = 0; i < k->nheld; i++) notes[n++] = k->held[i];
    if (n == 0) {                        /* no key: the gate closes, the pitches stay */
        if (k->gate) { k->gate = 0; }
        return;
    }
    int pri = (int)k->p[P_PRIORITY];
    int lo = notes[0], hi = notes[0], last = notes[n - 1];
    for (int i = 1; i < n; i++) { if (notes[i] < lo) lo = notes[i]; if (notes[i] > hi) hi = notes[i]; }
    int main = pri == PRI_LOW ? lo : pri == PRI_HIGH ? hi : last;
    int n1 = main, n2 = main;
    if (k->p[P_DUO] > 0.5f) {
        int kc = (int)k->p[P_KBCTRL];
        int other = main;                /* the second note: the newest other key */
        for (int i = n - 1; i >= 0; i--) if (notes[i] != main) { other = notes[i]; break; }
        int a = main < other ? main : other, b = main < other ? other : main;
        if (kc == KC_HI) { n1 = a; n2 = b; }
        else if (kc == KC_LO) { n1 = b; n2 = a; }
        else { n1 = main; n2 = -1; }     /* OFF: OSC 2 drones */
    }
    int was = k->gate;
    k->legato = was;
    k->n1 = n1;
    if (n2 >= 0) k->n2 = n2;
    k->t1 = (float)n1;
    if (n2 >= 0) k->t2 = (float)n2;
    int glide = k->p[P_GL_ON] > 0.5f && !(k->p[P_GL_LEGATO] > 0.5f && !was);
    int go = (int)k->p[P_GL_OSC];
    if (!glide || go == GO_OSC2) k->c1 = k->t1;
    if (!glide || go == GO_OSC1) k->c2 = k->t2;
    {   /* LCT: the rate that gets there in the glide time */
        float t = ktime(k->p[P_GL_TIME]);
        k->r1 = fabsf(k->t1 - k->c1) / t;
        k->r2 = fabsf(k->t2 - k->c2) / t;
    }
    k->gate = 1;
    if (retrig) {
        k->vel = vel;
        k->pgm_rand = rndf(&k->seed);
        if (k->p[P_KBRESET] > 0.5f) { k->ph1 = k->ph2 = k->phs = 0; k->sub_sign = 1.0f; }
        for (int m = 0; m < 2; m++)
            if (k->p[(m ? P_MOD2 : P_MOD1) + M_KBRESET] > 0.5f) { k->lfo[m].ph = 0; k->lfo[m].sh = rndf(&k->seed); }
        if (!was || k->p[EF(E_MULTI)] > 0.5f) env_trigger(k, &k->fe, 0);
        if (!was || k->p[EA(E_MULTI)] > 0.5f) env_trigger(k, &k->ae, 1);
    }
}

static void held_remove(ks_t *k, int note)
{
    for (int i = 0; i < k->nheld; i++)
        if (k->held[i] == note) {
            memmove(&k->held[i], &k->held[i + 1], sizeof(int) * (size_t)(k->nheld - i - 1));
            memmove(&k->hvel[i], &k->hvel[i + 1], sizeof(float) * (size_t)(k->nheld - i - 1));
            k->nheld--;
            return;
        }
}

static void seq_record(ks_t *k, int note)
{
    if (k->seq_len >= KS_SEQ_MAX) return;
    /* DUO: a key pressed while the step's first is still held joins it */
    if (k->p[P_DUO] > 0.5f && k->nheld > 1 && k->seq_len > 0 && k->seq[k->seq_len - 1].kind == ST_NOTE &&
        k->seq[k->seq_len - 1].note2 < 0) { k->seq[k->seq_len - 1].note2 = (int8_t)note; return; }
    k->seq[k->seq_len].note = (int8_t)note;
    k->seq[k->seq_len].note2 = -1;
    k->seq[k->seq_len].kind = ST_NOTE;
    k->seq_len++;
}

void ks_note_on(ks_t *k, int note, float vel)
{
    note += ((int)k->p[P_KB_OCT] - 2) * 12;
    if (note < 0 || note > 127) return;
    k->sustained[note] = 0;
    held_remove(k, note);
    if (k->nheld >= NHELD) { memmove(&k->held[0], &k->held[1], sizeof(int) * (NHELD - 1)); memmove(&k->hvel[0], &k->hvel[1], sizeof(float) * (NHELD - 1)); k->nheld--; }
    k->held[k->nheld] = note; k->hvel[k->nheld] = vel; k->nheld++;
    int pat = (int)k->p[P_AR_PATTERN];
    if (pat == AP_REC) seq_record(k, note);
    if (arp_active(k)) {
        if (k->latch_fresh || (k->p[P_AR_LATCH] < 0.5f && k->nheld == 1)) { k->nlatched = 0; k->latch_fresh = 0; }
        int dup = 0;
        for (int i = 0; i < k->nlatched; i++) if (k->latched[i] == note) dup = 1;
        if (!dup && k->nlatched < NHELD) k->latched[k->nlatched++] = note;
        k->vel = vel;
        if (!k->arp_first && k->arp_note < 0) {   /* the first key starts the pattern now */
            k->arp_first = 1;
            if (!(k->p[P_AR_SYNC] > 0.5f && k->host_playing)) { k->ppq = 0; k->arp_step = -1; }
            k->arp_idx = -1; k->arp_dir = 1;
            if (pat == AP_SEQ) { k->seq_base = note; k->seq_pos = -1; }
        }
        if (pat == AP_SEQ) k->seq_base = note;
        return;
    }
    assign(k, 1, vel);
}

void ks_note_off(ks_t *k, int note)
{
    note += ((int)k->p[P_KB_OCT] - 2) * 12;
    if (note < 0 || note > 127) return;
    if (k->sus) { k->sustained[note] = 1; return; }
    held_remove(k, note);
    if (arp_active(k)) {
        if (k->nheld == 0) {
            if (k->p[P_AR_LATCH] > 0.5f) k->latch_fresh = 1;
            else { k->nlatched = 0; k->arp_first = 0; }
        } else if (k->p[P_AR_LATCH] < 0.5f) {
            for (int i = 0; i < k->nlatched; i++)
                if (k->latched[i] == note) { memmove(&k->latched[i], &k->latched[i + 1], sizeof(int) * (size_t)(k->nlatched - i - 1)); k->nlatched--; break; }
        }
        return;
    }
    if (k->nheld > 0) {
        int keep = k->n1, keep2 = k->n2;
        assign(k, 0, k->vel);            /* back to the key still held, no new attack (as a monosynth) */
        if ((keep != k->n1 || keep2 != k->n2) && (k->p[EF(E_MULTI)] > 0.5f)) env_trigger(k, &k->fe, 0);
        if ((keep != k->n1 || keep2 != k->n2) && (k->p[EA(E_MULTI)] > 0.5f)) env_trigger(k, &k->ae, 1);
    } else k->gate = 0;
}

void ks_sustain(ks_t *k, int on)
{
    k->sus = on;
    if (!on)
        for (int n = 0; n < 128; n++)
            if (k->sustained[n]) { k->sustained[n] = 0; ks_note_off(k, n - ((int)k->p[P_KB_OCT] - 2) * 12); }
}
void ks_bend(ks_t *k, float v) { k->bendv = clampf(v, -1, 1); }
void ks_modwheel(ks_t *k, float v) { k->mw = clampf(v, 0, 1); }
void ks_pressure(ks_t *k, float v) { k->at = clampf(v, 0, 1); }
void ks_transport(ks_t *k, float bpm, double ppq, int playing)
{
    k->host_bpm = bpm;
    k->host_ppq = ppq;
    k->host_playing = playing;
}
void ks_offline(ks_t *k, int on) { if (k->offline != on) { k->offline = on; set_os(k); } }

void ks_all_off(ks_t *k)
{
    k->nheld = 0; k->nlatched = 0; k->gate = 0; k->arp_note = -1; k->arp_first = 0; k->arp_gate_on = 0;
    memset(k->sustained, 0, sizeof k->sustained);
    k->fe.stage = k->ae.stage = ST_IDLE; k->fe.lvl = k->ae.lvl = 0;
    memset(k->y, 0, sizeof k->y); memset(k->ty, 0, sizeof k->ty);
    k->fbz = k->mixfb = k->fblp = k->dcx = k->dcy = 0;
    memset(k->hb, 0, sizeof k->hb);
    k->o1lp = k->o2lp = k->mxhp = 0;
    k->seq_pos = -1;
    if (k->fx) fx_clear(k->fx);
}

/* ---------------------------------------------------------------------- sequencer --- */
void ks_seq_rest(ks_t *k)
{
    if (k->seq_len >= KS_SEQ_MAX) return;
    k->seq[k->seq_len].kind = ST_REST; k->seq[k->seq_len].note = -1; k->seq[k->seq_len].note2 = -1;
    k->seq_len++;
}
void ks_seq_tie(ks_t *k)
{
    if (k->seq_len >= KS_SEQ_MAX || k->seq_len == 0) return;
    k->seq[k->seq_len] = k->seq[k->seq_len - 1];
    k->seq[k->seq_len].kind = ST_TIE;
    k->seq_len++;
}
void ks_seq_clear(ks_t *k) { k->seq_len = 0; k->seq_pos = -1; }
int ks_seq_length(const ks_t *k) { return k->seq_len; }
const ks_step_t *ks_seq_steps(const ks_t *k) { return k->seq; }
void ks_seq_set(ks_t *k, const ks_step_t *s, int n)
{
    if (n < 0) n = 0;
    if (n > KS_SEQ_MAX) n = KS_SEQ_MAX;
    memcpy(k->seq, s, sizeof(ks_step_t) * (size_t)n);
    k->seq_len = n;
    k->seq_pos = -1;
}
int ks_seq_pos(const ks_t *k) { return k->seq_pos; }

/* the arpeggiator's next note */
static int arp_next(ks_t *k)
{
    int n = k->nlatched;
    if (n == 0) return -1;
    int notes[NHELD];
    memcpy(notes, k->latched, sizeof(int) * (size_t)n);
    int pat = (int)k->p[P_AR_PATTERN];
    if (pat == AP_UP || pat == AP_DOWN) {                 /* sorted */
        for (int i = 1; i < n; i++) for (int j = i; j > 0 && notes[j] < notes[j - 1]; j--) { int t = notes[j]; notes[j] = notes[j - 1]; notes[j - 1] = t; }
    }
    int range = (int)k->p[P_AR_RANGE] - 2, octs = abs(range) + 1, dirOct = range < 0 ? -1 : 1;
    int total = n * octs;
    if (pat == AP_RANDOM) {
        int i = (int)(rnd(&k->seed) % (uint32_t)total);
        return (int)clampf((float)(notes[i % n] + 12 * dirOct * (i / n)), 0, 127);
    }
    int bf = k->p[P_AR_BF] > 0.5f;
    if (k->arp_idx < 0) { k->arp_idx = 0; k->arp_dir = 1; }
    else if (!bf) k->arp_idx = (k->arp_idx + 1) % total;
    else {
        if (total < 2) k->arp_idx = 0;
        else {
            int nx = k->arp_idx + k->arp_dir;
            if (nx >= total || nx < 0) { k->arp_dir = -k->arp_dir; nx = k->arp_idx + k->arp_dir; }
            k->arp_idx = nx;
        }
    }
    int i = k->arp_idx;
    if (pat == AP_DOWN) i = total - 1 - i;
    int note, oct;
    if (k->p[P_AR_INVERT] > 0.5f) { note = i / octs; oct = i % octs; }   /* each note through its octaves first */
    else { note = i % n; oct = i / n; }
    return (int)clampf((float)(notes[note] + 12 * dirOct * oct), 0, 127);
}

/* -------------------------------------------------------------------------- clock --- */
static float clock_bpm(const ks_t *k)
{
    if (k->p[P_AR_SYNC] > 0.5f && k->host_bpm > 1.0f) return k->host_bpm;
    return 2.0f + 278.0f * k->p[P_AR_RATE];
}

/* the arpeggiator and the sequencer, once a sample */
static void arp_tick(ks_t *k)
{
    int on = arp_active(k), pat = (int)k->p[P_AR_PATTERN];
    if (!on || k->nlatched == 0 || (pat == AP_SEQ && k->seq_len == 0)) {
        if (k->arp_note >= 0 || k->arp_gate_on) {
            k->arp_note = -1; k->arp_gate_on = 0;
            if (k->nheld == 0 || on) k->gate = 0;
            if (!on && k->nheld) assign(k, 1, k->vel);
        }
        if (!on || k->nlatched == 0) { k->arp_first = 0; k->seq_pos = -1; }
        return;
    }
    double L = DIVQ[(int)k->p[P_AR_DIV]];
    double pos = k->ppq;
    /* swing: the odd steps start later (or earlier) */
    double pair = floor(pos / (2.0 * L)), in = pos - pair * 2.0 * L;
    double sw = clampf(k->p[P_AR_SWING], 0.1f, 0.9f);
    long step = (long)pair * 2 + (in >= L * 2.0 * sw ? 1 : 0);
    if (step != k->arp_step) {
        k->arp_step = step;
        int note = -1, tie = 0;
        if (pat == AP_SEQ) {
            k->seq_pos = (k->seq_pos + 1) % k->seq_len;
            ks_step_t *s = &k->seq[k->seq_pos];
            int tr = k->seq_base - (k->seq[0].kind == ST_NOTE ? k->seq[0].note : 60);
            if (s->kind == ST_NOTE) note = (int)clampf((float)(s->note + tr), 0, 127);
            else if (s->kind == ST_TIE) { tie = 1; note = k->arp_note; }
            k->arp_note2 = s->kind == ST_NOTE && s->note2 >= 0 ? s->note2 + tr : (tie ? k->arp_note2 : -1);
        } else { note = arp_next(k); k->arp_note2 = -1; }
        double gl = clampf(k->p[P_AR_GATE], 0.02f, 1.0f);
        k->arp_off_at = pos + L * gl * (gl >= 0.999f ? 2.0 : 1.0);
        if (note >= 0) {
            int was = k->arp_gate_on;
            k->arp_note = note;
            k->arp_gate_on = 1;
            if (!tie) {
                if (was) k->gate = k->p[P_GL_LEGATO] > 0.5f && gl >= 0.999f;   /* (a new attack each step, unless legato) */
                assign(k, 1, k->vel);
            }
        } else { k->arp_gate_on = 0; k->gate = 0; }
    }
    if (k->arp_gate_on && pos >= k->arp_off_at && k->p[P_AR_GATE] < 0.999f) {
        int pat2 = pat;
        int nextTie = pat2 == AP_SEQ && k->seq_len > 0 && k->seq[(k->seq_pos + 1) % k->seq_len].kind == ST_TIE;
        if (!nextTie) { k->arp_gate_on = 0; k->gate = 0; }
    }
}

/* ------------------------------------------------------------------------ envelopes --- */
static float env_tick(ks_t *k, env_t *e, int which, float dt, float timescale, int gate)
{
    const float *E = &k->ps[which ? P_AEG : P_FEG];
    const float *Ei = &k->p[which ? P_AEG : P_FEG];
    int latch = Ei[E_LATCH] > 0.5f, loop = Ei[E_LOOP] > 0.5f;
    if (latch) gate = 1;
    if (!gate && e->stage != ST_IDLE && e->stage != ST_RELEASE) { e->stage = ST_RELEASE; }
    float kb = exp2f(-((float)k->n1 - 60.0f) / 12.0f * E[E_KB]);   /* KB TRACK: shorter up the keyboard */
    float ts = timescale;
    switch (e->stage) {
    case ST_IDLE: break;
    case ST_DELAY:
        e->t += dt;
        if (e->t >= ktime(E[E_DELAY]) * ts) { e->stage = ST_ATTACK; e->t = 0; e->start = e->lvl; }
        break;
    case ST_ATTACK: {
        float at = ktime(E[E_A]) * ts;
        if (Ei[E_EXP] > 0.5f) {          /* exponential: an RC charging past the top */
            e->lvl += (1.35f - e->lvl) * (1.0f - expf(-dt / (at * 0.72f)));
        } else e->lvl += dt / at;
        if (e->lvl >= 1.0f) { e->lvl = 1.0f; e->t = 0; e->stage = E[E_HOLD] > 0.001f ? ST_HOLD : ST_DECAY; }
        break;
    }
    case ST_HOLD:
        e->t += dt;
        if (e->t >= ktime(E[E_HOLD]) * ts) e->stage = ST_DECAY;
        break;
    case ST_DECAY: {
        float s = E[E_S], tau = ktime(E[E_D]) * ts * kb * 0.25f;
        e->lvl = s + (e->lvl - s) * expf(-dt / tau);
        if (fabsf(e->lvl - s) < 0.002f) {
            e->lvl = s;
            if (loop && gate && !latch) e->stage = ST_RELEASE;
            else e->stage = ST_SUSTAIN;
        }
        break;
    }
    case ST_SUSTAIN:
        e->lvl = E[E_S];
        if (loop && gate) e->stage = ST_RELEASE;
        break;
    case ST_RELEASE: {
        float tau = ktime(E[E_R]) * ts * kb * 0.25f;
        e->lvl *= expf(-dt / tau);
        if (e->lvl < 0.0005f) {
            e->lvl = 0;
            if (loop && gate) { e->start = 0; e->t = 0; e->stage = E[E_DELAY] > 0.001f ? ST_DELAY : ST_ATTACK; }
            else e->stage = ST_IDLE;
        }
        break;
    }
    }
    return e->lvl;
}

/* ----------------------------------------------------------------------- the LFOs --- */
static float lfo_tick(ks_t *k, int m, float hz, float dt)
{
    lfo_t *l = &k->lfo[m];
    l->ph += hz * dt;
    l->wrapped = 0;
    if (l->ph >= 1.0f) { l->ph -= floorf(l->ph); l->sh = rndf(&k->seed); l->wrapped = 1; }
    float p = l->ph;
    switch ((int)k->p[(m ? P_MOD2 : P_MOD1) + M_SOURCE]) {
    case SRC_TRI: l->val = 1.0f - 4.0f * fabsf(p - 0.5f); break;
    case SRC_SQR: l->val = p < 0.5f ? 1.0f : -1.0f; break;
    case SRC_SAW: l->val = 1.0f - 2.0f * p; break;
    case SRC_RAMP: l->val = 2.0f * p - 1.0f; break;
    default: l->val = l->sh; break;
    }
    return l->val;
}

/* ------------------------------------------------------------------------- render --- */
typedef struct {
    float pitch1, pitch2, wave1, wave2, noise, vca, egtime, lfo_rate[2];
    float cutoff, res, drive, o1, sub, o2, fb, egamt, glide, beat;
} modsum_t;

static float pgm_source(ks_t *k, int m)
{
    switch ((int)k->p[(m ? P_MOD2 : P_MOD1) + M_PGM_SRC]) {
    case PS_FEG: return k->fe.lvl;
    case PS_AEG: return k->ae.lvl;
    case PS_LFO: return k->lfo[1 - m].val;
    case PS_NOISE: return k->white;
    case PS_VEL: return k->vels;
    case PS_AT: return k->at;
    case PS_MW: return k->mw;
    case PS_KEY: return ((float)k->n1 - 60.0f) / 24.0f;
    default: return k->pgm_rand;
    }
}

void ks_render(ks_t *k, float *L, float *R, int n)
{
    const float dt = 1.0f / k->sr;
    const int os = k->os;
    const float odt = 1.0f / k->osr;
    for (int i = 0; i < n; i++) {
        /* the knobs, smoothed */
        for (int p = 0; p < KS_NPARAM; p++) k->ps[p] += (k->p[p] - k->ps[p]) * k->smooth;
        const float *P = k->ps;
        /* the velocity: a legato note's new velocity glides in over a few ms (a step in the VCA's gain clicks) */
        k->vels += (k->vel - k->vels) * k->velk;
        /* the clock */
        float bpm = clock_bpm(k);
        if (k->p[P_AR_SYNC] > 0.5f && k->host_playing) k->ppq = k->host_ppq + (double)i * (double)k->host_bpm / 60.0 * (double)dt;
        else k->ppq += (double)bpm / 60.0 * (double)dt;
        arp_tick(k);

        /* the mod busses */
        modsum_t ms;
        memset(&ms, 0, sizeof ms);
        ms.lfo_rate[0] = ms.lfo_rate[1] = 1.0f;
        float lfoval[2];
        float srcv[2];
        for (int m = 0; m < 2; m++) {
            const float *M = &P[m ? P_MOD2 : P_MOD1];
            const float *Mi = &k->p[m ? P_MOD2 : P_MOD1];
            float hz;
            if (Mi[M_SYNC] > 0.5f) {     /* SYNC: the rate knob picks a clock division (left: slow) */
                int d = (int)lroundf(M[M_RATE] * (float)(NDV - 1));
                hz = bpm / 60.0f / DIVQ[d];
            } else hz = 0.1f * powf(1000.0f, M[M_RATE]) * (Mi[M_HI] > 0.5f ? 10.0f : 1.0f);
            hz *= exp2f(((float)k->n1 - 60.0f) / 12.0f * M[M_KBTRK] * 2.0f);
            k->lfo[m].prev = hz;
            lfoval[m] = 0;
        }
        /* MOD 1 -> LFO 2 RATE and MOD 2 -> LFO 1 RATE: from the values of the sample before */
        for (int m = 0; m < 2; m++) {
            const float *M = &P[m ? P_MOD2 : P_MOD1];
            const float *Mi = &k->p[m ? P_MOD2 : P_MOD1];
            if ((int)Mi[M_DEST] == MD_LFO) ms.lfo_rate[1 - m] *= exp2f(k->lfo[m].val * bip(M[M_AMT]) * 5.0f);
        }
        for (int m = 0; m < 2; m++) lfoval[m] = lfo_tick(k, m, k->lfo[m].prev * ms.lfo_rate[m], dt);
        for (int m = 0; m < 2; m++) {
            const float *M = &P[m ? P_MOD2 : P_MOD1];
            const float *Mi = &k->p[m ? P_MOD2 : P_MOD1];
            float s = (int)Mi[M_SOURCE] == SRC_EGPGM ? pgm_source(k, m) : lfoval[m];
            float f = 1.0f;                                   /* the controllers scale the bus */
            if (M[M_MW] > 0.0f) f *= 1.0f - M[M_MW] + M[M_MW] * k->mw;
            if (M[M_VEL] > 0.0f) f *= 1.0f - M[M_VEL] + M[M_VEL] * k->vels;
            if (M[M_AT] > 0.0f) f *= 1.0f - M[M_AT] + M[M_AT] * k->at;
            s *= f;
            srcv[m] = s;
            float pa = curve2(bip(M[M_PITCH])) * 24.0f * s;  /* PITCH AMT: up to +-2 octaves */
            int po = (int)Mi[M_PITCH_OSC];
            if (po != PO_OSC2) ms.pitch1 += pa;
            if (po != PO_OSC1) ms.pitch2 += pa;
            ms.cutoff += curve2(bip(M[M_FILTER])) * 6.0f * s;   /* FILTER AMT: up to +-6 octaves */
            float d = bip(M[M_AMT]) * s;
            switch ((int)Mi[M_DEST]) {
            case MD_VCA: ms.vca += d; break;
            case MD_W1: ms.wave1 += d * 0.5f; break;
            case MD_W2: ms.wave2 += d * 0.5f; break;
            case MD_WBOTH: ms.wave1 += d * 0.5f; ms.wave2 += d * 0.5f; break;
            case MD_NOISE: ms.noise += d; break;
            case MD_EGPGM:
                switch ((int)Mi[M_PGM_DEST]) {
                case PD_EGTIME: ms.egtime += d; break;
                case PD_CUTOFF: ms.cutoff += d * 5.0f; break;
                case PD_RES: ms.res += d * 0.5f; break;
                case PD_DRIVE: ms.drive += d * 0.5f; break;
                case PD_O1: ms.o1 += d * 0.5f; break;
                case PD_SUB: ms.sub += d * 0.5f; break;
                case PD_O2: ms.o2 += d * 0.5f; break;
                case PD_NOISE: ms.noise += d; break;
                case PD_FB: ms.fb += d * 0.5f; break;
                case PD_O1PITCH: ms.pitch1 += d * 24.0f; break;
                case PD_O2PITCH: ms.pitch2 += d * 24.0f; break;
                case PD_EGAMT: ms.egamt += d * 0.5f; break;
                case PD_GLIDE: ms.glide += d * 0.5f; break;
                default: ms.beat += d * 3.5f; break;
                }
                break;
            default: break;
            }
        }
        (void)srcv;
        float timescale = exp2f(ms.egtime * 3.0f);
        float fenv = env_tick(k, &k->fe, 0, dt, timescale, k->gate);
        float aenv = env_tick(k, &k->ae, 1, dt, timescale, k->gate);

        /* glide */
        if (k->p[P_GL_ON] > 0.5f && !(k->p[P_GL_GATED] > 0.5f && !k->gate)) {
            float t = ktime(clampf(P[P_GL_TIME] + ms.glide, 0, 1)) - 0.0009f;
            int type = (int)k->p[P_GL_TYPE];
            float *c[2] = { &k->c1, &k->c2 }, tg[2] = { k->t1, k->t2 }, rr[2] = { k->r1, k->r2 };
            for (int o = 0; o < 2; o++) {
                float d = tg[o] - *c[o];
                if (d == 0.0f) continue;
                if (type == GT_EXP) *c[o] += d * (1.0f - expf(-dt / (t * 0.3f + 1e-5f)));
                else {
                    float rate = type == GT_LCR ? 12.0f / (t + 1e-5f) : rr[o];
                    float st = rate * dt;
                    *c[o] = fabsf(d) <= st ? tg[o] : *c[o] + (d > 0 ? st : -st);
                }
            }
        } else if (k->p[P_GL_ON] < 0.5f) { k->c1 = k->t1; k->c2 = k->t2; }

        /* the pitches */
        static const float BENDS[9] = { 0, 1, 2, 3, 4, 5, 7, 12, 24 };
        float bend = k->bendv >= 0 ? k->bendv * BENDS[(int)k->p[P_BEND_UP]] : k->bendv * BENDS[(int)k->p[P_BEND_DN]];
        int bd = (int)k->p[P_BEND_DEST];
        float fine = bip(P[P_FINE]);
        float drone = k->p[P_DUO] > 0.5f && (int)k->p[P_KBCTRL] == KC_OFF;
        /* each oscillator's slow analog wander: white noise smoothed twice (about 2 cents) */
        {
            const float a = 2.0f * PI_F * 0.6f * dt;
            for (int o = 0; o < 2; o++) {
                k->drift[o][0] += (rndf(&k->seed) * 7.0f - k->drift[o][0]) * a;
                k->drift[o][1] += (k->drift[o][0] - k->drift[o][1]) * a;
            }
        }
        float n1 = k->c1 + ((float)(int)k->p[P_O1_OCT] - 1.0f) * 12.0f + fine + ms.pitch1 + k->drift[0][1] * 0.02f * 12.0f +
                   (bd == BD_OSC1 || bd == BD_BOTH ? bend : 0);
        float base2 = k->p[P_DUO] > 0.5f ? (drone ? 48.0f : k->c2) : k->c1;
        float n2 = base2 + ((float)(int)k->p[P_O2_OCT] - 1.0f) * 12.0f + fine + ms.pitch2 +
                   bip(P[P_O2_FREQ]) * (drone ? 36.0f : 7.0f) + k->drift[1][1] * 0.02f * 12.0f + (bd == BD_OSC2 || bd == BD_BOTH ? bend : 0);
        float f1 = clampf(mtof(n1), 1.0f, 0.45f * k->osr);
        float f2 = clampf(mtof(n2) + bip(P[P_O2_BEAT]) * 3.5f + ms.beat, 0.5f, 0.45f * k->osr);
        float dt1 = f1 * odt, dt2 = f2 * odt;
        float w1 = clampf(P[P_O1_WAVE] + ms.wave1, 0, 1), w2 = clampf(P[P_O2_WAVE] + ms.wave2, 0, 1);

        /* the mixer's gains: 5 is unity, past it the filter's input is driven */
        #define LVL(v) (powf(clampf(v, 0, 1) * 2.0f, 1.5f))
        float g1 = k->p[P_ON_O1] > 0.5f ? LVL(P[P_MX_O1] + ms.o1) : 0;
        float gs = k->p[P_ON_SUB] > 0.5f ? LVL(P[P_MX_SUB] + ms.sub) : 0;
        float g2 = k->p[P_ON_O2] > 0.5f ? LVL(P[P_MX_O2] + ms.o2) : 0;
        float gn = k->p[P_ON_NOISE] > 0.5f ? LVL(P[P_MX_NOISE] + ms.noise) : 0;
        float gf = k->p[P_ON_FB] > 0.5f ? LVL(P[P_MX_FB] + ms.fb) * 0.9f : 0;

        /* the filter's cutoff in octaves above 20 Hz */
        float vel_f = 1.0f - P[EF(E_VEL)] * (1.0f - k->vels);
        float ea = clampf(bip(P[P_EGAMT]) + ms.egamt * 2.0f, -1, 1);
        float oct = P[P_CUTOFF] * 9.966f + (curve2(ea) * 0.6f + ea * 0.4f) * 9.0f * fenv * vel_f +
                    (k->c1 - 48.0f) / 12.0f * P[P_KBTRACK] * 2.0f + ms.cutoff;   /* (the key tracking follows the glide, as the hardware's CV does) */
        float hz = 20.0f * exp2f(clampf(oct, -1.0f, 10.2f));
        hz = clampf(hz, 8.0f, 0.42f * k->osr);
        float wc = PI_F * hz * odt;
        float g = wc / (1.0f + wc);                        /* (a one-pole's coefficient, prewarped enough) */
        g = 1.0f - expf(-2.0f * wc);
        float res = clampf(P[P_RES] + ms.res, 0, 1);
        float kres = 1.45f * res;
        int slope = (int)k->p[P_SLOPE];
        float drive = clampf(P[P_DRIVE] + ms.drive, 0, 1);

        const float edge = 1.0f - expf(-2.0f * PI_F * 15000.0f * odt);   /* (the VCOs' edges, a hair rounded) */
        const float couple = 1.0f - expf(-2.0f * PI_F * 9.0f * odt);     /* (the mixer's coupling: squares sag a little) */
        float acc[MAXOS];
        for (int s = 0; s < os; s++) {
            /* OSC 1 and its wave: triangle -> saw -> square -> narrow pulse */
            float p1 = k->ph1, p2;
            float o1, o2;
            {
                float pw = w1 < 2.0f / 3.0f ? 0.5f : 0.5f - 0.44f * (w1 - 2.0f / 3.0f) * 3.0f;
                float saw = 2.0f * p1 - 1.0f - blep(p1, dt1);
                saw += 0.07f * (saw * saw - 0.3333f);   /* (an analog ramp's slight curve: a touch of even harmonics) */
                float q = p1 + 1.0f - pw; q -= floorf(q);
                float sq = (p1 < pw ? 1.0f : -1.0f) + blep(p1, dt1) - blep(q, dt1) - (2.0f * pw - 1.0f);
                float tri = 1.0f - 4.0f * fabsf(p1 - 0.5f);
                float h = p1 + 0.5f; h -= floorf(h);
                tri += 4.0f * dt1 * (blamp(p1, dt1) - blamp(h, dt1));
                if (w1 < 1.0f / 3.0f) { float x = w1 * 3.0f; o1 = tri * (1.0f - x) + saw * x; }
                else if (w1 < 2.0f / 3.0f) { float x = (w1 - 1.0f / 3.0f) * 3.0f; o1 = saw * (1.0f - x) + sq * x * 0.85f; }
                else o1 = sq * 0.85f;
            }
            k->o1lp += (o1 - k->o1lp) * edge; o1 = k->o1lp;
            /* the sub: a square an octave under OSC 1 (it flips each time OSC 1 wraps) */
            float subv = k->sub_sign;
            {
                float ps = k->phs, ds = dt1 * 0.5f;
                float q = ps + 0.5f; q -= floorf(q);
                subv = (ps < 0.5f ? 1.0f : -1.0f) + blep(ps, ds) - blep(q, ds);
            }
            k->ph1 += dt1;
            k->phs += dt1 * 0.5f; if (k->phs >= 1.0f) k->phs -= 1.0f;
            int wrap = 0; float frac = 0;
            if (k->ph1 >= 1.0f) { k->ph1 -= 1.0f; wrap = 1; frac = k->ph1 / dt1; }
            /* OSC 2 (HARD SYNC: it starts over when OSC 1 does) */
            p2 = k->ph2;
            {
                float pw = w2 < 2.0f / 3.0f ? 0.5f : 0.5f - 0.44f * (w2 - 2.0f / 3.0f) * 3.0f;
                float saw = 2.0f * p2 - 1.0f - blep(p2, dt2);
                saw += 0.07f * (saw * saw - 0.3333f);
                float q = p2 + 1.0f - pw; q -= floorf(q);
                float sq = (p2 < pw ? 1.0f : -1.0f) + blep(p2, dt2) - blep(q, dt2) - (2.0f * pw - 1.0f);
                float tri = 1.0f - 4.0f * fabsf(p2 - 0.5f);
                float h = p2 + 0.5f; h -= floorf(h);
                tri += 4.0f * dt2 * (blamp(p2, dt2) - blamp(h, dt2));
                if (w2 < 1.0f / 3.0f) { float x = w2 * 3.0f; o2 = tri * (1.0f - x) + saw * x; }
                else if (w2 < 2.0f / 3.0f) { float x = (w2 - 1.0f / 3.0f) * 3.0f; o2 = saw * (1.0f - x) + sq * x * 0.85f; }
                else o2 = sq * 0.85f;
            }
            k->o2lp += (o2 - k->o2lp) * edge; o2 = k->o2lp;
            k->ph2 += dt2;
            if (k->p[P_SYNC] > 0.5f && wrap) k->ph2 = frac * dt2;
            if (k->ph2 >= 1.0f) k->ph2 -= floorf(k->ph2);
            /* pink noise (Paul Kellet's filter on white) */
            float w = rndf(&k->seed);
            k->white = w;
            float *b = k->pk;
            b[0] = 0.99886f * b[0] + w * 0.0555179f; b[1] = 0.99332f * b[1] + w * 0.0750759f;
            b[2] = 0.96900f * b[2] + w * 0.1538520f; b[3] = 0.86650f * b[3] + w * 0.3104856f;
            b[4] = 0.55000f * b[4] + w * 0.5329522f; b[5] = -0.7616f * b[5] - w * 0.0168980f;
            float pink = (b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362f) * 0.2f;
            b[6] = w * 0.115926f;
            /* the mixer, its feedback (the mixer's output, a little darkened, back in) */
            float mx = o1 * g1 + subv * gs * 0.9f + o2 * g2 + pink * gn * 1.6f + k->fblp * gf;
            k->mxhp += (mx - k->mxhp) * couple; mx -= k->mxhp;
            /* the mixer's output stage: generous headroom, then a soft, slightly asymmetric limit (a little even
               harmonic warmth, and the analog compression that makes a driven bass sit) */
            mx = (tanh_f(mx * 0.5f + 0.07f) - 0.0698860f) * 2.0f;
            k->fblp += (mx - k->fblp) * 0.35f;
            /* the ladder: four stages, the feedback from the fourth, the output from the stage the slope picks */
            float fb = 0.5f * (k->y[3] + k->fbz);
            k->fbz = k->y[3];
            float xin = mx * 0.36f;     /* (the ladder's input: warm when the mixer is pushed, not squashed) */
            /* (part of the input back in the feedback: the low end the ladder loses to resonance, partly restored) */
            float u = tanh_f(xin * (1.0f + 1.2f * kres) - 4.0f * kres * (fb - 0.22f * xin));
            k->y[0] += g * (u - k->ty[0]); k->ty[0] = tanh_f(k->y[0]);
            k->y[1] += g * (k->ty[0] - k->ty[1]); k->ty[1] = tanh_f(k->y[1]);
            k->y[2] += g * (k->ty[1] - k->ty[2]); k->ty[2] = tanh_f(k->y[2]);
            k->y[3] += g * (k->ty[2] - k->ty[3]); k->ty[3] = tanh_f(k->y[3]);
            float fo = k->y[slope] * (1.0f + 0.55f * kres) * (slope == SL_6 ? 0.85f : 1.0f);
            /* MULTIDRIVE: an OTA (soft, asymmetric) then a FET (harder) */
            float x = fo;
            if (drive > 0.0005f) {
                float gd = 1.0f + drive * drive * 12.0f;
                float ota = tanh_f(x * gd + 0.2f * drive) - tanh_f(0.2f * drive);
                float fet = ota;
                if (drive > 0.45f) {
                    float h = (drive - 0.45f) / 0.55f;
                    float y = ota * (1.0f + h * 6.0f);
                    float hard = y / powf(1.0f + powf(fabsf(y), 4.0f), 0.25f);
                    fet = ota + (hard - ota) * h;
                }
                x = fet * powf(0.6f / tanh_f(0.6f * gd), 1.4f);     /* (about the level kept: a little drive warms, a lot growls) */
            }
            acc[s] = x;
        }
        /* down to the output rate */
        float o;
        if (os == 1) o = acc[0];
        else {
            int m = os;
            float buf[MAXOS];
            memcpy(buf, acc, sizeof(float) * (size_t)os);
            int st = os == 8 ? 2 : os == 4 ? 1 : 0;
            while (m > 1) {
                for (int j = 0; j < m / 2; j++) buf[j] = hb_down(&k->hb[st], HB_C[st], HB_N[st], buf[2 * j], buf[2 * j + 1]);
                m /= 2; st--;
            }
            o = buf[0];
        }
        /* the DC the asymmetry leaves */
        float dc = o - k->dcx + 0.9995f * k->dcy;
        k->dcx = o; k->dcy = dc;
        /* the VCA */
        float vel_a = 1.0f - P[EA(E_VEL)] * (1.0f - k->vels);
        float amp = aenv * vel_a * clampf(1.0f + ms.vca, 0.0f, 2.0f);
        float vol = P[P_VOLUME];
        float vca = dc * amp * 1.15f;
        vca = tanh_f(vca) / 1.15f;            /* (the VCA's own gentle ceiling) */
        float out = vca * vol * vol * 1.6f;
        fx_params_t fp;
        memset(&fp, 0, sizeof fp);
        fp.rv_on = k->p[P_RV_ON] > 0.5f; fp.rv_type = (int)k->p[P_RV_TYPE];
        fp.rv_decay = P[P_RV_DECAY]; fp.rv_mod = P[P_RV_MOD]; fp.rv_hicut = P[P_RV_TONE]; fp.rv_mix = P[P_RV_MIX];
        /* (the rest, set for a bass: a short predelay, a mid size, a slow sweep, the lows kept out of the tail) */
        fp.rv_pre = 0.06f; fp.rv_size = 0.7f; fp.rv_rate = 0.35f; fp.rv_locut = 0.42f;
        if (fp.rv_on) fx_tick(k->fx, &fp, out, &L[i], &R[i], k->fx_trig);
        else { L[i] = out; R[i] = out; }
        k->fx_trig = 0;
    }
    /* the host's position moves on by the block (the arp reads it per sample above) */
    if (k->host_playing) k->host_ppq += (double)n * (double)k->host_bpm / 60.0 * (double)dt;
}

/* ----------------------------------------------------------------------- the panel --- */
int ks_notes(const ks_t *k, int *n1, int *n2)
{
    *n1 = k->n1; *n2 = k->n2;
    return k->ae.stage != ST_IDLE;
}
float ks_env(const ks_t *k, int which) { return which ? k->ae.lvl : k->fe.lvl; }
float ks_lfo(const ks_t *k, int which) { return k->lfo[which & 1].val; }
