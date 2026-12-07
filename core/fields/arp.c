/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* arp: a slow chord-tone arpeggio, up and down, in each sound's own register.
 * A sound's angle sets where it starts in the pattern; depth sets how often a
 * step plays and how loud, so sounds near the edge play sparse, seeded
 * fragments. As Gener8's src/core/fields/arp.ts (MIT, Copyright (c) 2026
 * Graham Coulby). */
#include "field.h"
#include "rand.h"

/* chord tones stacked in thirds, in scale steps: root, 3rd, 5th, 7th, octave, 10th, 12th, 14th */
static const int8_t THIRDS[8] = {0, 2, 4, 6, 7, 9, 11, 13};
static const uint16_t STEP_TICKS[6] = {3840, 1920, 960, 480, 320, 240};   /* 1 a bar .. 4 a beat */
static const char *const RATE_TEXT[6] = {"1/BAR", "1/2BT", "1/BEAT", "2/BEAT", "3/BEAT", "4/BEAT"};

static int rate_i(const float *h) { return (int)(h[0] * 5.0f + 0.5f); }
static int span(const float *h) { return 3 + (int)(h[1] * 5.0f + 0.5f); }

static void rate_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, RATE_TEXT[rate_i(h)]);
}

static void span_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)span(h), b);
    g8_text_cat(b, " TONES");
}

static void step(const g8_field_ctx *c, const g8_member *m, int nm, uint32_t s, uint32_t tick)
{
    int sp = span(c->h), len = 2 * sp - 2, i;
    uint32_t st = STEP_TICKS[rate_i(c->h)];
    for (i = 0; i < nm; i++) {
        int off = (int)(m[i].angle * (float)len), j, deg;
        float p = 0.3f + 0.7f * m[i].depth;
        if (g8_rand01(c->seed, c->id, g8_hash32((uint32_t)m[i].sound + 1u), s) >= p)
            continue;
        j = (int)((s + (uint32_t)off) % (uint32_t)len);
        deg = j < sp ? THIRDS[j] : THIRDS[len - j];   /* up the tones, then back down */
        g8_emit(c, m[i].sound, tick, deg, 0.3f + 0.45f * m[i].depth + (deg == 0 ? 0.1f : 0.0f), st * 8u / 5u);
    }
}

static void schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    uint32_t st = STEP_TICKS[rate_i(c->h)], s;
    for (s = g8_grid_first(c, st); g8_in_block(c, s * st); s++)
        step(c, m, nm, s, s * st);
}

const g8_field_type g8_field_arp = {
    .name = "ARP", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 340.0f, .h = 340.0f,
    .nhandles = 2, .handle = {{"RATE", 0.4f, rate_text}, {"SPAN", 0.4f, span_text}},
    .schedule = schedule,
};
