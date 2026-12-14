/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* pad: sustained. An open chord (root, 5th, 9th, 10th) of detuned saws, three
 * to a note, spread across the stereo field. Each saw wanders slowly and the
 * filter breathes; notes that reach it become slow swells over a floor. As
 * Gener8's src/core/sounds/pad.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "g8math.h"
#include "sound.h"

#define TONES 4
#define UNISON 3
#define N (TONES * UNISON)

enum { P_TONE, P_BREATH, P_DETUNE, P_ATTACK, P_RELEASE, P_FLOOR, NP };
enum { C_TONE, C_BREATH, C_DETUNE, C_ATT, C_REL, C_FLOOR };
enum { S_PH = 0, S_PITCH = N, S_SWELL, S_TARGET, S_ATTACKING, S_L0, S_L1, S_R0, S_R1 };
typedef char state_fits[S_R1 < G8_SUS_STATE ? 1 : -1];

static const g8_param_spec PARAMS[NP] = {
    {"TONE", 100.0f, 8000.0f, 6.321928f, 0.547211f, G8_U_HZ},
    {"BREATH", 0.0f, 2.0f, 0.0f, 0.300000f, G8_U_PLAIN},
    {"DETUNE", 0.0f, 40.0f, 0.0f, 0.350000f, G8_U_CENTS},
    {"ATTACK", 0.05f, 12.0f, 7.906891f, 0.747056f, G8_U_TIME},
    {"RELEASE", 0.1f, 20.0f, 7.643856f, 0.827060f, G8_U_TIME},
    {"FLOOR", 0.0f, 1.0f, 0.0f, 0.350000f, G8_U_PCT},
};

/* unison saw d of each note: left, centre, right */
static const float PAN_L[UNISON] = {0.92f, 0.6f, 0.25f};
static const float PAN_R[UNISON] = {0.25f, 0.6f, 0.92f};

static void coefs(const float *p, float sr, float *c)
{
    float a = p[P_ATTACK] * sr, rl = p[P_RELEASE] * sr;
    c[C_TONE] = p[P_TONE];
    c[C_BREATH] = p[P_BREATH];
    c[C_DETUNE] = p[P_DETUNE];
    c[C_ATT] = 1.0f - g8_exp(-4.0f / (a < 1.0f ? 1.0f : a));
    c[C_REL] = g8_exp(-5.0f / (rl < 1.0f ? 1.0f : rl));
    c[C_FLOOR] = p[P_FLOOR];
}

static void init(g8_sus *v)
{
    int i;
    for (i = 0; i < G8_SUS_STATE; i++)
        v->s[i] = 0.0f;
    for (i = 0; i < N; i++)
        v->s[S_PH + i] = g8_sus_noise(v, 3u, (float)i) * 0.5f + 0.5f;
    v->s[S_PITCH] = -1.0f;
}

static void accent(g8_sus *v, float vel)
{
    if (vel > v->s[S_TARGET] || v->s[S_ATTACKING] == 0.0f)
        v->s[S_TARGET] = vel > v->s[S_SWELL] ? vel : v->s[S_SWELL];
    v->s[S_ATTACKING] = 1.0f;
}

G8_HOT static void render(g8_sus *v, const float *c, const g8_mod *m, float *l, float *r, uint32_t n)
{
    float sr = v->sr, secs = (float)v->t / sr, pitch = v->s[S_PITCH], spread = c[C_DETUNE];
    float dt[N], *ph = &v->s[S_PH];
    float swell = v->s[S_SWELL], target = v->s[S_TARGET], att = c[C_ATT], rel = c[C_REL], floor = c[C_FLOOR];
    int attacking = v->s[S_ATTACKING] != 0.0f, i, d;
    float st_l[2] = {v->s[S_L0], v->s[S_L1]}, st_r[2] = {v->s[S_R0], v->s[S_R1]};
    g8_svf f;
    uint32_t k;
    if (pitch < 0.0f)
        pitch = m->pitch;
    pitch += (m->pitch - pitch) * g8_sus_glide(n, sr);
    for (i = 0; i < TONES; i++) {
        float hz = g8_midi_hz(pitch + m->chord[i]);
        for (d = 0; d < UNISON; d++) {
            int j = i * UNISON + d;
            float wander = g8_sus_noise(v, 10u + (uint32_t)j, secs * 0.07f) * spread * 0.35f;
            float x = hz * g8_exp2(((float)(d - 1) * spread + wander) * (1.0f / 1200.0f)) / sr;
            dt[j] = x < 0.45f ? x : 0.45f;
        }
    }
    /* slow filter breathing (about a 20 s cycle, seeded) and the swell */
    g8_svf_set(&f, c[C_TONE] * g8_exp2(g8_sus_noise(v, 30u, secs * 0.05f) * c[C_BREATH] + swell * 0.8f), 0.12f, sr);
    for (k = 0; k < n; k++) {
        float xl = 0.0f, xr = 0.0f, g;
        for (i = 0; i < N; i++) {
            float p = ph[i], s = g8_saw(p, dt[i]);
            d = i % UNISON;
            xl += s * PAN_L[d];
            xr += s * PAN_R[d];
            p += dt[i];
            ph[i] = p >= 1.0f ? p - 1.0f : p;
        }
        if (attacking) {
            swell += (target - swell) * att;
            if (swell >= target * 0.98f)
                attacking = 0;
        } else {
            swell *= rel;
        }
        g = 0.075f * (floor + (1.0f - floor) * swell);
        l[k] += g8_svf_lp(&f, st_l, xl) * g;
        r[k] += g8_svf_lp(&f, st_r, xr) * g;
    }
    v->s[S_PITCH] = pitch;
    v->s[S_SWELL] = swell;
    v->s[S_TARGET] = target;
    v->s[S_ATTACKING] = attacking ? 1.0f : 0.0f;
    v->s[S_L0] = st_l[0];
    v->s[S_L1] = st_l[1];
    v->s[S_R0] = st_r[0];
    v->s[S_R1] = st_r[1];
    v->t += n;
}

const g8_sound_type g8_sound_pad = {
    "PAD", G8_SOUND_STEREO | G8_SOUND_SUSTAINED, NP, P_ATTACK, PARAMS, coefs, 0, 0, 0, init, accent, render, 0,
};
