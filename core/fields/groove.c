/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Transformers for feel: swing, accent and throttle (a density limit). As
 * Gener8's src/core/fields/groove.ts (MIT, Copyright (c) 2026 Graham
 * Coulby). */
#include "field.h"
#include "rand.h"

/* ---------------------------------------------------------------- swing --- */
/* Pushes the off-beats of each pair late. The pair is remapped piecewise so nothing moves earlier: the off-beat goes
 * from halfway to up to 75% of the pair at full amount and depth, and everything between follows. */

static const uint16_t SWING_GRID[2] = {480, 240};
static const char *const SWING_TEXT[2] = {"1/8", "1/16"};

static void amount_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)g8_round(50.0f + h[0] * 25.0f), b);
    g8_text_cat(b, "%");
}

static void grid_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, SWING_TEXT[g8_pick(h[1], 2)]);
}

static void swing(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    uint32_t g = SWING_GRID[g8_pick(c->h[1], 2)];
    float k = c->h[0] * depth * 0.5f;
    g8_event x = *e;
    if (k > 0.0f) {
        float pos = (float)(e->tick % (2u * g)) + e->tfrac, mid = (float)g * (1.0f + k);
        float moved = pos < (float)g ? pos / (float)g * mid : mid + (pos - (float)g) / (float)g * (2.0f * (float)g - mid);
        if (moved > pos)
            g8_event_later(&x, moved - pos);
    }
    g8_out_push(o, &x);
}

const g8_field_type g8_field_swing = {
    .name = "SWING", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"AMOUNT", 0.5f, amount_text}, {"GRID", 1.0f, grid_text}},
    .transform = swing,
};

/* --------------------------------------------------------------- accent --- */
/* Weights a grid of 16ths: notes nearest every Nth step get louder, the rest softer, so a flat pattern finds a
 * downbeat. Depth scales the strength. */

static int accent_every(const float *h) { return 2 + g8_round(h[0] * 6.0f); }

static void every_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)accent_every(h), b);
    g8_text_cat(b, " X 1/16");
}

static void strength_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)g8_round(h[1] * 100.0f), b);
    g8_text_cat(b, "%");
}

static void accent(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    float s = c->h[1] * depth, v;
    uint32_t step = e->tick / 240u + (e->tick % 240u >= 120u ? 1u : 0u);   /* the nearest 16th */
    g8_event x = *e;
    v = step % (uint32_t)accent_every(c->h) == 0u ? e->vel * (1.0f + s * 0.6f) : e->vel * (1.0f - s * 0.55f);
    x.vel = v > 1.0f ? 1.0f : v < 0.05f ? 0.05f : v;
    g8_out_push(o, &x);
}

const g8_field_type g8_field_accent = {
    .name = "ACCENT", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 240.0f, .h = 240.0f,
    .nhandles = 2, .handle = {{"EVERY", 0.33f, every_text}, {"STRENGTH", 0.6f, strength_text}},
    .transform = accent,
};

/* ------------------------------------------------------------- throttle --- */
/* A density limit: each sound plays `max` notes a window, first come first served, and each note over that is
 * dropped with a chance of depth, so busy generators thin out gradually as a sound moves in. Each sound keeps its
 * window (low 24 bits) and its count in it (high 8). */

static const uint16_t THROTTLE_BEATS_X2[4] = {1, 2, 4, 8};   /* half beats */
static const char *const THROTTLE_TEXT[4] = {"1/8", "BEAT", "1/2 BAR", "BAR"};

static int throttle_max(const float *h) { return 1 + g8_round(h[0] * 7.0f); }

static void max_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)throttle_max(h), b);
    g8_text_cat(b, " NOTES");
}

static void per_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, "PER ");
    g8_text_cat(b, THROTTLE_TEXT[g8_pick(h[1], 4)]);
}

static void throttle(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    uint32_t win = (e->tick / (THROTTLE_BEATS_X2[g8_pick(c->h[1], 4)] * G8_PPQ / 2u)) & 0xffffffu;
    uint32_t kept = (uint32_t)c->state[e->sound], n = (kept & 0xffffffu) == win ? kept >> 24 : 0u;
    c->state[e->sound] = (int32_t)(win | ((n < 255u ? n + 1u : n) << 24));
    if ((int)n >= throttle_max(c->h) &&
        g8_rand01(c->seed, c->id, g8_sound_stream(e->sound), g8_event_moment(e)) < depth)
        return;
    g8_out_push(o, e);
}

const g8_field_type g8_field_throttle = {
    .name = "THROTTLE", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"MAX", 0.14f, max_text}, {"PER", 0.33f, per_text}},
    .transform = throttle,
};
