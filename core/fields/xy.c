/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* xy: a rectangle whose axes map position to placement: by default x left to
 * right is pan, y bottom to top is pitch. As Gener8's src/core/fields/maps.ts
 * (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"

static int locate(float w, float h, float dx, float dy, const float *hnd, float *out)
{
    float hw = w * 0.5f, hh = h * 0.5f;
    (void)hnd;
    if ((dx < 0.0f ? -dx : dx) > hw || (dy < 0.0f ? -dy : dy) > hh)
        return 0;
    out[0] = dx;
    out[1] = hw;
    out[2] = dy;
    out[3] = hh;
    return 1;
}

const g8_field_type g8_field_xy = {
    .name = "XY", .role = G8_ROLE_MAP, .shape = G8_SHAPE_RECT, .w = 800.0f, .h = 480.0f,
    .naxes = 2, .axis_to = {G8_TO_PAN, G8_TO_PITCH}, .axis_min = {-1.0f, 48.0f}, .axis_max = {1.0f, 84.0f},
    .locate = locate,
};
