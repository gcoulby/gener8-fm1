/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* filter: an insert. A resonant lowpass on each sound inside, swept by depth
 * from fully open at the edge to its cutoff at the centre. As Gener8's
 * src/core/fields/fx.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "g8math.h"
#include "sound.h"

#define LOG2_60 5.9068906f
#define OPEN_LOG 14.1357093f   /* log2(18000) */

static void cutoff_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)(g8_exp2(LOG2_60 + h[0] * 8.0f) + 0.5f), b);
    g8_text_cat(b, "HZ");
}

G8_HOT static void insert(const float *h, float depth, float *st, float *l, float *r, uint32_t n, float sr)
{
    g8_svf f;
    uint32_t k;
    g8_svf_set(&f, g8_exp2(OPEN_LOG + (LOG2_60 + h[0] * 8.0f - OPEN_LOG) * depth), h[1] * 0.95f * depth, sr);
    for (k = 0; k < n; k++)
        l[k] = g8_svf_lp(&f, st, l[k]);
    if (r)
        for (k = 0; k < n; k++)
            r[k] = g8_svf_lp(&f, st + 2, r[k]);
}

const g8_field_type g8_field_filter = {
    .name = "FILTER", .role = G8_ROLE_FX, .shape = G8_SHAPE_CIRCLE, .w = 280.0f, .h = 280.0f,
    .nhandles = 2, .handle = {{"CUTOFF", 0.3f, cutoff_text}, {"RES", 0.4f, 0}},
    .insert = insert,
};
