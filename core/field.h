/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Fields: shapes on a page that act on the sounds inside them. Each type is one
 * file in fields/ and one line in fields/registry.c. A field's role says how
 * the engine uses it, in Gener8's fixed order: generators make notes,
 * transformers change, add or drop them, fx colour the sound, and maps turn a
 * sound's position into its placement (pitch, pan, level, ripple reach). */
#ifndef G8_FIELD_H
#define G8_FIELD_H

#include <stdint.h>

#include "music.h"

#define G8_PPQ 960u
#define G8_MAX_HANDLES 4
#define G8_MAP_AXES 3

enum { G8_ROLE_GENERATOR, G8_ROLE_TRANSFORMER, G8_ROLE_FX, G8_ROLE_MAP, G8_NROLES };
/* a triangle's w is its circumcircle's diameter, one corner straight up */
enum { G8_SHAPE_CIRCLE, G8_SHAPE_RECT, G8_SHAPE_TRI };

/* The shared buses an fx field may feed (see fx.h) */
enum { G8_BUS_SPACE, G8_BUS_CHORUS, G8_BUS_DELAY, G8_NBUS };
#define G8_BUS_PARAMS 4

/* An insert's own state for one sound */
#define G8_INSERT_STATE 4

/* What a map's axis drives */
enum { G8_TO_NONE, G8_TO_PITCH, G8_TO_PAN, G8_TO_LEVEL, G8_TO_REACH, G8_NTARGETS };

/* A sequencer's steps, kept in the field: a scale degree each from the sound's own note, or a rest */
#define G8_STEPS 16
#define G8_STEP_RANGE 7
#define G8_REST (-128)

typedef struct {
    const char *label;
    float def;                                  /* 0..1 */
    void (*text)(const float *h, char *buf);    /* the value as shown; 0: a percentage */
} g8_handle_spec;

/* A sound inside a generator */
typedef struct {
    int8_t sound;
    float depth;      /* 0 at the edge, 1 at the centre */
    float angle;      /* turns, clockwise from straight up */
    float lx, ly;     /* where it is from the field's centre, world units, y up */
    float r;          /* its radius */
    int32_t root;     /* its own note, as a scale index */
} g8_member;

/* event flags */
#define G8_EV_HELD 1u     /* from a key: lasts until its note-off, and no transformer touches it */
#define G8_EV_DONE 2u     /* through its transformers already: a note that waited for a later block */
#define G8_EV_RIPPLE 4u   /* the master's, from a ripple: the sounds a generator drives do not answer it */

/* A note on its way to a voice */
typedef struct {
    uint32_t tick;    /* when, in whole ticks */
    float tfrac;      /* and the fraction of a tick */
    uint32_t dur;     /* samples */
    float pitch, vel;
    float glide;      /* ticks to slide in from the sound's last note over (voices that can), 0 for none */
    int8_t sound;
    uint8_t chain;    /* 0 from a generator or key; +1 for each ripple it came through */
    uint8_t flags;    /* G8_EV_* */
    uint8_t owner;    /* whose it is, while it waits for a later block (fx.h) */
} g8_event;

/* Where a transformer puts what it makes of a note: none, one or several */
typedef struct {
    g8_event *e;
    int n, cap;
} g8_out;

static inline void g8_out_push(g8_out *o, const g8_event *e)
{
    if (o->n < o->cap)
        o->e[o->n++] = *e;
}

struct g8_page;
typedef struct g8_field_ctx g8_field_ctx;

struct g8_field_ctx {
    struct g8_page *page;
    uint32_t seed;
    uint32_t id;          /* the field's own id: its random stream */
    const float *h;       /* handles, 0..1 */
    const int8_t *steps;  /* its steps (a sequencer's) */
    uint32_t t0;          /* the block's start, whole ticks */
    float f0;             /* and fraction */
    float len;            /* the block's length in ticks */
    float tps;            /* ticks a sample */
    float w, hh;          /* its size now (a circle's diameter in both) */
    float bw, bh;         /* its size as placed, without motion */
    int32_t key;          /* the key: root pitch class and scale */
    const g8_scale *sc;
    int32_t *state;       /* the field's own, a value for each member: kept between blocks, 0 when the field is new */
    void *big;            /* the type's own state, `state` bytes: zeroed when the field is new; 0 if there was no room */
    /* where a generator's notes go: 0 for a page's sounds; the master sets its own, to play instruments */
    void (*emit)(const g8_field_ctx *c, int member, uint32_t tick, float frac, int32_t degree, float vel,
                 float dur_ticks);
    void *owner;          /* the emit's own */
};

/* Generators call these for each note: degree is scale steps above the member's own note. The _f form takes a
 * fraction of a tick, in [0, 1), and a length in ticks that need not be whole. */
void g8_emit(const g8_field_ctx *c, int sound, uint32_t tick, int32_t degree, float vel, uint32_t dur_ticks);
void g8_emit_f(const g8_field_ctx *c, int sound, uint32_t tick, float frac, int32_t degree, float vel,
               float dur_ticks);

/* The first multiple of period at or after the block's start */
static inline uint32_t g8_grid_first(const g8_field_ctx *c, uint32_t period)
{
    uint32_t k = c->t0 / period;
    if (k * period < c->t0 || (k * period == c->t0 && c->f0 > 0.0f))
        k++;
    return k;
}

/* Whether tick falls before the block's end */
static inline int g8_in_block(const g8_field_ctx *c, uint32_t tick)
{
    return (float)(tick - c->t0) - c->f0 < c->len;
}

/* Where tick + frac falls from the block's start, in ticks: below 0 before it, len or more after it */
static inline float g8_block_pos(const g8_field_ctx *c, uint32_t tick, float frac)
{
    return (float)(int32_t)(tick - c->t0) + frac - c->f0;
}

/* Whether tick falls before the block's end, though it may be before its start */
static inline int g8_before_end(const g8_field_ctx *c, uint32_t tick)
{
    return (float)(int32_t)(tick - c->t0) - c->f0 < c->len;
}

/* Whether tick + frac falls in the block */
static inline int g8_in_block_f(const g8_field_ctx *c, uint32_t tick, float frac)
{
    float p = g8_block_pos(c, tick, frac);
    return p >= 0.0f && p < c->len;
}

/* tick + frac, frac any size above -tick, as a whole tick and a fraction in [0, 1) */
static inline void g8_tick_norm(uint32_t *tick, float *frac)
{
    float f = *frac;
    int32_t w = (int32_t)f;
    if ((float)w > f)
        w--;
    *tick += (uint32_t)w;
    *frac = f - (float)w;
}

/* A note moved later by ticks, which may be fractional */
static inline void g8_event_later(g8_event *e, float ticks)
{
    e->tfrac += ticks;
    g8_tick_norm(&e->tick, &e->tfrac);
}

/* A note's length in ticks, and set from ticks */
static inline float g8_event_ticks(const g8_field_ctx *c, const g8_event *e) { return (float)e->dur * c->tps; }

static inline void g8_event_set_ticks(const g8_field_ctx *c, g8_event *e, float ticks)
{
    float d = ticks / c->tps;
    e->dur = d < 1.0f ? 1u : (uint32_t)d;
}

/* The random stream of a member's sound, and a note's moment in quarter ticks plus its chain (Gener8's
 * floor(tick * 4) + chain): what transformers choose by */
uint32_t g8_sound_stream(int sound);
uint32_t g8_event_moment(const g8_event *e);

/* A MIDI note folded into the playable range by whole octaves */
float g8_fold(float m);
/* A pitch snapped to the key */
float g8_snap(float m, int32_t root, const g8_scale *sc);

typedef struct g8_field_type {
    const char *name;
    uint8_t role;
    uint8_t shape;
    float w, h;                       /* default size: a circle's or triangle's diameter in w */
    uint8_t nhandles;
    g8_handle_spec handle[G8_MAX_HANDLES];
    /* map: its axes, and where a point (dx, dy from its centre, its size w x h now) falls on them: for each axis,
     * the offset from the axis's middle and its half length into out[2i], out[2i + 1]; 0 when outside. A field
     * keeps its own targets and ranges for the first two axes; a third is the type's. */
    uint8_t naxes;
    uint8_t axis_to[G8_MAP_AXES];     /* defaults (G8_TO_*) */
    float axis_min[G8_MAP_AXES], axis_max[G8_MAP_AXES];
    int (*locate)(float w, float h, float dx, float dy, const float *hnd, float *out);
    /* generator: notes in the block for its members */
    void (*schedule)(const g8_field_ctx *c, const g8_member *m, int nm);
    uint16_t state;                   /* bytes of its own it keeps (ctx big), beyond a value for each member */
    const int8_t *steps;              /* a sequencer's steps as made, G8_STEPS of them */
    /* transformer: what becomes of e, pushed to o (nothing drops it); the notes may land in later blocks */
    void (*transform)(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o);
    /* and of a sustained sound's pitch inside it, or 0 to leave it */
    float (*transform_pitch)(const g8_field_ctx *c, float pitch, float depth);
    /* fx insert: colours one sound's block in place, depth 0..1; r is 0 for a mono sound; st is that sound's
     * G8_INSERT_STATE floats */
    void (*insert)(const float *h, float depth, float *st, float *l, float *r, uint32_t n, float sr);
    /* fx bus: the bus it feeds, G8_BUS_* + 1 (0: not a bus), and the values it sets on it: each only where
     * have[i] is 0, setting have[i] */
    uint8_t bus;
    void (*bus_set)(const float *h, float *bp, uint8_t *have);
} g8_field_type;

extern const g8_field_type *const g8_field_types[];
extern const int g8_nfield_types;
int g8_field_type_find(const char *name);

/* Text for the handles' values (fields/text.c) */
void g8_text_uint(uint32_t u, char *b);
void g8_text_int(int32_t v, char *b);
void g8_text_fixed(float v, int dec, char *b);
void g8_text_cat(char *b, const char *s);
/* one of a list of labels, picked by a handle: index round(h * (n - 1)) */
int g8_pick(float h, int n);
/* floor(x + 0.5), as Gener8's Math.round */
int32_t g8_round(float x);

#endif
