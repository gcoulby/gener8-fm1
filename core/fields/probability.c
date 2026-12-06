/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* probability: thins the notes of the sounds inside it, more towards the
 * centre. The choice is counter-based on the sound and the note's time, so the
 * same patch thins the same notes every time. As Gener8's
 * src/core/fields/transformers.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "rand.h"

static int transform(const g8_field_ctx *c, g8_event *e, float depth)
{
    float p = depth * c->h[0];
    uint32_t q = e->tick * 4u + (uint32_t)(e->tfrac * 4.0f);   /* quarter ticks */
    return g8_rand01(c->seed, c->id, g8_hash32((uint32_t)e->sound + 1u), q + e->chain) >= p;
}

const g8_field_type g8_field_probability = {
    "PROB", G8_ROLE_TRANSFORMER, G8_SHAPE_CIRCLE, 240.0f, 240.0f,
    1, {{"THINNING", 0.7f, 0}},
    {0, 0}, {0, 0}, {0, 0},
    0, transform, 0, 0, 0, 0,
};
