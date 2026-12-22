/* SPDX-License-Identifier: GPL-3.0-only */
/* The crate: the records an FM-1 holds, put there by the record store. Part of app.c (included there).
 *
 * 32 slots of 8 KiB in the flash's data area, each empty or one record's file (core/lf_rec.h), read in place. A slot
 * counts only when its file checks whole (lf_rec_open), so a write cut short leaves an empty slot, not a wrong
 * record. The records play in the slots' order; with none, the firmware's own play.
 *
 * The store talks SysEx, F0 7D 4C 52 <command> ... F7, a frame and its answer at a time, every byte under 0x80:
 *   01                     open the store. The needle lifts and stays up until it closes.   -> 41 version slots
 *   02 slot                what a slot holds        -> 42 slot 0 | 42 slot 1 crc*5 len*2 name
 *   03 slot len*2 crc*5    a file is coming: the slot is erased (or it holds that file already)
 *                                                    -> 43 slot 0 send it | 43 slot 2 held already | 43 slot e (5: say 01 first; 3: too long)
 *   04 slot off*2 data     its bytes from off on, in order, eight bytes for every seven (the first holds their top bits)
 *                                                    -> 44 slot next*2 | 44 slot 7F 7F out of turn
 *   05 slot                all sent: checked        -> 45 slot 0 a record | 45 slot e (10 + why not, lf_rec.h)
 *   06 slot                empty the slot           -> 46 slot 0
 *   07                     close the store: the records are counted again   -> 47 how many
 *   08                     which firmware is this? Asked at any time: the store stays as it is, the needle too
 *                                                    -> 48 version slots build*5 name (CRATE_WHO: "LO-FM 0.4.0", "LO-FM DEV")
 *                          build is the build's own number (FM1B_BUILD: base/tools/build.py prints it as "build"), so two
 *                          builds of one version can be told apart. A firmware from before this command says nothing.
 * A number in two bytes is its high seven bits, then its low seven; in five, the same from the top.
 * A store that goes quiet for CRATE_QUIET_MS is closed for it. */
#include "lf_rec.h"

#define CRATE_BASE 0x97000u
#define CRATE_SLOTS 32
#define CRATE_SLOT 8192u
#define CRATE_QUIET_MS 4000u
#ifndef APP_VERSION
#define APP_VERSION "DEV"                        /* (a release build passes its own: base/tools/build.py --release) */
#endif
#ifndef FM1B_BUILD
#define FM1B_BUILD 0u                            /* (the emulator's build has none) */
#endif
#define CRATE_WHO APP_NAME " " APP_VERSION
_Static_assert(sizeof CRATE_WHO <= 32, "the firmware's name and version fit the answer");
_Static_assert(CRATE_SLOT == LF_REC_MAX && CRATE_BASE >= PLAT_DATA_LO && CRATE_BASE + CRATE_SLOTS * CRATE_SLOT <= 0xDC000u,
               "the crate lies in the data area, under the store's objects");

static LfRec crate_rec[CRATE_SLOTS];             /* each slot's record as the engine takes it (its bytes stay in the flash) */
static uint8_t crate_has[CRATE_SLOTS];
static const LfTrack *crate_list[CRATE_SLOTS];   /* the records, in the slots' order */
static const uint8_t *crate_cov[CRATE_SLOTS];    /* and their covers */
static const LfRec *crate_pic[CRATE_SLOTS];      /* the record itself where its cover is a smooth one, else 0 */
static const uint8_t *crate_fx[CRATE_SLOTS];     /* and what moves on each */
static int32_t crate_n;
static volatile uint8_t crate_open;              /* the store is open: the interrupt plays nothing and says so (crate_seen) */
static volatile uint8_t crate_seen;
static uint32_t crate_at;                        /* plat_ms at the store's last frame */
static int32_t crate_slot = -1;                  /* the slot being written, and how far */
static uint32_t crate_next, crate_len;

static void crate_scan(void)
{
    int32_t s;
    crate_n = 0;
    for (s = 0; s < CRATE_SLOTS; s++) {
        const uint8_t *p = plat_data(CRATE_BASE + (uint32_t)s * CRATE_SLOT);
        crate_has[s] = p && lf_rec_open(p, CRATE_SLOT, &crate_rec[s]) == LF_REC_OK;
        if (crate_has[s]) {
            crate_cov[crate_n] = crate_rec[s].cover;
            crate_pic[crate_n] = crate_rec[s].pic ? &crate_rec[s] : 0;
            crate_fx[crate_n] = crate_rec[s].fx;
            crate_list[crate_n++] = &crate_rec[s].track;
        }
    }
}

static void crate_answer(uint8_t cmd, const uint8_t *body, uint32_t n)
{
    uint8_t f[48];
    uint32_t i;
    f[0] = 0xF0u; f[1] = 0x7Du; f[2] = 0x4Cu; f[3] = 0x52u; f[4] = cmd;
    for (i = 0; i < n && i < sizeof f - 6u; i++)
        f[5u + i] = body[i] & 0x7Fu;
    f[5u + i] = 0xF7u;
    plat_sysex_send(f, 6u + i);
}

static void crate_close(void);

/* a SysEx frame (APP_SYSEX: the bytes between F0 and F7), in the main loop. 1: the store's */
static int crate_sysex(const uint8_t *p, uint32_t n)
{
    uint8_t a[40];
    uint32_t slot, at;
    if (n < 4u || p[0] != 0x7Du || p[1] != 0x4Cu || p[2] != 0x52u)
        return 0;
    slot = n > 4u ? p[4] : 0xFFu;
    at = CRATE_BASE + slot * CRATE_SLOT;
    a[0] = (uint8_t)slot;
    if (p[3] == 0x08u) {                         /* who is asked: not the store's business, so its clock is left alone */
        static const char who[] = CRATE_WHO;
        const uint32_t b = FM1B_BUILD;
        uint32_t i;
        a[0] = 1; a[1] = CRATE_SLOTS;
        a[2] = (uint8_t)(b >> 28); a[3] = (uint8_t)(b >> 21); a[4] = (uint8_t)(b >> 14); a[5] = (uint8_t)(b >> 7); a[6] = (uint8_t)b;
        for (i = 0; who[i]; i++)
            a[7u + i] = (uint8_t)who[i];
        crate_answer(0x48, a, 7u + i);
        return 1;
    }
    crate_at = plat_ms();
    switch (p[3]) {
    case 0x01:
        crate_open = 1;
        crate_slot = -1;
        a[0] = 1; a[1] = CRATE_SLOTS;
        crate_answer(0x41, a, 2);
        break;
    case 0x02:
        if (slot >= CRATE_SLOTS)
            break;
        a[1] = crate_has[slot];
        if (crate_has[slot]) {
            const LfRec *r = &crate_rec[slot];
            uint32_t i;
            a[2] = (uint8_t)(r->crc >> 28); a[3] = (uint8_t)(r->crc >> 21); a[4] = (uint8_t)(r->crc >> 14);
            a[5] = (uint8_t)(r->crc >> 7); a[6] = (uint8_t)r->crc; a[7] = (uint8_t)(r->len >> 7); a[8] = (uint8_t)r->len;
            for (i = 0; r->track.name[i] && i < LF_REC_NAME; i++)
                a[9u + i] = (uint8_t)r->track.name[i];
            crate_answer(0x42, a, 9u + i);
        } else
            crate_answer(0x42, a, 2);
        break;
    case 0x03: {
        uint32_t len, crc;
        if (slot >= CRATE_SLOTS || n < 12u)
            break;
        len = (uint32_t)p[5] << 7 | p[6];
        crc = (uint32_t)p[7] << 28 | (uint32_t)p[8] << 21 | (uint32_t)p[9] << 14 | (uint32_t)p[10] << 7 | p[11];
        crate_slot = -1;
        if (!crate_open || !crate_seen)          /* not until the interrupt has let go of the records */
            a[1] = 5;
        else if (len < 44u || len > CRATE_SLOT)
            a[1] = 3;
        else if (crate_has[slot] && crate_rec[slot].crc == crc && crate_rec[slot].len == len)
            a[1] = 2;
        else {
            crate_has[slot] = 0;
            a[1] = plat_data_erase(at) || plat_data_erase(at + 0x1000u) ? 4 : 0;
            if (!a[1]) {
                crate_slot = (int32_t)slot; crate_next = 0; crate_len = len;
            }
        }
        crate_answer(0x43, a, 2);
        break;
    }
    case 0x04: {
        static uint8_t raw[560];
        uint32_t off, i, m = 0, top = 0;
        if (slot >= CRATE_SLOTS || n < 8u)
            break;
        off = (uint32_t)p[5] << 7 | p[6];
        for (i = 7u; i < n && m < sizeof raw; i++) {          /* eight for seven: the first of each eight is the top bits */
            if ((i - 7u) % 8u == 0u)
                top = p[i];
            else
                raw[m++] = (uint8_t)(p[i] | (top >> ((i - 7u) % 8u - 1u) & 1u) << 7);
        }
        if ((int32_t)slot != crate_slot || off != crate_next || !m || off + m > crate_len ||
            plat_data_write(at + off, raw, m)) {
            crate_slot = -1;                                    /* out of turn, too much, or the flash refused: begin again */
            a[1] = 0x7Fu; a[2] = 0x7Fu;
        } else {
            crate_next += m;
            a[1] = (uint8_t)(crate_next >> 7); a[2] = (uint8_t)crate_next;
        }
        crate_answer(0x44, a, 3);
        break;
    }
    case 0x05: {
        int e = 9;
        if (slot >= CRATE_SLOTS)
            break;
        if ((int32_t)slot == crate_slot && crate_next == crate_len)
            e = lf_rec_open(plat_data(at), CRATE_SLOT, &crate_rec[slot]);
        crate_has[slot] = e == LF_REC_OK;
        crate_slot = -1;
        a[1] = e ? (uint8_t)(10 + e) : 0;
        crate_answer(0x45, a, 2);
        break;
    }
    case 0x06: {
        uint8_t none[4] = {0, 0, 0, 0};          /* on the stack: the flash is written from RAM only, and a const is in flash */
        if (slot >= CRATE_SLOTS)
            break;
        a[1] = 5;
        if (crate_open && crate_seen) {                         /* its first four bytes to 0: no erase, and no record */
            crate_has[slot] = 0;
            a[1] = plat_data_write(at, none, 4) ? 4 : 0;
        }
        crate_answer(0x46, a, 2);
        break;
    }
    case 0x07:
        crate_close();
        a[0] = (uint8_t)crate_n;
        crate_answer(0x47, a, 1);
        break;
    default:
        break;
    }
    return 1;
}
