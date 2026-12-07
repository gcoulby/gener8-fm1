/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* pulse: a Euclidean rhythm as a music box. The pattern turns clockwise one
 * step per sixteenth; a sound inside fires when a hit passes its angle, louder
 * nearer the centre. As Gener8's src/core/fields/generators.ts (MIT,
 * Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "pulse.h"

static void uint_text(uint32_t u, char *b)
{
    char t[8];
    int n = 0;
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 7);
    while (n)
        *b++ = t[--n];
    *b = 0;
}

int g8_pulse_length(const float *h) { return 2 + (int)(h[1] * 14.0f + 0.5f); }

int g8_pulse_hits(const float *h)
{
    int n = g8_pulse_length(h), k = (int)(h[0] * (float)n + 0.5f);
    return k < 1 ? 1 : k > n ? n : k;
}

int g8_pulse_is_hit(int idx, int k, int n) { return (idx * k) % n < k; }

static void hits_text(const float *h, char *b)
{
    uint_text((uint32_t)g8_pulse_hits(h), b);
    while (*b)
        b++;
    *b++ = '/';
    uint_text((uint32_t)g8_pulse_length(h), b);
}

static void length_text(const float *h, char *b) { uint_text((uint32_t)g8_pulse_length(h), b); }

static void step(const g8_field_ctx *c, const g8_member *m, int nm, uint32_t s, uint32_t tick)
{
    const uint32_t len = G8_PPQ / 4u;
    int n = g8_pulse_length(c->h), k = g8_pulse_hits(c->h), i;
    for (i = 0; i < nm; i++) {
        int rot = (int)(m[i].angle * (float)n + 0.5f) % n;
        int idx = ((rot - (int)(s % (uint32_t)n)) % n + n) % n;
        float vel;
        if (!g8_pulse_is_hit(idx, k, n))
            continue;
        vel = 0.35f + 0.6f * m[i].depth + (idx == 0 ? 0.08f : 0.0f);
        g8_emit(c, m[i].sound, tick, 0, vel < 1.0f ? vel : 1.0f, len * 4u / 5u);
    }
}

static void schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    const uint32_t len = G8_PPQ / 4u;
    uint32_t s;
    for (s = g8_grid_first(c, len); g8_in_block(c, s * len); s++)
        step(c, m, nm, s, s * len);
}

const g8_field_type g8_field_pulse = {
    .name = "PULSE", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 320.0f, .h = 320.0f,
    .nhandles = 2, .handle = {{"HITS", 0.3125f, hits_text}, {"LENGTH", 1.0f, length_text}},
    .schedule = schedule,
};
