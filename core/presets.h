/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Preset pages. Choir, Ambient and Loops are Gener8's own patches
 * (patches/choir.json, demo.json, loops.json; MIT, Copyright (c) 2026 Graham
 * Coulby) laid on an FM-1 page: the same pitches and placement where the page
 * holds them (Gener8's map gives a tenth of a semitone a world unit, and so
 * does ours), objects beyond the page's edge drawn in, and the few types the
 * FM-1 lacks left out. Bells is the first page this firmware played, made
 * gentler. */
#ifndef G8_PRESETS_H
#define G8_PRESETS_H

#include "page.h"

enum { G8_PRESET_CHOIR, G8_PRESET_AMBIENT, G8_PRESET_LOOPS, G8_PRESET_BELLS, G8_NPRESETS };

extern const char *const g8_preset_names[G8_NPRESETS];

/* Fills p with preset i, with the tempo, key and scale it was made for (a canvas shares those) */
void g8_preset_load(g8_patch *p, int i);

#endif
