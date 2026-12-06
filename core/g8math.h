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

/* e^x */
static inline float g8_exp(float x) { return g8_exp2(x * G8_LOG2E); }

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
