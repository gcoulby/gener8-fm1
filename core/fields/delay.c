/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* delay: feeds the tape delay bus, a ping-pong whose repeats darken and thin,
 * with wow and flutter on the head. Time in note lengths at the tempo. As
 * Gener8's src/core/fields/fx.ts and src/core/dsp/delay.ts (MIT, Copyright (c)
 * 2026 Graham Coulby). */
#include "field.h"
#include "fx.h"

static const float BEATS[7] = {0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f};
static const char *const TIME_TEXT[7] = {"1/8", "3/16", "1/4", "3/8", "1/2", "3/4", "1 BAR"};

static int time_i(const float *h) { return (int)(h[0] * 6.0f + 0.5f); }

static void time_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, TIME_TEXT[time_i(h)]);
}

static void bus_set(const float *h, float *bp, uint8_t *have)
{
    if (!have[G8_DELAY_BEATS])
        bp[G8_DELAY_BEATS] = BEATS[time_i(h)], have[G8_DELAY_BEATS] = 1;
    if (!have[G8_DELAY_FEEDBACK])
        bp[G8_DELAY_FEEDBACK] = h[1], have[G8_DELAY_FEEDBACK] = 1;
}

const g8_field_type g8_field_delay = {
    .name = "DELAY", .role = G8_ROLE_FX, .shape = G8_SHAPE_CIRCLE, .w = 320.0f, .h = 320.0f,
    .nhandles = 2, .handle = {{"TIME", 0.5f, time_text}, {"FEEDBACK", 0.55f, 0}},
    .bus = G8_BUS_DELAY + 1, .bus_set = bus_set,
};
