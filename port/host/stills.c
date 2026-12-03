/* SPDX-License-Identifier: GPL-3.0-only */
/* Draws LoFM-1's picture on this computer, in strips as the FM-1 will: a run of frames as PPMs.
   stills OUTDIR shot wobble dust section frames fps bpm [filter held out stopped] */
#include "lf_scene.h"
#include <stdio.h>
#include <stdlib.h>
#define STRIP 24
int main(int argc, char **argv)
{
    static uint16_t strip[240 * STRIP];
    static unsigned char rgb[240 * 240 * 3];
    if (argc < 9) { fprintf(stderr, "stills OUTDIR shot wobble dust section frames fps bpm [filter held out stopped]\n"); return 2; }
    int frames = atoi(argv[6]);
    float fps = (float)atof(argv[7]), bpm = (float)atof(argv[8]);
    for (int f = 0; f < frames; f++) {
        LfView v = { 0 };
        v.shot = atoi(argv[2]); v.t = 3.0f + (float)f / fps; v.wobble = (float)atof(argv[3]); v.dust = (float)atof(argv[4]);
        v.slots = 16; v.section = atoi(argv[5]);
        v.filter = argc > 9 ? (float)atof(argv[9]) : 0.0f;
        v.held = argc > 10 ? (uint32_t)strtoul(argv[10], 0, 0) : 0u;
        v.out = argc > 11 ? atoi(argv[11]) : 0;
        v.stopped = argc > 12 ? (float)atof(argv[12]) : 0.0f;
        v.beat = v.t * bpm / 60.0f;
        v.slot = (int)(v.beat * 2.0f) % 16;
        float into = v.beat * 0.5f - (float)(int)(v.beat * 0.5f);         /* a kick every other beat */
        v.kick = into < 0.12f ? 1.0f - into / 0.12f : 0.0f;
        for (int y = 0; y < 240; y += STRIP) {
            lf_scene_rows(&v, strip, y, STRIP);
            for (int i = 0; i < 240 * STRIP; i++) {
                unsigned c = strip[i], r = c >> 11, g = c >> 5 & 63, b = c & 31;
                unsigned char *o = rgb + (y * 240 + i) * 3;
                o[0] = (unsigned char)(r << 3 | r >> 2); o[1] = (unsigned char)(g << 2 | g >> 4); o[2] = (unsigned char)(b << 3 | b >> 2);
            }
        }
        char name[512];
        snprintf(name, sizeof name, "%s/f%04d.ppm", argv[1], f);
        FILE *o = fopen(name, "wb");
        if (!o) return 1;
        fprintf(o, "P6\n240 240\n255\n");
        fwrite(rgb, 1, sizeof rgb, o);
        fclose(o);
    }
    return 0;
}
