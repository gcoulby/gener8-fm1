/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Rhythms from where sounds sit: phase (loops drifting apart, as in Music for
 * Airports), wave (a line sweeping across), bounce (a ball settling) and poly
 * (one cycle divided differently for each sound). As Gener8's
 * src/core/fields/rhythms.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "rand.h"

static void beats_text(uint32_t beats, char *b)
{
    g8_text_uint(beats, b);
    g8_text_cat(b, beats == 1u ? " BEAT" : " BEATS");
}

/* ---------------------------------------------------------------- phase --- */
/* Each sound loops a short seeded motif; its distance from the centre sets the loop's length, one bar at the centre
 * and up to four at the edge, so loops at different distances drift in and out of phase. */

#define PHASE_BASE 16   /* 16ths: a one-bar loop at the centre */

static int phase_notes(const float *h) { return 2 + g8_round(h[0] * 6.0f); }
static uint32_t phase_loop(const float *h, float depth)
{
    return PHASE_BASE + (uint32_t)g8_round((1.0f - depth) * h[1] * 3.0f * PHASE_BASE);
}

static void motif_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)phase_notes(h), b);
    g8_text_cat(b, " NOTES");
}

static void spread_text(const float *h, char *b)
{
    b[0] = '1';
    b[1] = '-';
    g8_text_fixed((float)phase_loop(h, 0.0f) / (float)PHASE_BASE, 2, b + 2);
    g8_text_cat(b, " BARS");
}

static void phase_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    const uint32_t step = G8_PPQ / 4u;
    int n = phase_notes(c->h), i, j;
    uint32_t s;
    for (s = g8_grid_first(c, step); g8_in_block(c, s * step); s++)
        for (i = 0; i < nm; i++) {
            uint32_t len = phase_loop(c->h, m[i].depth), at = s % len, st = g8_sound_stream(m[i].sound);
            for (j = 0; j < n; j++) {
                float r = g8_rand01(c->seed, c->id, st, (uint32_t)j * 2u);
                if ((uint32_t)(((float)j + r) / (float)n * (float)len) != at)
                    continue;
                g8_emit(c, m[i].sound, s * step,
                        (int32_t)(g8_rand01(c->seed, c->id, st, (uint32_t)j * 2u + 1u) * 7.0f) - 2,
                        (0.35f + 0.4f * m[i].depth) * (j == 0 ? 1.0f : 0.85f), G8_PPQ);
            }
        }
}

const g8_field_type g8_field_phase = {
    .name = "PHASE", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 360.0f, .h = 360.0f,
    .nhandles = 2, .handle = {{"MOTIF", 0.33f, motif_text}, {"SPREAD", 0.5f, spread_text}},
    .schedule = phase_schedule,
};

/* ----------------------------------------------------------------- wave --- */
/* A vertical line sweeps left to right (and back) across the field, playing each sound it passes. */

static const uint8_t WAVE_BEATS[5] = {1, 2, 4, 8, 16};

static uint32_t wave_beats(const float *h) { return WAVE_BEATS[g8_pick(h[0], 5)]; }
static int wave_back(const float *h) { return h[1] >= 0.5f; }

static void period_text(const float *h, char *b) { beats_text(wave_beats(h), b); }

static void back_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, wave_back(h) ? "THERE+BACK" : "ONE WAY");
}

static void wave_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    uint32_t p = wave_beats(c->h) * G8_PPQ, k;
    int back = wave_back(c->h), i, j;
    for (i = 0; i < nm; i++) {
        float f = m[i].lx / c->w + 0.5f, at[2];
        f = f < 0.0f ? 0.0f : f > 0.999f ? 0.999f : f;
        at[0] = back ? f * 0.5f : f;
        at[1] = 1.0f - f * 0.5f;
        for (j = 0; j < (back ? 2 : 1); j++) {
            float off = at[j] * (float)p;
            uint32_t whole = (uint32_t)off;
            for (k = c->t0 / p ? c->t0 / p - 1u : 0u; g8_before_end(c, k * p + whole); k++)
                if (g8_in_block_f(c, k * p + whole, off - (float)whole))
                    g8_emit_f(c, m[i].sound, k * p + whole, off - (float)whole, 0, 0.35f + 0.55f * m[i].depth,
                              (float)(G8_PPQ / 2u));
        }
    }
}

const g8_field_type g8_field_wave = {
    .name = "WAVE", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_RECT, .w = 320.0f, .h = 180.0f,
    .nhandles = 2, .handle = {{"PERIOD", 0.5f, period_text}, {"SWEEP", 0.0f, back_text}},
    .schedule = wave_schedule,
};

/* --------------------------------------------------------------- bounce --- */
/* Every few beats each sound plays a bouncing ball: repeats that come faster and softer until they settle. Depth
 * sets the height of the drop (the first gap); angle offsets each sound's drop, so they take turns. */

static const uint8_t BOUNCE_EVERY[4] = {2, 4, 8, 16};

static uint32_t bounce_every(const float *h) { return BOUNCE_EVERY[g8_pick(h[0], 4)]; }
static float bounce_ratio(const float *h) { return 0.45f + 0.4f * h[1]; }

static void every_text(const float *h, char *b) { beats_text(bounce_every(h), b); }

static void bounce_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    uint32_t every = bounce_every(c->h), period = every * G8_PPQ, k;
    float ratio = bounce_ratio(c->h), min_gap = (float)(G8_PPQ / 16u);
    int i, j;
    for (i = 0; i < nm; i++) {
        float gap0 = (float)G8_PPQ * (0.35f + 0.65f * m[i].depth), span = gap0 / (1.0f - ratio);
        uint32_t offset = (uint32_t)(m[i].angle * (float)every) * G8_PPQ;
        uint32_t back = (uint32_t)(span / (float)period) + 1u;
        k = c->t0 > offset ? (c->t0 - offset) / period : 0u;
        for (k = k > back ? k - back : 0u; g8_before_end(c, k * period + offset); k++) {
            float t = 0.0f, gap = gap0, vel = 0.4f + 0.5f * m[i].depth;
            for (j = 0; j < 16 && gap >= min_gap; j++) {
                uint32_t whole = (uint32_t)t;
                if (g8_in_block_f(c, k * period + offset + whole, t - (float)whole))
                    g8_emit_f(c, m[i].sound, k * period + offset + whole, t - (float)whole, 0, vel,
                              (gap < (float)G8_PPQ ? gap : (float)G8_PPQ) * 0.9f);
                t += gap;
                gap *= ratio;
                vel *= 0.8f;
            }
        }
    }
}

const g8_field_type g8_field_bounce = {
    .name = "BOUNCE", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 300.0f, .h = 300.0f,
    .nhandles = 2, .handle = {{"EVERY", 0.33f, every_text}, {"BOUNCE", 0.5f, 0}},
    .schedule = bounce_schedule,
};

/* ----------------------------------------------------------------- poly --- */
/* One cycle, divided differently for each sound: the deeper it sits, the more evenly spaced hits a cycle, so 3 plays
 * against 4 against 5. Each cycle's first hit is accented; angle turns where a sound's hits fall. */

static const uint8_t POLY_CYCLE[5] = {2, 3, 4, 6, 8};

static uint32_t poly_cycle(const float *h) { return POLY_CYCLE[g8_pick(h[0], 5)]; }
static int poly_max(const float *h) { return 3 + g8_round(h[1] * 6.0f); }

static void cycle_text(const float *h, char *b) { beats_text(poly_cycle(h), b); }

static void max_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, "UP TO ");
    g8_text_uint((uint32_t)poly_max(h), b + 6);
}

static void poly_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    uint32_t cycle = poly_cycle(c->h) * G8_PPQ;
    int i;
    for (i = 0; i < nm; i++) {
        uint32_t n = 2u + (uint32_t)g8_round(m[i].depth * (float)(poly_max(c->h) - 2)), k;
        float gap = (float)cycle / (float)n, offset = m[i].angle * gap;
        uint32_t k0 = c->t0 / cycle * n;
        /* hit k at k * cycle / n + offset, worked out in whole ticks and a remainder so a long run keeps time */
        for (k = k0 > n ? k0 - n : 0u;; k++) {
            uint32_t q = k / n, rem = k % n, part = rem * cycle, whole = q * cycle + part / n;
            float frac = (float)(part % n) / (float)n + offset;
            uint32_t t = whole;
            g8_tick_norm(&t, &frac);
            if (g8_block_pos(c, t, frac) >= c->len)
                break;
            if (g8_in_block_f(c, t, frac))
                g8_emit_f(c, m[i].sound, t, frac, 0, (0.35f + 0.35f * m[i].depth) * (rem == 0u ? 1.25f : 1.0f),
                          (gap < (float)G8_PPQ ? gap : (float)G8_PPQ) * 0.8f);
        }
    }
}

const g8_field_type g8_field_poly = {
    .name = "POLY", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 340.0f, .h = 340.0f,
    .nhandles = 2, .handle = {{"CYCLE", 0.5f, cycle_text}, {"UP TO", 0.5f, max_text}},
    .schedule = poly_schedule,
};
