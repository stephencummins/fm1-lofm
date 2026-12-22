/* SPDX-License-Identifier: GPL-3.0-only */
/* A record's smooth cover (lf_rec.h, version 2): a small JPEG of 200 x 200, unpacked once to the screen's own 240 x 240.
   Only the kind tools/smooth_covers.py makes is read: baseline, eight bits, three parts, the colour at half size both
   ways, no restarts. Nothing in the file is trusted: a place, a size or a code that is wrong stops it. No hardware,
   no libm. */
#ifndef LF_PIC_H
#define LF_PIC_H
#include <stdint.h>

#define LF_PIC_SRC 200               /* the JPEG's side */
#define LF_PIC_W 240                 /* the picture's, as the screen has it */

/* 0: p's n bytes begin as such a JPEG does (its tables are whole, its size is right); what follows is not looked at */
int lf_pic_check(const uint8_t *p, uint32_t n);
/* the picture into out (LF_PIC_W * LF_PIC_W, RGB565). 0: all of it; else it is not to be shown */
int lf_pic_draw(const uint8_t *p, uint32_t n, uint16_t *out);
#endif
