/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "g8math.h"

#define SIN_N 1024

static float sin_table[SIN_N + 1];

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
    for (i = 0; i <= SIN_N; i++) {
        float ph = (float)i / (float)SIN_N;
        /* fold into [-1/4, 1/4] turn, where the series is accurate */
        float x = ph < 0.25f ? ph : ph < 0.75f ? 0.5f - ph : ph - 1.0f;
        sin_table[i] = sin_series(x * G8_TAU);
    }
}

float g8_sin_turns(float t)
{
    float f;
    int32_t i;
    t -= (float)g8_floor_i(t);
    if (t >= 1.0f) /* a tiny negative t rounds up to exactly 1 */
        t = 0.0f;
    f = t * (float)SIN_N;
    i = (int32_t)f;
    return sin_table[i] + (sin_table[i + 1] - sin_table[i]) * (f - (float)i);
}

float g8_exp2(float x)
{
    union {
        float f;
        uint32_t u;
    } scale;
    int32_t n;
    float y, term, sum;
    int k;
    if (x > 127.0f)
        x = 127.0f;
    if (x < -126.0f)
        x = -126.0f;
    n = g8_floor_i(x);
    /* 2^frac as e^(frac * ln 2), frac in [0, 1) */
    y = (x - (float)n) * 0.69314718055994530942f;
    term = 1.0f;
    sum = 1.0f;
    for (k = 1; k <= 8; k++) {
        term *= y / (float)k;
        sum += term;
    }
    scale.u = (uint32_t)(n + 127) << 23;
    return sum * scale.f;
}
