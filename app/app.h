/* SPDX-License-Identifier: MPL-2.0 */
/* LoFM-1 on the FM-1: the app's half of the contract with fm1-base (device/unity.c, host/plat_host.c).
 * Begun from fm1-base's template, Copyright (C) 2026 Charles Vestal. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "LOFM-1"
#define APP_SPLASH_RGB RGB(222, 96, 104)
#define APP_SYSEX                        /* the record store's frames: app_sysex (crate.c) */
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */

/* the store: the app's settings, the panel calibration (the platform's), Bluetooth's (unused), and their flash offsets */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u}

void app_init(void);                     /* boot: the engine, then the saved settings (or defaults) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* input and a redraw */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message to a screen reader */
#define APP_TICK_FAST                    /* 10 kHz: the music's clock leaves on time */
void app_tick_fast(void);
#define APP_TICK                         /* 1 kHz: and its notes */
void app_tick(void);

/* the host simulator's checks ("expect"): track, playing, bar, filter, wobble, dust, chop, dirty, tip, tipfits,
 * kept, loops, ended, sounding, queued */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
