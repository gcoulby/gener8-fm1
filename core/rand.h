/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Counter-based randomness: a value depends only on (seed, id, stream, index),
 * never on how many values were drawn before it, so adding an object never
 * shifts another object's choices. The same hash chain as Gener8's
 * src/core/rand.ts (MIT, Copyright (c) 2026 Graham Coulby), for indices below
 * 2^32. */
#ifndef G8_RAND_H
#define G8_RAND_H

#include <stdint.h>

#include "g8math.h"

G8_INLINE uint32_t g8_hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

/* Uniform 32-bit value. */
G8_INLINE uint32_t g8_rand_u32(uint32_t seed, uint32_t id, uint32_t stream, uint32_t index)
{
    uint32_t h = g8_hash32(seed ^ 0x9e3779b9u);
    h = g8_hash32(h ^ id);
    h = g8_hash32(h ^ stream);
    h = g8_hash32(h); /* the index's high word, 0 */
    return g8_hash32(h ^ index);
}

/* Uniform in [0, 1), 24 bits. */
G8_INLINE float g8_rand01(uint32_t seed, uint32_t id, uint32_t stream, uint32_t index)
{
    return (float)(g8_rand_u32(seed, id, stream, index) >> 8) * (1.0f / 16777216.0f);
}

/* Smooth value noise in [-1, 1] at time t >= 0 (any unit): seeded values at whole t, a smoothstep between. */
G8_INLINE float g8_noise1(uint32_t seed, uint32_t id, uint32_t stream, float t)
{
    int32_t i = (int32_t)t;
    float f, a, b;
    if ((float)i > t)
        i--;
    f = t - (float)i;
    a = g8_rand01(seed, id, stream, (uint32_t)i);
    b = g8_rand01(seed, id, stream, (uint32_t)i + 1u);
    return (a + (b - a) * f * f * (3.0f - 2.0f * f)) * 2.0f - 1.0f;
}

/* Three octaves of value noise, roughly in [-1, 1]. */
float g8_fbm(uint32_t seed, uint32_t id, uint32_t stream, float t);

#endif
