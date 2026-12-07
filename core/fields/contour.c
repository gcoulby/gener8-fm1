/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Transformers that shape a line: scatter (octave leaps), smooth (no big
 * jumps) and glide (portamento). As Gener8's src/core/fields/contour.ts (MIT,
 * Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "rand.h"

static void pct_text(float v, char *b)
{
    g8_text_uint((uint32_t)g8_round(v * 100.0f), b);
    g8_text_cat(b, "%");
}

/* -------------------------------------------------------------- scatter --- */
/* Throws a share of notes up or down by whole octaves (1 to `range`), so a narrow pattern spreads over the keyboard.
 * Depth scales the chance. */

static int scatter_range(const float *h) { return 1 + g8_round(h[0] * 2.0f); }

static void range_text(const float *h, char *b)
{
    b[0] = '+';
    b[1] = '-';
    g8_text_uint((uint32_t)scatter_range(h), b + 2);
    g8_text_cat(b, " OCT");
}

static void chance_text(const float *h, char *b) { pct_text(h[1], b); }

static void scatter(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    uint32_t st = g8_sound_stream(e->sound), k = g8_event_moment(e);
    g8_event x = *e;
    if (g8_rand01(c->seed, c->id, st, k) < c->h[1] * depth) {
        int n = scatter_range(c->h);
        float r = g8_rand01(c->seed, c->id, st + 1u, k);
        int oct = 1 + (int)(r * 2.0f * (float)n) % n;
        x.pitch = g8_fold(x.pitch + (r < 0.5f ? -12.0f : 12.0f) * (float)oct);
    }
    g8_out_push(o, &x);
}

const g8_field_type g8_field_scatter = {
    .name = "SCATTER", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"RANGE", 0.0f, range_text}, {"CHANCE", 0.5f, chance_text}},
    .transform = scatter,
};

/* --------------------------------------------------------------- smooth --- */
/* Keeps lines singable: when a note jumps further than `leap` semitones from the sound's last note, fold moves it by
 * octaves towards it, squeeze pulls it to the in-key note `leap` away. Towards the edge larger leaps get through
 * (leap + 24 (1 - depth)). Each sound's last note is kept, in hundredths of a semitone. */

static int smooth_leap(const float *h) { return 2 + g8_round(h[0] * 10.0f); }
static int smooth_mode(const float *h) { return g8_round(h[1]); }

static void leap_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)smooth_leap(h), b);
    g8_text_cat(b, " ST");
}

static void mode_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, smooth_mode(h) ? "SQUEEZE" : "FOLD");
}

static void smooth(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    int32_t kept = c->state[e->sound];
    g8_event x = *e;
    float p = x.pitch;
    if (kept) {
        float prev = (float)kept * 0.01f, leap = (float)smooth_leap(c->h) + 24.0f * (1.0f - depth), d = p - prev;
        if ((d < 0.0f ? -d : d) > leap) {
            if (!smooth_mode(c->h)) {
                while (p - prev > 6.0f && p - 12.0f >= 24.0f)
                    p -= 12.0f;
                while (prev - p > 6.0f && p + 12.0f <= 96.0f)
                    p += 12.0f;
            } else {
                p = g8_snap(prev + (d < 0.0f ? -leap : leap), c->key, c->sc);
            }
        }
    }
    c->state[e->sound] = g8_round(p * 100.0f);
    x.pitch = p;
    g8_out_push(o, &x);
}

const g8_field_type g8_field_smooth = {
    .name = "SMOOTH", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"MAX LEAP", 0.5f, leap_text}, {"MODE", 0.0f, mode_text}},
    .transform = smooth,
};

/* ---------------------------------------------------------------- glide --- */
/* Portamento: a share of notes (scaled by depth) slide in from the sound's last note instead of starting on their
 * own. Sounds whose voices can glide (FM and SUB) follow it; the rest play as they are. */

static const float GLIDE_BEATS[4] = {0.125f, 0.25f, 0.5f, 1.0f};
static const char *const GLIDE_TEXT[4] = {"1/32", "1/16", "1/8", "1/4"};

static void time_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, GLIDE_TEXT[g8_pick(h[0], 4)]);
}

static void share_text(const float *h, char *b) { pct_text(h[1], b); }

static void glide(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    g8_event x = *e;
    if (g8_rand01(c->seed, c->id, g8_sound_stream(e->sound), g8_event_moment(e)) < c->h[1] * depth)
        x.glide = GLIDE_BEATS[g8_pick(c->h[0], 4)] * (float)G8_PPQ;
    g8_out_push(o, &x);
}

const g8_field_type g8_field_glide = {
    .name = "GLIDE", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"TIME", 0.33f, time_text}, {"SHARE", 0.8f, share_text}},
    .transform = glide,
};
