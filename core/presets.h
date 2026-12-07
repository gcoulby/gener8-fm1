/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Preset canvases. Choir, Ambient, Loops, Cells and Bloom are Gener8's own
 * patches (patches/choir.json, demo.json, loops.json, cells.json, bloom.json;
 * MIT, Copyright (c) 2026 Graham Coulby) laid out as instruments on the master: each sound, or each group of
 * sounds a generator plays together, is an instrument at its place in the
 * patch, with the fields that act on it alone on its own canvas, and the fields
 * that span the patch (the reverb, shimmer, delay, chorus) on the master. Each
 * instrument's map is set so its sounds keep their pitches. Bells is the first
 * page this firmware played, made gentler. Gears, Swarm, Pegs, Belfry, Sprout
 * and Signal are this firmware's own, each showing off a few of the fields
 * that play by rules: rhythms, a flock, plinko, change ringing, an L-system
 * and an automaton, a Turing machine and chords. Init is the blank canvas a new patch
 * starts from: one FM instrument in the middle and nothing else, so it is
 * silent until it is played or given a generator. */
#ifndef G8_PRESETS_H
#define G8_PRESETS_H

#include "master.h"

enum {
    G8_PRESET_CHOIR,
    G8_PRESET_AMBIENT,
    G8_PRESET_LOOPS,
    G8_PRESET_BELLS,
    G8_PRESET_CELLS,
    G8_PRESET_BLOOM,
    G8_PRESET_GEARS,
    G8_PRESET_SWARM,
    G8_PRESET_PEGS,
    G8_PRESET_BELFRY,
    G8_PRESET_SPROUT,
    G8_PRESET_SIGNAL,
    G8_PRESET_INIT,
    G8_NPRESETS
};

extern const char *const g8_preset_names[G8_NPRESETS];

/* Fills mp with preset i, with the tempo, key and scale it was made for */
void g8_preset_load(g8_master_patch *mp, int i);

#endif
