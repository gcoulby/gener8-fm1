/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* shimmer: feeds the space bus and sets its octave-up feedback, so the tails
 * bloom upwards. As Gener8's src/core/fields/shimmer.ts (MIT, Copyright (c)
 * 2026 Graham Coulby). */
#include "field.h"
#include "fx.h"

static void size_text(const float *h, char *b)
{
    g8_text_fixed(1.0f + h[0] * h[0] * 24.0f, 1, b);
    g8_text_cat(b, "S");
}

static void bus_set(const float *h, float *bp, uint8_t *have)
{
    if (!have[G8_SPACE_SIZE])
        bp[G8_SPACE_SIZE] = h[0], have[G8_SPACE_SIZE] = 1;
    if (!have[G8_SPACE_SHIMMER])
        bp[G8_SPACE_SHIMMER] = h[1], have[G8_SPACE_SHIMMER] = 1;
    if (!have[G8_SPACE_DAMP])
        bp[G8_SPACE_DAMP] = 0.5f, have[G8_SPACE_DAMP] = 1;
}

const g8_field_type g8_field_shimmer = {
    .name = "SHIMMER", .role = G8_ROLE_FX, .shape = G8_SHAPE_CIRCLE, .w = 460.0f, .h = 460.0f,
    .nhandles = 2, .handle = {{"SIZE", 0.75f, size_text}, {"SHIMMER", 0.45f, 0}},
    .bus = G8_BUS_SPACE + 1, .bus_set = bus_set,
};
