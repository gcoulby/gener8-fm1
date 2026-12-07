/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* A page: one instrument's own canvas. Fields and sounds placed on a bounded
 * canvas, run once a block in Gener8's order: motion, placement (maps),
 * membership, generators, ripple arrivals, hits from the master, transformers,
 * the voices, then each sound through its inserts. Every note of an event sound
 * sends a ripple out from it; a ripple that reaches a sound no generator drives
 * plays it (a sustained sound: accents it). What a page makes is its
 * instrument's sound alone: the master canvas (master.h) places it, plays it
 * from outside, and adds its own effects.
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

#include <stddef.h>
#include <stdint.h>

#include "field.h"
#include "motion.h"
#include "ripple.h"
#include "sound.h"

#define G8_PAGE_FIELDS 6
#define G8_PAGE_SOUNDS 4
#define G8_RIPPLES 8
#define G8_HITS 4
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
    g8_motion mot;
} g8_field;

/* A sequencer's steps live where a map keeps its axes' ranges, which it has none of: G8_STEPS bytes */
typedef char g8_steps_fit[offsetof(g8_field, axis_max) == offsetof(g8_field, axis_min) + 2 * sizeof(float) &&
                                  G8_STEPS <= 4 * sizeof(float) ? 1 : -1];
static inline int8_t *g8_field_steps(g8_field *f) { return (int8_t *)(void *)f->axis_min; }
static inline const int8_t *g8_field_steps_c(const g8_field *f) { return (const int8_t *)(const void *)f->axis_min; }

typedef struct {
    int8_t type;                   /* index in g8_sound_types, -1 for an empty slot */
    uint8_t id;
    uint8_t rsv[2];
    float x, y, size;              /* centre and diameter */
    float reach;                   /* its ripples' reach, x its size, unless a map sets it */
    float u[G8_MAX_PARAMS];        /* parameters as knob positions, 0..1 */
    g8_motion mot;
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


/* Where an object is in this block, its motion applied: centre, and size (a sound's diameter in w) */
typedef struct {
    float x, y, w, h;
} g8_pose;

/* Each sound's state in the render */
typedef struct {
    float coef[G8_SOUND_COEFS];
    g8_mod mod;                     /* a sustained sound's pitch and chord */
    float pitch, pan, gain, reach;  /* placement */
    int32_t root_index;             /* its own note, as a scale index */
    float gl, gr;                   /* the pan gains reached at the end of the last block */
    float last_note;                /* the last note it started, for a glide from it; 0 for none yet */
    uint32_t last_ripple;           /* sample of the last ripple it answered */
    uint8_t answered;               /* it has answered one */
    uint8_t driven;                 /* inside a generator: it does not listen to ripples */
    uint8_t ntrans;
    int8_t trans[G8_PAGE_FIELDS];   /* transformers it is inside, layer order */
    float tdepth[G8_PAGE_FIELDS];
    uint8_t nins;
    int8_t ins[G8_PAGE_FIELDS];     /* inserts it is inside, layer order */
    float idepth[G8_PAGE_FIELDS];
    float send[G8_NBUS];            /* how much it sends to each bus, this block and the last */
    float send_prev[G8_NBUS];
    /* a sustained sound's voice: its type (-1 none yet) and level, which fades in as its page plays and out
     * when it stops */
    int8_t sus_type;
    float sus_level, sus_prev;
} g8_sound_rt;

/* A hit: the master plays the whole instrument, every sound at its own note and `degree` scale steps above it */
typedef struct {
    uint32_t tick;                 /* when, in the next block */
    float tfrac;
    int32_t degree;
    float vel;
    uint32_t dur;                  /* samples */
    uint8_t chain;
    uint8_t ripple;                /* from a ripple: the sounds a generator drives do not answer it */
    uint8_t rsv[2];
} g8_hit;

struct g8_work;

typedef struct g8_page {
    g8_patch *patch;
    float sr;
    struct g8_work *work;          /* the big buffers and the buses, shared by all pages */
    g8_pool *pool;                 /* voices, shared by all pages */
    int8_t base;                   /* its sounds' owner numbers in the pool start here */
    uint8_t nhit;
    g8_hit hit[G8_HITS];
    /* the loudest note it started in the last block, for a ripple on the master */
    uint8_t out;
    uint8_t out_chain;
    uint32_t out_at;
    float out_vel;
    uint32_t sample;               /* at the start of the next block */
    uint32_t tick;                 /* musical time at the start of the next block */
    float tfrac;
    uint8_t running;               /* generators run; ripples and keys play either way */
    g8_sound_rt srt[G8_PAGE_SOUNDS];
    g8_sus sus[G8_PAGE_SOUNDS];
    int8_t fstate_type[G8_PAGE_FIELDS];              /* the type each field's state belongs to */
    int32_t fstate[G8_PAGE_FIELDS][G8_PAGE_SOUNDS];  /* each field's own state, a value a sound */
    float ins_state[G8_PAGE_SOUNDS][G8_PAGE_FIELDS][G8_INSERT_STATE];
    g8_ripple rip[G8_RIPPLES];
    uint32_t notes[G8_PAGE_SOUNDS];   /* notes each sound has started, for the screen */
    float last_vel[G8_PAGE_SOUNDS];
    /* the block in progress */
    uint32_t s0, t0;
    float f0, tps, len;
    /* each note as it starts (tests log them), or 0 */
    void (*on_note)(void *ctx, int sound, uint32_t sample, float pitch, float vel, int chain);
    void *on_note_ctx;
} g8_page;

/* An empty page: no fields, no sounds, Gener8's defaults for the rest */
void g8_patch_clear(g8_patch *p);
/* Puts a field or sound of a type (index in the registry) in slot i, with the type's defaults; 0 if the type
 * is not known. A sound's u may be 0 (the type's defaults), or its knob positions, -1 for a default. */
g8_field *g8_patch_field(g8_patch *p, int i, int type, uint8_t id, float x, float y);
g8_sound *g8_patch_sound(g8_patch *p, int i, int type, uint8_t id, float x, float y, const float *u);
/* Sets a sound's parameter by value (in its units), not knob position */
void g8_sound_set(g8_sound *s, int param, float value);
/* A field of a type with the type's defaults, in place: for fields outside a page (the master's) */
void g8_field_init(g8_field *f, int type, uint8_t id, float x, float y);

/* A page whose voices come from a pool shared with other pages: its sounds are owners base .. base + 3.
 * work: the big buffers (fx.h), never 0 */
void g8_page_init(g8_page *pg, g8_patch *p, float sr, g8_pool *pool, int base, struct g8_work *work);
/* Writes n samples (n <= G8_BLOCK_MAX) of stereo, in -1..1: the mix and the buses, through the master level and
 * soft clip. */
void g8_page_render(g8_page *pg, float *l, float *r, uint32_t n);
/* Writes the mix alone and adds the page's sends to the buses: to be placed and summed by the master, then
 * g8_fx_run and g8_master_out. */
void g8_page_mix(g8_page *pg, float *l, float *r, uint32_t n);
/* The master level and a gentle soft clip above 0.6, in place */
void g8_master_out(float *l, float *r, uint32_t n);
/* The master plays the instrument at tick + tfrac (in the next block), as g8_hit says */
void g8_page_hit(g8_page *pg, uint32_t tick, float tfrac, int32_t degree, float vel, uint32_t dur, int chain,
                 int ripple);
/* A held note on a sound, from a key: starts with the next block and sends a ripple. It waits in the work's queue
 * (fx.h), so the page must have its work. */
void g8_page_key_on(g8_page *pg, int sound, float note, float vel);
void g8_page_key_off(g8_page *pg, int sound, float note);
void g8_page_silence(g8_page *pg);
/* Stops this page's own voices, ripples and sustained sounds, and forgets its fields' state: for a page whose patch
 * is about to be replaced. The shared pool's other voices play on. */
void g8_page_stop(g8_page *pg);
/* Stops one sound's voices: for a sound whose type is about to change */
void g8_page_stop_sound(g8_page *pg, int sound);
/* A page with nothing in it: its clock keeps time for n samples, nothing plays */
void g8_page_idle(g8_page *pg, uint32_t n);
int g8_page_voices(const g8_page *pg);
/* How far a ripple has spread, in world units, `samples` after it left */
float g8_page_ripple_radius(const g8_page *pg, uint32_t samples);
/* The most notes one note may become through a sound's transformers */
#define G8_CHAIN 16
/* Runs e through transformers in order: fields[idx[j]] (posed at poses[idx[j]]) at depth[j], each with its state at
 * state + idx[j] * stride; c holds what every field sees (the clock, the key). What becomes of e goes to out, at
 * most cap (and G8_CHAIN); returns how many. */
int g8_chain(g8_field_ctx *c, const g8_field *fields, const g8_pose *poses, const int8_t *idx, const float *depth,
             int nt, int32_t *state, int stride, const g8_event *e, g8_event *out, int cap);
/* A shape's depth at a point: 1 at the centre, 0 at the edge, below 0 outside */
float g8_pose_depth(const g8_pose *f, int shape, float px, float py);
/* A field's depth at a point: 1 at the centre, 0 at the edge, below 0 outside */
float g8_field_depth(const g8_field *f, int shape, float px, float py);

#endif
