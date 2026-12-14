/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "g8math.h"
#include "rand.h"
#include "sound.h"

float g8_param_value(const g8_param_spec *s, float u)
{
    if (s->log2_ratio > 0.0f)
        return s->min * g8_exp2(u * s->log2_ratio);
    return s->min + (s->max - s->min) * u;
}

float g8_param_u(const g8_param_spec *s, float value)
{
    float u;
    if (s->log2_ratio > 0.0f)
        u = value > 0.0f ? g8_log2(value / s->min) / s->log2_ratio : 0.0f;
    else
        u = s->max != s->min ? (value - s->min) / (s->max - s->min) : 0.0f;
    return g8_clampf(u, 0.0f, 1.0f);
}

float g8_rate48(float k, float sr) { return g8_exp2(g8_log2(k) * 48000.0f / sr); }

void g8_pool_init(g8_pool *p, int cap)
{
    int i;
    p->cap = (uint8_t)(cap < 1 ? 1 : cap > G8_POOL_MAX ? G8_POOL_MAX : cap);
    p->limit = p->cap;
    p->clock = 0;
    for (i = 0; i < G8_POOL_MAX; i++) {
        g8_voice *v = &p->v[i];
        v->stage = 0;
        v->gate = 0;
        v->timed = 0;
        v->level = 0.0f;
        v->note = -1.0f;
        v->owner = -1;
    }
}

g8_voice *g8_pool_pick(g8_pool *p)
{
    g8_voice *best = 0;
    int i;
    if (g8_pool_active(p) < p->limit)
        for (i = 0; i < p->cap; i++)
            if (!p->v[i].stage)
                return &p->v[i];
    for (i = 0; i < p->cap; i++) {
        g8_voice *v = &p->v[i];
        if (v->stage && !v->gate && (!best || v->level < best->level))
            best = v;
    }
    if (best)
        return best;
    for (i = 0; i < p->cap; i++)
        if (p->v[i].stage && (!best || p->v[i].age < best->age))
            best = &p->v[i];
    return best ? best : &p->v[0];
}

void g8_pool_limit(g8_pool *p, int n)
{
    int i, over;
    p->limit = (uint8_t)(n < 1 ? 1 : n > p->cap ? p->cap : n);
    over = g8_pool_active(p) - p->limit;
    for (i = 0; i < p->cap && over > 0; i++) {
        g8_voice *v = &p->v[i];
        if (v->stage && !v->gate && v->level < 0.02f) {
            v->stage = 0;
            v->level = 0.0f;
            v->note = -1.0f;
            over--;
        }
    }
}

void g8_pool_start(g8_pool *p, g8_voice *v, const g8_sound_type *t, const float *coef, float sr, int owner,
                   float note, float vel)
{
    v->owner = (int8_t)owner;
    v->note = note;
    v->vel = vel;
    v->age = ++p->clock;
    v->gate = 1;
    v->timed = 0;
    v->gl_left = v->gl_len = 0;
    if (v->kind != t)   /* stolen from another type: its state means nothing to this one, which starts it afresh */
        v->stage = 0;   /* from the level it has, so it still does not click */
    v->kind = t;
    t->note_on(v, coef, sr);
}

void g8_pool_off(g8_pool *p, const g8_sound_type *t, int owner, float note)
{
    int i;
    for (i = 0; i < p->cap; i++) {
        g8_voice *v = &p->v[i];
        if (v->owner == owner && v->note == note && v->gate && !v->timed) {
            v->gate = 0;
            if (v->stage)
                t->note_off(v);
        }
    }
}

void g8_pool_silence(g8_pool *p)
{
    int i;
    for (i = 0; i < G8_POOL_MAX; i++) {
        p->v[i].stage = 0;
        p->v[i].gate = 0;
        p->v[i].level = 0.0f;
        p->v[i].note = -1.0f;
    }
}

int g8_pool_active(const g8_pool *p)
{
    int i, n = 0;
    for (i = 0; i < p->cap; i++)
        n += p->v[i].stage != 0;
    return n;
}
