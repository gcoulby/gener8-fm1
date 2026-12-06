/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Motion: an object moves round its home and swells and shrinks, closed-form
 * in beats, so it follows the tempo, needs no state and plays the same every
 * time. As Gener8's src/core/motion.ts (MIT, Copyright (c) 2026 Graham
 * Coulby), the shapes that fit three values. */
#ifndef G8_MOTION_H
#define G8_MOTION_H

#include <stdint.h>

enum { G8_MOT_NONE, G8_MOT_ORBIT, G8_MOT_DRIFT, G8_MOT_SHUTTLE, G8_MOT_PENDULUM, G8_MOT_LISSAJOUS, G8_NMOTIONS };

typedef struct {
    uint8_t type;          /* G8_MOT_* */
    uint8_t rsv[3];
    float beats;           /* one cycle; drift: how slowly it wanders */
    float size;            /* world units: orbit's radius, drift's amplitude, shuttle's reach, pendulum's length,
                            * lissajous's size */
    float shape;           /* 0..1: orbit's phase, shuttle's angle (turns from up), pendulum's swing (of a half
                            * turn), lissajous's ratio */
    float breathe;         /* how far its size swells and shrinks, 0..1 */
    float breathe_beats;   /* one breath */
} g8_motion;

extern const char *const g8_motion_names[G8_NMOTIONS];

/* No motion, with cycles of 32 beats ready for when one is chosen */
void g8_motion_clear(g8_motion *m);

/* Where an object is at musical time tick + tfrac (960 a beat), as an offset from home, and its size as a
 * multiple; id is its own random stream (drift) */
void g8_motion_at(const g8_motion *m, uint32_t seed, uint32_t id, uint32_t tick, float tfrac, float *dx, float *dy,
                  float *scale);

#endif
