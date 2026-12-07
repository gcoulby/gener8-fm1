/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* What many fields share: random streams, folding and snapping pitches. */
#include "field.h"
#include "rand.h"

#define MIDI_MIN 24.0f
#define MIDI_MAX 96.0f

uint32_t g8_sound_stream(int sound) { return g8_hash32((uint32_t)sound + 1u); }

uint32_t g8_event_moment(const g8_event *e) { return e->tick * 4u + (uint32_t)(e->tfrac * 4.0f) + e->chain; }

float g8_fold(float m)
{
    while (m < MIDI_MIN)
        m += 12.0f;
    while (m > MIDI_MAX)
        m -= 12.0f;
    return m;
}

float g8_snap(float m, int32_t root, const g8_scale *sc)
{
    return (float)g8_index_midi(g8_nearest_index(m, root, sc), root, sc);
}

int32_t g8_round(float x)
{
    int32_t i = (int32_t)(x + 0.5f);
    return (float)i > x + 0.5f ? i - 1 : i;
}

int g8_pick(float h, int n)
{
    int i = g8_round(h * (float)(n - 1));
    return i < 0 ? 0 : i >= n ? n - 1 : i;
}
