/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "g8math.h"
#include "sound.h"

float g8_param_value(const g8_param_spec *s, float u)
{
    if (s->log2_ratio > 0.0f)
        return s->min * g8_exp2(u * s->log2_ratio);
    return s->min + (s->max - s->min) * u;
}

void g8_pool_init(g8_pool *p, int cap)
{
    int i;
    p->cap = (uint8_t)(cap < 1 ? 1 : cap > G8_POOL_MAX ? G8_POOL_MAX : cap);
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
    for (i = 0; i < p->cap; i++)
        if (!p->v[i].stage)
            return &p->v[i];
    for (i = 0; i < p->cap; i++) {
        g8_voice *v = &p->v[i];
        if (!v->gate && (!best || v->level < best->level))
            best = v;
    }
    if (best)
        return best;
    best = &p->v[0];
    for (i = 1; i < p->cap; i++)
        if (p->v[i].age < best->age)
            best = &p->v[i];
    return best;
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
