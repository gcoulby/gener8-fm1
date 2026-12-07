/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The one place field types are registered: a type is one file and one line here. */
#include "field.h"

extern const g8_field_type g8_field_pulse, g8_field_probability, g8_field_xy, g8_field_arp, g8_field_drift,
    g8_field_filter, g8_field_reverb, g8_field_shimmer, g8_field_chorus, g8_field_delay;
extern const g8_field_type g8_field_rain, g8_field_strum, g8_field_grid, g8_field_phase, g8_field_chords,
    g8_field_turing, g8_field_topo, g8_field_plinko, g8_field_wave, g8_field_bounce, g8_field_poly,
    g8_field_sequencer, g8_field_lsystem, g8_field_bells, g8_field_automaton, g8_field_pendulum, g8_field_flock;
extern const g8_field_type g8_field_transpose, g8_field_quantise, g8_field_harmony, g8_field_humanise, g8_field_hold,
    g8_field_ratchet, g8_field_every_nth, g8_field_canon, g8_field_mirror, g8_field_swing, g8_field_accent,
    g8_field_throttle, g8_field_scatter, g8_field_smooth, g8_field_glide, g8_field_echo, g8_field_retrograde;
extern const g8_field_type g8_field_radial, g8_field_sweep, g8_field_tri, g8_field_spiral, g8_field_tonnetz;

/* A saved patch keeps its fields' places in this list, so a new type goes on the end */
const g8_field_type *const g8_field_types[] = {
    &g8_field_pulse,
    &g8_field_probability,
    &g8_field_xy,
    &g8_field_arp,
    &g8_field_drift,
    &g8_field_filter,
    &g8_field_reverb,
    &g8_field_shimmer,
    &g8_field_chorus,
    &g8_field_delay,
    /* generators */
    &g8_field_rain,
    &g8_field_strum,
    &g8_field_grid,
    &g8_field_phase,
    &g8_field_chords,
    &g8_field_turing,
    &g8_field_topo,
    &g8_field_plinko,
    &g8_field_wave,
    &g8_field_bounce,
    &g8_field_poly,
    &g8_field_sequencer,
    &g8_field_lsystem,
    &g8_field_bells,
    &g8_field_automaton,
    &g8_field_pendulum,
    &g8_field_flock,
    /* transformers */
    &g8_field_transpose,
    &g8_field_quantise,
    &g8_field_harmony,
    &g8_field_humanise,
    &g8_field_hold,
    &g8_field_ratchet,
    &g8_field_every_nth,
    &g8_field_canon,
    &g8_field_mirror,
    &g8_field_swing,
    &g8_field_accent,
    &g8_field_throttle,
    &g8_field_scatter,
    &g8_field_smooth,
    &g8_field_glide,
    &g8_field_echo,
    &g8_field_retrograde,
    /* maps */
    &g8_field_radial,
    &g8_field_sweep,
    &g8_field_tri,
    &g8_field_spiral,
    &g8_field_tonnetz,
};
const int g8_nfield_types = (int)(sizeof g8_field_types / sizeof g8_field_types[0]);

int g8_field_type_find(const char *name)
{
    int i;
    for (i = 0; i < g8_nfield_types; i++) {
        const char *a = g8_field_types[i]->name, *b = name;
        while (*a && *a == *b)
            a++, b++;
        if (!*a && !*b)
            return i;
    }
    return -1;
}
