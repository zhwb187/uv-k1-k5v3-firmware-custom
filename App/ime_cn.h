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
 * Text input method (ENABLE_FEAT_F4HWN_CN): EN and PY (T9 pinyin).
 *
 * The input method is split in three independent parts, so that the caller (the channel-name
 * editor, or an overlay app) decides where the input field and its content are drawn:
 *
 *   1. the state machine  IME_Key(): keys in, text and cursor out, working on the caller's buffer;
 *   2. the candidate panel IME_DrawPanel(): the pinyin line and the candidate characters, drawn
 *      from a frame buffer page the caller chooses, in one of two layouts;
 *   3. the mode badge     IME_DrawBadge(): "PY" / "EN", white on black, at a position the caller
 *      chooses.
 *
 * A Chinese character is two bytes (GB2312, both >= 0xA1) and takes two cells of the field; the
 * cursor is a byte position.
 *
 *  The cursor is an insertion point, 0..cap: it stands after the last cell when the field is full
 *  (typing is refused there). * deletes the character before the cursor, nothing at position 0.
 *  Typing inserts at the cursor and pushes the rest of the text right (it never overwrites); when
 *  the field is full nothing is typed. EN multi-tap: the first press inserts, repeating the key
 *  changes that character, another key (or a cursor move) settles it.
 *  Both modes: UP / DOWN move the cursor (previous / next character, wrapping around the text);
 *       EXIT is never used to move, it is left to the caller as "back".
 *  EN : multi-tap, every key cycles digit, upper case, lower case (key 2: 2 A B C a b c).
 *       0 gives 0 and space; a long press gives the digit.
 *  PY : keys 2..9 type the T9 pinyin (at most 6 keys), 0 types a space. While pinyin is typed UP /
 *       DOWN move along the matching pinyin, a short MENU starts choosing the character, the number
 *       keys pick it, UP / DOWN turn the page, EXIT leaves the choice (or drops the typed pinyin).
 *  F switches EN <-> PY (held: '#'), * deletes.
 */

#ifndef IME_CN_H
#define IME_CN_H

#include <stdbool.h>
#include <stdint.h>

#include "cn_font.h"

#define IME_NAME_LEN 10u     /* channel name: the default capacity */
#define IME_MAX_T9   6u
#define IME_MAX_CAND 24u
#define IME_PAGE     9u      /* most characters per page (full layout) */

typedef enum { IME_MODE_EN = 0, IME_MODE_PY } ime_mode_t;

/* Candidate layout: FULL shows 9 characters on two rows (keys 1..9), COMPACT one row of 4 (keys
 * 1..4). The panel takes 5 (FULL) or 3 (COMPACT) frame buffer pages. */
typedef enum { IME_LAYOUT_FULL = 0, IME_LAYOUT_COMPACT } ime_layout_t;

/* Entering an input field: EN mode, nothing typed, capacity IME_NAME_LEN. */
void       IME_Begin(ime_layout_t layout);
void       IME_SetMode(ime_mode_t mode);
ime_mode_t IME_Mode(void);
void       IME_ToggleMode(void);
void       IME_Settle(void);            /* the multi-tapped character is final */

/* ---- 1. the state machine ----
 * One key press of an input field: key is a KEY_* code (the app API mirrors them), held is true
 * for the long-press event. buf has `cap` bytes of text (padded with spaces), *cursor is the byte
 * position. Returns IME_EV_* flags; 0 means the key is not for the input method and the caller
 * should treat it itself (MENU = confirm, EXIT = back, long MENU = finish ...). */
#define IME_EV_USED    0x01u   /* the key was used by the input method */
#define IME_EV_CHANGED 0x02u   /* the text or the cursor changed: redraw the input field */
#define IME_EV_REDRAW  0x04u   /* the candidates or the mode changed: redraw the panel / badge */

/* key == KEY_INVALID is a poll, nothing is pressed: the input method owns the multi-tap time-out
 * (1 s since the last press); once it has passed, the character becomes final and the cursor moves
 * past it (IME_EV_CHANGED). The caller only has to poll now and then while the field is open, it
 * keeps no timer of its own. */
uint8_t IME_Key(uint8_t key, bool held, char *buf, uint8_t cap, uint8_t *cursor);

/* ---- 2. / 3. drawing (frame buffer pages 0..6, see ime_cn_ui.c) ---- */
void IME_DrawPanel(uint8_t page);               /* nothing is drawn in EN mode */
void IME_DrawBadge(uint8_t x, uint8_t y);       /* y: frame buffer row, 19 x 9 pixels */
uint8_t IME_PanelPages(void);                   /* pages the panel takes: 5 or 3 */

/* ---- building blocks, used by the channel-name editor (cap = IME_NAME_LEN) ---- */
void    IME_NameBreakPair(char *name, int i);
uint8_t IME_CharLenAt(const char *name, int i);
void    IME_AlignCursor(const char *name, int *cursor);
void    IME_Delete(char *name, int *cursor);
uint8_t IME_EnCount(const char *map);
char    IME_EnChar(const char *map, uint8_t index);
bool    IME_PyDigit(uint8_t digit, char *name, int *cursor);
bool    IME_PyUpDown(int8_t direction);         /* > 0: next */
bool    IME_PyMenu(void);
bool    IME_PyExit(void);

/* ---- for the panel ---- */
bool    IME_InPick(void);
uint8_t IME_PageSize(void);                     /* 9 or 4 */
uint8_t IME_CandCount(void);
bool    IME_PinyinKey(uint8_t i, char key[CN_PINYIN_KEY_MAX + 1]);
uint8_t IME_HanziPage(uint16_t gb[IME_PAGE]);

#endif
