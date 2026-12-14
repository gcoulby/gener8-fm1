/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* subtractive: two band-limited oscillators, one leaning left and one right,
 * into a resonant lowpass per side, with an envelope on the filter and one on
 * the amplitude. A slow wobble per note stands in for analogue drift. As
 * Gener8's src/core/sounds/subtractive.ts (MIT, Copyright (c) 2026 Graham
 * Coulby), with the filter envelope's attack and release taken from the
 * amplitude's so it fits twelve knobs. */
#include "g8math.h"
#include "rand.h"
#include "sound.h"

enum { P_SHAPE, P_DETUNE, P_WOBBLE, P_CUTOFF, P_RES, P_ENVAMT, P_FDECAY, P_FSUS, P_A, P_D, P_S, P_R, NP };
enum { IDLE, ATTACK, DECAY, SUSTAIN, RELEASE };
enum { C_SHAPE, C_DETR, C_WOB, C_CUT, C_RES, C_ENV, C_FDC, C_FS, C_AINC, C_DC, C_S, C_RC, C_SR };
enum { S_PH1, S_PH2, S_DT, S_LFO, S_LFORATE, S_FENV, S_FSTAGE, S_L0, S_L1, S_R0, S_R1 };

static const g8_param_spec PARAMS[NP] = {
    {"SHAPE", 0.0f, 1.0f, 0.0f, 0.200000f, G8_U_PCT},
    {"DETUNE", 0.0f, 30.0f, 0.0f, 0.300000f, G8_U_CENTS},
    {"WOBBLE", 0.0f, 30.0f, 0.0f, 0.166667f, G8_U_CENTS},
    {"CUTOFF", 60.0f, 12000.0f, 7.643856f, 0.565412f, G8_U_HZ},
    {"RES", 0.0f, 0.95f, 0.0f, 0.210526f, G8_U_PCT},
    {"ENV AMT", 0.0f, 6.0f, 0.0f, 0.250000f, G8_U_PLAIN},
    {"F.DECAY", 0.01f, 6.0f, 9.228819f, 0.748405f, G8_U_TIME},
    {"F.SUS", 0.0f, 1.0f, 0.0f, 0.250000f, G8_U_PCT},
    {"ATTACK", 0.001f, 6.0f, 12.550747f, 0.390964f, G8_U_TIME},
    {"DECAY", 0.01f, 6.0f, 9.228819f, 0.783288f, G8_U_TIME},
    {"SUSTAIN", 0.0f, 1.0f, 0.0f, 0.500000f, G8_U_PCT},
    {"RELEASE", 0.01f, 10.0f, 9.965784f, 0.825707f, G8_U_TIME},
};

static void coefs(const float *p, float sr, float *c)
{
    float an = p[P_A] * sr;
    c[C_SHAPE] = p[P_SHAPE];
    c[C_DETR] = g8_exp2(p[P_DETUNE] * (1.0f / 1200.0f));
    c[C_WOB] = p[P_WOBBLE] * (1.0f / 1200.0f);
    c[C_CUT] = p[P_CUTOFF];
    c[C_RES] = p[P_RES];
    c[C_ENV] = p[P_ENVAMT];
    c[C_FDC] = g8_decay_coef(p[P_FDECAY], sr);
    c[C_FS] = g8_clampf(p[P_FSUS], 0.0f, 1.0f);
    c[C_AINC] = 1.0f / (an < 1.0f ? 1.0f : an);
    c[C_DC] = g8_decay_coef(p[P_D], sr);
    c[C_S] = g8_clampf(p[P_S], 0.0f, 1.0f);
    c[C_RC] = g8_decay_coef(p[P_R], sr);
    c[C_SR] = sr;
}

static void note_on(g8_voice *v, const float *c, float sr)
{
    (void)c;
    v->s[S_DT] = g8_midi_hz(v->note) / sr;
    v->s[S_LFO] = (float)(g8_hash32(v->age * 2654435761u) >> 8) * (1.0f / 16777216.0f);
    v->s[S_LFORATE] = 0.15f + 0.3f * (float)(g8_hash32(v->age * 2246822519u + 1u) >> 8) * (1.0f / 16777216.0f);
    if (v->stage == IDLE) {
        v->s[S_PH1] = 0.0f;
        v->s[S_PH2] = 0.37f;
        v->s[S_FENV] = 0.0f;
        v->s[S_L0] = v->s[S_L1] = v->s[S_R0] = v->s[S_R1] = 0.0f;
    }
    v->s[S_FSTAGE] = (float)ATTACK;
    v->stage = ATTACK;   /* from the present level, so a stolen voice does not click */
}

static void retune(g8_voice *v, float note, float sr) { v->s[S_DT] = g8_midi_hz(note) / sr; }

static void note_off(g8_voice *v)
{
    if (v->stage != IDLE) {
        v->stage = RELEASE;
        v->s[S_FSTAGE] = (float)RELEASE;
    }
}

/* one step of an envelope: linear attack, exponential decay and release */
G8_INLINE float env_step(float level, uint8_t *stage, float ainc, float dc, float s, float rc)
{
    switch (*stage) {
    case ATTACK:
        level += ainc;
        if (level >= 1.0f) {
            level = 1.0f;
            *stage = DECAY;
        }
        break;
    case DECAY:
        level = s + (level - s) * dc;
        if (level - s < 1e-4f) {
            level = s;
            *stage = SUSTAIN;
        }
        break;
    case SUSTAIN:
        level = s;
        break;
    case RELEASE:
        level *= rc;
        break;
    }
    return level;
}

G8_HOT static void render(g8_voice *v, const float *c, float *l, float *r, uint32_t n)
{
    float sr = c[C_SR];
    float wob = g8_exp2(g8_sin_turns(v->s[S_LFO]) * c[C_WOB]);
    float dt1 = v->s[S_DT] * wob, dt2, ph1 = v->s[S_PH1], ph2 = v->s[S_PH2];
    float shape = c[C_SHAPE], cut = c[C_CUT], envamt = c[C_ENV], res = c[C_RES];
    float ainc = c[C_AINC], dc = c[C_DC], sus = c[C_S], rc = c[C_RC], fdc = c[C_FDC], fs = c[C_FS];
    float level = v->level, fenv = v->s[S_FENV], gain = v->vel * 0.3f;
    float st_l[2] = {v->s[S_L0], v->s[S_L1]}, st_r[2] = {v->s[S_R0], v->s[S_R1]};
    uint8_t stage = v->stage, fstage = (uint8_t)v->s[S_FSTAGE];
    g8_svf f = {1.0f, 0.0f, 0.0f};
    uint32_t k;
    v->s[S_LFO] += (float)n * v->s[S_LFORATE] / sr;
    if (v->s[S_LFO] >= 1.0f)
        v->s[S_LFO] -= 1.0f;
    dt1 = dt1 < 0.45f ? dt1 : 0.45f;
    dt2 = dt1 * c[C_DETR];
    dt2 = dt2 < 0.45f ? dt2 : 0.45f;
    for (k = 0; k < n; k++) {
        float s1, s2, o1, o2, e;
        if ((k & 15u) == 0)
            g8_svf_set(&f, cut * g8_exp2(envamt * fenv), res, sr);
        s1 = g8_saw(ph1, dt1);
        s2 = g8_saw(ph2, dt2);
        o1 = s1;
        o2 = s2;
        if (shape > 0.0f) {
            o1 += (g8_square(ph1, dt1) - s1) * shape;
            o2 += (g8_square(ph2, dt2) - s2) * shape;
        }
        ph1 += dt1;
        if (ph1 >= 1.0f)
            ph1 -= 1.0f;
        ph2 += dt2;
        if (ph2 >= 1.0f)
            ph2 -= 1.0f;
        fenv = env_step(fenv, &fstage, ainc, fdc, fs, rc);
        level = env_step(level, &stage, ainc, dc, sus, rc);
        e = level * gain;
        l[k] += g8_svf_lp(&f, st_l, o1 * 0.7f + o2 * 0.3f) * e;
        r[k] += g8_svf_lp(&f, st_r, o2 * 0.7f + o1 * 0.3f) * e;
    }
    if ((stage == RELEASE && level < 1e-3f) || (stage == SUSTAIN && level < 1e-4f)) {
        stage = IDLE;
        level = 0.0f;
        v->note = -1.0f;
        v->gate = 0;
    }
    v->s[S_PH1] = ph1;
    v->s[S_PH2] = ph2;
    v->s[S_FENV] = fenv;
    v->s[S_FSTAGE] = (float)fstage;
    v->s[S_L0] = st_l[0];
    v->s[S_L1] = st_l[1];
    v->s[S_R0] = st_r[0];
    v->s[S_R1] = st_r[1];
    v->level = level;
    v->stage = stage;
}

const g8_sound_type g8_sound_subtractive = {
    "SUB", G8_SOUND_STEREO, NP, P_A, PARAMS, coefs, note_on, note_off, render, 0, 0, 0, retune,
};
