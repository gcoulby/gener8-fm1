/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The one place field types are registered: a type is one file and one line here. */
#include "field.h"

extern const g8_field_type g8_field_pulse, g8_field_probability, g8_field_xy, g8_field_arp, g8_field_drift,
    g8_field_filter, g8_field_reverb, g8_field_shimmer, g8_field_chorus, g8_field_delay;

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
