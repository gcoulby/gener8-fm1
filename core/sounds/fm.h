/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Two-operator FM: a sine modulator phase-modulates a sine carrier. The
 * modulation index has its own fast decay, so notes start bright and settle
 * towards a purer tone: bells at high ratios, soft keys at ratio 1.
 * Sound and parameters follow Gener8's `fm` sound (src/core/sounds/fm.ts,
 * MIT, Copyright (c) 2026 Graham Coulby). */
#ifndef G8_SOUNDS_FM_H
#define G8_SOUNDS_FM_H

#include "sound.h"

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

extern const g8_sound_type g8_sound_fm;

#endif
