/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "fm.h"
#include "g8math.h"

enum { IDLE, ATTACK, DECAY, SUSTAIN, RELEASE };
enum { C_RATIO, C_INDEX, C_IFLOOR, C_SUSTAIN, C_AINC, C_IDC, C_DC, C_RC };
enum { S_CPH, S_MPH, S_IENV, S_CINC };   /* phases in turns, index envelope, carrier turns per sample */

static const g8_param_spec PARAMS[G8_FM_NPARAMS] = {
    [G8_FM_RATIO] = {"RATIO", 0.5f, 8.0f, 0.0f, 0.4f, G8_U_PLAIN},
    [G8_FM_INDEX] = {"INDEX", 0.0f, 10.0f, 0.0f, 0.3f, G8_U_PLAIN},
    [G8_FM_IDECAY] = {"I.DECAY", 0.02f, 6.0f, 8.228819f, 0.596303f, G8_U_TIME},
    [G8_FM_IFLOOR] = {"I.FLOOR", 0.0f, 1.0f, 0.0f, 0.05f, G8_U_PCT},
    [G8_FM_ATTACK] = {"ATTACK", 0.001f, 4.0f, 11.965784f, 0.083572f, G8_U_TIME},
    [G8_FM_DECAY] = {"DECAY", 0.01f, 8.0f, 9.643856f, 0.825998f, G8_U_TIME},
    [G8_FM_SUSTAIN] = {"SUSTAIN", 0.0f, 1.0f, 0.0f, 0.0f, G8_U_PCT},
    [G8_FM_RELEASE] = {"RELEASE", 0.01f, 10.0f, 9.965784f, 0.825701f, G8_U_TIME},
};

static void coefs(const float *p, float sr, float *c)
{
    float an = p[G8_FM_ATTACK] * sr;
    c[C_RATIO] = p[G8_FM_RATIO];
    c[C_INDEX] = p[G8_FM_INDEX] * (1.0f / G8_TAU); /* radians to turns */
    c[C_IFLOOR] = g8_clampf(p[G8_FM_IFLOOR], 0.0f, 1.0f);
    c[C_SUSTAIN] = g8_clampf(p[G8_FM_SUSTAIN], 0.0f, 1.0f);
    c[C_AINC] = 1.0f / (an < 1.0f ? 1.0f : an);
    c[C_IDC] = g8_decay_coef(p[G8_FM_IDECAY], sr);
    c[C_DC] = g8_decay_coef(p[G8_FM_DECAY], sr);
    c[C_RC] = g8_decay_coef(p[G8_FM_RELEASE], sr);
}

static void note_on(g8_voice *v, const float *c, float sr)
{
    (void)c;
    v->s[S_IENV] = 0.4f + 0.6f * v->vel;
    v->s[S_CINC] = g8_midi_hz(v->note) / sr;
    if (v->stage == IDLE)
        v->s[S_CPH] = v->s[S_MPH] = 0.0f;
    v->stage = ATTACK; /* from the present level, so a stolen voice does not click */
}

static void retune(g8_voice *v, float note, float sr) { v->s[S_CINC] = g8_midi_hz(note) / sr; }

static void note_off(g8_voice *v)
{
    if (v->stage != IDLE)
        v->stage = RELEASE;
}

G8_HOT static void render(g8_voice *v, const float *c, float *out, float *r, uint32_t n)
{
    float ratio = c[C_RATIO], index = c[C_INDEX], ifloor = c[C_IFLOOR], sustain = c[C_SUSTAIN];
    float ainc = c[C_AINC], idc = c[C_IDC], dc = c[C_DC], rc = c[C_RC];
    float cph = v->s[S_CPH], mph = v->s[S_MPH], ienv = v->s[S_IENV], level = v->level;
    float cinc = v->s[S_CINC] < 0.45f ? v->s[S_CINC] : 0.45f;
    float minc = v->s[S_CINC] * ratio;
    float gain = v->vel * 0.32f;
    uint8_t stage = v->stage;
    uint32_t k;
    (void)r;
    minc = minc < 0.45f ? minc : 0.45f;
    for (k = 0; k < n; k++) {
        float m;
        switch (stage) {
        case ATTACK:
            level += ainc;
            if (level >= 1.0f) {
                level = 1.0f;
                stage = DECAY;
            }
            break;
        case DECAY:
            level = sustain + (level - sustain) * dc;
            if (level - sustain < 1e-4f) {
                level = sustain;
                stage = SUSTAIN;
            }
            break;
        case SUSTAIN:
            level = sustain;
            break;
        case RELEASE:
            level *= rc;
            break;
        }
        m = g8_sin_turns(mph) * index * (ifloor + (1.0f - ifloor) * ienv);
        out[k] += g8_sin_turns(cph + m) * level * gain;
        cph += cinc;
        if (cph >= 1.0f)
            cph -= 1.0f;
        mph += minc;
        if (mph >= 1.0f)
            mph -= 1.0f;
        ienv *= idc;
    }
    /* a release ends below 1e-3 (about -60 dB); a held note at zero sustain has finished sounding */
    if ((stage == RELEASE && level < 1e-3f) || (stage == SUSTAIN && level < 1e-4f)) {
        stage = IDLE;
        level = 0.0f;
        v->note = -1.0f;
        v->gate = 0;
    }
    v->s[S_CPH] = cph;
    v->s[S_MPH] = mph;
    v->s[S_IENV] = ienv;
    v->level = level;
    v->stage = stage;
}

const g8_sound_type g8_sound_fm = {"FM", 0, G8_FM_NPARAMS, G8_FM_ATTACK, PARAMS, coefs, note_on, note_off, render, 0, 0, 0,
                                    retune};
