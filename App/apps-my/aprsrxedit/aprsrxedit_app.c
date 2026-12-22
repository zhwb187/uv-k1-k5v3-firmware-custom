/* APRS RX EDIT - sets the home position APRS RX DST measures distance and
 * bearing from.
 *
 * The position is the 12-byte HOME block of APRS RX DST's assets: a marker, then
 * latitude and longitude in 1/100 arc-minute, signed (S and W negative); 0, 0
 * means not set. Like APRS Edit for APRS TX, this app declares that block in
 * its own asset prefix (configuration proxy): cfg_load / cfg_save then read and
 * stage the target's block, and the resident loader writes it, with the asset
 * CRC, when the app returns. Nothing is written until EXIT.
 *
 * Keys: 0-9 set the digit under the cursor and move on · UP / DOWN (UV-K1: LEFT /
 * RIGHT) move the cursor, held to repeat · * flips N/S or E/W of the line the
 * cursor is on · PTT opens the fifteen presets (below) · EXIT clamps the values,
 * saves them if they changed and quits.
 *
 * Presets 1-15 are in the assets (position as in the HOME block, 0, 0 = empty,
 * and a name of up to 10 GBK bytes, shown instead of the number when it is not
 * empty; the CHIRP driver rewrites them). In their list UP / DOWN select (0-9 jump to
 * 1-10), MENU or PTT copies the preset into the editor, EXIT goes back unchanged.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../app_api.h"
#include "aprsrxedit_assets.h"

#define LOOP_MS      10u
#define REPEAT_FIRST 32u        /* loops held before the cursor repeats      */
#define REPEAT_EVERY 6u
#define LAT_DIGITS   6u         /* DDMMhh                                    */
#define LON_DIGITS   7u         /* DDDMMhh                                   */
#define DIGITS       (LAT_DIGITS + LON_DIGITS)
#define ROW_LAT      0u         /* 8-pixel text lines                        */
#define ROW_LON      1u
#define CHAR_W       7u         /* normal font                               */
#define LIST_ROWS    2u         /* presets shown at once: 16 px rows (2 lines each) */

typedef struct { uint32_t magic; int32_t lat, lon; } home_t;
typedef struct { int32_t lat, lon; char name[12]; } preset_t;   /* name: 10 bytes of GBK, NUL padded */
_Static_assert(sizeof(preset_t) == PRESET_STRIDE, "preset layout");
_Static_assert(sizeof(home_t) == HOME_LEN, "HOME block layout");

static struct {
    const app_api_t *A;
    home_t   home;               /* as loaded */
    uint8_t  d[DIGITS];          /* lat DD MM hh, lon DDD MM hh */
    uint8_t  south, west;
    uint8_t  cur, prevKey, held, sel;
    bool     running, dirty, missing, list, back;   /* back: opened by APRS RX DST, which EXIT returns to */
    bool     pick, retTx;                           /* opened by APRS Edit to pick a position for APRS TX */
    char     from[APP_NAME_LEN + 1];
} g;

/* ---- no division: the Cortex-M0+ has none ---- */
static uint32_t sub(uint32_t *v, uint32_t d) {
    uint32_t q = 0;
    while (*v >= d) { *v -= d; q++; }
    return q;
}

/* v as n decimal digits, most significant first */
static void digits(uint8_t *d, uint32_t v, unsigned n) {
    while (n--) { uint32_t t = v; v = sub(&t, 10u); d[n] = (uint8_t)t; }
}

/* 1/100 arc-minute -> the digits of DD(D) MM hh */
static void toDigits(uint8_t *d, uint32_t u, unsigned degDigits) {
    uint32_t deg = sub(&u, 6000u), min = sub(&u, 100u);
    digits(d, deg, degDigits);
    digits(d + degDigits, min, 2u);
    digits(d + degDigits + 2u, u, 2u);
}

static uint32_t num(const uint8_t *d, unsigned n) {
    uint32_t v = 0;
    while (n--) v = v * 10u + *d++;
    return v;
}

/* the digits back to 1/100 arc-minute, clamped to a real position */
static int32_t toUnits(const uint8_t *d, unsigned degDigits, uint32_t maxDeg, bool neg) {
    uint32_t deg = num(d, degDigits), min = num(d + degDigits, 2u), hun = num(d + degDigits + 2u, 2u);
    if (min > 59u) min = 59u;
    if (deg >= maxDeg) { deg = maxDeg; min = 0; hun = 0; }
    int32_t v = (int32_t)((deg * 60u + min) * 100u + hun);
    return neg ? -v : v;
}

/* ---- display ---- */
static void drawRow(unsigned row, const char *name, const uint8_t *d, unsigned nd,
                    char hemi, int cur) {
    char s[24], *o = s;
    unsigned col = 0xFFu;
    while (*name) *o++ = *name++;
    for (unsigned i = 0; i < nd + 4u; i++) {
        if (i == nd) *o++ = ' ';
        if (i == nd + 2u) *o++ = '.';
        if ((int)i == cur) col = (unsigned)(o - s);
        *o++ = (char)('0' + d[i]);
    }
    *o++ = ' '; *o++ = hemi; *o = '\0';
    g.A->print_normal(s, 0, 0, (uint8_t)row);
    if (col != 0xFFu) {
        const int16_t x = (int16_t)(col * CHAR_W), y = (int16_t)(row * 8u + 7u);
        g.A->draw_line(g.A->fb, x, y, (int16_t)(x + 5), y, true);
    }
}

static void readPreset(unsigned n, preset_t *p) {
    g.A->asset_read((uint16_t)(PRESETS + n * PRESET_STRIDE), p, PRESET_STRIDE);
    p->name[10] = '\0';
}

/* the selected preset's position, 8 px each: "48 50.90N" on line 5, "002 16.25E" on line 6 */
static void drawPreset(void) {
    preset_t p;
    readPreset(g.sel, &p);
    for (unsigned k = 0; k < 2u; k++) {
        char s[12], *o = s;
        uint8_t d[7];
        const int32_t v = k ? p.lon : p.lat;
        const unsigned nd = 2u + k;
        const bool neg = v < 0;
        toDigits(d, (uint32_t)(neg ? -v : v), nd);
        for (unsigned i = 0; i < nd + 4u; i++) {
            if (i == nd) *o++ = ' ';
            if (i == nd + 2u) *o++ = '.';
            *o++ = (char)('0' + d[i]);
        }
        *o++ = k ? (neg ? 'W' : 'E') : (neg ? 'S' : 'N');
        *o = '\0';
        g.A->print_normal(s, 0, 0, (uint8_t)(5u + k));
    }
}

static void drawList(void) {
    char s[20];
    unsigned first = g.sel >= 1u ? g.sel - 1u : 0u;   /* the selection is the lower row, but at the top */
    if (first + LIST_ROWS > PRESET_COUNT) first = PRESET_COUNT - LIST_ROWS;
    for (unsigned r = 0; r < LIST_ROWS; r++) {
        const unsigned n = first + r;
        preset_t p;
        char *o = s;
        readPreset(n, &p);
        *o++ = (n == g.sel) ? '>' : ' ';
        *o++ = (n + 1u >= 10u) ? '1' : ' ';                              /* the number, always */
        *o++ = (char)('0' + (n + 1u >= 10u ? n + 1u - 10u : n + 1u));
        if (p.name[0]) {                                                 /* ...then the name */
            *o++ = ' ';
            for (const char *t = p.name; *t; ) *o++ = *t++;
        }
        *o = '\0';
        g.A->print_string(s, 0, 0, (uint8_t)(1u + 2u * r), 8);   /* the 16 x 16 font */
    }
    drawPreset();
}

static void draw(void) {
    const app_api_t *A = g.A;
    A->display_clear();
    A->status_clear();
    A->print_inverse("APRS RX EDIT", 2, 0, true, true, 2u + 12u * 4u);
    A->draw_battery();
    if (g.list) {
        drawList();
    } else if (g.missing) {
        A->print_bold("NO TARGET", 0, 127, 2);
        A->print_normal("Need APRS RX DST", 0, 0, 4);
    } else {
        const bool lat = g.cur < LAT_DIGITS;
        drawRow(ROW_LAT, "LAT ", g.d, 2u, g.south ? 'S' : 'N', lat ? (int)g.cur : -1);
        drawRow(ROW_LON, "LON ", g.d + LAT_DIGITS, 3u, g.west ? 'W' : 'E',
                lat ? -1 : (int)(g.cur - LAT_DIGITS));
        A->print_normal("0-9 set UP/DN move", 0, 0, 3);   /* 18 chars of 7 px: the full width */
        A->print_normal("* N/S E/W", 0, 0, 4);
        A->print_normal("PTT presets", 0, 0, 5);
        A->print_normal("EXIT save & quit", 0, 0, 6);
    }
    A->blit_status();
    A->blit_full();
}

/* ---- keys ---- */
static void load(void) {
    g.A->cfg_load((uint8_t *)&g.home, sizeof g.home);
    g.missing = g.home.magic != HOME_MAGIC;
    if (g.missing) return;
    g.south = g.home.lat < 0;
    g.west = g.home.lon < 0;
    toDigits(g.d, (uint32_t)(g.south ? -g.home.lat : g.home.lat), 2u);
    toDigits(g.d + LAT_DIGITS, (uint32_t)(g.west ? -g.home.lon : g.home.lon), 3u);
}

static void save(void) {
    home_t h = g.home;
    h.lat = toUnits(g.d, 2u, 90u, g.south);
    h.lon = toUnits(g.d + LAT_DIGITS, 3u, 180u, g.west);
    if (h.lat != g.home.lat || h.lon != g.home.lon) g.A->cfg_save((const uint8_t *)&h, sizeof h);
}

/* copy the selected preset into the editor's digits */
static void usePreset(void) {
    preset_t p;
    readPreset(g.sel, &p);
    g.south = p.lat < 0;
    g.west = p.lon < 0;
    toDigits(g.d, (uint32_t)(g.south ? -p.lat : p.lat), 2u);
    toDigits(g.d + LAT_DIGITS, (uint32_t)(g.west ? -p.lon : p.lon), 3u);
}

/* back to APRS Edit with the position in g.d (ok), or 0xFF in the first digit (cancelled) */
static void sendPick(bool ok) {
    uint8_t m[15];
    m[0] = g.retTx;
    m[1] = 0xFFu;
    if (ok) {
        for (unsigned i = 0; i < DIGITS; i++) m[1u + i] = g.d[i];
        m[14] = (uint8_t)(g.south | (g.west << 1));
    }
    g.A->handoff(g.from, m, sizeof m);
    g.running = false;
}

static void listKey(uint8_t key) {
    const int8_t dir = g.A->nav_dir(key);
    if (key == APP_KEY_MENU || key == APP_KEY_PTT) {
        usePreset();
        if (g.pick) { sendPick(true); return; }
        g.list = false; g.cur = 0;
    }
    else if (key == APP_KEY_EXIT) { if (g.pick) { sendPick(false); return; } g.list = false; }
    else if (key <= APP_KEY_9) g.sel = key ? (uint8_t)(key - 1u) : 9u;   /* 0 = 10 */
    else if (dir < 0) g.sel = g.sel + 1u < PRESET_COUNT ? (uint8_t)(g.sel + 1u) : 0u;   /* reversed: UP = next */
    else if (dir > 0) g.sel = g.sel ? (uint8_t)(g.sel - 1u) : (uint8_t)(PRESET_COUNT - 1u);
    g.dirty = true;
}

static void press(uint8_t key) {
    if (g.list) { listKey(key); return; }
    if (key == APP_KEY_EXIT) {
        if (!g.missing) save();
        if (g.back) g.A->handoff(g.from, NULL, 0u);   /* the loader commits the position first */
        g.running = false;
    } else if (!g.missing) {
        const int8_t dir = g.A->nav_dir(key);
        if (key <= APP_KEY_9) {
            g.d[g.cur] = key;
            if (++g.cur >= DIGITS) g.cur = 0;
        } else if (dir > 0) {
            if (++g.cur >= DIGITS) g.cur = 0;
        } else if (dir < 0) {
            g.cur = g.cur ? (uint8_t)(g.cur - 1u) : (uint8_t)(DIGITS - 1u);
        } else if (key == APP_KEY_STAR) {
            if (g.cur < LAT_DIGITS) g.south ^= 1u; else g.west ^= 1u;
        } else if (key == APP_KEY_PTT) {
            g.list = true;
        }
    }
    g.dirty = true;
}

__attribute__((section(".text.entry"), used))
void app_main(const app_api_t *api) {
    g.A = api;
    g.prevKey = APP_KEY_INVALID;
    g.running = g.dirty = true;
    uint8_t request = 0;
    const int16_t n = api->handoff_read(&request, sizeof request, g.from);
    g.back = n >= 1 && request == 1u;
    g.pick = n >= 1 && request >= 2u;           /* 2 / 3: a position for APRS TX (3: APRS Edit returns to it) */
    g.retTx = request & 1u;
    g.list = g.pick;
    load();
    api->backlight_on();
    while (g.running) {
        if (g.dirty) { g.dirty = false; draw(); }
        const uint8_t key = api->get_key();
        if (key == APP_KEY_SAVER || key == APP_KEY_WAKE) {
            g.prevKey = APP_KEY_INVALID; g.held = 0; g.dirty = true;
        } else if (key == APP_KEY_INVALID) {
            g.prevKey = key; g.held = 0;
        } else if (key != g.prevKey) {
            g.prevKey = key; g.held = 0;
            press(key);
        } else if (api->nav_dir(key) && ++g.held >= REPEAT_FIRST) {
            g.held = REPEAT_FIRST - REPEAT_EVERY;
            press(key);
        }
        api->battery_sample();
        api->delay_ms(LOOP_MS);
        api->backlight_update();
    }
}
