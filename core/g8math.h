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

#define G8_TAU 6.28318530717958647692f
#define G8_LOG2E 1.44269504088896340736f

/* Fills the sine table. Call once before any other function here. */
void g8_math_init(void);

/* sin(2 * pi * t), with t in turns. Any finite t. */
float g8_sin_turns(float t);

/* 2^x. Clamped to the normal float range. */
float g8_exp2(float x);

/* cos(2 * pi * t), with t in turns. */
static inline float g8_cos_turns(float t) { return g8_sin_turns(t + 0.25f); }

/* tan(2 * pi * t), for t in (-1/4, 1/4). */
static inline float g8_tan_turns(float t) { return g8_sin_turns(t) / g8_cos_turns(t); }

/* log2(x) for x > 0 (a very negative number for x <= 0). */
float g8_log2(float x);

/* e^x */
static inline float g8_exp(float x) { return g8_exp2(x * G8_LOG2E); }

/* Square root, x >= 0 (0 for x <= 0). */
float g8_sqrt(float x);

/* The angle of the vector (x, y) in turns, in (-1/2, 1/2], as atan2(y, x) / 2 pi. */
float g8_atan2_turns(float y, float x);

/* A smooth saturator: x(27 + x^2) / (27 + 9x^2), clamped at +-3 where it reaches +-1. */
static inline float g8_tanh(float x)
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
static inline float g8_db_gain(float db) { return g8_exp2(db * (1.0f / 6.0205999f)); }

/* MIDI note number to Hz, A4 = 440 Hz. */
static inline float g8_midi_hz(float m) { return 440.0f * g8_exp2((m - 69.0f) * (1.0f / 12.0f)); }

/* Largest integer not above x, for |x| < 2^31. */
static inline int32_t g8_floor_i(float x)
{
    int32_t i = (int32_t)x;
    return (float)i > x ? i - 1 : i;
}

static inline float g8_clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

/* The per-sample coefficient of an exponential segment that falls to e^-5
 * (about -43 dB) in `seconds`. */
static inline float g8_decay_coef(float seconds, float sr)
{
    float n = seconds * sr;
    return g8_exp(-5.0f / (n < 1.0f ? 1.0f : n));
}

#endif
