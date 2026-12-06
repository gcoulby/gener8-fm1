/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "fm.h"
#include "g8math.h"

enum { IDLE, ATTACK, DECAY, SUSTAIN, RELEASE };

void g8_fm_defaults(g8_fm_params *p)
{
    p->v[G8_FM_RATIO] = 3.5f;
    p->v[G8_FM_INDEX] = 3.0f;
    p->v[G8_FM_IDECAY] = 0.6f;
    p->v[G8_FM_IFLOOR] = 0.05f;
    p->v[G8_FM_ATTACK] = 0.002f;
    p->v[G8_FM_DECAY] = 2.5f;
    p->v[G8_FM_SUSTAIN] = 0.0f;
    p->v[G8_FM_RELEASE] = 3.0f;
}

void g8_fm_init(g8_fm *s, float sr)
{
    int i;
    s->sr = sr;
    s->clock = 0;
    for (i = 0; i < G8_FM_VOICES; i++) {
        g8_fm_voice *v = &s->voice[i];
        v->note = -1;
        v->stage = IDLE;
        v->gate = 0;
        v->level = 0.0f;
        v->cph = v->mph = 0.0f;
    }
}

/* A free voice, else the quietest released one, else the oldest. */
static g8_fm_voice *pick_voice(g8_fm *s)
{
    g8_fm_voice *best = 0;
    int i;
    for (i = 0; i < G8_FM_VOICES; i++)
        if (s->voice[i].stage == IDLE)
            return &s->voice[i];
    for (i = 0; i < G8_FM_VOICES; i++) {
        g8_fm_voice *v = &s->voice[i];
        if (!v->gate && (!best || v->level < best->level))
            best = v;
    }
    if (best)
        return best;
    best = &s->voice[0];
    for (i = 1; i < G8_FM_VOICES; i++)
        if (s->voice[i].age < best->age)
            best = &s->voice[i];
    return best;
}

void g8_fm_note_on(g8_fm *s, int32_t note, float vel)
{
    g8_fm_voice *v = pick_voice(s);
    v->note = note;
    v->age = ++s->clock;
    v->vel = vel;
    v->ienv = 0.4f + 0.6f * vel;
    v->gate = 1;
    v->stage = ATTACK; /* from the current level, so a stolen voice does not click */
    v->cinc = g8_midi_hz((float)note) / s->sr;
}

void g8_fm_note_off(g8_fm *s, int32_t note)
{
    int i;
    for (i = 0; i < G8_FM_VOICES; i++) {
        g8_fm_voice *v = &s->voice[i];
        if (v->note == note && v->gate) {
            v->gate = 0;
            if (v->stage != IDLE)
                v->stage = RELEASE;
        }
    }
}

void g8_fm_silence(g8_fm *s)
{
    int i;
    for (i = 0; i < G8_FM_VOICES; i++) {
        s->voice[i].stage = IDLE;
        s->voice[i].gate = 0;
        s->voice[i].level = 0.0f;
        s->voice[i].note = -1;
    }
}

int g8_fm_active(const g8_fm *s)
{
    int i, n = 0;
    for (i = 0; i < G8_FM_VOICES; i++)
        n += s->voice[i].stage != IDLE;
    return n;
}

void g8_fm_render(g8_fm *s, const g8_fm_params *p, float *out, uint32_t n)
{
    float sr = s->sr;
    float ratio = p->v[G8_FM_RATIO];
    float index = p->v[G8_FM_INDEX] * (1.0f / G8_TAU); /* radians to turns */
    float ifloor = g8_clampf(p->v[G8_FM_IFLOOR], 0.0f, 1.0f);
    float sustain = g8_clampf(p->v[G8_FM_SUSTAIN], 0.0f, 1.0f);
    float an = p->v[G8_FM_ATTACK] * sr;
    float ainc = 1.0f / (an < 1.0f ? 1.0f : an);
    float idc = g8_decay_coef(p->v[G8_FM_IDECAY], sr);
    float dc = g8_decay_coef(p->v[G8_FM_DECAY], sr);
    float rc = g8_decay_coef(p->v[G8_FM_RELEASE], sr);
    int i;
    for (i = 0; i < G8_FM_VOICES; i++) {
        g8_fm_voice *v = &s->voice[i];
        float cph, mph, ienv, level, cinc, minc, gain;
        uint8_t stage;
        uint32_t k;
        if (v->stage == IDLE)
            continue;
        cph = v->cph;
        mph = v->mph;
        ienv = v->ienv;
        level = v->level;
        stage = v->stage;
        cinc = v->cinc < 0.45f ? v->cinc : 0.45f;
        minc = v->cinc * ratio;
        minc = minc < 0.45f ? minc : 0.45f;
        gain = v->vel * 0.32f;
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
            v->note = -1;
            v->gate = 0;
        }
        v->cph = cph;
        v->mph = mph;
        v->ienv = ienv;
        v->level = level;
        v->stage = stage;
    }
}
