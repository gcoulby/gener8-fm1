/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "motion.h"
#include "field.h"
#include "g8math.h"
#include "rand.h"

const char *const g8_motion_names[G8_NMOTIONS] = {"NONE", "ORBIT", "DRIFT", "SHUTTLE", "PENDULUM", "LISSAJOUS"};

/* Lissajous frequency ratios */
static const uint8_t LISS[6][2] = {{1, 2}, {2, 3}, {3, 4}, {1, 3}, {3, 5}, {4, 5}};

/* how far through a cycle of `beats`, in [0, 1): exact over any length of time */
static float cycle(uint32_t tick, float tfrac, float beats)
{
    uint32_t period = (uint32_t)((beats < 0.25f ? 0.25f : beats) * (float)G8_PPQ + 0.5f);
    float u = ((float)(tick % period) + tfrac) / (float)period;
    return u >= 1.0f ? u - 1.0f : u;
}

static float tri(float u) { return u < 0.5f ? u * 2.0f : 2.0f - u * 2.0f; }

void g8_motion_at(const g8_motion *m, uint32_t seed, uint32_t id, uint32_t tick, float tfrac, float *dx, float *dy,
                  float *scale)
{
    float u;
    *dx = *dy = 0.0f;
    *scale = 1.0f;
    switch (m->type) {
    case G8_MOT_ORBIT:
        u = cycle(tick, tfrac, m->beats) + m->shape;
        *dx = m->size * g8_sin_turns(u);
        *dy = m->size * g8_cos_turns(u);
        break;
    case G8_MOT_DRIFT: {
        float rate = m->beats < 0.25f ? 0.25f : m->beats;
        float t = ((float)tick + tfrac) / ((float)G8_PPQ * rate);
        uint32_t h = g8_hash32(id);
        *dx = m->size * g8_fbm(seed, h, 11u, t);
        *dy = m->size * g8_fbm(seed, h, 23u, t);
        break;
    }
    case G8_MOT_SHUTTLE: {
        float s = (tri(cycle(tick, tfrac, m->beats)) * 2.0f - 1.0f) * m->size;
        *dx = s * g8_sin_turns(m->shape);
        *dy = s * g8_cos_turns(m->shape);
        break;
    }
    case G8_MOT_PENDULUM: {
        float th = m->shape * 0.5f * g8_cos_turns(cycle(tick, tfrac, m->beats));
        *dx = m->size * g8_sin_turns(th);
        *dy = m->size * (1.0f - g8_cos_turns(th));
        break;
    }
    case G8_MOT_LISSAJOUS: {
        int r = (int)(m->shape * 5.0f + 0.5f);
        u = cycle(tick, tfrac, m->beats);
        *dx = m->size * g8_sin_turns((float)LISS[r][0] * u + 0.25f);
        *dy = m->size * g8_sin_turns((float)LISS[r][1] * u);
        break;
    }
    }
    if (m->breathe > 0.0f) {
        *scale = 1.0f + m->breathe * g8_sin_turns(cycle(tick, tfrac, m->breathe_beats));
        if (*scale < 0.05f)
            *scale = 0.05f;
    }
}

void g8_motion_clear(g8_motion *m)
{
    m->type = G8_MOT_NONE;
    m->rsv[0] = m->rsv[1] = m->rsv[2] = 0;
    m->beats = 32.0f;
    m->size = 0.0f;
    m->shape = 0.0f;
    m->breathe = 0.0f;
    m->breathe_beats = 32.0f;
}
