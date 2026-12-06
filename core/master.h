/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The master canvas: where instruments are placed and played. An instrument is
 * a page (page.h) with a place on the master: its own canvas of fields and up
 * to four sounds makes its sound in isolation, and the master pans it by where
 * it sits, sets its level by its size, moves it by its motion, and runs its own
 * fields on whichever instruments are inside them: master generators play
 * them, master transformers thin those notes, master inserts colour them and
 * master buses take their sends. Ripples on the master are how instruments
 * play each other: the loudest note an instrument makes in a block sends a
 * ripple out from its place, and an instrument it reaches plays (each of its
 * sounds that no generator of its own drives), unless a master generator
 * drives it, as a driven sound does not listen within a page.
 *
 * All instruments share one voice pool, so the voice cap holds across the
 * whole canvas, one set of buses (reverb, chorus, delay), and one tempo, key
 * and seed (each instrument's choices offset from the seed by its number). */
#ifndef G8_MASTER_INCLUDED
#define G8_MASTER_INCLUDED

#include <stdint.h>

#include "page.h"
#include "ripple.h"

#define G8_INSTRUMENTS 16
#define G8_MASTER_FIELDS 8
#define G8_MASTER_RIPPLES 16
#define G8_MASTER_VOICES 16

/* The master canvas is four pages' area: 1600 x 960 world units centred on 0, 0 */
#define G8_MASTER_W 1600.0f
#define G8_MASTER_H 960.0f

/* An instrument's place on the master canvas */
typedef struct {
    float x, y;
    float size;                    /* its level, as a sound's size: 48 plays at 0 dB */
    float reach;                   /* its ripples' reach, x its size */
    g8_motion mot;
    uint8_t id;                    /* stable: its motion's random stream */
    uint8_t rsv[3];
} g8_place;

typedef struct {
    uint32_t seed;
    float tempo;
    uint8_t root, scale;
    uint8_t rsv[2];
    g8_field field[G8_MASTER_FIELDS];   /* layer order, lowest first */
    g8_place place[G8_INSTRUMENTS];
    g8_patch inst[G8_INSTRUMENTS];      /* each instrument's own canvas; one with no sound is an empty slot */
} g8_master_patch;

/* Each instrument's state on the master, in the render */
typedef struct {
    float gl, gr;                  /* the gains reached at the end of the last block */
    float send[G8_NBUS], send_prev[G8_NBUS];
    uint8_t driven;                /* inside a master generator: it does not listen to master ripples */
    uint8_t answered;
    uint8_t ntrans, nins;
    int8_t trans[G8_MASTER_FIELDS];
    float tdepth[G8_MASTER_FIELDS];
    int8_t ins[G8_MASTER_FIELDS];
    float idepth[G8_MASTER_FIELDS];
    uint32_t last_ripple;
} g8_inst_rt;

typedef struct {
    g8_master_patch *mp;
    float sr;
    struct g8_work *work;          /* the big buffers and the buses (fx.h) */
    uint32_t sample;               /* at the start of the next block */
    uint32_t tick;
    float tfrac;
    uint8_t running;
    /* the block in progress */
    uint32_t s0, t0, n;
    float f0, tps, len;
    g8_pool pool;
    g8_page page[G8_INSTRUMENTS];
    g8_inst_rt irt[G8_INSTRUMENTS];
    g8_pose fpose[G8_MASTER_FIELDS], ipose[G8_INSTRUMENTS];
    int8_t fstate_type[G8_MASTER_FIELDS];
    int32_t fstate[G8_MASTER_FIELDS][G8_INSTRUMENTS];
    float ins_state[G8_INSTRUMENTS][G8_MASTER_FIELDS][G8_INSERT_STATE];
    g8_ripple rip[G8_MASTER_RIPPLES];
    uint32_t hits[G8_INSTRUMENTS];  /* the master's hits each instrument has taken, for the screen */
    float l[G8_BLOCK_MAX], r[G8_BLOCK_MAX];
} g8_master;

/* An empty canvas: no fields, no instruments, Gener8's defaults for the rest */
void g8_master_clear(g8_master_patch *mp);
/* A field of a type (index in the registry) in master slot i; 0 if the type is not known */
g8_field *g8_master_field(g8_master_patch *mp, int i, int type, float x, float y);
/* Instrument i made new at x, y on the master: its canvas cleared but for an XY map (pitch up, pan across) */
g8_patch *g8_inst_new(g8_master_patch *mp, int i, float x, float y);
/* Whether instrument i has a sound */
int g8_inst_live(const g8_master_patch *mp, int i);
/* The canvas a first start plays: the first preset */
void g8_master_patch_default(g8_master_patch *mp);

/* work: the big buffers, never 0 */
void g8_master_init(g8_master *m, g8_master_patch *mp, float sr, struct g8_work *work);
/* Writes n samples (n <= G8_BLOCK_MAX) of stereo, in -1..1 */
void g8_master_render(g8_master *m, float *l, float *r, uint32_t n);
void g8_master_silence(g8_master *m);
/* Stops everything playing and forgets every field's state: for a canvas about to be replaced */
void g8_master_stop(g8_master *m);
/* Forgets master field i's state: for a field whose type is about to change */
void g8_master_stop_field(g8_master *m, int i);

#endif
