/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Transformers that move, repeat or count notes: transpose, quantise, ratchet
 * and every Nth. As Gener8's src/core/fields/transformers.ts (MIT, Copyright
 * (c) 2026 Graham Coulby). */
#include "field.h"

/* ------------------------------------------------------------ transpose --- */

static int semis(const float *h) { return g8_round((h[0] - 0.5f) * 24.0f); }

static void interval_text(const float *h, char *b)
{
    g8_text_int(semis(h), b);
    g8_text_cat(b, " ST");
}

static void transpose(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    g8_event x = *e;
    (void)depth;
    x.pitch += (float)semis(c->h);
    g8_out_push(o, &x);
}

static float transpose_pitch(const g8_field_ctx *c, float pitch, float depth)
{
    (void)depth;
    return pitch + (float)semis(c->h);
}

const g8_field_type g8_field_transpose = {
    .name = "TRANSPOSE", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 240.0f, .h = 240.0f,
    .nhandles = 1, .handle = {{"INTERVAL", 0.75f, interval_text}},
    .transform = transpose, .transform_pitch = transpose_pitch,
};

/* ------------------------------------------------------------- quantise --- */
/* Snaps notes to a scale of its own on a root of its own; a sustained sound is pulled towards it by depth */

static const g8_scale *q_scale(const float *h) { return &g8_scales[g8_pick(h[0], g8_nscales)]; }
static int q_root(const float *h) { return g8_round(h[1] * 11.0f); }

static void scale_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, q_scale(h)->name);
}

static void root_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, g8_note_names[q_root(h)]);
}

static void quantise(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    g8_event x = *e;
    (void)depth;
    x.pitch = g8_snap(x.pitch, q_root(c->h), q_scale(c->h));
    g8_out_push(o, &x);
}

static float quantise_pitch(const g8_field_ctx *c, float pitch, float depth)
{
    return pitch + (g8_snap(pitch, q_root(c->h), q_scale(c->h)) - pitch) * depth;
}

const g8_field_type g8_field_quantise = {
    .name = "QUANTISE", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"SCALE", 0.5f, scale_text}, {"ROOT", 0.0f, root_text}},
    .transform = quantise, .transform_pitch = quantise_pitch,
};

/* -------------------------------------------------------------- ratchet --- */
/* Each note repeats quickly, softer each time: once at the edge, four times at the centre */

static const uint16_t RATCHET_TICKS[3] = {120, 160, 240};
static const char *const RATCHET_TEXT[3] = {"1/32", "1/16T", "1/16"};

static void ratchet_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, RATCHET_TEXT[g8_pick(h[0], 3)]);
}

static void ratchet(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    int count = 1 + g8_round(depth * 3.0f), i;
    float gap = (float)RATCHET_TICKS[g8_pick(c->h[0], 3)], d = g8_event_ticks(c, e), v = e->vel;
    for (i = 0; i < count; i++) {
        g8_event x = *e;
        g8_event_later(&x, (float)i * gap);
        x.vel = v;
        g8_event_set_ticks(c, &x, d < gap * 0.9f ? d : gap * 0.9f);
        g8_out_push(o, &x);
        v *= 0.75f;
    }
}

const g8_field_type g8_field_ratchet = {
    .name = "RATCHET", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 220.0f, .h = 220.0f,
    .nhandles = 1, .handle = {{"RATE", 0.0f, ratchet_text}},
    .transform = ratchet,
};

/* ------------------------------------------------------------ every nth --- */
/* Lets through one note in N of each sound's, from an offset; the rest are dropped */

static int nth(const float *h) { return 2 + g8_round(h[0] * 6.0f); }
static int nth_off(const float *h) { return g8_round(h[1] * (float)(nth(h) - 1)); }

static void n_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, "EVERY ");
    g8_text_uint((uint32_t)nth(h), b + 6);
}

static void offset_text(const float *h, char *b)
{
    b[0] = '+';
    g8_text_uint((uint32_t)nth_off(h), b + 1);
}

static void every_nth(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    int n = nth(c->h), count = (int)c->state[e->sound];
    (void)depth;
    c->state[e->sound] = count + 1;
    if ((((count - nth_off(c->h)) % n) + n) % n == 0)
        g8_out_push(o, e);
}

const g8_field_type g8_field_every_nth = {
    .name = "EVERY NTH", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 220.0f, .h = 220.0f,
    .nhandles = 2, .handle = {{"N", 0.17f, n_text}, {"OFFSET", 0.0f, offset_text}},
    .transform = every_nth,
};
