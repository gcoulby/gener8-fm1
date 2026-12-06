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
