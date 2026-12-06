/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Ripples: rings that leave a point at a moment and spread at a fixed speed
 * until their reach, losing strength with distance. The same engine runs
 * twice: inside an instrument, from sound to sound, and on the master canvas,
 * from instrument to instrument. The caller owns the listeners and what a hit does. As
 * Gener8's ripples (src/core/engine.ts, MIT, Copyright (c) 2026 Graham
 * Coulby). */
#ifndef G8_RIPPLE_H
#define G8_RIPPLE_H

#include <stdint.h>

typedef struct {
    float x, y;
    uint32_t born;                 /* sample it left */
    float max_r, vel, falloff;
    int8_t emitter;                /* the listener it came from, which it does not reach */
    uint8_t chain;
    uint8_t live;
    uint16_t hit;                  /* listeners it has reached, a bit each (at most 16) */
} g8_ripple;

/* A free slot, else the oldest ripple's */
g8_ripple *g8_ripple_slot(g8_ripple *r, int n);
void g8_ripple_start(g8_ripple *r, float x, float y, uint32_t born, float max_r, float vel, int emitter, int chain);
/* Ends a ripple that has spread past its reach by sample s0; returns whether it still travels */
int g8_ripple_travels(g8_ripple *r, uint32_t s0, float sps);
/* Whether the ripple first reaches listener i at (x, y) within the block [s0, s0 + n), spreading sps units a
 * sample: then *at is the sample (s0 at the earliest) and *d the distance. A listener is reached once. */
int g8_ripple_reaches(g8_ripple *r, int i, float x, float y, uint32_t s0, uint32_t n, float sps, uint32_t *at, float *d);
/* Its strength at distance d */
static inline float g8_ripple_vel(const g8_ripple *r, float d) { return r->vel * (1.0f - r->falloff * (d / r->max_r)) * 0.9f; }

#endif
