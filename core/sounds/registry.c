/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The one place sound types are registered: a type is one file and one line here. */
#include "fm.h"

const g8_sound_type *const g8_sound_types[] = {
    &g8_sound_fm,
};
const int g8_nsound_types = (int)(sizeof g8_sound_types / sizeof g8_sound_types[0]);
