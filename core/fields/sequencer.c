/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* sequencer: a step sequence written by hand, each step a scale degree from
 * the sound's own note, or a rest. Every sound inside plays it, starting at
 * the step its angle points to, so sounds round the circle play it as a
 * round. The steps are the field's own (EDIT's later pages write them). As
 * Gener8's src/core/fields/input.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"

/* until they are written: a rising and falling phrase with rests */
static const int8_t DEFAULT_STEPS[G8_STEPS] = {0, 2, 4, 2, 5, 4, 2, G8_REST, 0, G8_REST, 4, 7, 5, 4, 2, G8_REST};
static const uint16_t STEP_TICKS[3] = {240, 480, 960};
static const char *const RATE_TEXT[3] = {"1/16", "1/8", "1/4"};

static int seq_len(const float *h) { return 1 + g8_round(h[1] * (float)(G8_STEPS - 1)); }

static void rate_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, RATE_TEXT[g8_pick(h[0], 3)]);
}

static void length_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)seq_len(h), b);
    g8_text_cat(b, " STEPS");
}

static void schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    uint32_t st = STEP_TICKS[g8_pick(c->h[0], 3)], n = (uint32_t)seq_len(c->h), s;
    int i;
    for (s = g8_grid_first(c, st); g8_in_block(c, s * st); s++)
        for (i = 0; i < nm; i++) {
            uint32_t off = (uint32_t)g8_round(m[i].angle * (float)n) % n;
            int deg = c->steps[(s + off) % n];
            if (deg < -G8_STEP_RANGE || deg > G8_STEP_RANGE)
                continue;   /* a rest */
            g8_emit(c, m[i].sound, s * st, deg, 0.4f + 0.5f * m[i].depth, st * 17u / 20u);
        }
}

const g8_field_type g8_field_sequencer = {
    .name = "SEQUENCER", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 320.0f, .h = 320.0f,
    .nhandles = 2, .handle = {{"RATE", 0.5f, rate_text}, {"LENGTH", 1.0f, length_text}},
    .schedule = schedule, .steps = DEFAULT_STEPS,
};
