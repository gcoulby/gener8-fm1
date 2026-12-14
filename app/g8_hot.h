/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Included first in each engine unit (fm1.toml o2_include): the engine's per-sample DSP (G8_HOT) runs from the
 * FM-1's RAM code, out of the way of the flash cache's misses, and the flash calls it through a pointer (G8_FAR). */
#ifndef G8_HOT_H
#define G8_HOT_H

#include "plat.h"

#define G8_HOT PLAT_RAM_CODE
#define G8_FAR(fn) PLAT_FAR(fn)

#endif
