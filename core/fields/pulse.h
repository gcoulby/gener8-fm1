/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#ifndef G8_FIELDS_PULSE_H
#define G8_FIELDS_PULSE_H

#include "field.h"

extern const g8_field_type g8_field_pulse;

/* The pattern, for drawing it: steps, hits, and whether step idx is a hit */
int g8_pulse_length(const float *h);
int g8_pulse_hits(const float *h);
int g8_pulse_is_hit(int idx, int k, int n);

#endif
