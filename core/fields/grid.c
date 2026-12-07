/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* grid: Conway's Life on cells 24 world units across, wrapping at the edges,
 * with a few seeded births each generation so it never dies out. A sound
 * plays when the cell under it is born. As Gener8's
 * src/core/fields/generators.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "visuals.h"
#include "rand.h"

#define CELL 24.0f
#define MAX_SIDE 16

typedef struct {
    uint8_t cols, rows;              /* 0: not started */
    uint16_t cells[MAX_SIDE];        /* a row each, a bit a column */
    uint16_t born[MAX_SIDE];
    uint32_t gen;                    /* the last generation worked out, + 1 */
} grid_state;

static const float RATES[4] = {0.5f, 1.0f, 2.0f, 4.0f};   /* generations a beat */

static int dim(float size, int least)
{
    int n = (int)(size / CELL);
    return n < least ? least : n > MAX_SIDE ? MAX_SIDE : n;
}

static int cell(const uint16_t *rows, int c, int r) { return (rows[r] >> c) & 1; }

static void rate_text(const float *h, char *b)
{
    float r = RATES[g8_pick(h[0], 4)];
    g8_text_fixed(r, r < 1.0f ? 1 : 0, b);
    g8_text_cat(b, " GEN/BEAT");
}

/* fits the cells to the field's size, keeping those that still fit */
static void fit(const g8_field_ctx *c, grid_state *st)
{
    int cols = dim(c->bw, 2), rows = dim(c->bh, 2), r, k;
    if (st->cols == cols && st->rows == rows)
        return;
    if (!st->cols) {   /* new: seeded at random, three in ten alive */
        for (k = 0; k < cols * rows; k++)
            if (g8_rand01(c->seed, c->id, 1u, (uint32_t)k) < 0.3f)
                st->cells[k / cols] |= (uint16_t)(1u << (k % cols));
    } else {
        for (r = 0; r < MAX_SIDE; r++)
            st->cells[r] = r < rows ? (uint16_t)(st->cells[r] & ((1u << cols) - 1u)) : 0u;
    }
    for (r = 0; r < MAX_SIDE; r++)
        st->born[r] = 0;
    st->cols = (uint8_t)cols;
    st->rows = (uint8_t)rows;
}

static void life(const g8_field_ctx *c, grid_state *st, uint32_t g)
{
    int cols = st->cols, rows = st->rows, r, col, j, births;
    uint16_t next[MAX_SIDE] = {0};
    for (r = 0; r < rows; r++)
        for (col = 0; col < cols; col++) {
            int n = 0, dr, dc, alive;
            for (dr = -1; dr <= 1; dr++)
                for (dc = -1; dc <= 1; dc++)
                    if (dr || dc)
                        n += cell(st->cells, (col + dc + cols) % cols, (r + dr + rows) % rows);
            alive = cell(st->cells, col, r) ? n == 2 || n == 3 : n == 3;
            if (alive)
                next[r] |= (uint16_t)(1u << col);
        }
    for (r = 0; r < rows; r++)
        st->born[r] = (uint16_t)(next[r] & ~st->cells[r]);
    births = g8_round(c->h[1] * (float)(cols * rows) * 0.04f);
    for (j = 0; j < births; j++) {
        int i = (int)(g8_rand01(c->seed, c->id, 2u, g * 64u + (uint32_t)j) * (float)(cols * rows));
        uint16_t b = (uint16_t)(1u << (i % cols));
        if (!(next[i / cols] & b)) {
            next[i / cols] |= b;
            st->born[i / cols] |= b;
        }
    }
    for (r = 0; r < MAX_SIDE; r++)
        st->cells[r] = next[r];
    st->gen = g + 1u;
}

static void schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    grid_state *st = (grid_state *)c->big;
    uint32_t gen_t = (uint32_t)((float)G8_PPQ / RATES[g8_pick(c->h[0], 4)]), g;
    int i;
    fit(c, st);
    for (g = g8_grid_first(c, gen_t); g8_in_block(c, g * gen_t); g++) {
        life(c, st, g);
        for (i = 0; i < nm; i++) {
            int col = (int)((m[i].lx / c->w + 0.5f) * (float)st->cols), row = (int)((0.5f - m[i].ly / c->hh) * (float)st->rows);
            col = col < 0 ? 0 : col >= st->cols ? st->cols - 1 : col;
            row = row < 0 ? 0 : row >= st->rows ? st->rows - 1 : row;
            if (cell(st->born, col, row))
                g8_emit(c, m[i].sound, g * gen_t, 0, 0.4f + 0.6f * m[i].depth, gen_t * 9u / 10u);
        }
    }
}

const g8_field_type g8_field_grid = {
    .name = "GRID", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_RECT, .w = 240.0f, .h = 168.0f,
    .nhandles = 2, .handle = {{"RATE", 0.33f, rate_text}, {"ENTROPY", 0.25f, 0}},
    .schedule = schedule, .state = sizeof(grid_state),
};

/* The cells, for drawing them: columns, rows, and a row each; 0 if not started */
int g8_grid_cells(const void *big, int *cols, const uint16_t **rows)
{
    const grid_state *st = (const grid_state *)big;
    if (!st || !st->cols)
        return 0;
    *cols = st->cols;
    *rows = st->cells;
    return st->rows;
}
