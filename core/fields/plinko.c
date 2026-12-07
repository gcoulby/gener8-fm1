/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* plinko: the sounds inside are the pegs of a plinko board. Every so often a
 * ball drops in near the top centre, falls, and bounces off whatever sounds
 * are in its way; each one it hits plays, harder the faster the ball is
 * going. Moving the sounds rearranges the board. With snap, hits land on the
 * next step of a grid instead of when they happen. Plain arithmetic in the
 * field's own coordinates (y up), stepped once a block with substeps for fast
 * balls, so it plays the same every time. As Gener8's
 * src/core/fields/plinko.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "visuals.h"
#include "g8math.h"
#include "rand.h"

#define BALL 4.0f         /* radius, world units */
#define MAX_BALLS 12
#define BOUNCE 0.55f
#define GRAVITY 0.5f      /* field heights a beat squared: a ball falls the board in about two beats */
#define MAX_SPEED 2.0f    /* field heights a beat */

static const float DROP_BEATS[5] = {0.5f, 1.0f, 2.0f, 4.0f, 8.0f};
static const char *const DROP_TEXT[5] = {"1/8", "1/4", "1/2", "1 BAR", "2 BARS"};
static const uint16_t SNAP_TICKS[4] = {0, 120, 240, 480};
static const char *const SNAP_TEXT[4] = {"FREE", "1/32", "1/16", "1/8"};

typedef struct {
    float x, y, vx, vy, age;   /* age in beats */
    uint32_t last_tick;        /* when it last hit a sound, and which (-1: none), so resting contact does not */
    int8_t last;               /* machine-gun it */
} ball;

typedef struct {
    ball b[MAX_BALLS];
    uint8_t n;
    uint8_t started;
    uint32_t next;             /* the next drop */
} plinko_state;

static void drop_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, DROP_TEXT[g8_pick(h[0], 5)]);
}

static void snap_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, SNAP_TEXT[g8_pick(h[1], 4)]);
}

static void schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    plinko_state *st = (plinko_state *)c->big;
    float w = c->w, h = c->hh, dt = c->len / (float)G8_PPQ, g = GRAVITY * h, vmax = MAX_SPEED * h;
    uint32_t period = (uint32_t)(DROP_BEATS[g8_pick(c->h[0], 5)] * (float)G8_PPQ), snap = SNAP_TICKS[g8_pick(c->h[1], 4)];
    uint32_t k;
    int bi, i, j, kept = 0;
    if (!st->started) {
        st->started = 1;
        st->next = 0;
    }
    for (k = g8_grid_first(c, period); g8_in_block(c, k * period); k++) {
        ball *b;
        if (k < st->next)
            continue;
        st->next = k + 1u;
        if (st->n >= MAX_BALLS) {   /* the oldest makes way */
            for (i = 1; i < st->n; i++)
                st->b[i - 1] = st->b[i];
            st->n--;
        }
        b = &st->b[st->n++];
        b->x = (g8_rand01(c->seed, c->id, 7u, k * 2u) * 2.0f - 1.0f) * 0.15f * w;
        b->y = h * 0.5f - BALL;
        b->vx = (g8_rand01(c->seed, c->id, 7u, k * 2u + 1u) * 2.0f - 1.0f) * 0.05f * h;
        b->vy = 0.0f;
        b->age = 0.0f;
        b->last = -1;
        b->last_tick = 0;
    }
    for (bi = 0; bi < st->n; bi++) {
        ball *b = &st->b[bi];
        float speed = g8_sqrt(b->vx * b->vx + b->vy * b->vy) * dt * 0.5f;
        int n = speed > 1.0f ? (int)speed + (speed > (float)(int)speed) : 1;
        float sdt = dt / (float)n;
        for (j = 0; j < n; j++) {
            float sp, frac = c->f0 + (float)(j + 1) / (float)n * c->len;
            uint32_t tick = c->t0;
            b->vy -= g * sdt;
            sp = g8_sqrt(b->vx * b->vx + b->vy * b->vy);
            if (sp > vmax) {
                b->vx *= vmax / sp;
                b->vy *= vmax / sp;
            }
            b->x += b->vx * sdt;
            b->y += b->vy * sdt;
            b->age += sdt;
            if (b->x < -w * 0.5f + BALL || b->x > w * 0.5f - BALL) {
                b->x = b->x < 0.0f ? -w * 0.5f + BALL : w * 0.5f - BALL;
                b->vx = -b->vx * BOUNCE;
            }
            g8_tick_norm(&tick, &frac);
            for (i = 0; i < nm; i++) {
                float dx = b->x - m[i].lx, dy = b->y - m[i].ly, rr = m[i].r + BALL, d2 = dx * dx + dy * dy, d, nx, ny, vn;
                if (d2 >= rr * rr)
                    continue;
                d = g8_sqrt(d2);
                if (d <= 0.0f)
                    d = 1e-6f;
                nx = dx / d;
                ny = dy / d;
                vn = b->vx * nx + b->vy * ny;
                b->x = m[i].lx + nx * rr;
                b->y = m[i].ly + ny * rr;
                if (vn >= 0.0f)
                    continue;
                b->vx -= (1.0f + BOUNCE) * vn * nx;
                b->vy -= (1.0f + BOUNCE) * vn * ny;
                b->vx += (g8_rand01(c->seed, c->id, 9u, tick * 16u + (uint32_t)bi) - 0.5f) * 0.04f * h;
                if (-vn < 0.08f * h || (b->last == m[i].sound && tick - b->last_tick < G8_PPQ / 8u))
                    continue;
                b->last = m[i].sound;
                b->last_tick = tick;
                {
                    float vel = 0.2f + (-vn / h) * 0.8f;
                    uint32_t at = tick;
                    float af = frac;
                    if (snap) {   /* on to the next step of the grid */
                        uint32_t q = at / snap;
                        if (q * snap < at || af > 0.0f)
                            q++;
                        at = q * snap;
                        af = 0.0f;
                    }
                    g8_emit_f(c, m[i].sound, at, af, 0, vel < 1.0f ? vel : 1.0f, (float)(G8_PPQ / 2u));
                }
            }
        }
    }
    for (bi = 0; bi < st->n; bi++)   /* off the bottom, or too old */
        if (st->b[bi].y > -h * 0.5f - BALL * 2.0f && st->b[bi].age < 32.0f)
            st->b[kept++] = st->b[bi];
    st->n = (uint8_t)kept;
}

const g8_field_type g8_field_plinko = {
    .name = "PLINKO", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_RECT, .w = 240.0f, .h = 300.0f,
    .nhandles = 2, .handle = {{"DROP", 0.5f, drop_text}, {"SNAP", 0.0f, snap_text}},
    .schedule = schedule, .state = sizeof(plinko_state),
};

/* The balls, for drawing them: how many, and each one's place from the field's centre */
int g8_plinko_balls(const void *big, float *xy, int most)
{
    const plinko_state *st = (const plinko_state *)big;
    int i;
    if (!st)
        return 0;
    for (i = 0; i < st->n && i < most; i++) {
        xy[2 * i] = st->b[i].x;
        xy[2 * i + 1] = st->b[i].y;
    }
    return i;
}
