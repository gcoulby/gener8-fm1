/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* chorus: feeds the chorus bus, an ensemble of three moving copies a side,
 * added to the dry sound. As Gener8's src/core/fields/chorus.ts (MIT,
 * Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "fx.h"

static void rate_text(const float *h, char *b)
{
    g8_text_fixed(0.1f + h[0] * 1.4f, 2, b);
    g8_text_cat(b, "HZ");
}

static void depth_text(const float *h, char *b)
{
    g8_text_fixed(1.0f + h[1] * 7.0f, 1, b);
    g8_text_cat(b, "MS");
}

static void bus_set(const float *h, float *bp, uint8_t *have)
{
    if (!have[G8_CHORUS_RATE])
        bp[G8_CHORUS_RATE] = h[0], have[G8_CHORUS_RATE] = 1;
    if (!have[G8_CHORUS_DEPTH])
        bp[G8_CHORUS_DEPTH] = h[1], have[G8_CHORUS_DEPTH] = 1;
}

const g8_field_type g8_field_chorus = {
    .name = "CHORUS", .role = G8_ROLE_FX, .shape = G8_SHAPE_CIRCLE, .w = 340.0f, .h = 340.0f,
    .nhandles = 2, .handle = {{"RATE", 0.35f, rate_text}, {"DEPTH", 0.5f, depth_text}},
    .bus = G8_BUS_CHORUS + 1, .bus_set = bus_set,
};
