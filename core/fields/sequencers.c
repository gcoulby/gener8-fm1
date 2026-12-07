/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Generators that share one musical idea across the sounds inside: a chord
 * progression, a Turing machine's shift register, and a map of drum
 * patterns. As Gener8's src/core/fields/sequencers.ts (MIT, Copyright (c)
 * 2026 Graham Coulby). */
#include "field.h"
#include "visuals.h"
#include "rand.h"

static void pct_text(float v, char *b)
{
    g8_text_uint((uint32_t)g8_round(v * 100.0f), b);
    g8_text_cat(b, "%");
}

/* --------------------------------------------------------------- chords --- */
/* A seeded progression in the key, one chord every few bars. Each sound takes a chord tone by its angle, in the
 * octave nearest its own note, so the voices lead smoothly from chord to chord; sounds deeper than halfway restrike
 * every bar. Sounds are staggered a little by angle, like a soft strum. */

static const uint8_t CHORD_EVERY[4] = {4, 8, 16, 32};   /* beats */
static const char *const EVERY_TEXT[4] = {"1 BAR", "2 BARS", "4 BARS", "8 BARS"};
static const int8_t PROGRESSIONS[6][4] = {   /* roots as scale degrees: I vi IV V, I V vi IV, ... */
    {0, 5, 3, 4}, {0, 4, 5, 3}, {0, 3, 4, 0}, {5, 3, 0, 4}, {0, 5, 1, 4}, {0, 2, 3, 4},
};
static const char *const COLOUR_TEXT[3] = {"TRIADS", "7THS", "9THS"};

static int chord_tones(const float *h) { return 3 + g8_round(h[1] * 2.0f); }

static void chord_every_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, EVERY_TEXT[g8_pick(h[0], 4)]);
}

static void colour_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, COLOUR_TEXT[chord_tones(h) - 3]);
}

static void chords_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    const uint32_t bar = 4u * G8_PPQ, stagger = 60u;
    uint32_t period = CHORD_EVERY[g8_pick(c->h[0], 4)] * G8_PPQ, b;
    int tones = chord_tones(c->h), len = c->sc->n, i;
    const int8_t *prog = PROGRESSIONS[(int)(g8_rand01(c->seed, c->id, 5u, 0u) * 6.0f)];
    for (b = c->t0 > stagger ? (c->t0 - stagger) / bar : 0u; g8_before_end(c, b * bar); b++) {
        uint32_t tick = b * bar;
        int change = tick % period == 0u, root = prog[(tick / period) % 4u];
        for (i = 0; i < nm; i++) {
            uint32_t at = tick + (uint32_t)g8_round(m[i].angle * (float)stagger);
            int tone, target;
            if (!change && m[i].depth <= 0.5f)
                continue;
            if (!g8_in_block_f(c, at, 0.0f))
                continue;
            tone = root + 2 * (int)(m[i].angle * (float)tones);
            target = tone + len * g8_round((float)(m[i].root - tone) / (float)len);
            g8_emit_f(c, m[i].sound, at, 0.0f, target - m[i].root,
                      (0.35f + 0.4f * m[i].depth) * (change ? 1.0f : 0.7f),   /* held until its next strike */
                      (float)(m[i].depth > 0.5f ? bar : period) * 0.95f);
        }
    }
}

const g8_field_type g8_field_chords = {
    .name = "CHORDS", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 360.0f, .h = 360.0f,
    .nhandles = 2, .handle = {{"EVERY", 0.33f, chord_every_text}, {"COLOUR", 0.5f, colour_text}},
    .schedule = chords_schedule,
};

/* --------------------------------------------------------------- turing --- */
/* After the Music Thing Modular Turing Machine: a 16-bit shift register that loops every `length` steps (8ths). Each
 * step the bit coming round may flip, so the loop slowly mutates; with change at 0 it repeats exactly. Every sound
 * reads the register from its own tap, picked by angle: it plays when that bit is set, and the bits after it choose
 * the note. Depth widens the range. */

typedef struct {
    uint32_t reg;     /* 16 bits */
    uint32_t next;    /* the next step to take */
    uint8_t started;
} turing_state;

static int turing_len(const float *h) { return 2 + g8_round(h[0] * 14.0f); }
static float turing_change(const float *h) { return h[1] * h[1]; }
static int bit(uint32_t reg, int i) { return (int)((reg >> (i & 15)) & 1u); }

static void length_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)turing_len(h), b);
    g8_text_cat(b, " STEPS");
}

static void change_text(const float *h, char *b)
{
    b[0] = 0;
    if (turing_change(h) == 0.0f)
        g8_text_cat(b, "LOCKED");
    else
        pct_text(turing_change(h), b);
}

static void turing_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    turing_state *st = (turing_state *)c->big;
    const uint32_t step = G8_PPQ / 2u;
    int len = turing_len(c->h), i;
    float p = turing_change(c->h);
    uint32_t s;
    if (!st->started) {
        st->reg = (uint32_t)(g8_rand01(c->seed, c->id, 6u, 0u) * 65536.0f);
        st->next = 0;
        st->started = 1;
    }
    for (s = g8_grid_first(c, step); g8_in_block(c, s * step); s++) {
        int out;
        if (s < st->next)
            continue;
        out = bit(st->reg, len - 1);
        if (g8_rand01(c->seed, c->id, 7u, s) < p)
            out ^= 1;
        st->reg = ((st->reg << 1) | (uint32_t)out) & 0xffffu;
        st->next = s + 1u;
        for (i = 0; i < nm; i++) {
            int tap = (int)(m[i].angle * (float)len), v;
            if (!bit(st->reg, tap))
                continue;
            v = bit(st->reg, tap + 1) | (bit(st->reg, tap + 2) << 1) | (bit(st->reg, tap + 3) << 2);
            g8_emit(c, m[i].sound, s * step, g8_round((float)v / 7.0f * (float)(3 + g8_round(m[i].depth * 7.0f))) - 2,
                    0.35f + 0.3f * m[i].depth + 0.2f * (float)bit(st->reg, tap + 4), step * 9u / 10u);
        }
    }
}

const g8_field_type g8_field_turing = {
    .name = "TURING", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 340.0f, .h = 340.0f,
    .nhandles = 2, .handle = {{"LENGTH", 0.43f, length_text}, {"CHANGE", 0.2f, change_text}},
    .schedule = turing_schedule, .state = sizeof(turing_state),
};

/* The register and its length, for drawing it; 0 if it has not started */
int g8_turing_reg(const void *big, const float *h, uint32_t *reg)
{
    const turing_state *st = (const turing_state *)big;
    if (!st || !st->started)
        return 0;
    *reg = st->reg;
    return turing_len(h);
}

/* ----------------------------------------------------------------- topo --- */
/* After Mutable Instruments Grids: a 3 x 3 map of drum patterns, one set for each part (low, mid, high), each a
 * seeded variation on a template. A sound's place inside the field blends the four nearest patterns, so moving it
 * morphs its groove; its angle picks its part. A step plays when its level beats a threshold that density and depth
 * lower; chaos jitters the levels. The patterns are worked out from the seed as they are needed. */

#define TOPO_STEPS 16
#define TOPO_NODES 3
static const float TEMPLATES[3][TOPO_STEPS] = {
    {1, 0, 0.2f, 0, 0.5f, 0, 0.3f, 0.1f, 0.8f, 0, 0.2f, 0, 0.5f, 0, 0.4f, 0.2f},
    {0, 0, 0.1f, 0, 1, 0, 0, 0.2f, 0, 0.1f, 0, 0, 1, 0, 0.2f, 0.35f},
    {0.8f, 0.2f, 0.6f, 0.2f, 0.8f, 0.2f, 0.6f, 0.3f, 0.8f, 0.2f, 0.6f, 0.2f, 0.8f, 0.3f, 0.6f, 0.45f},
};

static float topo_level(const g8_field_ctx *c, int part, int node, int s)
{
    uint32_t base = (uint32_t)(part * 9 + node) * 64u;
    float mix = 0.15f + 0.45f * g8_rand01(c->seed, c->id, 8u, base), t;
    int shift = 0;
    if (g8_rand01(c->seed, c->id, 8u, base + 1u) < 0.3f)   /* some push the template off the beat */
        shift = 1 + (int)(g8_rand01(c->seed, c->id, 8u, base + 2u) * 2.0f);
    t = TEMPLATES[part][(s - shift + TOPO_STEPS) % TOPO_STEPS];
    return t * (1.0f - mix) + g8_rand01(c->seed, c->id, 8u, base + 3u + (uint32_t)s) * mix * (0.4f + 0.6f * t);
}

static void density_text(const float *h, char *b) { pct_text(h[0], b); }
static void chaos_text(const float *h, char *b) { pct_text(h[1], b); }

static float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void topo_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    const uint32_t step = G8_PPQ / 4u;
    const int span = TOPO_NODES - 1;
    float density = c->h[0], chaos = c->h[1];
    uint32_t s;
    int i;
    for (s = g8_grid_first(c, step); g8_in_block(c, s * step); s++) {
        int k = (int)(s % TOPO_STEPS);
        for (i = 0; i < nm; i++) {
            int part = (int)(m[i].angle * 3.0f), col, row;
            float u = clamp01(m[i].lx / c->w + 0.5f) * (float)span, v = clamp01(0.5f - m[i].ly / c->hh) * (float)span;
            float fu, fv, level;
            part = part > 2 ? 2 : part;
            col = (int)u < span - 1 ? (int)u : span - 1;
            row = (int)v < span - 1 ? (int)v : span - 1;
            fu = u - (float)col;
            fv = v - (float)row;
            level = (topo_level(c, part, row * TOPO_NODES + col, k) * (1.0f - fu) +
                     topo_level(c, part, row * TOPO_NODES + col + 1, k) * fu) * (1.0f - fv) +
                    (topo_level(c, part, (row + 1) * TOPO_NODES + col, k) * (1.0f - fu) +
                     topo_level(c, part, (row + 1) * TOPO_NODES + col + 1, k) * fu) * fv;
            level += (g8_rand01(c->seed, c->id, g8_sound_stream(m[i].sound), s) * 2.0f - 1.0f) * chaos * 0.5f;
            if (level <= 1.0f - density * (0.4f + 0.6f * m[i].depth))
                continue;
            g8_emit(c, m[i].sound, s * step, 0, level < 1.0f ? 0.3f + 0.7f * level : 1.0f, step * 4u / 5u);
        }
    }
}

const g8_field_type g8_field_topo = {
    .name = "TOPO", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_RECT, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"DENSITY", 0.5f, density_text}, {"CHAOS", 0.15f, chaos_text}},
    .schedule = topo_schedule,
};
