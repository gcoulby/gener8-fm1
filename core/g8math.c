/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "g8math.h"

float g8_sin_table[G8_SIN_N + 1];

/* Taylor series of sin(x) for |x| <= pi/2: enough terms for single precision. */
static float sin_series(float x)
{
    float x2 = x * x, term = x, sum = x;
    int n;
    for (n = 1; n < 8; n++) {
        term *= -x2 / (float)((2 * n) * (2 * n + 1));
        sum += term;
    }
    return sum;
}

void g8_math_init(void)
{
    int i;
    for (i = 0; i <= G8_SIN_N; i++) {
        float ph = (float)i / (float)G8_SIN_N;
        /* fold into [-1/4, 1/4] turn, where the series is accurate */
        float x = ph < 0.25f ? ph : ph < 0.75f ? 0.5f - ph : ph - 1.0f;
        g8_sin_table[i] = sin_series(x * G8_TAU);
    }
}




/* atan(z) / 2 pi for |z| <= 1: a minimax polynomial, error about 1e-5 radians */
static float atan_unit_turns(float z)
{
    float z2 = z * z;
    float a = z * (0.9998660f + z2 * (-0.3302995f + z2 * (0.1801410f + z2 * (-0.0851330f + z2 * 0.0208351f))));
    return a * (1.0f / G8_TAU);
}

float g8_atan2_turns(float y, float x)
{
    float ax = x < 0.0f ? -x : x, ay = y < 0.0f ? -y : y, a;
    if (ax == 0.0f && ay == 0.0f)
        return 0.0f;
    a = ay <= ax ? atan_unit_turns(ay / ax) : 0.25f - atan_unit_turns(ax / ay);
    if (x < 0.0f)
        a = 0.5f - a;
    return y < 0.0f ? -a : a;
}

float g8_log2(float x)
{
    union {
        float f;
        uint32_t u;
    } v;
    float m, z, z2;
    int32_t e;
    if (!(x > 0.0f))
        return -127.0f;
    v.f = x;
    e = (int32_t)((v.u >> 23) & 0xFFu) - 127;
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;   /* the mantissa, in [1, 2) */
    m = v.f;
    if (m > 1.41421356f) {                      /* into [sqrt 1/2, sqrt 2), where the series converges fast */
        m *= 0.5f;
        e++;
    }
    /* ln m = 2 atanh z, z = (m - 1) / (m + 1), |z| < 0.172 */
    z = (m - 1.0f) / (m + 1.0f);
    z2 = z * z;
    return (float)e + 2.0f * z * (1.0f + z2 * (1.0f / 3.0f + z2 * (1.0f / 5.0f + z2 * (1.0f / 7.0f + z2 * (1.0f / 9.0f))))) *
                          G8_LOG2E;
}
