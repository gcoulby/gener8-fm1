/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* additive: sustained. Up to sixteen harmonics with a spectral tilt
 * (darkness), an odd and even balance (hollow) and a slow shimmer on each.
 * Partials alternate left and right; any above the Nyquist limit are dropped,
 * so it never aliases. Notes that reach it brighten it for a moment. As
 * Gener8's src/core/sounds/additive.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "g8math.h"
#include "sound.h"

#define MAXP 16

enum { P_PARTIALS, P_DARK, P_HOLLOW, P_SHIMMER, NP };
enum { C_PARTIALS, C_DARK, C_HOLLOW, C_SHIMMER, C_KG, C_KP };
enum { S_PH = 0, S_AMP = MAXP, S_PITCH = 2 * MAXP, S_GLOW, S_GLOWPK };
typedef char state_fits[S_GLOWPK < G8_SUS_STATE ? 1 : -1];

static const g8_param_spec PARAMS[NP] = {
    {"PARTIALS", 2.0f, 16.0f, 0.0f, 0.714286f, G8_U_INT},
    {"DARKNESS", 0.0f, 3.0f, 0.0f, 0.433333f, G8_U_PLAIN},
    {"HOLLOW", 0.0f, 1.0f, 0.0f, 0.300000f, G8_U_PCT},
    {"SHIMMER", 0.0f, 1.0f, 0.0f, 0.600000f, G8_U_PCT},
};

/* log2 of each harmonic number */
static const float LOG2K[MAXP + 1] = {
    0.0f, 0.0f, 1.0f, 1.5849625f, 2.0f, 2.3219281f, 2.5849625f, 2.8073549f, 3.0f,
    3.169925f, 3.3219281f, 3.4594316f, 3.5849625f, 3.7004397f, 3.8073549f, 3.9068906f, 4.0f,
};

static void coefs(const float *p, float sr, float *c)
{
    c[C_PARTIALS] = p[P_PARTIALS];
    c[C_DARK] = p[P_DARK];
    c[C_HOLLOW] = p[P_HOLLOW];
    c[C_SHIMMER] = p[P_SHIMMER];
    c[C_KG] = g8_log2(1.0f - 0.0004f) * 48000.0f / sr;   /* the glow follows its peak, per sample, as log2 */
    c[C_KP] = g8_log2(0.99997f) * 48000.0f / sr;         /* and the peak falls away */
}

static void init(g8_sus *v)
{
    int i;
    for (i = 0; i < G8_SUS_STATE; i++)
        v->s[i] = 0.0f;
    for (i = 0; i < MAXP; i++)
        v->s[S_PH + i] = g8_sus_noise(v, 7u, (float)(i + 1)) * 0.5f + 0.5f;
    v->s[S_PITCH] = -1.0f;
}

static void accent(g8_sus *v, float vel)
{
    if (vel > v->s[S_GLOWPK])
        v->s[S_GLOWPK] = vel;
}

G8_HOT static void render(g8_sus *v, const float *c, const g8_mod *m, float *l, float *r, uint32_t n)
{
    float sr = v->sr, secs = (float)v->t / sr, pitch = v->s[S_PITCH], hz, tilt, norm = 0.0f, g, inv = 1.0f / (float)n;
    float amp[MAXP + 1], prev[MAXP + 1];
    float glow = v->s[S_GLOW], pk = v->s[S_GLOWPK];
    int np = (int)(c[C_PARTIALS] + 0.5f), k;
    if (pitch < 0.0f)
        pitch = m->pitch;
    pitch += (m->pitch - pitch) * g8_sus_glide(n, sr);
    hz = g8_midi_hz(pitch);
    tilt = c[C_DARK] - glow * 0.8f;
    tilt = tilt > 0.0f ? tilt : 0.0f;
    for (k = 1; k <= MAXP; k++) {
        float a;
        prev[k] = v->s[S_AMP + k - 1];
        if (k > np || hz * (float)k > sr * 0.45f) {
            amp[k] = 0.0f;
            continue;
        }
        a = g8_exp2(-tilt * LOG2K[k]);
        if (!(k & 1))
            a *= 1.0f - c[C_HOLLOW];
        a *= 1.0f + c[C_SHIMMER] * g8_sus_noise(v, 20u + (uint32_t)k, secs * (0.05f + (float)k * 0.011f));
        amp[k] = a > 0.0f ? a : 0.0f;
        norm += amp[k];
    }
    g = norm > 0.0f ? 0.14f / g8_sqrt(norm) : 0.0f;
    for (k = 1; k <= MAXP; k++) {
        float a1 = amp[k] * g, a0 = prev[k], da, a, q, inc;
        float *main_ch = (k & 1) ? l : r, *other = (k & 1) ? r : l;
        uint32_t i;
        v->s[S_AMP + k - 1] = a1;
        if (a0 == 0.0f && a1 == 0.0f)
            continue;
        da = (a1 - a0) * inv;
        a = a0;
        q = v->s[S_PH + k - 1];
        inc = hz * (float)k / sr;
        for (i = 0; i < n; i++) {
            float s = g8_sin_turns(q) * a;
            main_ch[i] += s * 0.85f;
            other[i] += s * 0.35f;
            a += da;
            q += inc;
            if (q >= 1.0f)
                q -= 1.0f;
        }
        v->s[S_PH + k - 1] = q;
    }
    /* the glow, once a block: follows its peak, which falls away */
    glow += (pk - glow) * (1.0f - g8_exp2(c[C_KG] * (float)n));
    pk *= g8_exp2(c[C_KP] * (float)n);
    v->s[S_PITCH] = pitch;
    v->s[S_GLOW] = glow;
    v->s[S_GLOWPK] = pk;
    v->t += n;
}

const g8_sound_type g8_sound_additive = {
    "ADDITIVE", G8_SOUND_STEREO | G8_SOUND_SUSTAINED, NP, NP, PARAMS, coefs, 0, 0, 0, init, accent, render, 0,
};
