/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Sounds: each type is one file in sounds/ and one line in sounds/registry.c.
 * The engine knows a sound only through its type's table and hooks.
 *
 * A type's parameters are knob positions u in 0..1 (what is stored and
 * turned); g8_param_value turns u into the value. Once a block, `coefs` turns
 * the values into whatever the type's voices need per sample, so a voice's
 * render does no setup of its own. */
#ifndef G8_SOUND_H
#define G8_SOUND_H

#include <stdint.h>

#define G8_MAX_PARAMS 8
#define G8_SOUND_COEFS 8
#define G8_VOICE_STATE 6

enum { G8_U_PLAIN, G8_U_TIME, G8_U_PCT };

typedef struct {
    const char *label;
    float min, max;
    float log2_ratio;  /* log2(max / min) for an exponential curve, 0 for linear */
    float u_default;   /* u of the default value */
    uint8_t unit;      /* G8_U_*: how the value is written */
} g8_param_spec;

float g8_param_value(const g8_param_spec *s, float u);

/* One voice of the shared pool. stage 0 is free; other stages are the type's own. */
typedef struct {
    float note, vel;
    float level;       /* amplitude now, 0..1 for every type: stealing takes the quietest released voice,
                        * and a stolen voice's next note starts from it, so it does not click */
    uint32_t age;      /* order of note-on: stealing takes the oldest last */
    uint32_t off_at;   /* the sample its gate closes, when timed */
    int8_t owner;      /* the sound playing it */
    uint8_t stage;
    uint8_t gate;      /* still held */
    uint8_t timed;     /* closes at off_at; otherwise at a note-off */
    float s[G8_VOICE_STATE];
} g8_voice;

typedef struct {
    const char *name;
    uint8_t nparams;
    const g8_param_spec *params;
    void (*coefs)(const float *value, float sr, float *coef);
    /* note, vel and gate are set; start the envelope from the voice's present level */
    void (*note_on)(g8_voice *v, const float *coef, float sr);
    void (*note_off)(g8_voice *v);
    /* adds n samples to out; sets stage 0 once the voice has fallen silent */
    void (*render)(g8_voice *v, const float *coef, float *out, uint32_t n);
} g8_sound_type;

extern const g8_sound_type *const g8_sound_types[];
extern const int g8_nsound_types;

/* The voice pool, shared by every sound of a page. */
#define G8_POOL_MAX 16

typedef struct {
    g8_voice v[G8_POOL_MAX];
    uint8_t cap;       /* voices in use, at most G8_POOL_MAX */
    uint32_t clock;
} g8_pool;

void g8_pool_init(g8_pool *p, int cap);
/* A free voice, else the quietest released one, else the oldest. */
g8_voice *g8_pool_pick(g8_pool *p);
/* Starts a note on a voice from g8_pool_pick. */
void g8_pool_start(g8_pool *p, g8_voice *v, const g8_sound_type *t, const float *coef, float sr, int owner,
                   float note, float vel);
/* Releases owner's held voices on note. */
void g8_pool_off(g8_pool *p, const g8_sound_type *t, int owner, float note);
void g8_pool_silence(g8_pool *p);
int g8_pool_active(const g8_pool *p);

#endif
