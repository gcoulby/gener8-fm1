/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The effects and the engine's big work buffers.
 *
 * Inserts colour one sound at a time (a filter), or on the master one
 * instrument at a time: their state is small and lives with the page or the
 * master. Buses are shared sends: every sound or instrument inside a bus field
 * sends to it, as much as its depth, and the bus's output (wet only) joins the
 * mix. There is one bus of each kind for the whole canvas, because their
 * delay lines are big: a reverb and a shimmer share the space bus, and the
 * fields that feed a bus set it, the master's first, then in layer order, the
 * first to set a value keeping it for that block.
 *
 * g8_work holds everything big (the bus lines, each sound's scratch buffers):
 * the firmware puts it in the platform's pool of RAM, the host tests in plain
 * memory. Zeroed memory is a valid starting state; g8_work_init sets the rest. */
#ifndef G8_FX_H
#define G8_FX_H

#include <stdint.h>

#include "page.h"

/* the space bus's parameters */
enum { G8_SPACE_SIZE, G8_SPACE_DAMP, G8_SPACE_SHIMMER };
/* the chorus's */
enum { G8_CHORUS_RATE, G8_CHORUS_DEPTH };
/* the delay's: time in beats, feedback 0..1 */
enum { G8_DELAY_BEATS, G8_DELAY_FEEDBACK };

/* the reverb: an 8-line feedback delay network, as Gener8's src/core/dsp/reverb.ts */
#define G8_FDN_N 8
#define G8_FDN_SIZE 4096
#define G8_FDN_PRE 1323                 /* 30 ms pre-delay at 44.1 kHz */
#define G8_OCT_SIZE 2048                /* the shimmer's octave-up window line */
#define G8_DIFF_LEN 1785                /* the input diffusers' lines, all eight */

typedef struct {
    float line[G8_FDN_N][G8_FDN_SIZE];
    float pre[2 * G8_FDN_PRE];
    float diff[G8_DIFF_LEN];
    uint16_t diff_i[8];
    float lp[G8_FDN_N], g[G8_FDN_N], mph[G8_FDN_N];
    uint32_t w, pw;
    float hpl, hpr, damp, k_size;
    /* the shimmer: the space's own output an octave up, fed back in one block late */
    float oct[2][G8_OCT_SIZE];
    float oct_d;
    uint32_t oct_w;
    float fb[2][G8_BLOCK_MAX];
    float shp[2];
} g8_space;

#define G8_CHORUS_SIZE 1024
typedef struct {
    float bl[G8_CHORUS_SIZE], br[G8_CHORUS_SIZE];
    uint32_t w;
    float ph;
} g8_chorus;

/* the tape delay keeps its lines at a third of the sample rate, 16 bits: about 1.67 s at 44.1 kHz */
#define G8_DELAY_DEC 3
#define G8_DELAY_SIZE 24576
typedef struct {
    int16_t bl[G8_DELAY_SIZE], br[G8_DELAY_SIZE];
    uint32_t w;                          /* samples written, full rate */
    float cur;                           /* the head's distance now, full-rate samples: it glides to a new time */
    float lpl, lpr, hpl, hpr, wow, flut;
    float in_l, in_r, acc_l, acc_r;      /* the input's anti-alias filter and the sum of the samples to keep */
} g8_delay;

typedef struct g8_work {
    float sb[G8_PAGE_SOUNDS][2][G8_BLOCK_MAX];   /* each sound's own two channels, in the block being made */
    g8_pose fpose[G8_PAGE_FIELDS];               /* and where its page's objects are in it (pages are made one by */
    g8_pose spose[G8_PAGE_SOUNDS];               /* one, so they share these) */
    float bus[G8_NBUS][2][G8_BLOCK_MAX];         /* the sends to each bus */
    float bp[G8_NBUS][G8_BUS_PARAMS];            /* each bus's parameters, set by its fields this block */
    uint8_t have[G8_NBUS][G8_BUS_PARAMS];        /* which are set */
    uint8_t sent[G8_NBUS];                       /* something was sent this block */
    uint32_t idle[G8_NBUS];                      /* blocks since anything was: the tail plays out, then it rests */
    g8_space space;
    g8_chorus chorus;
    g8_delay delay;
} g8_work;

void g8_work_init(g8_work *w);
/* Runs the buses on what was sent to them this block and adds their output to l and r; clears the sends. */
void g8_fx_run(g8_work *w, float *l, float *r, uint32_t n, float sr, float tempo);
/* Silences every bus's tail */
void g8_fx_silence(g8_work *w);

#endif
