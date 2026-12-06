/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The master canvas: the second level. Each page is a shape placed on it, and
 * the same ripple engine runs between pages as within them. Every block a page
 * plays a note, the loudest of them sends a ripple out from the page's place,
 * with the page's reach. A ripple that reaches a listening page fires one step
 * of its generators, softer the further it travelled. A running page follows
 * the clock and does not listen, as a driven sound does not in a page.
 *
 * All pages share one voice pool, so the voice cap holds across the whole
 * instrument, one set of buses (reverb, chorus, delay), and one tempo, key and
 * seed. */
#ifndef G8_MASTER_H
#define G8_MASTER_H

#include <stdint.h>

#include "page.h"
#include "ripple.h"

#define G8_PAGES 4
#define G8_MASTER_RIPPLES 12
#define G8_MASTER_VOICES 16

enum { G8_SLOT_OFF, G8_SLOT_RUN, G8_SLOT_LISTEN, G8_NSLOT_MODES };

/* A page's place on the master canvas */
typedef struct {
    float x, y;                    /* world units, the canvas 800 x 480 as a page's */
    float reach;                   /* how far its ripples spread, world units */
    uint8_t mode;                  /* G8_SLOT_* */
    uint8_t rsv[3];
} g8_slot;

typedef struct {
    uint32_t seed;
    float tempo;
    uint8_t root, scale;
    uint8_t rsv[2];
    g8_slot slot[G8_PAGES];
    g8_patch page[G8_PAGES];
} g8_master_patch;

typedef struct {
    g8_master_patch *mp;
    float sr;
    struct g8_work *work;          /* the big buffers and the buses (fx.h) */
    uint32_t sample;
    uint8_t running;
    g8_pool pool;
    g8_page page[G8_PAGES];
    g8_ripple rip[G8_MASTER_RIPPLES];
    uint32_t last_kick[G8_PAGES];
    uint8_t kicked[G8_PAGES];      /* it has answered a ripple: last_kick holds */
    uint32_t kicks[G8_PAGES];      /* kicks each page has taken, for the screen */
    float kick_vel[G8_PAGES];
    float l[G8_BLOCK_MAX], r[G8_BLOCK_MAX];
} g8_master;

/* The canvas a first start plays: the first preset running on page 1, the others ready and switched off */
void g8_master_patch_default(g8_master_patch *mp);
/* work: the big buffers, never 0 */
void g8_master_init(g8_master *m, g8_master_patch *mp, float sr, struct g8_work *work);
/* Writes n samples (n <= G8_BLOCK_MAX) of stereo, in -1..1 */
void g8_master_render(g8_master *m, float *l, float *r, uint32_t n);
void g8_master_silence(g8_master *m);

#endif
