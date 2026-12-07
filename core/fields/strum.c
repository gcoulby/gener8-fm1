/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* strum: every few bars, a slow strummed chord on each sound, built in thirds
 * from its own note. Depth sets how many strings ring (three at the edge, six
 * at the centre); angle offsets each sound's strum within the period, so the
 * sounds take turns. As Gener8's src/core/fields/strum.ts (MIT, Copyright (c)
 * 2026 Graham Coulby). */
#include "field.h"

static const uint8_t PERIODS[5] = {2, 4, 8, 16, 32};   /* beats */
static const int8_t CHORD[6] = {0, 2, 4, 6, 7, 9};      /* root, 3rd, 5th, 7th, octave, 10th */

static uint32_t period_beats(const float *h) { return PERIODS[g8_pick(h[0], 5)]; }
static uint32_t gap(const float *h) { return (uint32_t)g8_round(h[1] * 240.0f); }   /* up to a 1/16 a string */

static void every_text(const float *h, char *b)
{
    g8_text_uint(period_beats(h), b);
    g8_text_cat(b, " BEATS");
}

static void spread_text(const float *h, char *b)
{
    b[0] = 0;
    if (!gap(h)) {
        g8_text_cat(b, "BLOCK");
        return;
    }
    g8_text_uint(gap(h), b);
    g8_text_cat(b, " TICKS");
}

static void schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    uint32_t beats = period_beats(c->h), period = beats * G8_PPQ, g = gap(c->h), k;
    int i, j;
    for (i = 0; i < nm; i++) {
        int strings = 3 + g8_round(m[i].depth * 3.0f);
        uint32_t offset = (uint32_t)(m[i].angle * (float)beats) * G8_PPQ, back = offset + (uint32_t)strings * g;
        for (k = c->t0 > back ? (c->t0 - back) / period : 0u; g8_before_end(c, k * period + offset); k++)
            for (j = 0; j < strings; j++) {
                uint32_t tick = k * period + offset + (uint32_t)j * g;
                if (g8_in_block_f(c, tick, 0.0f))
                    g8_emit_f(c, m[i].sound, tick, 0.0f, CHORD[j], (0.35f + 0.4f * m[i].depth) * (1.0f - (float)j * 0.07f),
                              (float)period * 0.9f);
            }
    }
}

const g8_field_type g8_field_strum = {
    .name = "STRUM", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 320.0f, .h = 320.0f,
    .nhandles = 2, .handle = {{"EVERY", 0.5f, every_text}, {"STRUM", 0.4f, spread_text}},
    .schedule = schedule,
};
