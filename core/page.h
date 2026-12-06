/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* A page: one Gener8 zone. Fields and sounds placed on a bounded canvas, run
 * once a block in Gener8's order: placement (maps), membership, generators,
 * ripple arrivals, transformers, then the voices. Every note sends a ripple out
 * from its sound; a ripple that reaches a sound no generator drives plays it.
 *
 * The patch (g8_patch) is what is edited and saved: a writer may change
 * positions, sizes and values at any time, one float at a time. The rest of
 * g8_page belongs to the render.
 *
 * Coordinates are Gener8's world units, y up: the default page is 800 x 480
 * centred on 0, 0. Time: an integer sample counter, and musical time in ticks
 * (960 a beat) as a whole count and a fraction. Patterns and choices come from
 * the counter-based random hash, so a patch plays the same every time. */
#ifndef G8_PAGE_INCLUDED
#define G8_PAGE_INCLUDED

#include <stdint.h>

#include "field.h"
#include "ripple.h"
#include "sound.h"

#define G8_PAGE_FIELDS 6
#define G8_PAGE_SOUNDS 6
#define G8_RIPPLES 16
#define G8_EVENTS 48
#define G8_BLOCK_MAX 256u
#define G8_VOICES 12

#define G8_PAGE_W 800.0f
#define G8_PAGE_H 480.0f

/* Gener8's ripple and placement constants (src/core/constants.ts) */
#define G8_RIPPLE_SPEED 240.0f     /* world units a beat */
#define G8_MAX_CHAIN 4
#define G8_REFRACTORY_BEATS 0.25f
#define G8_RIPPLE_REACH 6.0f       /* x the sound's size */
#define G8_UNITY_SIZE 48.0f        /* a sound this size plays at 0 dB */
#define G8_Y0_MIDI 60
#define G8_MIDI_MIN 24.0f
#define G8_MIDI_MAX 96.0f

typedef struct {
    int8_t type;                   /* index in g8_field_types, -1 for an empty slot */
    uint8_t id;                    /* stable: its random stream */
    uint8_t axis_to[2];            /* a map's targets, G8_TO_* */
    float x, y, w, h;              /* centre and size; a circle's diameter is w */
    float hnd[G8_MAX_HANDLES];     /* handles, 0..1 */
    float axis_min[2], axis_max[2];
} g8_field;

typedef struct {
    int8_t type;                   /* index in g8_sound_types, -1 for an empty slot */
    uint8_t id;
    uint8_t rsv[2];
    float x, y, size;              /* centre and diameter */
    float reach;                   /* its ripples' reach, x its size, unless a map sets it */
    float u[G8_MAX_PARAMS];        /* parameters as knob positions, 0..1 */
} g8_sound;

typedef struct {
    uint32_t seed;
    float tempo;                   /* beats a minute */
    uint8_t root;                  /* key: 0 = C */
    uint8_t scale;                 /* index in g8_scales */
    uint8_t rsv[2];
    g8_field field[G8_PAGE_FIELDS];   /* layer order, lowest first */
    g8_sound sound[G8_PAGE_SOUNDS];
} g8_patch;


/* Each sound's state in the render */
typedef struct {
    float coef[G8_SOUND_COEFS];
    float pitch, pan, gain, reach;  /* placement */
    int32_t root_index;             /* its own note, as a scale index */
    float gl, gr;                   /* the pan gains reached at the end of the last block */
    uint32_t last_ripple;           /* sample of the last ripple it answered */
    uint8_t answered;               /* it has answered one */
    uint8_t driven;                 /* inside a generator: it does not listen to ripples */
    uint8_t ntrans;
    int8_t trans[G8_PAGE_FIELDS];   /* transformers it is inside, layer order */
    float tdepth[G8_PAGE_FIELDS];
} g8_sound_rt;

/* A kick: a ripple from another page reached this one */
typedef struct {
    uint32_t at;
    float vel;
    uint8_t chain;
} g8_kick;

#define G8_KICKS 4

typedef struct g8_page {
    g8_patch *patch;
    float sr;
    g8_pool *pool;                 /* its own, or one shared by several pages */
    int8_t base;                   /* its sounds' owner numbers in the pool start here */
    uint8_t listen;                /* its generators step on kicks, not on the clock */
    uint32_t steps;                /* steps kicks have fired */
    g8_kick kick[G8_KICKS];
    uint8_t nkick;
    /* the loudest note it started in the last block, for a ripple beyond the page */
    uint8_t out;
    uint8_t out_chain;
    uint32_t out_at;
    float out_vel;
    uint32_t sample;               /* at the start of the next block */
    uint32_t tick;                 /* musical time at the start of the next block */
    float tfrac;
    uint8_t running;               /* generators run; ripples and keys play either way */
    g8_pool own_pool;
    g8_sound_rt srt[G8_PAGE_SOUNDS];
    g8_ripple rip[G8_RIPPLES];
    g8_event ev[G8_EVENTS];
    uint16_t ev_off[G8_EVENTS];
    int nev;
    uint32_t notes[G8_PAGE_SOUNDS];   /* notes each sound has started, for the screen */
    float last_vel[G8_PAGE_SOUNDS];
    /* the block in progress */
    float kick_vel;                /* a kick's strength while its step runs */
    uint8_t kick_chain;
    uint32_t s0, t0;
    float f0, tps, len;
    float tmp[G8_BLOCK_MAX];
    /* each note as it starts (tests log them), or 0 */
    void (*on_note)(void *ctx, int sound, uint32_t sample, float pitch, float vel, int chain);
    void *on_note_ctx;
} g8_page;

void g8_patch_default(g8_patch *p);
/* A starting page: 0 the default, 1 low and slow, 2 high bells, 3 a second low page */
void g8_patch_preset(g8_patch *p, int which);
void g8_page_init(g8_page *pg, g8_patch *p, float sr, int voices);
/* A page whose voices come from a pool shared with other pages: its sounds are owners base .. base + 5 */
void g8_page_init_shared(g8_page *pg, g8_patch *p, float sr, g8_pool *pool, int base);
/* Writes n samples (n <= G8_BLOCK_MAX) of stereo, in -1..1: the mix, through the master level and soft clip. */
void g8_page_render(g8_page *pg, float *l, float *r, uint32_t n);
/* Writes the mix alone, to be summed with other pages' and then g8_master_out. */
void g8_page_mix(g8_page *pg, float *l, float *r, uint32_t n);
/* The master level and a gentle soft clip above 0.6, in place */
void g8_master_out(float *l, float *r, uint32_t n);
/* A ripple from beyond the page reached it at sample `at` (in the next block) with strength vel */
void g8_page_kick(g8_page *pg, uint32_t at, float vel, int chain);
/* A held note on a sound, from a key: starts with the next block and sends a ripple. */
void g8_page_key_on(g8_page *pg, int sound, float note, float vel);
void g8_page_key_off(g8_page *pg, int sound, float note);
void g8_page_silence(g8_page *pg);
/* A page switched off: its clock keeps time for n samples, its voices stop, nothing plays */
void g8_page_idle(g8_page *pg, uint32_t n);
int g8_page_voices(const g8_page *pg);
/* How far a ripple has spread, in world units, `samples` after it left */
float g8_page_ripple_radius(const g8_page *pg, uint32_t samples);
/* A field's depth at a point: 1 at the centre, 0 at the edge, below 0 outside */
float g8_field_depth(const g8_field *f, int shape, float px, float py);

#endif
