/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The buses. The reverb, shimmer, chorus and tape delay follow Gener8's
 * src/core/dsp/reverb.ts, src/core/fields/shimmer.ts, chorus.ts and
 * src/core/dsp/delay.ts (MIT, Copyright (c) 2026 Graham Coulby), sized for the
 * FM-1: the reverb's lines are 1.35 times Gener8's base lengths (Gener8 uses
 * 2.1 at 48 kHz), and the delay keeps its lines at a third of the rate. */
#include <stddef.h>

#include "fx.h"
#include "g8math.h"

/* a bus with nothing sent for this many blocks rests (about 30 s at 44.1 kHz) */
#define REST_BLOCKS 5200u

/* ------------------------------------------------------------------ space --- */

static const uint16_t LENS[G8_FDN_N] = {1392, 1791, 2056, 2431, 2772, 3120, 3555, 3987};
static const float MOD_RATES[G8_FDN_N] = {0.11f, 0.13f, 0.17f, 0.19f, 0.23f, 0.29f, 0.31f, 0.37f};
#define MOD_DEPTH 14.0f
#define FDN_MASK (G8_FDN_SIZE - 1)
/* output signs decorrelate left and right */
static const float OUT_L[G8_FDN_N] = {1, -1, 1, -1, 1, 1, -1, -1};
static const float OUT_R[G8_FDN_N] = {1, 1, -1, -1, -1, 1, 1, -1};
/* the input diffusers: four allpasses a side */
static const uint16_t DIFF_LEN[8] = {142, 379, 107, 277, 151, 353, 113, 263};
static const float DIFF_G[4] = {0.7f, 0.68f, 0.65f, 0.62f};

static const uint16_t DIFF_OFF[8] = {0, 142, 521, 628, 905, 1056, 1409, 1522};   /* where each sits in diff */

G8_INLINE float allpass(g8_space *s, int k, float x)
{
    float *b = &s->diff[DIFF_OFF[k] + s->diff_i[k]], d = *b, v;
    v = x - DIFF_G[k & 3] * d;
    *b = v;
    if (++s->diff_i[k] >= DIFF_LEN[k])
        s->diff_i[k] = 0;
    return d + DIFF_G[k & 3] * v;
}

static void space_set(g8_space *s, float size, float damping, float sr)
{
    int k;
    s->damp = 0.05f + damping * 0.8f;
    if (size == s->k_size)
        return;
    s->k_size = size;
    for (k = 0; k < G8_FDN_N; k++) {
        float rt60 = 1.0f + size * size * 24.0f;
        s->g[k] = g8_exp2(-3.0f * 3.3219281f * (float)LENS[k] / (sr * rt60));
    }
}

G8_INLINE int16_t space_to16(float x)
{
    float y = x * G8_SPACE_SCALE;
    return (int16_t)(y > 32767.0f ? 32767 : y < -32767.0f ? -32767 : (int32_t)y);
}

/* octave up: two crossfaded taps sweeping through a short line, sin^2 windows that sum to one */
G8_INLINE float octave_up(g8_space *s, int ch, float x)
{
    const float win = (float)G8_OCT_SIZE * 0.5f;
    int16_t *b = s->oct[ch];
    float d = s->oct_d, d2 = d + win * 0.5f >= win ? d - win * 0.5f : d + win * 0.5f, wa, wb;
    uint32_t w = s->oct_w, m = G8_OCT_SIZE - 1u;
    b[w & m] = space_to16(x);
    wa = g8_sin_turns(d / win * 0.5f);
    wb = g8_sin_turns(d2 / win * 0.5f);
    return ((float)b[(w - (uint32_t)d - 1u) & m] * wa * wa + (float)b[(w - (uint32_t)d2 - 1u) & m] * wb * wb) *
           (1.0f / G8_SPACE_SCALE);
}

G8_HOT static void space_run(g8_space *s, float *l, float *r, uint32_t n, float sr, float shimmer)
{
    float off0[G8_FDN_N], off1[G8_FDN_N], v[G8_FDN_N], inv = 1.0f / (float)n, amt = shimmer * 0.55f;
    uint32_t i, w = s->w, pw = s->pw;
    float hpl = s->hpl, hpr = s->hpr, damp = s->damp;
    int k, h, a, j;
    if (amt > 0.0f)
        for (i = 0; i < n; i++) {
            l[i] += s->fb[0][i] * amt;
            r[i] += s->fb[1][i] * amt;
        }
    for (k = 0; k < G8_FDN_N; k++) {   /* the lines' slow modulation, ramped across the block */
        float ph = s->mph[k] + MOD_RATES[k] * (float)n / sr;
        off0[k] = (float)LENS[k] + MOD_DEPTH * (1.0f + g8_sin_turns(s->mph[k]));
        s->mph[k] = ph >= 1.0f ? ph - 1.0f : ph;
        off1[k] = (float)LENS[k] + MOD_DEPTH * (1.0f + g8_sin_turns(s->mph[k]));
    }
    for (i = 0; i < n; i++) {
        float xl, xr, outl = 0.0f, outr = 0.0f, t = (float)i * inv;
        uint32_t wi;
        /* low cut (about 150 Hz), then the pre-delay */
        hpl += (l[i] - hpl) * 0.02f;
        hpr += (r[i] - hpr) * 0.02f;
        s->pre[pw] = l[i] - hpl;
        s->pre[pw + 1] = r[i] - hpr;
        pw += 2u;
        if (pw >= 2u * G8_FDN_PRE)
            pw = 0;
        xl = allpass(s, 3, allpass(s, 2, allpass(s, 1, allpass(s, 0, s->pre[pw]))));
        xr = allpass(s, 7, allpass(s, 6, allpass(s, 5, allpass(s, 4, s->pre[pw + 1]))));
        for (k = 0; k < G8_FDN_N; k++) {
            float rp = (float)w - (off0[k] + (off1[k] - off0[k]) * t), fr, d, x0;
            int32_t i0 = g8_floor_i(rp);
            fr = rp - (float)i0;
            x0 = (float)s->line[k][(uint32_t)i0 & FDN_MASK];
            d = (x0 + ((float)s->line[k][(uint32_t)(i0 + 1) & FDN_MASK] - x0) * fr) * (1.0f / G8_SPACE_SCALE);
            s->lp[k] = d + (s->lp[k] - d) * damp;
            v[k] = s->lp[k] * s->g[k];
            outl += v[k] * OUT_L[k];
            outr += v[k] * OUT_R[k];
        }
        for (h = 1; h < G8_FDN_N; h *= 2)   /* Hadamard mixing */
            for (a = 0; a < G8_FDN_N; a += 2 * h)
                for (j = a; j < a + h; j++) {
                    float p = v[j], q = v[j + h];
                    v[j] = p + q;
                    v[j + h] = p - q;
                }
        wi = w & FDN_MASK;
        for (k = 0; k < G8_FDN_N; k++)
            s->line[k][wi] = space_to16(v[k] * 0.35355339f + ((k & 1) ? xr : xl) * 0.4f);
        w++;
        l[i] = outl * 0.32f;
        r[i] = outr * 0.32f;
    }
    s->w = w & FDN_MASK;
    s->pw = pw;
    s->hpl = hpl;
    s->hpr = hpr;
    if (amt > 0.0f) {
        const float win = (float)G8_OCT_SIZE * 0.5f;
        for (i = 0; i < n; i++) {   /* ratio 2: the taps' delay shrinks by one sample a sample */
            float a0, a1;
            s->shp[0] += (l[i] - s->shp[0]) * 0.03f;
            s->shp[1] += (r[i] - s->shp[1]) * 0.03f;
            s->oct_d -= 1.0f;
            if (s->oct_d < 0.0f)
                s->oct_d += win;
            a0 = octave_up(s, 0, l[i] - s->shp[0]);
            a1 = octave_up(s, 1, r[i] - s->shp[1]);
            s->oct_w++;
            s->fb[0][i] = g8_tanh(a0 * 1.5f) * (1.0f / 1.5f);
            s->fb[1][i] = g8_tanh(a1 * 1.5f) * (1.0f / 1.5f);
        }
    }
}

/* ----------------------------------------------------------------- chorus --- */

G8_INLINE float chorus_read(const float *b, float pos)
{
    int32_t i0 = g8_floor_i(pos);
    float fr = pos - (float)i0, a = b[(uint32_t)i0 & (G8_CHORUS_SIZE - 1u)];
    return a + (b[(uint32_t)(i0 + 1) & (G8_CHORUS_SIZE - 1u)] - a) * fr;
}

G8_HOT static void chorus_run(g8_chorus *c, float *l, float *r, uint32_t n, float sr, float rate_h, float depth_h)
{
    float rate = 0.1f + rate_h * 1.4f, depth = (1.0f + depth_h * 7.0f) * 0.001f * sr, base = 0.012f * sr;
    float inc = rate / sr, ph = c->ph;
    uint32_t i, w = c->w;
    int k;
    for (i = 0; i < n; i++) {
        float ol = 0.0f, orr = 0.0f;
        c->bl[w & (G8_CHORUS_SIZE - 1u)] = l[i];
        c->br[w & (G8_CHORUS_SIZE - 1u)] = r[i];
        for (k = 0; k < 3; k++) {   /* three taps a side, the right half a cycle from the left */
            float pk = ph + (float)k * (1.0f / 3.0f);
            ol += chorus_read(c->bl, (float)w - base - depth * (1.0f + g8_sin_turns(pk)) * 0.5f);
            orr += chorus_read(c->br, (float)w - base - depth * (1.0f + g8_sin_turns(pk + 0.5f)) * 0.5f);
        }
        l[i] = ol * 0.45f;
        r[i] = orr * 0.45f;
        w++;
        ph += inc;
        if (ph >= 1.0f)
            ph -= 1.0f;
    }
    c->w = w & (G8_CHORUS_SIZE - 1u);
    c->ph = ph;
}

/* ------------------------------------------------------------------ delay --- */

#define DELAY_SCALE 16384.0f
#define DELAY_MASK (G8_DELAY_SIZE - 1u)

G8_INLINE int16_t to16(float x)
{
    float y = x * DELAY_SCALE;
    return (int16_t)(y > 32767.0f ? 32767 : y < -32767.0f ? -32767 : (int32_t)y);
}

/* the line at full-rate distance pos behind the head (pos >= 0), interpolated between its kept samples */
G8_INLINE float delay_read(const int16_t *b, uint32_t w, float back)
{
    float p = ((float)(w / G8_DELAY_DEC) - back * (1.0f / G8_DELAY_DEC)), fr, a;
    int32_t i0 = g8_floor_i(p);
    fr = p - (float)i0;
    a = (float)b[(uint32_t)i0 % G8_DELAY_SIZE];
    return (a + ((float)b[(uint32_t)(i0 + 1) % G8_DELAY_SIZE] - a) * fr) * (1.0f / DELAY_SCALE);
}

G8_HOT static void delay_run(g8_delay *d, float *l, float *r, uint32_t n, float sr, float tempo, float beats, float fb)
{
    float target = beats * 60.0f * sr / tempo, maxd = (float)((G8_DELAY_SIZE - 8) * G8_DELAY_DEC);
    float lpc = 0.08f + 0.35f * 0.5f, wow_inc = 0.43f / sr, flut_inc = 5.7f / sr;
    uint32_t i;
    fb *= 0.97f;
    target = target < 1.0f ? 1.0f : target > maxd ? maxd : target;
    if (d->cur <= 0.0f)
        d->cur = target;
    for (i = 0; i < n; i++) {
        float m, dl, dr, fl, frr;
        d->cur += (target - d->cur) * 0.00004f;
        d->wow += wow_inc;
        if (d->wow >= 1.0f)
            d->wow -= 1.0f;
        d->flut += flut_inc;
        if (d->flut >= 1.0f)
            d->flut -= 1.0f;
        m = d->cur * 0.0022f * g8_sin_turns(d->wow) + 9.0f * g8_sin_turns(d->flut) * 0.12f;
        dl = delay_read(d->bl, d->w, d->cur + m);
        dr = delay_read(d->br, d->w, d->cur + m * 0.8f + 17.0f);
        /* darken and thin the repeats */
        d->lpl += (dl - d->lpl) * lpc;
        d->lpr += (dr - d->lpr) * lpc;
        d->hpl += (d->lpl - d->hpl) * 0.013f;
        d->hpr += (d->lpr - d->hpr) * 0.013f;
        fl = g8_tanh((d->lpl - d->hpl) * fb * 1.3f) * (1.0f / 1.3f);
        frr = g8_tanh((d->lpr - d->hpr) * fb * 1.3f) * (1.0f / 1.3f);
        /* what goes on the tape, through a gentle lowpass, kept every third sample as the mean of three */
        d->in_l += (((l[i] + r[i]) * 0.5f + frr) - d->in_l) * 0.5f;
        d->in_r += (fl - d->in_r) * 0.5f;
        d->acc_l += d->in_l;
        d->acc_r += d->in_r;
        d->w++;
        if (d->w % G8_DELAY_DEC == 0) {
            uint32_t k = (d->w / G8_DELAY_DEC) % G8_DELAY_SIZE;
            d->bl[k] = to16(d->acc_l * (1.0f / G8_DELAY_DEC));
            d->br[k] = to16(d->acc_r * (1.0f / G8_DELAY_DEC));
            d->acc_l = d->acc_r = 0.0f;
        }
        l[i] = dl * 0.85f;
        r[i] = dr * 0.85f;
    }
    /* keep the counter a whole number of the line's turns, so the head never jumps */
    if (d->w >= G8_DELAY_SIZE * G8_DELAY_DEC * 64u)
        d->w -= G8_DELAY_SIZE * G8_DELAY_DEC * 32u;
}

/* -------------------------------------------------------------- the buses --- */

static void zero(void *p, uint32_t n)
{
    uint32_t *u = (uint32_t *)p;   /* every part of g8_work is a multiple of four bytes */
    n /= 4u;
    while (n--)
        *u++ = 0;
}

static void sends_clear(g8_work *w, uint32_t n);

void g8_fx_silence(g8_work *w)
{
    int b;
    zero(&w->space, sizeof w->space);
    zero(&w->chorus, sizeof w->chorus);
    zero(&w->delay, sizeof w->delay);
    sends_clear(w, G8_BLOCK_MAX);
    w->fx_n = 0;
    w->space.k_size = -1.0f;
    for (b = 0; b < G8_NBUS; b++)
        w->idle[b] = REST_BLOCKS;
}

void g8_work_init(g8_work *w)
{
    /* everything after what the app set, which init keeps */
    zero(&w->prof, (uint32_t)(sizeof *w - offsetof(g8_work, prof)));
    g8_fx_silence(w);
}

/* the buses on the sends in, with their parameters; what they give back added to l and r */
static void buses_run(g8_work *w, float (*in)[2][G8_BLOCK_MAX], float (*bp)[G8_BUS_PARAMS],
                      const uint8_t (*have)[G8_BUS_PARAMS], const uint8_t *sent, float *l, float *r, uint32_t n,
                      float sr, float tempo)
{
    int b;
    uint32_t i;
    for (b = 0; b < G8_NBUS; b++) {
        float *bl = in[b][0], *br = in[b][1], *p = bp[b];
        if (sent[b])
            w->idle[b] = 0;
        else if (w->idle[b] < REST_BLOCKS)
            w->idle[b]++;
        if (w->idle[b] < REST_BLOCKS) {
            switch (b) {
            case G8_BUS_SPACE:
                space_set(&w->space, have[b][G8_SPACE_SIZE] ? p[G8_SPACE_SIZE] : 0.7f,
                          have[b][G8_SPACE_DAMP] ? p[G8_SPACE_DAMP] : 0.4f, sr);
                G8_FAR(space_run)(&w->space, bl, br, n, sr, have[b][G8_SPACE_SHIMMER] ? p[G8_SPACE_SHIMMER] : 0.0f);
                break;
            case G8_BUS_CHORUS:
                G8_FAR(chorus_run)(&w->chorus, bl, br, n, sr, have[b][G8_CHORUS_RATE] ? p[G8_CHORUS_RATE] : 0.35f,
                                   have[b][G8_CHORUS_DEPTH] ? p[G8_CHORUS_DEPTH] : 0.5f);
                break;
            case G8_BUS_DELAY:
                G8_FAR(delay_run)(&w->delay, bl, br, n, sr, tempo, have[b][G8_DELAY_BEATS] ? p[G8_DELAY_BEATS] : 1.0f,
                                  have[b][G8_DELAY_FEEDBACK] ? p[G8_DELAY_FEEDBACK] : 0.55f);
                break;
            }
            for (i = 0; i < n; i++) {
                l[i] += bl[i];
                r[i] += br[i];
            }
        }
    }
}

/* this block's sends cleared, for the next */
static void sends_clear(g8_work *w, uint32_t n)
{
    int b, k;
    uint32_t i;
    for (b = 0; b < G8_NBUS; b++) {
        for (i = 0; i < n; i++)
            w->bus[b][0][i] = w->bus[b][1][i] = 0.0f;
        w->sent[b] = 0;
        for (k = 0; k < G8_BUS_PARAMS; k++)
            w->have[b][k] = 0;
    }
}

void g8_fx_run(g8_work *w, float *l, float *r, uint32_t n, float sr, float tempo)
{
    buses_run(w, w->bus, w->bp, (const uint8_t (*)[G8_BUS_PARAMS])w->have, w->sent, l, r, n, sr, tempo);
    sends_clear(w, n);
}

void g8_fx_job(g8_work *w)
{
    uint32_t i, t = g8_prof_now(w);
    for (i = 0; i < w->fx_n; i++)
        w->fx_out[0][i] = w->fx_out[1][i] = 0.0f;
    if (w->fx_n)
        buses_run(w, w->fx_in, w->fx_bp, (const uint8_t (*)[G8_BUS_PARAMS])w->fx_have, w->fx_sent, w->fx_out[0],
                  w->fx_out[1], w->fx_n, w->fx_sr, w->fx_tempo);
    g8_prof_mark(w, G8_PROF_BUSES, &t);
}

void g8_fx_begin(g8_work *w) { w->fx_handed = (uint8_t)(w->cpu2_run && w->fx_n && w->cpu2_run()); }

void g8_fx_end(g8_work *w, float *l, float *r, uint32_t n, float sr, float tempo)
{
    int b, k;
    uint32_t i;
    if (!w->fx_handed || !w->cpu2_wait || w->cpu2_wait() != 0)
        g8_fx_job(w);
    w->fx_handed = 0;
    for (i = 0; i < w->fx_n && i < n; i++) {
        l[i] += w->fx_out[0][i];
        r[i] += w->fx_out[1][i];
    }
    for (b = 0; b < G8_NBUS; b++) {
        for (i = 0; i < n; i++) {
            w->fx_in[b][0][i] = w->bus[b][0][i];
            w->fx_in[b][1][i] = w->bus[b][1][i];
        }
        for (k = 0; k < G8_BUS_PARAMS; k++) {
            w->fx_bp[b][k] = w->bp[b][k];
            w->fx_have[b][k] = w->have[b][k];
        }
        w->fx_sent[b] = w->sent[b];
    }
    w->fx_n = n;
    w->fx_sr = sr;
    w->fx_tempo = tempo;
    sends_clear(w, n);
}
