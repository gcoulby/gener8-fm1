/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* xy: a rectangle whose axes map position to placement: by default x left to
 * right is pan, y bottom to top is pitch. As Gener8's src/core/fields/maps.ts
 * (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"

const g8_field_type g8_field_xy = {
    "XY", G8_ROLE_MAP, G8_SHAPE_RECT, 800.0f, 480.0f,
    0, {{0, 0, 0}},
    {G8_TO_PAN, G8_TO_PITCH}, {-1.0f, 48.0f}, {1.0f, 84.0f},
    0, 0, 0, 0, 0, 0,
};
