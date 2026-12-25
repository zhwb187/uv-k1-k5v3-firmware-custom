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

#include "driver/keyboard.h"
#include "ime_cn.h"
#include "scheduler.h"

#define IME_CAP_MAX 64u
#define IME_TAP_TIMEOUT_10MS 100u   /* a multi-tapped character is final after 1 s without a key */

/* T9 digit of the letters a..z */
static const char kT9[] = "22233344455566677778889999";

/* multi-tap keys: the digit is the last character */
static const char *const kEnMap[10] = {
    " 0",                           /* KEY_0 */
    ".,-()@/\\+=*#<>[]~1",          /* KEY_1 */
    "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9"
};

static ime_mode_t gMode;
static uint8_t    gCap = IME_NAME_LEN;     /* bytes of the text being edited */
static uint8_t    gPageSize = IME_PAGE;    /* 9 (full layout) or 4 (compact) */
static char       gT9[IME_MAX_T9 + 1];     /* typed keys, '2'..'9' */
static uint8_t    gT9Len;
static uint16_t   gCand[IME_MAX_CAND];     /* pinyin table records matching the typed keys */
static uint8_t    gCandCnt;
static uint8_t    gSel;                    /* selected pinyin */
static uint8_t    gPage;                   /* page of characters of the selected pinyin */
static bool       gPick;                   /* choosing the character */
static uint8_t    gLastKey = 255;          /* EN multi-tap */
static uint8_t    gCharIdx;
static uint32_t   gTapTick;                /* SCHEDULER_GetTick10ms() of the last multi-tap press */

static void Rebuild(void);

static bool IsHi(char c)
{
    const uint8_t u = (uint8_t)c;
    return u >= 0xA1u && u != 0xFFu;
}

/* Start and length of the character containing byte i; the text is parsed from the left, a
 * character is a pair of high bytes or a single byte. */
static uint8_t CharStartLen(const char *n, int i, uint8_t *len)
{
    uint8_t p = 0;

    while (p < gCap)
    {
        const uint8_t l = (IsHi(n[p]) && (uint8_t)(p + 1u) < gCap && IsHi(n[p + 1u])) ? 2u : 1u;

        if (i < (int)(p + l))
        {
            *len = l;
            return p;
        }
        p = (uint8_t)(p + l);
    }
    *len = 1;
    return (uint8_t)i;
}

static void ClearTyped(void)
{
    gT9Len = 0;
    gT9[0] = '\0';
    gCandCnt = 0;
    gSel = 0;
    gPage = 0;
    gPick = false;
}

void IME_Begin(ime_layout_t layout)
{
    gCap = IME_NAME_LEN;
    gPageSize = (layout == IME_LAYOUT_COMPACT) ? 4u : IME_PAGE;
    gMode = IME_MODE_EN;
    gLastKey = 255;
    gCharIdx = 0;
    ClearTyped();
}

/* The character being multi-tapped is final (the caller moved the cursor). */
void IME_Settle(void)
{
    gLastKey = 255;
}

void IME_SetMode(ime_mode_t mode)
{
    gMode = mode;
    gLastKey = 255;
    ClearTyped();
}

ime_mode_t IME_Mode(void)
{
    return gMode;
}

void IME_ToggleMode(void)
{
    IME_SetMode(gMode == IME_MODE_EN ? IME_MODE_PY : IME_MODE_EN);
}

uint8_t IME_PageSize(void)
{
    return gPageSize;
}

/* ---------------- text buffer ---------------- */

void IME_NameBreakPair(char *name, int i)
{
    uint8_t len;

    if (i < 0 || i >= (int)gCap)
        return;

    const uint8_t s = CharStartLen(name, i, &len);
    if (len == 2u)
    {
        name[s] = ' ';
        name[s + 1u] = ' ';
    }
}

uint8_t IME_CharLenAt(const char *name, int i)
{
    uint8_t len;

    if (i < 0 || i >= (int)gCap)
        return 1;

    const uint8_t s = CharStartLen(name, i, &len);
    return (uint8_t)(s + len - i);
}

void IME_AlignCursor(const char *name, int *cursor)
{
    uint8_t len;

    if (*cursor < 0 || *cursor >= (int)gCap)
        return;
    *cursor = CharStartLen(name, *cursor, &len);
}

/* Insert mode: open a gap of n blanks at c by pushing the text right. It only works when the last
 * n bytes are blanks (nothing is ever pushed out of the field); c must be a character start. */
static bool InsertGap(char *name, int c, uint8_t n)
{
    if (c < 0 || c + n > (int)gCap)
        return false;
    for (uint8_t i = 0; i < n; i++)
        if (name[gCap - 1u - i] != ' ')
            return false;

    memmove(name + c + n, name + c, gCap - c - n);
    memset(name + c, ' ', n);
    return true;
}

/* The cursor after the character it is on, never past the last cell. */
static void StepRight(const char *name, int *cursor)
{
    *cursor += IME_CharLenAt(name, *cursor);
    if (*cursor > (int)gCap)
        *cursor = (int)gCap;                    /* the cursor may stand after the last cell (field full) */
}

void IME_Delete(char *name, int *cursor)
{
    uint8_t len;
    int i;

    if (gMode == IME_MODE_EN && gLastKey != 255)
        StepRight(name, cursor);                /* the character just typed is the one to delete */
    gLastKey = 255;
    i = *cursor;

    if (gMode == IME_MODE_PY)
    {
        if (gPick)
            return;
        if (gT9Len)
        {   /* drop the last typed key */
            gT9[--gT9Len] = '\0';
            Rebuild();
            return;
        }
    }

    /* The character before the cursor; at the first position there is nothing to delete. */
    if (i > (int)gCap)
        i = (int)gCap;
    if (i <= 0)
        return;

    {
        const uint8_t s = CharStartLen(name, i - 1, &len);
        memmove(name + s, name + s + len, gCap - s - len);
        memset(name + gCap - len, ' ', len);
        *cursor = s;
        return;
    }

    /* The cursor cannot go past the last cell: when the field is full it stays on the last character,
     * and that is the one to delete. Otherwise the character before the cursor (or the one under it
     * at the start of the text). */
    uint8_t s = CharStartLen(name, i, &len);
    if (!(i > 0 && name[gCap - 1u] != ' ' && (uint8_t)(s + len) == gCap))
        s = CharStartLen(name, i > 0 ? i - 1 : 0, &len);

    memmove(name + s, name + s + len, gCap - s - len);
    memset(name + gCap - len, ' ', len);
    if (i > 0)
        *cursor = s;
}

/* ---------------- EN multi-tap ---------------- */

static uint8_t LeadingLetters(const char *map)
{
    uint8_t l = 0;

    while (map[l] >= 'a' && map[l] <= 'z')
        l++;
    return l;
}

/* The order on one key: the digit (the last character of the map), the other characters
 * (space, symbols), the upper case letters, the lower case letters: "abc2" -> 2 A B C a b c */
uint8_t IME_EnCount(const char *map)
{
    return (uint8_t)(strlen(map) + LeadingLetters(map));
}

char IME_EnChar(const char *map, uint8_t index)
{
    const uint8_t l = LeadingLetters(map);
    const uint8_t len = (uint8_t)strlen(map);
    const uint8_t s = (uint8_t)(len - l - 1u);  /* characters between the letters and the digit */

    if (index == 0)
        return map[len - 1u];                   /* digit */
    index--;
    if (index < s)
        return map[l + index];                  /* space, symbols */
    index = (uint8_t)(index - s);
    if (index < l)
        return (char)(map[index] - 32);         /* upper case */
    return map[index - l];                      /* lower case */
}

/* ---------------- PY ---------------- */

/* the pinyin table records whose T9 code is exactly the typed keys */
static void Rebuild(void)
{
    char key[CN_PINYIN_KEY_MAX + 1];
    uint16_t first;
    uint8_t cnt;
    const uint16_t n = CN_PINYIN_RecordCount();

    gCandCnt = 0;
    gSel = 0;
    gPage = 0;

    for (uint16_t r = 0; r < n && gCandCnt < IME_MAX_CAND; r++)
    {
        if (!CN_PINYIN_Record(r, key, &first, &cnt) || cnt == 0)
            continue;

        uint8_t k = 0;
        while (key[k] && k < gT9Len && kT9[key[k] - 'a'] == gT9[k])
            k++;
        if (k == gT9Len && key[k] == '\0')
            gCand[gCandCnt++] = r;
    }
}

static bool PickHanzi(uint8_t k, char *name, int *cursor)
{
    char key[CN_PINYIN_KEY_MAX + 1];
    uint16_t first, gb;
    uint8_t cnt;

    if (gCandCnt == 0 || !CN_PINYIN_Record(gCand[gSel], key, &first, &cnt))
        return false;

    const uint16_t idx = (uint16_t)gPage * gPageSize + k;
    if (idx >= cnt)
        return false;
    if (*cursor < 0 || *cursor > (int)gCap - 2)
        return false;                           /* a character needs two free bytes */

    CN_PINYIN_Entries((uint16_t)(first + idx), 1, &gb);

    if (!InsertGap(name, *cursor, 2u))
        return false;                           /* full: nothing is overwritten */
    name[*cursor] = (char)(gb >> 8);
    name[*cursor + 1] = (char)(gb & 0xFFu);

    *cursor += 2;
    if (*cursor > (int)gCap)
        *cursor = (int)gCap;

    ClearTyped();
    return true;
}

bool IME_PyDigit(uint8_t digit, char *name, int *cursor)
{
    if (gPick)
        return (digit >= 1u && digit <= gPageSize) ? PickHanzi((uint8_t)(digit - 1u), name, cursor) : false;

    if (digit == 0)
    {   /* space only */
        if (*cursor < 0 || *cursor >= (int)gCap)
            return false;
        if (!InsertGap(name, *cursor, 1u))
            return false;
        if (*cursor < (int)gCap)
            (*cursor)++;
        return true;
    }

    if (digit < 2u || gT9Len >= IME_MAX_T9)
        return false;

    gT9[gT9Len++] = (char)('0' + digit);
    gT9[gT9Len] = '\0';
    Rebuild();
    return true;
}

bool IME_PyUpDown(int8_t direction)
{
    if (gPick)
    {
        char key[CN_PINYIN_KEY_MAX + 1];
        uint16_t first;
        uint8_t cnt;

        if (gCandCnt && CN_PINYIN_Record(gCand[gSel], key, &first, &cnt))
        {
            const uint8_t pages = (uint8_t)((cnt + gPageSize - 1u) / gPageSize);
            gPage = (uint8_t)((gPage + pages + (direction > 0 ? 1 : -1)) % pages);
        }
        return true;
    }

    if (gCandCnt)
    {
        gSel = (uint8_t)((gSel + gCandCnt + (direction > 0 ? 1 : -1)) % gCandCnt);
        gPage = 0;
    }
    return true;
}

bool IME_PyMenu(void)
{
    if (gMode != IME_MODE_PY)
        return false;
    if (gPick)
        return true;                            /* already choosing */
    if (gT9Len == 0 || gCandCnt == 0)
        return false;                           /* nothing typed: MENU moves the cursor */

    gPick = true;
    gPage = 0;
    return true;
}

bool IME_PyExit(void)
{
    if (gMode != IME_MODE_PY)
        return false;
    if (gPick)
    {
        gPick = false;
        return true;
    }
    if (gT9Len)
    {
        ClearTyped();
        return true;
    }
    return false;
}

/* ---------------- the state machine for callers that have their own field ---------------- */

uint8_t IME_Key(uint8_t key, bool held, char *buf, uint8_t cap, uint8_t *cursor)
{
    int c = *cursor;
    uint8_t ev = 0;

    if (cap < 2u || cap > IME_CAP_MAX)
        return 0;
    gCap = cap;
    if (c > (int)cap)
        c = (int)cap;

    if (key == KEY_INVALID)
    {   /* poll: the multi-tap times out by itself, the character is final and the cursor moves past it */
        if (gMode == IME_MODE_EN && gLastKey != 255 &&
            (uint32_t)(SCHEDULER_GetTick10ms() - gTapTick) >= IME_TAP_TIMEOUT_10MS)
        {
            StepRight(buf, &c);
            gLastKey = 255;
            ev = IME_EV_USED | IME_EV_CHANGED;
        }
    }
    else if (key <= KEY_9)
    {
        if (gMode == IME_MODE_PY)
        {
            if (!held && IME_PyDigit(key, buf, &c))
                ev = IME_EV_USED | IME_EV_CHANGED | IME_EV_REDRAW;
        }
        else if (held)
        {   /* long press: the digit itself, inserted */
            if (gLastKey != 255)
                StepRight(buf, &c);
            if (InsertGap(buf, c, 1u))
            {
                buf[c] = (char)('0' + key);
                StepRight(buf, &c);
                ev = IME_EV_USED | IME_EV_CHANGED;
            }
            gLastKey = 255;
        }
        else
        {   /* multi-tap: the first press inserts, repeating the key changes that character */
            if (key != gLastKey)
            {
                if (gLastKey != 255)
                    StepRight(buf, &c);         /* the previous character is settled */
                if (InsertGap(buf, c, 1u))
                {
                    gLastKey = key;
                    gCharIdx = 0;
                }
                else
                    gLastKey = 255;             /* full */
            }
            else if (++gCharIdx >= IME_EnCount(kEnMap[key]))
                gCharIdx = 0;

            if (gLastKey == key)
            {
                gTapTick = SCHEDULER_GetTick10ms();
                buf[c] = IME_EnChar(kEnMap[key], gCharIdx);
                ev = IME_EV_USED | IME_EV_CHANGED;
            }
        }
    }
    else if (key == KEY_F)
    {
        if (held)
        {
            if (gLastKey != 255)
                StepRight(buf, &c);
            if (InsertGap(buf, c, 1u))
            {
                buf[c] = '#';
                StepRight(buf, &c);
                ev = IME_EV_USED | IME_EV_CHANGED;
            }
            gLastKey = 255;
        }
        else
        {
            IME_ToggleMode();
            ev = IME_EV_USED | IME_EV_REDRAW;
        }
    }
    else if (key == KEY_STAR)
    {
        if (!held)
        {
            int ci = c;
            IME_Delete(buf, &ci);
            c = ci;
            gLastKey = 255;
            ev = IME_EV_USED | IME_EV_CHANGED | IME_EV_REDRAW;
        }
    }
    else if (key == KEY_UP || key == KEY_DOWN)
    {
        if (gMode == IME_MODE_PY && gT9Len)
        {   /* pinyin typed: DOWN next pinyin / page, UP previous */
            IME_PyUpDown(key == KEY_DOWN ? 1 : -1);
            ev = IME_EV_USED | IME_EV_REDRAW;
        }
        else
        {   /* UP: cursor to the previous character, DOWN: to the next; both wrap around the text */
            uint8_t end = cap;

            while (end && buf[end - 1u] == ' ')
                end--;
            int e = end;
            IME_AlignCursor(buf, &e);

            if (key == KEY_DOWN)
                c = (c >= e) ? 0 : c + IME_CharLenAt(buf, c);
            else if (c == 0)
                c = e;
            else
            {
                c--;
                IME_AlignCursor(buf, &c);
            }
            gLastKey = 255;
            ev = IME_EV_USED | IME_EV_CHANGED;
        }
    }
    else if (key == KEY_MENU && !held)
    {   /* choose the character; with nothing typed the caller decides (confirm) */
        if (IME_PyMenu())
            ev = IME_EV_USED | IME_EV_REDRAW;
    }
    else if (key == KEY_EXIT && !held)
    {   /* only drops the typed pinyin / the choice; otherwise the caller decides (back) */
        if (IME_PyExit())
            ev = IME_EV_USED | IME_EV_REDRAW;
    }

    *cursor = (uint8_t)c;
    return ev;
}

/* ---------------- for the panel ---------------- */

bool IME_InPick(void)
{
    return gPick;
}

uint8_t IME_CandCount(void)
{
    return gCandCnt;
}

bool IME_PinyinKey(uint8_t i, char key[CN_PINYIN_KEY_MAX + 1])
{
    uint16_t first;
    uint8_t cnt;

    if (i >= gCandCnt)
        return false;
    return CN_PINYIN_Record(gCand[(gSel + i) % gCandCnt], key, &first, &cnt);
}

uint8_t IME_HanziPage(uint16_t gb[IME_PAGE])
{
    char key[CN_PINYIN_KEY_MAX + 1];
    uint16_t first;
    uint8_t cnt;

    if (gCandCnt == 0 || !CN_PINYIN_Record(gCand[gSel], key, &first, &cnt))
        return 0;

    const uint16_t start = (uint16_t)gPage * gPageSize;
    if (start >= cnt)
        return 0;

    uint8_t n = (uint8_t)(cnt - start);
    if (n > gPageSize)
        n = gPageSize;
    CN_PINYIN_Entries((uint16_t)(first + start), n, gb);
    return n;
}
