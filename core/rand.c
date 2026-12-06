/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "rand.h"

uint32_t g8_hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

uint32_t g8_rand_u32(uint32_t seed, uint32_t id, uint32_t stream, uint32_t index)
{
    uint32_t h = g8_hash32(seed ^ 0x9e3779b9u);
    h = g8_hash32(h ^ id);
    h = g8_hash32(h ^ stream);
    h = g8_hash32(h); /* the index's high word, 0 */
    return g8_hash32(h ^ index);
}

float g8_noise1(uint32_t seed, uint32_t id, uint32_t stream, float t)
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

float g8_fbm(uint32_t seed, uint32_t id, uint32_t stream, float t)
{
    return (g8_noise1(seed, id, stream, t) + 0.5f * g8_noise1(seed, id, stream + 101u, t * 2.0f) +
            0.25f * g8_noise1(seed, id, stream + 202u, t * 4.0f)) *
           (1.0f / 1.75f);
}
