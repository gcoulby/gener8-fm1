/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* drift: a seeded random-walk melody. Each sound inside wanders up and down
 * its scale from its own note, a step or so at a time, and plays more often
 * nearer the centre. As Gener8's src/core/fields/generators.ts (MIT,
 * Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "rand.h"

static const uint16_t STEP_TICKS[6] = {960, 480, 320, 240, 160, 120};   /* 1, 2, 3, 4, 6 and 8 a beat */
static const uint8_t RATE[6] = {1, 2, 3, 4, 6, 8};

static int rate_i(const float *h) { return (int)(h[0] * 5.0f + 0.5f); }

static void rate_text(const float *h, char *b)
{
    g8_text_uint(RATE[rate_i(h)], b);
    g8_text_cat(b, "/BEAT");
}

static void entropy_text(const float *h, char *b)
{
    b[0] = '+';
    b[1] = '-';
    g8_text_fixed(h[1] * 4.0f, 1, b + 2);
}

static int32_t round_i(float x)
{
    int32_t i = (int32_t)(x + 0.5f);
    return (float)i > x + 0.5f ? i - 1 : i;   /* floor(x + 0.5) */
}

static void step(const g8_field_ctx *c, const g8_member *m, int nm, uint32_t s, uint32_t tick)
{
    float maxstep = c->h[1] * 4.0f;
    uint32_t st = STEP_TICKS[rate_i(c->h)];
    int i;
    for (i = 0; i < nm; i++) {
        uint32_t stream = g8_hash32((uint32_t)m[i].sound + 1u);
        int32_t deg = c->state[m[i].sound];
        deg += round_i((g8_rand01(c->seed, c->id, stream, s * 2u) * 2.0f - 1.0f) * maxstep);
        if (deg > 7)
            deg = 14 - deg;
        if (deg < -7)
            deg = -14 - deg;
        c->state[m[i].sound] = deg;
        if (g8_rand01(c->seed, c->id, stream, s * 2u + 1u) < 0.15f + 0.85f * m[i].depth)
            g8_emit(c, m[i].sound, tick, deg, 0.45f + 0.4f * m[i].depth, st * 9u / 10u);
    }
}

static void schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    uint32_t st = STEP_TICKS[rate_i(c->h)], s;
    for (s = g8_grid_first(c, st); g8_in_block(c, s * st); s++)
        step(c, m, nm, s, s * st);
}

const g8_field_type g8_field_drift = {
    .name = "DRIFT", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 340.0f, .h = 340.0f,
    .nhandles = 2, .handle = {{"RATE", 0.4f, rate_text}, {"ENTROPY", 0.4f, entropy_text}},
    .schedule = schedule,
};
