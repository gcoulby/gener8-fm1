/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Fields: shapes on a page that act on the sounds inside them. Each type is one
 * file in fields/ and one line in fields/registry.c. A field's role says how
 * the engine uses it, in Gener8's fixed order: generators make notes,
 * transformers change or drop them, fx colour the sound, and maps turn a
 * sound's position into its placement (pitch, pan, level, ripple reach). */
#ifndef G8_FIELD_H
#define G8_FIELD_H

#include <stdint.h>

#define G8_PPQ 960u
#define G8_MAX_HANDLES 4

enum { G8_ROLE_GENERATOR, G8_ROLE_TRANSFORMER, G8_ROLE_FX, G8_ROLE_MAP, G8_NROLES };
enum { G8_SHAPE_CIRCLE, G8_SHAPE_RECT };

/* The shared buses an fx field may feed (see fx.h) */
enum { G8_BUS_SPACE, G8_BUS_CHORUS, G8_BUS_DELAY, G8_NBUS };
#define G8_BUS_PARAMS 4

/* An insert's own state for one sound */
#define G8_INSERT_STATE 4

/* What a map's axis drives */
enum { G8_TO_NONE, G8_TO_PITCH, G8_TO_PAN, G8_TO_LEVEL, G8_TO_REACH, G8_NTARGETS };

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
} g8_member;

/* A note on its way to a voice */
typedef struct {
    uint32_t tick;    /* when, in whole ticks */
    float tfrac;      /* and the fraction of a tick */
    uint32_t dur;     /* samples */
    float pitch, vel;
    int8_t sound;
    uint8_t chain;    /* 0 from a generator or key; +1 for each ripple it came through */
    uint8_t held;     /* from a key: lasts until its note-off */
    uint8_t rsv;
} g8_event;

struct g8_page;
typedef struct g8_field_ctx g8_field_ctx;

struct g8_field_ctx {
    struct g8_page *page;
    uint32_t seed;
    uint32_t id;          /* the field's own id: its random stream */
    const float *h;       /* handles, 0..1 */
    uint32_t t0;          /* the block's start, whole ticks */
    float f0;             /* and fraction */
    float len;            /* the block's length in ticks */
    int32_t *state;       /* the field's own, a value for each member: kept between blocks, 0 when the field is new */
    /* where a generator's notes go: 0 for a page's sounds; the master sets its own, to play instruments */
    void (*emit)(const g8_field_ctx *c, int member, uint32_t tick, int32_t degree, float vel, uint32_t dur_ticks);
    void *owner;          /* the emit's own */
};

/* Generators call this for each note: degree is scale steps above the member's own note */
void g8_emit(const g8_field_ctx *c, int sound, uint32_t tick, int32_t degree, float vel, uint32_t dur_ticks);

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

typedef struct {
    const char *name;
    uint8_t role;
    uint8_t shape;
    float w, h;                       /* default size: a circle's diameter in w */
    uint8_t nhandles;
    g8_handle_spec handle[G8_MAX_HANDLES];
    uint8_t axis_to[2];               /* a map's default targets (G8_TO_*) */
    float axis_min[2], axis_max[2];
    /* generator: notes in the block for its members */
    void (*schedule)(const g8_field_ctx *c, const g8_member *m, int nm);
    /* transformer: change e; return 0 to drop it */
    int (*transform)(const g8_field_ctx *c, g8_event *e, float depth);
    /* generator: the notes of its step `index`, all at `tick` (its schedule plays these on the clock) */
    void (*step)(const g8_field_ctx *c, const g8_member *m, int nm, uint32_t index, uint32_t tick);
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
void g8_text_fixed(float v, int dec, char *b);
void g8_text_cat(char *b, const char *s);

#endif
