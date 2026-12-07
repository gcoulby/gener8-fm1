/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Transformers that voice a note: harmony (parallel voices in key), hold
 * (long gates) and humanise (loose timing and dynamics). As Gener8's
 * src/core/fields/harmony.ts, hold.ts and humanise.ts (MIT, Copyright (c)
 * 2026 Graham Coulby). */
#include "field.h"
#include "rand.h"

static void pct_text(float v, char *b)
{
    g8_text_uint((uint32_t)g8_round(v * 100.0f), b);
    g8_text_cat(b, "%");
}

/* -------------------------------------------------------------- harmony --- */
/* Adds in-key parallel voices above each note, stacked by the chosen interval. Depth sets how many: one at the edge,
 * up to three at the centre (so 3rds at full depth make a 7th chord). */

static const int8_t INTERVALS[5] = {2, 3, 4, 5, 7};   /* scale degrees: 3rd, 4th, 5th, 6th, octave */
static const char *const STACK_TEXT[5] = {"3RDS", "4THS", "5THS", "6THS", "OCTAVES"};

static void stack_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, STACK_TEXT[g8_pick(h[0], 5)]);
}

static void level_text(const float *h, char *b) { pct_text(h[1], b); }

static void harmony(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    int step = INTERVALS[g8_pick(c->h[0], 5)], voices = 1 + g8_round(depth * 2.0f), v;
    int32_t idx = g8_nearest_index(e->pitch, c->key, c->sc);
    g8_out_push(o, e);
    for (v = 1; v <= voices; v++) {
        g8_event x = *e;
        x.pitch = (float)g8_index_midi(idx + v * step, c->key, c->sc);
        x.vel = e->vel * c->h[1] * (1.0f - (float)v * 0.1f);
        g8_out_push(o, &x);
    }
}

const g8_field_type g8_field_harmony = {
    .name = "HARMONY", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 240.0f, .h = 240.0f,
    .nhandles = 2, .handle = {{"STACK", 0.0f, stack_text}, {"LEVEL", 0.7f, level_text}},
    .transform = harmony,
};

/* ----------------------------------------------------------------- hold --- */
/* Stretches note gates so plucks and keys become long held swells: up to 32 times at the centre, by depth; notes
 * soften a little as they lengthen */

static void length_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, "UP TO ");
    g8_text_uint((uint32_t)g8_round(1.0f + h[0] * 31.0f), b + 6);
    g8_text_cat(b, "X");
}

static void hold(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    g8_event x = *e;
    float d = (float)e->dur * (1.0f + c->h[0] * 31.0f * depth);
    x.dur = d < 1.0f ? 1u : (uint32_t)d;
    x.vel = e->vel * (1.0f - 0.15f * depth);
    g8_out_push(o, &x);
}

const g8_field_type g8_field_hold = {
    .name = "HOLD", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 1, .handle = {{"LENGTH", 0.5f, length_text}},
    .transform = hold,
};

/* ------------------------------------------------------------- humanise --- */
/* Loosens notes: a seeded late push in time (up to a 1/16 at full depth and timing) and seeded variation in
 * velocity. Depth scales both. */

static void timing_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, "TO ");
    g8_text_uint((uint32_t)g8_round(h[0] * 240.0f), b + 3);
    g8_text_cat(b, " TICKS");
}

static void dynamics_text(const float *h, char *b)
{
    b[0] = '+';
    b[1] = '-';
    g8_text_uint((uint32_t)g8_round(h[1] * 50.0f), b + 2);
    g8_text_cat(b, "%");
}

static void humanise(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    uint32_t st = g8_sound_stream(e->sound), k = e->tick * 3u + e->chain;
    float late = g8_rand01(c->seed, c->id, st, k) * c->h[0] * 240.0f * depth;
    float dv = (g8_rand01(c->seed, c->id, st, k + 1u) * 2.0f - 1.0f) * c->h[1] * 0.5f * depth, v = e->vel * (1.0f + dv);
    g8_event x = *e;
    g8_event_later(&x, late);
    x.vel = v > 1.0f ? 1.0f : v < 0.05f ? 0.05f : v;
    g8_out_push(o, &x);
}

const g8_field_type g8_field_humanise = {
    .name = "HUMANISE", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"TIMING", 0.5f, timing_text}, {"DYNAMICS", 0.5f, dynamics_text}},
    .transform = humanise,
};
