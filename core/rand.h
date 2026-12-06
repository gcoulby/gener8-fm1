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

uint32_t g8_hash32(uint32_t x);

/* Uniform 32-bit value. */
uint32_t g8_rand_u32(uint32_t seed, uint32_t id, uint32_t stream, uint32_t index);

/* Uniform in [0, 1), 24 bits. */
static inline float g8_rand01(uint32_t seed, uint32_t id, uint32_t stream, uint32_t index)
{
    return (float)(g8_rand_u32(seed, id, stream, index) >> 8) * (1.0f / 16777216.0f);
}

/* Smooth value noise in [-1, 1] at time t >= 0 (any unit): seeded values at whole t, a smoothstep between. */
float g8_noise1(uint32_t seed, uint32_t id, uint32_t stream, float t);

/* Three octaves of value noise, roughly in [-1, 1]. */
float g8_fbm(uint32_t seed, uint32_t id, uint32_t stream, float t);

#endif
