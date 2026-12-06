/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Two-operator FM: a sine modulator phase-modulates a sine carrier. The
 * modulation index has its own fast decay, so notes start bright and settle
 * towards a purer tone: bells at high ratios, soft keys at ratio 1.
 * Sound and parameters follow Gener8's `fm` sound (src/core/sounds/fm.ts,
 * MIT, Copyright (c) 2026 Graham Coulby). */
#ifndef G8_FM_H
#define G8_FM_H

#include <stdint.h>

#define G8_FM_VOICES 8

/* Parameter order is the order shown on the knob pages. */
enum {
    G8_FM_RATIO,      /* modulator / carrier frequency */
    G8_FM_INDEX,      /* peak modulation index, radians */
    G8_FM_IDECAY,     /* seconds for the index to fall to its floor */
    G8_FM_IFLOOR,     /* index kept after the decay, 0..1 of the peak */
    G8_FM_ATTACK,     /* amplitude envelope, seconds */
    G8_FM_DECAY,      /* seconds */
    G8_FM_SUSTAIN,    /* level, 0..1 */
    G8_FM_RELEASE,    /* seconds */
    G8_FM_NPARAMS
};

typedef struct {
    float v[G8_FM_NPARAMS];
} g8_fm_params;

typedef struct {
    int32_t note;     /* -1 when free */
    uint32_t age;     /* order of note-on, to steal the oldest */
    uint8_t stage;    /* envelope stage */
    uint8_t gate;     /* key still held */
    float vel, level, ienv;
    float cph, mph;   /* phases in turns */
    float cinc;       /* carrier increment, turns per sample */
} g8_fm_voice;

typedef struct {
    float sr;
    uint32_t clock;
    g8_fm_voice voice[G8_FM_VOICES];
} g8_fm;

void g8_fm_init(g8_fm *s, float sr);
void g8_fm_defaults(g8_fm_params *p);
void g8_fm_note_on(g8_fm *s, int32_t note, float vel);
void g8_fm_note_off(g8_fm *s, int32_t note);
void g8_fm_silence(g8_fm *s);
/* Adds n mono samples to out. */
void g8_fm_render(g8_fm *s, const g8_fm_params *p, float *out, uint32_t n);
/* Voices sounding, released ones included until they fall silent. */
int g8_fm_active(const g8_fm *s);

#endif
