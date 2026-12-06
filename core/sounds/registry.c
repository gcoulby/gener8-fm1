/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The one place sound types are registered: a type is one file and one line here. */
#include "fm.h"

extern const g8_sound_type g8_sound_subtractive, g8_sound_drone, g8_sound_pad, g8_sound_additive;

const g8_sound_type *const g8_sound_types[] = {
    &g8_sound_fm,
    &g8_sound_subtractive,
    &g8_sound_drone,
    &g8_sound_pad,
    &g8_sound_additive,
};
const int g8_nsound_types = (int)(sizeof g8_sound_types / sizeof g8_sound_types[0]);

int g8_sound_type_find(const char *name)
{
    int i;
    for (i = 0; i < g8_nsound_types; i++) {
        const char *a = g8_sound_types[i]->name, *b = name;
        while (*a && *a == *b)
            a++, b++;
        if (!*a && !*b)
            return i;
    }
    return -1;
}
