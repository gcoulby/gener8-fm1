/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* rain: sparse, off-grid droplets. Each 1/32 slot may hold one drop at a
 * seeded place inside the slot, so timing is free while staying the same
 * every time. Pitch is a seeded scale degree within the range either side of
 * the sound's own note; depth sets how often drops land on a sound and how
 * hard. As Gener8's src/core/fields/rain.ts (MIT, Copyright (c) 2026 Graham
 * Coulby). */
#include "field.h"
#include "rand.h"

#define SLOT 120u   /* a 1/32 */

static float per_beat(const float *h) { return 0.05f + h[0] * h[0] * 3.0f; }
static int range(const float *h) { return g8_round(h[1] * 10.0f); }

static void density_text(const float *h, char *b)
{
    g8_text_fixed(per_beat(h), 2, b);
    g8_text_cat(b, "/BEAT");
}

static void range_text(const float *h, char *b)
{
    b[0] = '+';
    b[1] = '-';
    g8_text_uint((uint32_t)range(h), b + 2);
    g8_text_cat(b, " DEG");
}

static void schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    float per_slot = per_beat(c->h) / (float)(G8_PPQ / SLOT);
    int rg = range(c->h), i;
    uint32_t s;
    for (s = c->t0 / SLOT; g8_before_end(c, s * SLOT); s++)
        for (i = 0; i < nm; i++) {
            uint32_t st = g8_sound_stream(m[i].sound), tick;
            float off, frac;
            if (g8_rand01(c->seed, c->id, st, s * 4u) >= per_slot * (0.3f + 0.7f * m[i].depth))
                continue;
            off = g8_rand01(c->seed, c->id, st, s * 4u + 1u) * (float)SLOT;
            tick = s * SLOT + (uint32_t)off;
            frac = off - (float)(uint32_t)off;
            if (!g8_in_block_f(c, tick, frac))
                continue;
            g8_emit_f(c, m[i].sound, tick, frac, g8_round((g8_rand01(c->seed, c->id, st, s * 4u + 2u) * 2.0f - 1.0f) * (float)rg),
                      (0.25f + 0.5f * g8_rand01(c->seed, c->id, st, s * 4u + 3u)) * (0.5f + 0.5f * m[i].depth),
                      (float)G8_PPQ);
        }
}

const g8_field_type g8_field_rain = {
    .name = "RAIN", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 360.0f, .h = 360.0f,
    .nhandles = 2, .handle = {{"DENSITY", 0.3f, density_text}, {"RANGE", 0.4f, range_text}},
    .schedule = schedule,
};
