/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Maps besides xy: radial (a spotlight), sweep (round the clock), tri (three
 * corners that always blend), spiral (a pitch helix seen from above) and
 * tonnetz (Euler's map of harmony). Each says where a point falls on its axes
 * (field.h). As Gener8's src/core/fields/maps.ts (MIT, Copyright (c) 2026
 * Graham Coulby). */
#include "field.h"
#include "g8math.h"

#define S3 0.8660254f   /* sqrt(3) / 2 */

static float turns(float dx, float dy)   /* clockwise from straight up */
{
    float a = g8_atan2_turns(dx, dy);
    return a < 0.0f ? a + 1.0f : a;
}

/* --------------------------------------------------------------- radial --- */
/* A circle with one axis from the centre out to the edge: by default level, full at the centre */

static int radial_locate(float w, float h, float dx, float dy, const float *hnd, float *out)
{
    float r = w * 0.5f, d = g8_sqrt(dx * dx + dy * dy);
    (void)h;
    (void)hnd;
    if (d > r)
        return 0;
    out[0] = d - r * 0.5f;
    out[1] = r * 0.5f;
    return 1;
}

const g8_field_type g8_field_radial = {
    .name = "RADIAL", .role = G8_ROLE_MAP, .shape = G8_SHAPE_CIRCLE, .w = 480.0f, .h = 480.0f,
    .naxes = 1, .axis_to = {G8_TO_LEVEL}, .axis_min = {0.0f}, .axis_max = {-24.0f},
    .locate = radial_locate,
};

/* ---------------------------------------------------------------- sweep --- */
/* A circle with one axis going round clockwise from straight up: pairs with orbit motion */

static int sweep_locate(float w, float h, float dx, float dy, const float *hnd, float *out)
{
    float r = w * 0.5f;
    (void)h;
    (void)hnd;
    if (dx * dx + dy * dy > r * r)
        return 0;
    out[0] = turns(dx, dy) - 0.5f;
    out[1] = 0.5f;
    return 1;
}

const g8_field_type g8_field_sweep = {
    .name = "SWEEP", .role = G8_ROLE_MAP, .shape = G8_SHAPE_CIRCLE, .w = 480.0f, .h = 480.0f,
    .naxes = 1, .axis_to = {G8_TO_PITCH}, .axis_min = {48.0f}, .axis_max = {72.0f},
    .locate = sweep_locate,
};

/* ------------------------------------------------------------------ tri --- */
/* An equilateral triangle, one corner straight up, then clockwise. Each axis runs from the opposite edge (min) to its
 * own corner (max): barycentric weights, so the three always blend. */

static int tri_locate(float w, float h, float dx, float dy, const float *hnd, float *out)
{
    float r = w * 0.5f, k, wa, wb, wc;
    (void)h;
    (void)hnd;
    if (r <= 0.0f)
        return 0;
    k = 2.0f / (3.0f * r * r);
    wa = 1.0f / 3.0f + k * (dy * r);
    wb = 1.0f / 3.0f + k * (dx * r * S3 - dy * r * 0.5f);
    wc = 1.0f - wa - wb;
    if (wa < 0.0f || wb < 0.0f || wc < 0.0f)
        return 0;
    out[0] = wa - 0.5f;
    out[1] = 0.5f;
    out[2] = wb - 0.5f;
    out[3] = 0.5f;
    out[4] = wc - 0.5f;
    out[5] = 0.5f;
    return 1;
}

const g8_field_type g8_field_tri = {
    .name = "TRI", .role = G8_ROLE_MAP, .shape = G8_SHAPE_TRI, .w = 520.0f, .h = 520.0f,
    .naxes = 3, .axis_to = {G8_TO_PITCH, G8_TO_PAN, G8_TO_REACH}, .axis_min = {48.0f, 0.0f, 0.0f},
    .axis_max = {84.0f, 1.0f, 12.0f},
    .locate = tri_locate,
};

/* --------------------------------------------------------------- spiral --- */
/* A circle with one axis wound outwards from the centre, three turns: going round changes the note within an
 * octave, stepping out to the next arm goes up an octave, so the same angle is the same pitch class */

#define SPIRAL_TURNS 3.0f

static int spiral_locate(float w, float h, float dx, float dy, const float *hnd, float *out)
{
    float r = w * 0.5f, a, d, u;
    (void)h;
    (void)hnd;
    if (r <= 0.0f || dx * dx + dy * dy > r * r)
        return 0;
    a = turns(dx, dy);
    d = g8_sqrt(dx * dx + dy * dy) / r;
    u = a + (float)g8_round(d * SPIRAL_TURNS - a);   /* along the arm nearest the point */
    u = u < 0.0f ? 0.0f : u > SPIRAL_TURNS ? SPIRAL_TURNS : u;
    out[0] = u - SPIRAL_TURNS * 0.5f;
    out[1] = SPIRAL_TURNS * 0.5f;
    return 1;
}

const g8_field_type g8_field_spiral = {
    .name = "SPIRAL", .role = G8_ROLE_MAP, .shape = G8_SHAPE_CIRCLE, .w = 480.0f, .h = 480.0f,
    .naxes = 1, .axis_to = {G8_TO_PITCH}, .axis_min = {48.0f}, .axis_max = {84.0f},
    .locate = spiral_locate,
};

/* -------------------------------------------------------------- tonnetz --- */
/* A rectangle tiled with the tonnetz, seven hex cells across: each hex a pitch class, its neighbours a fifth to the
 * right, a major third up and right, a minor third up and left. Triangles of neighbours are triads, so sounds near
 * each other play in harmony. The axis is the cell's offset from the centre, -6 to +6 semitones. */

#define TONNETZ_CELLS 7.0f

static int tonnetz_locate(float w, float h, float dx, float dy, const float *hnd, float *out)
{
    float s = w / TONNETZ_CELLS, rf, qf, sf, eq, er, es;
    int32_t q, r, t, n;
    (void)hnd;
    if ((dx < 0.0f ? -dx : dx) > w * 0.5f || (dy < 0.0f ? -dy : dy) > h * 0.5f || s <= 0.0f)
        return 0;
    rf = dy / (s * S3);   /* the nearest hex, in axial coordinates: q right, r up and right at 60 degrees */
    qf = dx / s - rf * 0.5f;
    sf = -qf - rf;
    q = g8_round(qf);
    r = g8_round(rf);
    t = g8_round(sf);
    eq = (float)q - qf;
    er = (float)r - rf;
    es = (float)t - sf;
    eq = eq < 0.0f ? -eq : eq;
    er = er < 0.0f ? -er : er;
    es = es < 0.0f ? -es : es;
    if (eq > er && eq > es)
        q = -r - t;
    else if (er > es)
        r = -q - t;
    n = 7 * q + 4 * r;   /* fifths along q, major thirds along r, folded into -6..5 */
    out[0] = (float)((((n + 6) % 12) + 12) % 12 - 6);
    out[1] = 6.0f;
    return 1;
}

const g8_field_type g8_field_tonnetz = {
    .name = "TONNETZ", .role = G8_ROLE_MAP, .shape = G8_SHAPE_RECT, .w = 640.0f, .h = 440.0f,
    .naxes = 1, .axis_to = {G8_TO_PITCH}, .axis_min = {54.0f}, .axis_max = {66.0f},
    .locate = tonnetz_locate,
};
