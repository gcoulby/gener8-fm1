/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* probability: thins the notes of the sounds inside it, more towards the
 * centre. The choice is counter-based on the sound and the note's time, so the
 * same patch thins the same notes every time. As Gener8's
 * src/core/fields/transformers.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "rand.h"

static void transform(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    if (g8_rand01(c->seed, c->id, g8_sound_stream(e->sound), g8_event_moment(e)) >= depth * c->h[0])
        g8_out_push(o, e);
}

const g8_field_type g8_field_probability = {
    .name = "PROB", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 240.0f, .h = 240.0f,
    .nhandles = 1, .handle = {{"THINNING", 0.7f, 0}},
    .transform = transform,
};
