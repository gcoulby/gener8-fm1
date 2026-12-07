/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* GENER8-FM1: the app's settings and its half of the contract with the platform
 * (base/device/unity.c, base/host/plat_host.c). Layout follows fm1-base's template. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "GENER8"
#define APP_SPLASH_RGB RGB(243, 233, 216)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_SR 44100.0f
#define APP_TOUCH                        /* velocity and pressure from the keys (lib/touch.h) */

/* the store: the app's settings (the controls, and which saved patches there are), the panel calibration (the
 * platform's), and the saved patches: APP_USER_PATCHES of them, each a canvas cut into up to APP_USER_PARTS objects
 * (as many as it fills: a canvas of few instruments takes one or two). The settings and the panel have A/B pairs at
 * their offsets; the patches' objects share a pool of sectors in the data area (device/storage.c), so the flash a
 * patch takes is what it holds. The pool's objects' entries in APP_STORE_MAP are not used (left 0) */
#define APP_USER_PATCHES 16
#define APP_USER_PARTS 4
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_USER0, OBJ_NOBJ = OBJ_USER0 + APP_USER_PATCHES * APP_USER_PARTS };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}
#define APP_STORE_POOL
#define APP_STORE_POOL_BASE 0x97000u     /* the data area's start: 56 sectors, to 0xCEFFF */
#define APP_STORE_POOL_N 56u
#define APP_STORE_POOL_OLD 0u            /* nothing to move in: the pool is new */
#define APP_STORE_POOL_OBJ0 OBJ_USER0
#define APP_STORE_POOL_OBJN (APP_USER_PATCHES * APP_USER_PARTS)

/* the contract: the platform calls these */
void app_init(void);                     /* boot: the engine, then the saved settings (or defaults) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI: input and a redraw, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message on the screen and to a screen reader */

/* the host simulator's checks (host/plat_host.c "expect"): see app_expect in app.c */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
