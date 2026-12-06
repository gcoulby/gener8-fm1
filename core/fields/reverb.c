/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* reverb: feeds the space bus, as much as each sound's depth. Size sets the
 * tail (1 to 25 s), damping how fast its highs fade. As Gener8's
 * src/core/fields/fx.ts (MIT, Copyright (c) 2026 Graham Coulby). */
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
    if (!have[G8_SPACE_DAMP])
        bp[G8_SPACE_DAMP] = h[1], have[G8_SPACE_DAMP] = 1;
}

const g8_field_type g8_field_reverb = {
    "REVERB", G8_ROLE_FX, G8_SHAPE_CIRCLE, 440.0f, 440.0f,
    2, {{"SIZE", 0.7f, size_text}, {"DAMPING", 0.4f, 0}},
    {0, 0}, {0, 0}, {0, 0},
    0, 0, 0, 0, G8_BUS_SPACE + 1, bus_set,
};
