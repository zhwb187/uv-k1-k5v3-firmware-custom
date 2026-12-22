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

/* Drawing of the input method: the candidate panel and the mode badge. The input field itself
 * (the text, the cursor) is drawn by the caller. All positions are frame buffer pages (8 rows
 * each, page 0 is just below the status line) or frame buffer rows. */

#include <string.h>

#include "driver/st7565.h"
#include "ime_cn.h"
#include "ui/helper.h"

#define IME_LINE_CHARS 18u        /* characters of 7 columns that fit the pinyin line */

uint8_t IME_PanelPages(void)
{
    return (IME_PageSize() == 4u) ? 3u : 5u;
}

/* One row of candidates: digit (8 columns) + character (16 columns) per item. */
static void DrawRow(const uint16_t *gb, uint8_t first, uint8_t count, uint8_t page)
{
    for (uint8_t k = 0; k < count; k++)
    {
        const uint8_t x = (uint8_t)(k * 24u);
        const char num[2] = { (char)('1' + first + k), '\0' };

        UI_PrintString(num, x, 0, page, 8);
        CN_DrawBig(gb[first + k], gFrameBuffer[page] + x + 8, gFrameBuffer[page + 1] + x + 8,
                   (uint8_t)(LCD_WIDTH - (x + 8u)));
    }
}

/* " >" and as many of the pinyin as fit in `limit` characters, two spaces apart; returns how many. */
static uint8_t BuildPinyinLine(char *line, uint8_t limit)
{
    uint8_t len = 0, shown = 0;

    line[len++] = ' ';
    line[len++] = '>';
    for (uint8_t i = 0; i < IME_CandCount(); i++)
    {
        char key[CN_PINYIN_KEY_MAX + 1];

        if (!IME_PinyinKey(i, key))
            break;

        const uint8_t kl = (uint8_t)strlen(key);
        if (len + kl + (i ? 2u : 0u) > limit)
            break;
        if (i)
        {
            line[len++] = ' ';
            line[len++] = ' ';
        }
        memcpy(line + len, key, kl);
        len += kl;
        shown++;
    }
    line[len] = '\0';
    return shown;
}

void IME_DrawPanel(uint8_t page)
{
    uint16_t gb[IME_PAGE];
    char     line[24];

    if (IME_Mode() != IME_MODE_PY || page + IME_PanelPages() > FRAME_LINES)
        return;

    /* pinyin line (small font): " >" then the matching pinyin, two spaces apart. When they do not
     * all fit the line ends with " ~" (a space and a tilde), the last pinyin that fits is cut
     * early enough to leave room for it. */
    if (BuildPinyinLine(line, IME_LINE_CHARS) < IME_CandCount())
    {
        BuildPinyinLine(line, IME_LINE_CHARS - 2u);
        const uint8_t l = (uint8_t)strlen(line);
        line[l] = ' ';
        line[l + 1u] = '~';
        line[l + 2u] = '\0';
    }
    UI_PrintStringSmallNormal(line, 0, 0, page);

    /* choosing a character: the pinyin whose characters are shown is the first one, show it inverted
     * (2 characters " >" of 7 columns come first) */
    if (IME_InPick())
    {
        char key[CN_PINYIN_KEY_MAX + 1];

        if (IME_PinyinKey(0, key))
        {
            const uint8_t x0 = 14u;
            uint8_t x1 = (uint8_t)(x0 + strlen(key) * 7u);
            if (x1 > LCD_WIDTH)
                x1 = LCD_WIDTH;
            for (uint8_t x = x0; x < x1; x++)
                gFrameBuffer[page][x] ^= 0xFFu;
        }
    }

    /* characters: 1..5 on the first row, 6..9 on the second (full layout), or 1..4 (compact) */
    const uint8_t cnt = IME_HanziPage(gb);
    if (IME_PageSize() == 4u)
        DrawRow(gb, 0, cnt, (uint8_t)(page + 1u));
    else
    {
        DrawRow(gb, 0, cnt > 5u ? 5u : cnt, (uint8_t)(page + 1u));
        if (cnt > 5u)
            DrawRow(gb, 5, (uint8_t)(cnt - 5u), (uint8_t)(page + 3u));
    }
}

/* "PY" / "EN" on a 19 x 9 block, white on black, the four corner points blank. The block starts
 * at frame buffer row y and may straddle two pages. */
void IME_DrawBadge(uint8_t x, uint8_t y)
{
    uint8_t g[24];

    if ((unsigned)x + 19u > LCD_WIDTH || (unsigned)y + 9u > FRAME_LINES * 8u)
        return;

    memset(g, 0, sizeof(g));
    UI_PrintStringSmallBufferNormal(IME_Mode() == IME_MODE_PY ? "PY" : "EN", g + 2);

    const uint8_t page  = (uint8_t)(y >> 3);
    const uint8_t shift = (uint8_t)(y & 7u);

    for (uint8_t c = 0; c < 19u; c++)
    {
        /* row 0 and row 8 black, rows 1..7 the inverted 7 pixel high glyph */
        uint16_t v = 0x101u | (uint16_t)((~g[c] & 0x7Fu) << 1);
        if (c == 0 || c == 18u)
            v &= (uint16_t)~0x101u;                 /* the four corners stay blank */

        const uint16_t mask = (uint16_t)(0x1FFu << shift);
        const uint16_t val  = (uint16_t)(v << shift);

        gFrameBuffer[page][x + c] = (uint8_t)((gFrameBuffer[page][x + c] & ~mask) | (val & 0xFFu));
        if (page + 1u < FRAME_LINES)
            gFrameBuffer[page + 1u][x + c] =
                (uint8_t)((gFrameBuffer[page + 1u][x + c] & ~(mask >> 8)) | (val >> 8));
    }
}
