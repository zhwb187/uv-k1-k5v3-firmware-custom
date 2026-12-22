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

#include <string.h>

#include "cn_font.h"
#include "driver/py25q16.h"

#define COLS            94u
#define HAN_GLYPH_BYTES CN_HAN_GLYPH_BYTES
#define PY_HDR_SIZE     16u
#define PY_REC_SIZE     8u

static bool     gFontOk;
static bool     gPinyinOk;
static uint16_t gPinyinRecs;
static uint16_t gPinyinEntries;

static uint32_t Crc32(const uint8_t *p, uint32_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    while (n--)
    {
        crc ^= *p++;
        for (uint8_t k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static uint32_t Le32(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t Le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

void CN_FONT_Init(void)
{
    uint8_t h[64];

    gFontOk = false;
    gPinyinOk = false;

    /* font header: "CNF1" ("CNF2" for the 14x14 build), version 1, 64-byte header, CRC-32 of the first 60 bytes */
    PY25Q16_ReadBufferSafe(CN_FONT_BASE, h, sizeof(h));
    if (memcmp(h, CN_FONT_MAGIC, 4) == 0 && Le16(h + 4) == 1u && Le16(h + 6) == 64u &&
        Crc32(h, 60) == Le32(h + 60) &&
        Le32(h + 8)  == CN_SYM_BASE   && Le32(h + 16) == CN_HAN_BASE &&
        Le32(h + 24) == CN_SMALL_BASE && Le32(h + 32) == CN_PINYIN_BASE)
        gFontOk = true;

    /* pinyin header: "CNP1", version 1, nrec, nent, header size 16, payload CRC */
    PY25Q16_ReadBufferSafe(CN_PINYIN_BASE, h, PY_HDR_SIZE);
    if (memcmp(h, "CNP1", 4) == 0 && Le16(h + 4) == 1u && Le16(h + 10) == PY_HDR_SIZE)
    {
        gPinyinRecs    = Le16(h + 6);
        gPinyinEntries = Le16(h + 8);
        gPinyinOk = (PY_HDR_SIZE + (uint32_t)gPinyinRecs * PY_REC_SIZE +
                     (uint32_t)gPinyinEntries * 2u) <= CN_PINYIN_SIZE;
    }
}

bool CN_FONT_IsValid(void)   { return gFontOk; }
bool CN_PINYIN_IsValid(void) { return gPinyinOk; }

/* GB2312 code -> row/column (1-based). */
static bool GbPos(uint16_t gb, uint8_t *r, uint8_t *c)
{
    const uint8_t hi = (uint8_t)(gb >> 8), lo = (uint8_t)gb;

    if (hi <= 0xA0u || lo <= 0xA0u || lo > 0xA0u + COLS)
        return false;
    *r = hi - 0xA0u;
    *c = lo - 0xA0u;
    return true;
}

#ifdef ENABLE_FEAT_F4HWN_CN14
/* 23 bytes = 13 columns (2..14) x 14 bits (rows 1..14), LSB first -> 16x16 page layout. */
#define UNPACK_COLS 13u
#define UNPACK_BITS 14u
#define UNPACK_COL0 2u
#define UNPACK_ROW0 1u
#else
/* 18 bytes = 12 columns (2..13) x 12 bits (rows 2..13), LSB first -> 16x16 page layout. */
#define UNPACK_COLS 12u
#define UNPACK_BITS 12u
#define UNPACK_COL0 2u
#define UNPACK_ROW0 2u
#endif

static void Unpack12(const uint8_t *in, uint8_t *out)
{
    memset(out, 0, CN_BIG_BYTES);
    for (uint8_t i = 0; i < UNPACK_COLS; i++)
    {
        const uint16_t bit = (uint16_t)i * UNPACK_BITS;
        const uint8_t *p = in + (bit >> 3);
        const uint32_t w = p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
        const uint16_t col = (uint16_t)(((w >> (bit & 7u)) & ((1u << UNPACK_BITS) - 1u)) << UNPACK_ROW0);

        out[UNPACK_COL0 + i]      = (uint8_t)col;
        out[16u + UNPACK_COL0 + i] = (uint8_t)(col >> 8);
    }
}

bool CN_FONT_GetBig(uint16_t gb, uint8_t out[CN_BIG_BYTES])
{
    uint8_t r, c;

    if (!gFontOk || !GbPos(gb, &r, &c))
        return false;

    if (r >= 1u && r <= 9u)
    {
        PY25Q16_ReadBufferSafe(CN_SYM_BASE + ((uint32_t)(r - 1u) * COLS + (c - 1u)) * CN_BIG_BYTES,
                               out, CN_BIG_BYTES);
        return true;
    }
    if (r >= 16u && r <= 87u)
    {
        uint8_t buf[HAN_GLYPH_BYTES + 2];          /* 2 spare bytes: Unpack12 reads 3-byte windows */

        buf[HAN_GLYPH_BYTES] = buf[HAN_GLYPH_BYTES + 1] = 0;
        PY25Q16_ReadBufferSafe(CN_HAN_BASE + ((uint32_t)(r - 16u) * COLS + (c - 1u)) * HAN_GLYPH_BYTES,
                               buf, HAN_GLYPH_BYTES);
        Unpack12(buf, out);
        return true;
    }
    return false;
}

bool CN_FONT_GetSmall(uint16_t gb, uint8_t out[CN_SMALL_BYTES])
{
    uint8_t r, c;

    if (!gFontOk || !GbPos(gb, &r, &c))
        return false;

    if (!((r >= 1u && r <= 9u) || (r >= 16u && r <= 87u)))
        return false;

    const uint8_t k = (r <= 9u) ? (uint8_t)(r - 1u) : (uint8_t)(r - 7u);
    PY25Q16_ReadBufferSafe(CN_SMALL_BASE + ((uint32_t)k * COLS + (c - 1u)) * CN_SMALL_BYTES,
                           out, CN_SMALL_BYTES);
    return true;
}

uint16_t CN_PINYIN_RecordCount(void)
{
    return gPinyinOk ? gPinyinRecs : 0;
}

bool CN_PINYIN_Record(uint16_t index, char key[CN_PINYIN_KEY_MAX + 1],
                      uint16_t *first, uint8_t *count)
{
    uint8_t r[PY_REC_SIZE];

    if (!gPinyinOk || index >= gPinyinRecs)
        return false;

    PY25Q16_ReadBufferSafe(CN_PINYIN_BASE + PY_HDR_SIZE + (uint32_t)index * PY_REC_SIZE, r, sizeof(r));

    /* key: 5 bits per letter, a = 1 .. z = 26, first letter in the low bits */
    uint32_t k = Le32(r);
    uint8_t n = 0;
    while ((k & 31u) && n < CN_PINYIN_KEY_MAX)
    {
        key[n++] = (char)('a' - 1 + (k & 31u));
        k >>= 5;
    }
    key[n] = '\0';
    *first = Le16(r + 4);
    *count = r[6];
    return true;
}

void CN_PINYIN_Entries(uint16_t first, uint8_t n, uint16_t *gb)
{
    uint8_t b[2];

    for (uint8_t i = 0; i < n; i++)
    {
        PY25Q16_ReadBufferSafe(CN_PINYIN_BASE + PY_HDR_SIZE + (uint32_t)gPinyinRecs * PY_REC_SIZE +
                               ((uint32_t)first + i) * 2u, b, 2);
        gb[i] = (uint16_t)((b[0] << 8) | b[1]);          /* high byte first, as in GB2312 */
    }
}
uint16_t CN_WidthBig(const char *s, uint8_t ascii)
{
    uint16_t w = 0;

    while (*s)
    {
        if (CN_IsGb(s)) { w += CN_BIG_ADVANCE; s += 2; }
        else            { w += ascii;          s += 1; }
    }
    return w;
}

uint16_t CN_WidthSmall(const char *s, uint8_t ascii)
{
    uint16_t w = 0;

    while (*s)
    {
        if (CN_IsGb(s)) { w += CN_SMALL_ADVANCE; s += 2; }
        else            { w += ascii;            s += 1; }
    }
    return w;
}

void CN_DrawBig(uint16_t gb, uint8_t *top, uint8_t *bottom, uint8_t cols)
{
    uint8_t g[CN_BIG_BYTES];

    if (cols > 16u)
        cols = 16u;
    if (!CN_FONT_GetBig(gb, g))
        memset(g, 0, sizeof(g));
    memcpy(top, g, cols);
    memcpy(bottom, g + 16, cols);
}

void CN_DrawSmall(uint16_t gb, uint8_t *dst)
{
    if (!CN_FONT_GetSmall(gb, dst))
        memset(dst, 0, CN_SMALL_BYTES);
}
