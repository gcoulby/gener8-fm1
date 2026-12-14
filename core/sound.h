/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Sounds: each type is one file in sounds/ and one line in sounds/registry.c.
 * The engine knows a sound only through its type's table and hooks.
 *
 * A type's parameters are knob positions u in 0..1 (what is stored and
 * turned); g8_param_value turns u into the value. Once a block, `coefs` turns
 * the values into whatever the type's voices need per sample, so a voice's
 * render does no setup of its own.
 *
 * Two modes, as in Gener8. An event sound plays notes on voices from the
 * shared pool. A sustained sound is one voice of its own that sounds as long as
 * its page plays: its pitch follows where it sits, and notes that reach it
 * become accents (a swell, a brightening). A stereo type writes both channels;
 * a mono type writes the left only, and the engine pans it. */
#ifndef G8_SOUND_H
#define G8_SOUND_H

#include <stdint.h>

#include "g8math.h"
#include "rand.h"

#define G8_MAX_PARAMS 12
#define G8_SOUND_COEFS 16
#define G8_VOICE_STATE 16
#define G8_SUS_STATE 36

enum { G8_U_PLAIN, G8_U_TIME, G8_U_PCT, G8_U_HZ, G8_U_CENTS, G8_U_INT };

/* type flags */
#define G8_SOUND_STEREO 1u
#define G8_SOUND_SUSTAINED 2u

typedef struct {
    const char *label;
    float min, max;
    float log2_ratio;  /* log2(max / min) for an exponential curve, 0 for linear */
    float u_default;   /* u of the default value */
    uint8_t unit;      /* G8_U_*: how the value is written */
} g8_param_spec;

float g8_param_value(const g8_param_spec *s, float u);
/* The knob position of a value: the inverse of g8_param_value, clamped to 0..1 */
float g8_param_u(const g8_param_spec *s, float value);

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
    float gl_from;     /* a glide: the note it slides in from, over gl_len samples, gl_left of them still to go */
    uint32_t gl_left, gl_len;
    const void *kind;  /* the sound type its state belongs to */
    float s[G8_VOICE_STATE];
} g8_voice;

/* What a sustained voice follows: its pitch on the scale (where it sits, moved by
 * transformers) and an open chord on it (root, 5th, 9th, 10th) in semitones. */
typedef struct {
    float pitch;
    float chord[4];
} g8_mod;

/* A sustained sound's own voice */
typedef struct {
    uint32_t seed, id;  /* its random stream: slow drift and wander, the same every time */
    uint32_t t;         /* samples it has played */
    float sr;
    float s[G8_SUS_STATE];
} g8_sus;

typedef struct {
    const char *name;
    uint8_t flags;      /* G8_SOUND_* */
    uint8_t nparams;
    uint8_t env;        /* its envelope's parameters are env .. nparams - 1 (ENV); the rest are EDIT's */
    const g8_param_spec *params;
    void (*coefs)(const float *value, float sr, float *coef);
    /* event types: note, vel and gate are set; start the envelope from the voice's present level */
    void (*note_on)(g8_voice *v, const float *coef, float sr);
    void (*note_off)(g8_voice *v);
    /* adds n samples to l (and r, for a stereo type); sets stage 0 once the voice has fallen silent */
    void (*render)(g8_voice *v, const float *coef, float *l, float *r, uint32_t n);
    /* sustained types: start, an accent of strength vel, and n samples added to l and r */
    void (*sus_init)(g8_sus *v);
    void (*sus_accent)(g8_sus *v, float vel);
    void (*sus_render)(g8_sus *v, const float *coef, const g8_mod *m, float *l, float *r, uint32_t n);
    /* event types that can glide: the voice sounds at note from now on (v->note stays the note it was given), or 0 */
    void (*retune)(g8_voice *v, float note, float sr);
} g8_sound_type;

extern const g8_sound_type *const g8_sound_types[];
extern const int g8_nsound_types;
int g8_sound_type_find(const char *name);

/* The voice pool, shared by every sound of a page. */
#define G8_POOL_MAX 16

typedef struct {
    g8_voice v[G8_POOL_MAX];
    uint8_t cap;       /* voices in use, at most G8_POOL_MAX */
    uint8_t limit;     /* at most this many sound at once: a new note past it steals (the CPU governor sets it) */
    uint32_t clock;
} g8_pool;

void g8_pool_init(g8_pool *p, int cap);
/* A free voice while fewer than the limit sound, else the quietest released one, else the oldest. */
g8_voice *g8_pool_pick(g8_pool *p);
/* Sets how many voices may sound at once (1 .. cap); over it, released voices that are almost silent stop now */
void g8_pool_limit(g8_pool *p, int n);
/* Starts a note on a voice from g8_pool_pick. */
void g8_pool_start(g8_pool *p, g8_voice *v, const g8_sound_type *t, const float *coef, float sr, int owner,
                   float note, float vel);
/* Releases owner's held voices on note. */
void g8_pool_off(g8_pool *p, const g8_sound_type *t, int owner, float note);
void g8_pool_silence(g8_pool *p);
int g8_pool_active(const g8_pool *p);

/* Shared pieces for the types' voices */

/* PolyBLEP band-limited sawtooth and square, phase in [0, 1), dt = Hz / sr. As Gener8's src/core/dsp/blep.ts. */
G8_INLINE float g8_polyblep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

G8_INLINE float g8_saw(float ph, float dt) { return 2.0f * ph - 1.0f - g8_polyblep(ph, dt); }

G8_INLINE float g8_square(float ph, float dt)
{
    float h = ph + 0.5f;
    if (h >= 1.0f)
        h -= 1.0f;
    return (ph < 0.5f ? 1.0f : -1.0f) + g8_polyblep(ph, dt) - g8_polyblep(h, dt);
}

/* A topology-preserving state-variable filter (Zavalishin, Simper): three coefficients, two states. */
typedef struct {
    float a1, a2, a3;
} g8_svf;

/* res in [0, 1): 0 is about Butterworth, near 1 it rings */
G8_INLINE void g8_svf_set(g8_svf *f, float hz, float res, float sr)
{
    float fc = g8_clampf(hz, 20.0f, sr * 0.45f);
    float g = g8_tan_turns(fc / (2.0f * sr));
    float k = 2.0f - 1.96f * g8_clampf(res, 0.0f, 1.0f);
    f->a1 = 1.0f / (1.0f + g * (g + k));
    f->a2 = g * f->a1;
    f->a3 = g * f->a2;
}

/* Lowpass; st is the filter's two states */
G8_INLINE float g8_svf_lp(const g8_svf *f, float *st, float x)
{
    float v3 = x - st[1];
    float v1 = f->a1 * st[0] + f->a2 * v3;
    float v2 = st[1] + f->a2 * st[0] + f->a3 * v3;
    st[0] = 2.0f * v1 - st[0];
    st[1] = 2.0f * v2 - st[1];
    return v2;
}

/* How far a sustained voice's pitch glides towards a new note in a block of n samples: Gener8's 2% every
 * 128 samples at 48 kHz */
G8_INLINE float g8_sus_glide(uint32_t n, float sr) { return 1.0f - g8_exp2(-0.0291463f * 375.0f * (float)n / sr); }

/* A per-sample coefficient k at 48 kHz, as the same rate of change at sr: k^(48000 / sr) */
float g8_rate48(float k, float sr);

/* Gener8's slow seeded wander for a sustained voice: value noise in [-1, 1] on stream at time t */
G8_INLINE float g8_sus_noise(const g8_sus *v, uint32_t stream, float t)
{
    return g8_noise1(v->seed, v->id, stream, t);
}

#endif
