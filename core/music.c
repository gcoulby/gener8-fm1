/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "music.h"
#include "g8math.h"

/* Gener8's order: the scale handle walks this list */
const g8_scale g8_scales[] = {
    {"MAJOR", 7, {0, 2, 4, 5, 7, 9, 11}},
    {"LYDIAN", 7, {0, 2, 4, 6, 7, 9, 11}},
    {"MIXOLYD", 7, {0, 2, 4, 5, 7, 9, 10}},
    {"DORIAN", 7, {0, 2, 3, 5, 7, 9, 10}},
    {"MINOR", 7, {0, 2, 3, 5, 7, 8, 10}},
    {"PHRYGIAN", 7, {0, 1, 3, 5, 7, 8, 10}},
    {"MAJ PENT", 5, {0, 2, 4, 7, 9}},
    {"MIN PENT", 5, {0, 3, 5, 7, 10}},
    {"WHOLE", 6, {0, 2, 4, 6, 8, 10}},
    {"CHROMA", 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
};
const int g8_nscales = (int)(sizeof g8_scales / sizeof g8_scales[0]);

const char *const g8_note_names[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

int32_t g8_nearest_index(float m, int32_t root, const g8_scale *s)
{
    float rel = m - (float)root, pc, best_d = 1e9f, wrap;
    int32_t oct = g8_floor_i(rel / 12.0f), best = 0, j;
    pc = rel - (float)(oct * 12);
    for (j = 0; j < s->n; j++) {
        float d = pc - (float)s->step[j];
        if (d < 0.0f)
            d = -d;
        if (d < best_d) {
            best_d = d;
            best = j;
        }
    }
    wrap = (float)(s->step[0] + 12) - pc;
    if (wrap < best_d)
        return (oct + 1) * s->n;
    return oct * s->n + best;
}

int32_t g8_index_midi(int32_t i, int32_t root, const g8_scale *s)
{
    int32_t n = s->n, oct = i >= 0 ? i / n : -((-i + n - 1) / n);
    return root + oct * 12 + s->step[i - oct * n];
}
