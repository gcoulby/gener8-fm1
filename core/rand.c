/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "rand.h"




float g8_fbm(uint32_t seed, uint32_t id, uint32_t stream, float t)
{
    return (g8_noise1(seed, id, stream, t) + 0.5f * g8_noise1(seed, id, stream + 101u, t * 2.0f) +
            0.25f * g8_noise1(seed, id, stream + 202u, t * 4.0f)) *
           (1.0f / 1.75f);
}
