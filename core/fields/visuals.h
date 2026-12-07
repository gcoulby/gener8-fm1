/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* What the generators that simulate or unfold show of themselves, read from their own state (ctx big) for drawing.
 * The render writes that state while the screen reads it, so what is drawn may be a block old. */
#ifndef G8_FIELDS_VISUALS_H
#define G8_FIELDS_VISUALS_H

#include <stdint.h>

#include "field.h"

/* the generators that have something to show */
extern const g8_field_type g8_field_turing, g8_field_grid, g8_field_automaton, g8_field_pendulum, g8_field_flock,
    g8_field_plinko;

/* each returns 0 if the field has not started */
int g8_turing_reg(const void *big, const float *h, uint32_t *reg);                    /* its length */
int g8_grid_cells(const void *big, int *cols, const uint16_t **rows);                 /* rows; a bit a column */
int g8_automaton_rows(const void *big, int *cols, const uint32_t **rows);             /* rows, oldest first */
int g8_pendulum_arms(const void *big, float *a1, float *a2);                          /* radians from down */
int g8_flock_boids(const void *big, const float *h, const float **x, const float **y);   /* field radii */
int g8_plinko_balls(const void *big, float *xy, int most);                            /* world units */

#endif
