/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* drone: sustained. Two saws, one leaning each side, over a sine an octave
 * down, through a lowpass, with slow seeded drift in pitch and tone. Notes that
 * reach it open the filter a little and lift it. As Gener8's
 * src/core/sounds/drone.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "g8math.h"
#include "sound.h"

enum { P_TONE, P_SPREAD, P_DRIFT, P_SUB, NP };
enum { C_TONE, C_SPREAD, C_DRIFT, C_SUB, C_KP, C_KA };
enum { S_P0, S_P1, S_P2, S_PITCH, S_ACC, S_ACCPK, S_L0, S_L1, S_R0, S_R1 };
typedef char state_fits[S_R1 < G8_SUS_STATE ? 1 : -1];

static const g8_param_spec PARAMS[NP] = {
    {"TONE", 80.0f, 6000.0f, 6.228819f, 0.466684f, G8_U_HZ},
    {"SPREAD", 0.0f, 30.0f, 0.0f, 0.266667f, G8_U_CENTS},
    {"DRIFT", 0.0f, 60.0f, 0.0f, 0.166667f, G8_U_CENTS},
    {"SUB", 0.0f, 1.0f, 0.0f, 0.500000f, G8_U_PCT},
};

static void coefs(const float *p, float sr, float *c)
{
    c[C_TONE] = p[P_TONE];
    c[C_SPREAD] = p[P_SPREAD];
    c[C_DRIFT] = p[P_DRIFT];
    c[C_SUB] = p[P_SUB];
    c[C_KP] = g8_rate48(0.99998f, sr);          /* the accent's peak falls away */
    c[C_KA] = 1.0f - g8_rate48(0.9995f, sr);    /* and the accent follows it */
}

static void init(g8_sus *v)
{
    int i;
    for (i = 0; i < G8_SUS_STATE; i++)
        v->s[i] = 0.0f;
    v->s[S_P1] = 0.33f;
    v->s[S_P2] = 0.71f;
    v->s[S_PITCH] = -1.0f;
}

static void accent(g8_sus *v, float vel)
{
    if (vel > v->s[S_ACCPK])
        v->s[S_ACCPK] = vel;
}

G8_HOT static void render(g8_sus *v, const float *c, const g8_mod *m, float *l, float *r, uint32_t n)
{
    float sr = v->sr, secs = (float)v->t / sr, pitch = v->s[S_PITCH];
    float d1, d2, hz, dt0, dt1, dt2, sub = c[C_SUB], saw_gain = 1.0f - c[C_SUB] * 0.5f;
    float p0 = v->s[S_P0], p1 = v->s[S_P1], p2 = v->s[S_P2], acc = v->s[S_ACC], pk = v->s[S_ACCPK];
    float kp = c[C_KP], ka = c[C_KA];
    float st_l[2] = {v->s[S_L0], v->s[S_L1]}, st_r[2] = {v->s[S_R0], v->s[S_R1]};
    g8_svf f;
    uint32_t k;
    if (pitch < 0.0f)
        pitch = m->pitch;
    pitch += (m->pitch - pitch) * g8_sus_glide(n, sr);
    d1 = g8_sus_noise(v, 1u, secs * 0.09f) * c[C_DRIFT];
    d2 = g8_sus_noise(v, 2u, secs * 0.07f) * c[C_DRIFT];
    hz = g8_midi_hz(pitch);
    dt0 = hz * g8_exp2((d1 - c[C_SPREAD] * 0.5f) * (1.0f / 1200.0f)) / sr;
    dt1 = hz * g8_exp2((d2 + c[C_SPREAD] * 0.5f) * (1.0f / 1200.0f)) / sr;
    dt0 = dt0 < 0.45f ? dt0 : 0.45f;
    dt1 = dt1 < 0.45f ? dt1 : 0.45f;
    dt2 = hz * 0.5f / sr;
    g8_svf_set(&f, c[C_TONE] * g8_exp2(acc * 1.5f + g8_sus_noise(v, 3u, secs * 0.04f) * 0.5f), 0.2f, sr);
    for (k = 0; k < n; k++) {
        float a = g8_saw(p0, dt0) * saw_gain, b = g8_saw(p1, dt1) * saw_gain, s = g8_sin_turns(p2) * sub, g;
        p0 += dt0;
        if (p0 >= 1.0f)
            p0 -= 1.0f;
        p1 += dt1;
        if (p1 >= 1.0f)
            p1 -= 1.0f;
        p2 += dt2;
        if (p2 >= 1.0f)
            p2 -= 1.0f;
        acc += (pk - acc) * ka;
        pk *= kp;
        g = 0.13f * (1.0f + acc * 0.6f);
        l[k] += g8_svf_lp(&f, st_l, a * 0.8f + b * 0.25f + s) * g;
        r[k] += g8_svf_lp(&f, st_r, b * 0.8f + a * 0.25f + s) * g;
    }
    v->s[S_P0] = p0;
    v->s[S_P1] = p1;
    v->s[S_P2] = p2;
    v->s[S_PITCH] = pitch;
    v->s[S_ACC] = acc;
    v->s[S_ACCPK] = pk;
    v->s[S_L0] = st_l[0];
    v->s[S_L1] = st_l[1];
    v->s[S_R0] = st_r[0];
    v->s[S_R1] = st_r[1];
    v->t += n;
}

const g8_sound_type g8_sound_drone = {
    "DRONE", G8_SOUND_STEREO | G8_SOUND_SUSTAINED, NP, NP, PARAMS, coefs, 0, 0, 0, init, accent, render, 0,
};
