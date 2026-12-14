/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Deterministic maths for the engine. Built from + - * /, comparisons and
 * float/int conversions only, so results do not depend on a C library.
 * Single precision, matching the FM-1's FPU.
 * The approach follows Gener8's src/core/dspmath.ts (MIT, Copyright (c) 2026
 * Graham Coulby). */
#ifndef G8MATH_H
#define G8MATH_H

#include <stdint.h>

/* G8_HOT: a function the audio runs every sample, for a build to put in fast memory (the FM-1's RAM code, out of the
 * way of the flash cache's misses; the app defines it). G8_FAR(fn): fn called through a pointer, as code in the
 * flash must call one in RAM. G8_INLINE: a helper inlined everywhere, so hot code never calls out. */
#ifndef G8_HOT
#define G8_HOT
#endif
#ifndef G8_FAR
#define G8_FAR(fn) (&(fn))
#endif
#if defined(__GNUC__)
#define G8_INLINE static inline __attribute__((always_inline))
#else
#define G8_INLINE static inline
#endif

#define G8_TAU 6.28318530717958647692f
#define G8_LOG2E 1.44269504088896340736f

/* Fills the sine table. Call once before any other function here. */
void g8_math_init(void);

/* sin(2 * pi * t), with t in turns. Any finite t. */
#define G8_SIN_N 1024
extern float g8_sin_table[G8_SIN_N + 1];

/* Largest integer not above x, for |x| < 2^31. */
G8_INLINE int32_t g8_floor_i(float x)
{
    int32_t i = (int32_t)x;
    return (float)i > x ? i - 1 : i;
}

G8_INLINE float g8_sin_turns(float t)
{
    float f;
    int32_t i;
    t -= (float)g8_floor_i(t);
    if (t >= 1.0f) /* a tiny negative t rounds up to exactly 1 */
        t = 0.0f;
    f = t * (float)G8_SIN_N;
    i = (int32_t)f;
    return g8_sin_table[i] + (g8_sin_table[i + 1] - g8_sin_table[i]) * (f - (float)i);
}

/* 2^x. Clamped to the normal float range. */
G8_INLINE float g8_exp2(float x)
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

/* cos(2 * pi * t), with t in turns. */
G8_INLINE float g8_cos_turns(float t) { return g8_sin_turns(t + 0.25f); }

/* tan(2 * pi * t), for t in (-1/4, 1/4). */
G8_INLINE float g8_tan_turns(float t) { return g8_sin_turns(t) / g8_cos_turns(t); }

/* log2(x) for x > 0 (a very negative number for x <= 0). */
float g8_log2(float x);

/* e^x */
G8_INLINE float g8_exp(float x) { return g8_exp2(x * G8_LOG2E); }

/* Square root, x >= 0 (0 for x <= 0). */
G8_INLINE float g8_sqrt(float x)
{
    union {
        float f;
        uint32_t u;
    } g;
    float y;
    if (!(x > 0.0f))
        return 0.0f;
    g.f = x;
    g.u = 0x1fbd1df5u + (g.u >> 1); /* about sqrt(x), from the exponent bits */
    y = g.f;
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    return y;
}

/* The angle of the vector (x, y) in turns, in (-1/2, 1/2], as atan2(y, x) / 2 pi. */
float g8_atan2_turns(float y, float x);

/* A smooth saturator: x(27 + x^2) / (27 + 9x^2), clamped at +-3 where it reaches +-1. */
G8_INLINE float g8_tanh(float x)
{
    float x2;
    if (x > 3.0f)
        return 1.0f;
    if (x < -3.0f)
        return -1.0f;
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/* Decibels to gain. */
G8_INLINE float g8_db_gain(float db) { return g8_exp2(db * (1.0f / 6.0205999f)); }

/* MIDI note number to Hz, A4 = 440 Hz. */
G8_INLINE float g8_midi_hz(float m) { return 440.0f * g8_exp2((m - 69.0f) * (1.0f / 12.0f)); }

G8_INLINE float g8_clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

/* The per-sample coefficient of an exponential segment that falls to e^-5
 * (about -43 dB) in `seconds`. */
G8_INLINE float g8_decay_coef(float seconds, float sr)
{
    float n = seconds * sr;
    return g8_exp(-5.0f / (n < 1.0f ? 1.0f : n));
}

#endif
