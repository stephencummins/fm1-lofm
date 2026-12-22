/* SPDX-License-Identifier: GPL-3.0-only */
/* A record as a file: one track of LoFM-1's (lofm.h) with its cover, made by tools/track.py and read in place, from
   the flash or from memory. Nothing in a record is trusted: lf_rec_open checks every length, every place and every
   value the engine reads before the engine sees any of it, so a torn or made-up file is refused, never played.

   The file, little-endian, every place counted in bytes from its start:
      0  "LFR1"
      4  u16 its length (the cover too), u16 the version (1; 2: its cover is a smooth one)
      8  u32 CRC-32 of everything from 12 on
     12  u8 steps, kit, keys, sections        16  u8 loop_to, swing8, beats, shot
     20  f32 bpm      24  f32 swing      28  f32 the drums' level
     32  u16 where the name is, the credit, the beats' table, the sections' table
     40  u16 where the cover is (0: none)      42  u8 the bass (LF_BASS_*), the tune's instrument (LF_LEAD_*)
   (A firmware from before the vibraphone, the strings, the celesta, the upright bass and the trumpet refuses a record that names
   one: to it those are values it does not know.)
   The beats' table: for each beat eight u16, where its patterns are (kick, snare, hat, foot, shaker, sleigh, comp,
   bass), each a string of exactly `steps` characters and a 0.
   The sections' table: for each section 20 bytes: u8 bars, beat, parts, 0; u16 where its chords are (two a bar, five
   bytes each); then for the tune, the bells and the arp a u16 where and a u16 how many (six bytes a note, at an
   even place: LfNote as it is in memory).
   The cover: 16 colours (u16 each, as the screen takes them: RGB 5-6-5), then 80 rows of 80 pixels, two a byte, the
   left one in the high half.
   What moves on it (lf_scene.h), straight after the cover if there is any: "FX", u8 the weather (LF_WX_*), u8 how many
   lights (4 at most), then for each a u8 which of the 16 colours and a u8 how it changes (LF_LIGHT_*). A firmware
   from before this shows the cover still.
   A smooth cover (version 2, which a firmware from before 0.5 refuses): "JP", u16 its length, then a JPEG of 200 x 200
   (lf_pic.h). What moves on it follows at the next even place; it has no 16 colours, so it has no lights yet. */
#ifndef LF_REC_H
#define LF_REC_H
#include "lofm.h"

#define LF_REC_MAGIC 0x3152464Cu     /* "LFR1" */
#define LF_REC_MAX 8192u             /* a record's file is never longer (two sectors of the flash) */
#define LF_REC_SECS 12
#define LF_REC_BEATS 6
#define LF_REC_NAME 26               /* the longest name; a credit may be twice that */
#define LF_COVER_W 80
#define LF_COVER_BYTES (32u + LF_COVER_W * LF_COVER_W / 2u)

typedef struct {
    LfTrack track;                   /* what lf_play takes: its places are in the file, and in sec and beat below */
    LfSection sec[LF_REC_SECS];
    LfBeat beat[LF_REC_BEATS];
    const uint8_t *cover;            /* the colours, then the pixels (0: no cover) */
    const uint8_t *pic;              /* or the smooth cover, a JPEG (0: none) */
    const uint8_t *fx;               /* what moves on it, from its "FX" on (0: nothing) */
    uint32_t crc;                    /* the file's own: which record this is */
    uint16_t len, pic_len;
} LfRec;

uint32_t lf_crc32(const uint8_t *p, uint32_t n);
/* p: the file, at an even address, with `room` bytes that may be read. 0: a whole record of this kind (its length
   in *len if asked), else why not (LF_REC_E_*). Reads no further than the header until that says how long */
int lf_rec_check(const uint8_t *p, uint32_t room, uint32_t *len);
/* 0: r is the record, ready for lf_play(&r->track); r's places stay good for as long as p's bytes do. Else why not */
int lf_rec_open(const uint8_t *p, uint32_t room, LfRec *r);
enum { LF_REC_OK, LF_REC_E_MAGIC, LF_REC_E_LEN, LF_REC_E_CRC, LF_REC_E_HEAD, LF_REC_E_NAME, LF_REC_E_BEAT, LF_REC_E_SEC,
       LF_REC_E_CHORD, LF_REC_E_NOTE, LF_REC_E_COVER };
#endif
