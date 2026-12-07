/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Generators that simulate: a double pendulum, and a flock of boids. Stepped
 * on the beat's grid, so they play the same every time. As Gener8's
 * src/core/fields/physics.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "visuals.h"
#include "g8math.h"
#include "rand.h"

static float sin_r(float x) { return g8_sin_turns(x * (1.0f / G8_TAU)); }
static float cos_r(float x) { return g8_cos_turns(x * (1.0f / G8_TAU)); }

/* ------------------------------------------------------------- pendulum --- */
/* A double pendulum hangs from the field's centre and swings without friction: gentle and regular at low energy,
 * wildly chaotic at high. A sound plays each time the lower bob sweeps past its angle, harder the faster it goes. */

#define PEND_STEPS 32u   /* steps a beat, each four Runge-Kutta substeps */
#define PEND_SUB 4
#define GRAV 9.81f

typedef struct {
    float s[4];          /* the arms' angles from straight down (radians) and their angular speeds */
    float energy;        /* the energy it was started with */
    float last;          /* where the lower bob was at the last step, turns round the pivot */
    uint32_t next;       /* the next step to take */
    uint8_t started;
} pend_state;

static float pend_speed(const float *h) { return 0.5f + h[0] * 3.5f; }

static void speed_text(const float *h, char *b)
{
    g8_text_fixed(pend_speed(h), 1, b);
    g8_text_cat(b, "X");
}

static void energy_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, h[1] < 0.25f ? "CALM" : h[1] < 0.6f ? "LIVELY" : "CHAOTIC");
}

/* equal masses and arms: the arms' angular accelerations */
static void deriv(const float *s, float *o)
{
    float d = s[0] - s[1], den = 3.0f - cos_r(2.0f * d), w1 = s[2], w2 = s[3];
    o[0] = w1;
    o[1] = w2;
    o[2] = (-GRAV * 3.0f * sin_r(s[0]) - GRAV * sin_r(s[0] - 2.0f * s[1]) -
            2.0f * sin_r(d) * (w2 * w2 + w1 * w1 * cos_r(d))) / den;
    o[3] = (2.0f * sin_r(d) * (w1 * w1 * 2.0f + GRAV * 2.0f * cos_r(s[0]) + w2 * w2 * cos_r(d))) / den;
}

static void rk4(float *s, float h)
{
    float k1[4], k2[4], k3[4], k4[4], t[4];
    int i;
    deriv(s, k1);
    for (i = 0; i < 4; i++)
        t[i] = s[i] + k1[i] * h * 0.5f;
    deriv(t, k2);
    for (i = 0; i < 4; i++)
        t[i] = s[i] + k2[i] * h * 0.5f;
    deriv(t, k3);
    for (i = 0; i < 4; i++)
        t[i] = s[i] + k3[i] * h;
    deriv(t, k4);
    for (i = 0; i < 4; i++)
        s[i] += (k1[i] + 2.0f * k2[i] + 2.0f * k3[i] + k4[i]) * h / 6.0f;
}

/* the lower bob's angle round the pivot in turns, clockwise from up (hanging straight down at rest) */
static float lower_turns(const float *s)
{
    float a = g8_atan2_turns(sin_r(s[0]) + sin_r(s[1]), -cos_r(s[0]) - cos_r(s[1]));
    return a < 0.0f ? a + 1.0f : a;
}

static void pend_start(const g8_field_ctx *c, pend_state *st)
{
    float a = 0.5f + c->h[1] * 2.4f;
    st->s[0] = a;
    st->s[1] = a + 0.1f + g8_rand01(c->seed, c->id, 31u, 0u) * 0.3f;
    st->s[2] = st->s[3] = 0.0f;
    st->energy = c->h[1];
    st->last = lower_turns(st->s);
    st->started = 1;
}

static float wrap_half(float d) { return d > 0.5f ? d - 1.0f : d < -0.5f ? d + 1.0f : d; }

static void pend_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    pend_state *st = (pend_state *)c->big;
    const uint32_t step = G8_PPQ / PEND_STEPS;
    float h = pend_speed(c->h) * 0.5f / (float)PEND_STEPS / (float)PEND_SUB;
    uint32_t k;
    int i, j;
    if (!st->started || st->energy != c->h[1])
        pend_start(c, st);
    for (k = g8_grid_first(c, step); g8_in_block(c, k * step); k++) {
        float now, d;
        if (k < st->next)
            continue;
        st->next = k + 1u;
        for (j = 0; j < PEND_SUB; j++)
            rk4(st->s, h);
        now = lower_turns(st->s);
        d = wrap_half(now - st->last);
        for (i = 0; i < nm; i++) {
            float a = wrap_half(m[i].angle - st->last);
            if ((d > 0.0f && a > 0.0f && a <= d) || (d < 0.0f && a < 0.0f && a >= d)) {
                float v = 0.3f + (d < 0.0f ? -d : d) * 12.0f + 0.3f * m[i].depth;
                g8_emit(c, m[i].sound, k * step, 0, v < 1.0f ? v : 1.0f, G8_PPQ / 4u);
            }
        }
        st->last = now;
    }
}

const g8_field_type g8_field_pendulum = {
    .name = "PENDULUM", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 360.0f, .h = 360.0f,
    .nhandles = 2, .handle = {{"SPEED", 0.4f, speed_text}, {"ENERGY", 0.6f, energy_text}},
    .schedule = pend_schedule, .state = sizeof(pend_state),
};

/* The arms' angles, for drawing them; 0 if not started */
int g8_pendulum_arms(const void *big, float *a1, float *a2)
{
    const pend_state *st = (const pend_state *)big;
    if (!st || !st->started)
        return 0;
    *a1 = st->s[0];
    *a2 = st->s[1];
    return 1;
}

/* ---------------------------------------------------------------- flock --- */
/* A flock of boids (Reynolds' rules: stay close, don't collide, fly the same way) wheels round inside the field,
 * turning back at its edge. A sound plays when a boid flies into it. Cohesion pulls the flock into a tight swarm that
 * sweeps from sound to sound; low cohesion scatters it. Positions are in field radii from its centre. */

#define FLOCK_STEPS 16u
#define MAX_BOIDS 16
#define FLOCK_MEMBERS 16

typedef struct {
    float x[MAX_BOIDS], y[MAX_BOIDS], vx[MAX_BOIDS], vy[MAX_BOIDS];
    uint16_t inside[FLOCK_MEMBERS];   /* which boids are inside each member's sound, so only arrivals play */
    uint32_t next;
    uint8_t started;
} flock_state;

static int flock_count(const float *h) { return 3 + g8_round(h[0] * (float)(MAX_BOIDS - 3)); }

static void count_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)flock_count(h), b);
    g8_text_cat(b, " BOIDS");
}

static void flock_start(const g8_field_ctx *c, flock_state *st)
{
    int i;
    for (i = 0; i < MAX_BOIDS; i++) {
        float a = g8_rand01(c->seed, c->id, 41u, (uint32_t)i), r = 0.6f * g8_rand01(c->seed, c->id, 43u, (uint32_t)i);
        float h = g8_rand01(c->seed, c->id, 47u, (uint32_t)i);
        st->x[i] = r * g8_cos_turns(a);
        st->y[i] = r * g8_sin_turns(a);
        st->vx[i] = 0.4f * g8_cos_turns(h);
        st->vy[i] = 0.4f * g8_sin_turns(h);
    }
    st->started = 1;
}

static void flock_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    flock_state *st = (flock_state *)c->big;
    const uint32_t step = G8_PPQ / FLOCK_STEPS;
    const float dt = 1.0f / (float)FLOCK_STEPS;
    int n = flock_count(c->h), i, j;
    float coh = c->h[1], radius = c->bw * 0.5f;
    uint32_t k;
    if (!st->started)
        flock_start(c, st);
    if (nm > FLOCK_MEMBERS)
        nm = FLOCK_MEMBERS;
    for (k = g8_grid_first(c, step); g8_in_block(c, k * step); k++) {
        if (k < st->next)
            continue;
        st->next = k + 1u;
        for (i = 0; i < n; i++) {
            float cx = 0, cy = 0, ax = 0, ay = 0, sx = 0, sy = 0, r2, sp, want;
            int near = 0;
            for (j = 0; j < n; j++) {
                float dx, dy, d2;
                if (j == i)
                    continue;
                dx = st->x[j] - st->x[i];
                dy = st->y[j] - st->y[i];
                d2 = dx * dx + dy * dy;
                if (d2 > 0.25f)
                    continue;
                near++;
                cx += dx;
                cy += dy;
                ax += st->vx[j];
                ay += st->vy[j];
                if (d2 < 0.01f) {
                    sx -= dx / (d2 + 1e-4f);
                    sy -= dy / (d2 + 1e-4f);
                }
            }
            if (near) {
                st->vx[i] += cx / (float)near * coh * 1.5f * dt + (ax / (float)near - st->vx[i]) * 0.8f * dt;
                st->vy[i] += cy / (float)near * coh * 1.5f * dt + (ay / (float)near - st->vy[i]) * 0.8f * dt;
            }
            st->vx[i] += sx * 0.004f;
            st->vy[i] += sy * 0.004f;
            r2 = st->x[i] * st->x[i] + st->y[i] * st->y[i];
            if (r2 > 0.7f) {   /* turned back at the edge */
                st->vx[i] -= st->x[i] * (r2 - 0.7f) * 6.0f * dt;
                st->vy[i] -= st->y[i] * (r2 - 0.7f) * 6.0f * dt;
            }
            sp = g8_sqrt(st->vx[i] * st->vx[i] + st->vy[i] * st->vy[i]);
            if (sp <= 0.0f)
                sp = 1.0f;
            want = 0.5f + 0.3f * (1.0f - coh);
            st->vx[i] *= want / sp;
            st->vy[i] *= want / sp;
        }
        for (i = 0; i < n; i++) {
            st->x[i] += st->vx[i] * dt;
            st->y[i] += st->vy[i] * dt;
        }
        for (i = 0; i < nm; i++) {
            int q = m[i].sound < FLOCK_MEMBERS ? m[i].sound : FLOCK_MEMBERS - 1;
            float mx = m[i].lx / radius, my = m[i].ly / radius, rr = (m[i].r + 6.0f) / radius;
            uint16_t now = 0;
            for (j = 0; j < n; j++) {
                float dx = st->x[j] - mx, dy = st->y[j] - my;
                if (dx * dx + dy * dy < rr * rr) {
                    now |= (uint16_t)(1u << j);
                    if (!(st->inside[q] & (1u << j)))
                        g8_emit(c, m[i].sound, k * step, 0, 0.4f + 0.5f * m[i].depth, G8_PPQ / 4u);
                }
            }
            st->inside[q] = now;
        }
    }
}

const g8_field_type g8_field_flock = {
    .name = "FLOCK", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 400.0f, .h = 400.0f,
    .nhandles = 2, .handle = {{"BOIDS", 0.4f, count_text}, {"COHESION", 0.5f, 0}},
    .schedule = flock_schedule, .state = sizeof(flock_state),
};

/* The boids, for drawing them: how many, and their places in field radii; 0 if not started */
int g8_flock_boids(const void *big, const float *h, const float **x, const float **y)
{
    const flock_state *st = (const flock_state *)big;
    if (!st || !st->started)
        return 0;
    *x = st->x;
    *y = st->y;
    return flock_count(h);
}
