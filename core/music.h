/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Keys and scales: a scale is a ladder of degrees, indexed from the root's
 * octave 0 (index 0 is MIDI `root`). As Gener8's src/core/music.ts (MIT,
 * Copyright (c) 2026 Graham Coulby). */
#ifndef G8_MUSIC_H
#define G8_MUSIC_H

#include <stdint.h>

typedef struct {
    const char *name;
    uint8_t n;
    uint8_t step[12];
} g8_scale;

extern const g8_scale g8_scales[];
extern const int g8_nscales;
extern const char *const g8_note_names[12];

/* Index of the nearest scale note to MIDI pitch m. */
int32_t g8_nearest_index(float m, int32_t root, const g8_scale *s);
/* MIDI pitch of scale index i. */
int32_t g8_index_midi(int32_t i, int32_t root, const g8_scale *s);

#endif
