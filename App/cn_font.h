/* Copyright 2026 F4HWN CN localisation
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 *     Unless required by applicable law or agreed to in writing, software
 *     distributed under the License is distributed on an "AS IS" BASIS,
 *     WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *     See the License for the specific language governing permissions and
 *     limitations under the License.
 */

/*
 * Chinese font and pinyin data in the external flash (ENABLE_FEAT_F4HWN_CN).
 * GB2312 code -> glyph. Data is produced by tools/cnfont/gen_cnfont.py.
 *
 *   0x012000  pinyin table        24 KiB   (header "CNP1")
 *   0x195000  font header          4 KiB   (header "CNF1")
 *   0x196000  big font, symbols   28 KiB   GB2312 rows 1..9,   32 B / glyph
 *   0x19D000  big font, hanzi    120 KiB   GB2312 rows 16..87, 18 B / glyph (12x12 packed)
 *   0x1BB000  small font 8x8      60 KiB   rows 1..9 + 16..87,  8 B / glyph
 *   0x1CA000  firmware assets (unchanged)
 *
 * ENABLE_FEAT_F4HWN_CN14 (14x14 glyph window, header "CNF2") keeps the pinyin table,
 * the small font and the firmware assets where they are, and packs the hanzi as
 * 13 columns x 14 rows (rows 1..14, 23 B / glyph, 152 KiB):
 *   0x18C000  font header          4 KiB   (header "CNF2")
 *   0x18D000  big font, symbols   28 KiB   (as above)
 *   0x194000  big font, hanzi    156 KiB   GB2312 rows 16..87, 23 B / glyph
 *   0x1BB000  small font 8x8      60 KiB   (as above)
 *
 * Row r = high byte - 0xA0, column c = low byte - 0xA0.
 */

#ifndef CN_FONT_H
#define CN_FONT_H

#include <stdbool.h>
#include <stdint.h>

#define CN_PINYIN_BASE   0x00012000u
#define CN_PINYIN_SIZE   0x00006000u
#ifdef ENABLE_FEAT_F4HWN_CN14
#define CN_FONT_BASE     0x0018C000u
#define CN_FONT_HDR_SIZE 0x00001000u
#define CN_SYM_BASE      0x0018D000u
#define CN_SYM_SIZE      0x00007000u
#define CN_HAN_BASE      0x00194000u
#define CN_HAN_SIZE      0x00027000u
#define CN_HAN_GLYPH_BYTES 23u
#define CN_FONT_MAGIC    "CNF2"
#else
#define CN_FONT_BASE     0x00195000u
#define CN_FONT_HDR_SIZE 0x00001000u
#define CN_SYM_BASE      0x00196000u
#define CN_SYM_SIZE      0x00007000u
#define CN_HAN_BASE      0x0019D000u
#define CN_HAN_SIZE      0x0001E000u
#define CN_HAN_GLYPH_BYTES 18u
#define CN_FONT_MAGIC    "CNF1"
#endif
#define CN_SMALL_BASE    0x001BB000u
#define CN_SMALL_SIZE    0x0000F000u
#define CN_FONT_END      0x001CA000u      /* == MB_ASSET_REGION_BASE */

#define CN_BIG_BYTES     32u              /* 16x16 glyph, page layout: 16 columns, 2 pages */
#define CN_SMALL_BYTES   8u               /* 8x8 glyph: 8 columns, bit0 = top row */
#define CN_PINYIN_KEY_MAX 6u

#define CN_BIG_ADVANCE   16u              /* a big (16x16) character takes 16 columns */
#define CN_SMALL_ADVANCE 8u               /* a small (8x8) character takes 8 columns */

/* Read and validate both headers. Cheap (two short reads); call once at boot
 * and again after the data was rewritten. The segment CRCs in the header are for
 * the host tools: a full check reads 200 KiB and is not done here. */
void CN_FONT_Init(void);
bool CN_FONT_IsValid(void);         /* fonts usable */
bool CN_PINYIN_IsValid(void);       /* pinyin table usable */

/* GB2312 code (high byte first, e.g. 0xD6D0 for the character "zhong").
 * Return false when the code has no glyph or the data is missing; out is then
 * untouched. */
bool CN_FONT_GetBig(uint16_t gb, uint8_t out[CN_BIG_BYTES]);
bool CN_FONT_GetSmall(uint16_t gb, uint8_t out[CN_SMALL_BYTES]);

/* ---- text helpers (strings hold ASCII and GB2312 double-byte characters) ----
 * A GB2312 character is two bytes, both >= 0xA1. Everything else is ASCII, one
 * byte per character, as before. */
static inline bool CN_IsGb(const char *s)
{
    return (uint8_t)s[0] >= 0xA1u && (uint8_t)s[1] >= 0xA1u;
}
static inline uint16_t CN_GbCode(const char *s)
{
    return (uint16_t)(((uint8_t)s[0] << 8) | (uint8_t)s[1]);
}

/* Width in columns: an ASCII byte takes `ascii` columns, a Chinese character
 * CN_BIG_ADVANCE / CN_SMALL_ADVANCE. */
uint16_t CN_WidthBig(const char *s, uint8_t ascii);
uint16_t CN_WidthSmall(const char *s, uint8_t ascii);

/* Draw one character at the given frame buffer columns. Big: up to 16 columns on
 * two pages (top, bottom); `cols` (1..16) is the room left on the line: the glyph
 * has 2-3 blank columns on each side, so a fifth character that starts 2 columns
 * short of the edge is still fully visible. Small: 8 columns on one page. A
 * character without glyph (or without font data) is drawn blank, so the layout
 * stays intact. */
void CN_DrawBig(uint16_t gb, uint8_t *top, uint8_t *bottom, uint8_t cols);
void CN_DrawSmall(uint16_t gb, uint8_t *dst);

/* Pinyin table: records are syllables (and initial-letter shortcuts), sorted by T9
 * key. key is lower case ASCII, NUL terminated. first/count index the entry list. */
uint16_t CN_PINYIN_RecordCount(void);
bool     CN_PINYIN_Record(uint16_t index, char key[CN_PINYIN_KEY_MAX + 1],
                          uint16_t *first, uint8_t *count);
/* Copy n entries from entry index `first` (GB2312 codes, high byte first). */
void     CN_PINYIN_Entries(uint16_t first, uint8_t n, uint16_t *gb);

#endif