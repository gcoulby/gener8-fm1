/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "ripple.h"
#include "g8math.h"

g8_ripple *g8_ripple_slot(g8_ripple *r, int n)
{
    g8_ripple *o = &r[0];
    int i;
    for (i = 0; i < n; i++)
        if (!r[i].live)
            return &r[i];
    for (i = 1; i < n; i++)
        if ((int32_t)(r[i].born - o->born) < 0)
            o = &r[i];
    return o;
}

void g8_ripple_start(g8_ripple *r, float x, float y, uint32_t born, float max_r, float vel, int emitter, int chain)
{
    r->x = x;
    r->y = y;
    r->born = born;
    r->max_r = max_r;
    r->vel = vel;
    r->falloff = 1.0f;
    r->emitter = (int8_t)emitter;
    r->chain = (uint8_t)chain;
    r->hit = 0;
    r->live = 1;
}

int g8_ripple_travels(g8_ripple *r, uint32_t s0, float sps)
{
    if (r->live && (float)(s0 - r->born) * sps > r->max_r)
        r->live = 0;
    return r->live;
}

int g8_ripple_reaches(g8_ripple *r, int i, float x, float y, uint32_t s0, uint32_t n, float sps, uint32_t *at, float *d)
{
    float dx, dy, r_end = (float)(s0 + n - r->born) * sps;
    int32_t off;
    if (i == r->emitter || (r->hit >> i & 1u))
        return 0;
    dx = x - r->x;
    dy = y - r->y;
    *d = g8_sqrt(dx * dx + dy * dy);
    if (*d > r_end)
        return 0;
    r->hit |= (uint16_t)(1u << i);
    if (*d > r->max_r)
        return 0;
    *at = r->born + (uint32_t)(*d / sps);
    off = (int32_t)(*at - s0);
    if (off < 0)
        *at = s0;
    return 1;
}
