/* Copyright 2026 Armel F4HWN
 * https://github.com/armel
 *
 * USB-C paddle port and paddle keyer,
 * Copyright 2026 Johan Denoyer F4WAT
 * https://github.com/jdenoy
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * CW Keyer FM - manual Morse keyer for tone-keyed FM (MCW / F2A), derived from
 * CW Keyer (A1A, apps/cwkeyer): the straight / paddle keyer, the debounce, the
 * settings, the help page and the S-meter are the same; the RF side is not.
 * CW Keyer keys an unmodulated carrier and listens through the USB baseband.
 * Here the carrier stays up for the whole session and only an audio tone is
 * keyed: tx_set_params (carrier and PA, and the TX channel's CTCSS/DCS, so a
 * repeater opens), then the Tone1 generator is set up at the chosen pitch with
 * the tone off, and a silent lead carrier (key 7, 0-1500 ms in 50 ms steps,
 * 500 by default) precedes the first mark.
 * Unlike Beacon (made for fox hunting on a simplex frequency), the TX mute
 * (REG_50) is never toggled: each mark enables Tone1 (REG_70) and each space
 * disables it, so the CTCSS/DCS stays on the carrier without a break, which a
 * repeater needs to keep its squelch open between elements. The local sidetone
 * is the Tone1 generator on AF output 3, silent while it is disabled. After
 * the last mark the carrier hangs for the break-in delay, then tx_end returns
 * to normal FM reception, the speaker following the squelch. The tone is
 * 300-1500 Hz in 50 Hz steps (1000 Hz), the level 10-127 (66, as APRS TX).
 * Pair it with CW Decode FM, which listens for the same tone.
 *
 * PTT is a straight key; SIDE1 / SIDE2 are straight keys or a single paddle.
 * Keys: 0 speaker, 1 STRAIGHT / PADDLE, 2 speed, 3 tone, 4 break-in, 5 paddle
 * order, 6 tone level, 7 lead time, F then the key lowers, MENU help, EXIT leave.
 *
 * Element timing is measured on the SysTick counter rather than by counting
 * 1 ms waits: each wait iteration also scans the keypad (about 0.2 ms), which
 * would otherwise stretch every element by roughly 20 %.
 */

#include <stdbool.h>
#include <stdint.h>
#include "../app_api.h"

#define CW_KEYER_USB 0
#define IAMBIC_ENGINE 0
#include "cwkeyerfm_assets.h"

#define CFG_MAGIC          0xCCu
#define WPM_DEFAULT        18u
#define WPM_MIN             5u
#define WPM_MAX            60u
#define RX_PITCH_DEFAULT 1000u   /* the keyed tone, Hz (the name is CW Keyer's) */
#define RX_PITCH_MIN      300u
#define RX_PITCH_MAX     1500u
#define LVL_DEFAULT        66u   /* Tone1 gain: BK4819_TransmitTone's, as APRS TX */
#define LVL_MIN            10u
#define LVL_MAX           127u
#define LVL_STEP            4
#define LEAD_DEFAULT      500u   /* silent carrier before the first mark, ms      */
#define LEAD_MAX         1500u
#define LEAD_STEP          50
#define LEAD_X             46u   /* the LEAD capsule, line 6 between the two columns */
#define LEAD_END           83u
#define TONE_SETTLE_MS     20u   /* tone path set-up before the TX mute is lifted  */
#define TONE_ON(lvl)      ((uint16_t)(0x8000u | ((uint16_t)(lvl) << 8)))
#define REG_SQL          0x0Cu   /* bit 1: squelch open                           */
#define RX_PITCH_STEP      50u
#define BREAKIN_DEFAULT   300u
#define BREAKIN_MIN       250u
#define BREAKIN_MAX      1500u
#define BREAKIN_STEP       50u
#define UI_DEBOUNCE_MS      20u
#define NAV_REPEAT_DELAY_MS 400u
#define NAV_REPEAT_MS       100u
#define MARK_MAX_MS      10000u
#define SERVICE_MS          10u
/* The S-meter is the main-screen RSSI line (ui/main.c DisplayRSSIBar):
 * dBm, S reading and 13 bars, 7 rows high. It is drawn on line 2, then
 * moved down by 4 rows to sit in the 17 free rows between the frequency
 * (down to y = 14) and the settings capsules (from y = 32): y = 20 to 26. */
#define SMETER_LINE          2u
#define SMETER_MAX_LEVEL    13u   /* S1-S9, then S9+10 to S9+40 */
#define SMETER_TEXT_X       38u
#define SMETER_BAR_X        62u
#define SMETER_DBM_MAX     -53    /* S9+40, as on the main screen */
#define SMETER_DBM_START  -160    /* below the BK4829 floor: S0 */
#define SMETER_FALL_DB       3    /* per update: one S unit every 200 ms */
#define SMETER_EVERY_MS    100u
#define BATTERY_MS         500u
#if CW_KEYER_USB
_Static_assert(SERVICE_MS > 0u && SERVICE_MS <= UINT8_MAX && BATTERY_MS % SERVICE_MS == 0u &&
               BATTERY_MS / SERVICE_MS <= UINT8_MAX,
               "CW USB battery interval must fit in whole uint8_t ticks");
#endif
#define F_X                  72u
#define STATE_X              43u
#define TAG_LEFT_X            2u
#define TAG_RIGHT_X          87u
#define HELP_RIGHT_X         79u
#define DEBOUNCE_POLLS        3u   /* contacts: 5 identical polls, ~4.8 ms */
#define RX_SETTLE_MS         50u   /* RX return: REG_30 cycle to amplifier on */
#define AMP_SETTLE_MS        10u   /* TX: AF output settle before the amplifier */
#if CW_KEYER_USB
#define CONFIRM_CYCLES     9600u   /* paddle start: second read 200 us later */
#endif

_Static_assert(SMETER_BAR_X + SMETER_MAX_LEVEL * 5u <= 128u,
               "CW S-meter bars exceed the display width");
_Static_assert(SMETER_DBM_MAX + 93 == (SMETER_MAX_LEVEL - 9) * 10,
               "CW S-meter dBm cap must end on the last bar");

#define REG_TX_LINK        0x30u
#define REG_AM_CTRL        0x31u
#define REG_PA_BIAS        0x36u
#define REG_FREQ_LOW       0x38u
#define REG_FREQ_HIGH      0x39u
#define REG_AUDIO_GAIN     0x48u
#define REG_SUBAUDIO       0x51u
#define REG_AFC            0x73u
#define REG_TONE           0x70u
#define REG_TONE_FREQ      0x71u
#define AF_BEEP              3u
#define TX_LINK_OFF      0x0000u
#define TX_LINK_NO_MIC   0xC3FAu
#define TX_LINK_NO_PA    0xC3F2u
#define SIDETONE_GAIN        76u
#define TONE1_CONFIG      (0x8000u | (SIDETONE_GAIN << 8))
#define AUDIO_GAIN_BASE_MASK 0xFFF0u
#define AUDIO_DAC_GAIN_MAX     15u

#if !CW_KEYER_USB
/* These values are already returned by get_key(), but the app API only names
 * codes through PTT. They mirror KEY_SIDE2=17 and KEY_SIDE1=18. */
#define KEY_SIDE2          17u
#define KEY_SIDE1          18u
#endif

enum { MODE_STRAIGHT, MODE_PADDLE };
#if CW_KEYER_USB
#define GPIOA_MODER (*(volatile uint32_t *)0x50000000u)
#define GPIOA_PUPDR (*(volatile uint32_t *)0x5000000Cu)
#define GPIOA_IDR   (*(volatile uint32_t *)0x50000010u)
#define RCC_APBENR1 (*(volatile uint32_t *)0x4002103Cu)
#define USBEN       (1u << 23)
#define PIN_DM      11u   /* PA11 USB D-, adapter ring  */
#define PIN_DP      12u   /* PA12 USB D+, adapter tip   */
#define USB_PINS    (0xFu << (2u * PIN_DM))   /* PA11/PA12 MODER and PUPDR */
#define USB_PULLUP  (0x5u << (2u * PIN_DM))
#endif
#define SYST_LOAD   (*(volatile uint32_t *)0xE000E014u)
#define SYST_VAL    (*(volatile uint32_t *)0xE000E018u)
#define P_DIT 1u
#define P_DAH 2u

typedef struct {
    uint8_t magic, wpm, mode, reverse;
    uint16_t rxPitchHz, breakInMs;
    uint8_t speaker, lvl;
    uint16_t leadMs;
} config_t;

_Static_assert(sizeof(config_t) <= 16u, "CW Keyer config exceeds overlay slot");
#if IAMBIC_ENGINE
_Static_assert(sizeof(config_t) == 12u && __builtin_offsetof(config_t, reservedPort) == 11u,
               "CW USB legacy config layout must stay compatible");
#endif

/* Field order follows the Thumb-1 load/store immediate ranges: bytes first
 * (offsets up to 31), then halfwords (up to 62), then words (up to 124). A
 * field past its range costs an extra instruction at every access. */
static struct {
    const app_api_t *A;
    bool running, txReady, keyDown, denied, fArm, redraw, statusRedraw;
    bool uiHandled, help;
    bool reverse, speaker, sub;    /* sub: the TX channel's CTCSS/DCS is on (REG_51) */
#if CW_KEYER_USB
    bool portOpen;
    uint8_t armState; /* 0/1 release, 2/3 hold, 4/5 final release, 6 armed */
#endif
    uint8_t wpm, mode, uiCandidate, lvl;
    uint8_t padRaw, padStable, padPolls;
    uint8_t smMs;
#if CW_KEYER_USB
    uint8_t ampMs;   /* amplifier on in that many service milliseconds */
#if IAMBIC_ENGINE
    uint8_t iambic; /* element bits 0/1, mark 2, pending 3, mode 4/5 */
#endif
#endif
    uint16_t rxPitchHz, breakInMs, leadMs;
#if CW_KEYER_USB
    uint8_t batteryTicks; /* Service intervals, 0..BATTERY_MS/SERVICE_MS-1. */
    uint8_t serviceMs; /* Bounded by SERVICE_MS (10), shares byte padding. */
    uint16_t markMs, hangElapsedMs;
#else
    uint16_t serviceMs, batteryMs, markMs, hangElapsedMs;
#endif
#if CW_KEYER_USB
    uint32_t moder, pupdr, apbenr1;   /* saved USB-port bits only */
#endif
    uint32_t ticksPerMs, lastVal, hangAt;   /* hangAt: ticks_ms of the last key-up */
    int32_t smDbm;   /* held reading, capped at SMETER_DBM_MAX */
#if CW_KEYER_USB
    /* Candidate qualification precedes navigation repeats, never overlaps. */
    union { uint32_t uiCandidateAt, navRepeatAt; };
#else
    uint32_t uiCandidateAt, navRepeatAt;
#endif
#if CW_KEYER_USB
    /* Lock timing and element EXIT timing are never active together. */
    union { uint32_t exitTicks, armSince; }; /* armSince is a cycle deadline. */
#else
    uint32_t exitTicks;   /* EXIT read for this long in the keyer waits */
#endif
} g;

#define A (g.A)

/* Indicator LED: red while transmitting (the green one is for receiving). API level 5; an
 * older firmware has no red LED, so nothing happens there. */
static void ledTx(bool on)
{
    if (A->api_level >= 5u) {
        A->led_set(APP_LED_GREEN, false);
        A->led_set(APP_LED_RED, on);
    }
}

#if IAMBIC_ENGINE
enum { IAMBIC_AUTO = 0u, IAMBIC_A = 16u, IAMBIC_B = 32u };
/* Foreground only: callers pass AUTO/A/B. Busy requests are refused; retry
 * after RX. The UI now keeps every mode reachable without volatile state. */
static void setIambicMode(unsigned mode)
{
    if (!g.txReady && !(g.iambic & 3u))
        g.iambic = (uint8_t)mode;
}
#endif

static char *text(char *buf, uint16_t offset)
{
    A->asset_read(offset, buf, TEXT_MAX);
    return buf;
}

/* Appends an asset text read straight into the output; returns its end,
 * which is already NUL-terminated. Needs TEXT_MAX bytes free at out. */
static char *putText(char *out, uint16_t offset)
{
#if CW_KEYER_USB
    /* Share the read and its buffer-preserving return with text(). */
    out = text(out, offset);
#else
    A->asset_read(offset, out, TEXT_MAX);
#endif
    while (*out)
        out++;
    return out;
}

/* The resident formatter (API level 3). One local stub keeps every call a
 * plain bl: the service lies past the ldr immediate range of the table. */
__attribute__((noinline))
static char *putu(char *out, uint32_t value)
{
    return A->append_u32(out, value);
}

/* FM receive: the radio's own RX set-up (tx_end restores it, AF muted) with the
 * AF output on the demodulated FM; serviceOneMs opens the speaker with the
 * squelch. */
static void configureFmRx(void)
{
    A->set_af(APP_AF_FM);
}

static void returnToRx(void)
{
    A->audio_path(false);
    ledTx(false);
    A->tx_end();                        /* PA off, RX registers restored */
    g.txReady = false;
    g.hangElapsedMs = 0u;
    configureFmRx();
    g.statusRedraw = true;
}

static uint16_t dotMs(void)
{
    return (uint16_t)(uint32_t)A->uidivmod(1200u, g.wpm);
}

/* A capsule of the two-column layouts, from x to the end of its column: the
 * main screen's right column starts at TAG_RIGHT_X, the help page's wider
 * one at HELP_RIGHT_X. */
static void drawConfigTag(const char *s, uint8_t x, uint8_t line)
{
    A->print_inverse(s, x, line, false, true, x < 64u ? 42u : 127u);
}

static void drawStatus(uint16_t title, uint8_t titleChars)
{
    const app_api_t *const a = A;   /* one load: calls may change g */
    a->status_clear();
    char t[TEXT_MAX];
    a->print_inverse(text(t, title), 2u, 0u, true, true,
                     (uint8_t)(2u + titleChars * 4u));
#if IAMBIC_ENGINE
    a->print_tiny(text(t, T_VERSION + (g.iambic >> 4) * T_VERSION_STRIDE),
                  48u, 33u, false, true);
#else
    a->print_tiny(text(t, T_VERSION), 92u, 1u, true, false);
#endif
    a->draw_battery();
}

/* The main screen's big digits through the resident draw_frequency (API
 * level 3), centred: with d digits, the big part, its dot and the small
 * last two digits are (d - 2) x 13 + 17 = 13 d - 9 pixels wide. The
 * digits are counted by formatting the frequency into s. At 1 GHz and
 * above the service prints the whole frequency in the big text font. */
static void drawBigFrequency(char *s)
{
    const uint32_t frequency = A->tx_freq();
    const uint32_t digits = (uint32_t)(putu(s, frequency) - s);
    A->draw_frequency(frequency, (uint8_t)((137u - digits * 13u) >> 1), 0u);
}

static void drawMainStatus(void)
{
    const app_api_t *const a = A;
#if CW_KEYER_USB
    /* Reuse the title capsule for HELP / TX OFF instead of a second label.
     * The glyph certifies the hold (states 4/5/6), not TX permission (6). */
    drawStatus(g.help ? T_HELP : g.denied ? T_DENIED : T_TITLE, T_TITLE_CHARS);
    a->asset_read(g.armState >= 4u ? BMP_READY : BMP_LOCK,
                  a->status_line + 32u, BMP_LOCK_LEN);
#else
    char t[TEXT_MAX];
    drawStatus(T_TITLE, T_TITLE_CHARS);
    if (g.denied || !g.txReady) {
        const bool help = g.help, denied = g.denied;
        text(t, help ? T_HELP : denied ? T_DENIED : T_READY);
        a->print_inverse(t, STATE_X, 0u, true, true,
                         (uint8_t)(STATE_X + (help ? T_HELP_LEN - 1u
                                          : denied ? T_DENIED_LEN - 1u
                                                   : T_READY_LEN - 1u) * 4u));
    } else {                            /* on the air: TX SUB when the sub-audio is on */
        const bool sub = g.sub;
        text(t, sub ? T_TXSUB : T_TX);
        a->print_inverse(t, STATE_X, 0u, true, true,
                         (uint8_t)(STATE_X + ((sub ? T_TXSUB_LEN : T_TX_LEN) - 1u) * 4u));
    }
#endif
    /* F is never armed on the help page; it shows no speaker icon. */
#if CW_KEYER_USB
    if (g.fArm || (g.speaker && !g.help))
        a->asset_read(g.fArm ? BMP_F : BMP_SPEAKER, a->status_line + F_X,
                      g.fArm ? BMP_F_LEN : BMP_SPEAKER_LEN);
#else
    if (g.fArm)
        a->asset_read(BMP_F, a->status_line + F_X, BMP_F_LEN);
    else if (g.speaker && !g.help)
        a->asset_read(BMP_SPEAKER, a->status_line + F_X, BMP_SPEAKER_LEN);
#endif
}

/* S-meter scale of the main screen: S9 at -93 dBm, 6 dB per S-unit below
 * it, one more bar per 10 dB above it. The reading is capped at
 * SMETER_DBM_MAX, so the level never exceeds SMETER_MAX_LEVEL. The
 * divisions are multiply-shifts, exact on the ranges they see: x / 10 is
 * (x * 13) >> 7 for x <= 40 (S9 to S9+40), x / 6 is (x * 43) >> 8 for
 * x <= 53 (below S9). */
static uint8_t smeterLevel(int dbm)
{
    if (dbm >= -93)
        return (uint8_t)(9 + (((dbm + 93) * 13) >> 7));
    const int x = dbm + 147;
    return x > 0 ? (uint8_t)((x * 43) >> 8) : 0u;
}

/* The main-screen RSSI line: "% 4d dBm" in the 3x5 font, then S0-S9 or
 * +10 to +40, then 13 bars, hollow above S9. Line 2 is cleared and drawn,
 * then its rows are split across lines 2 and 3 (4 rows down). */
static void drawSmeter(void)
{
    const app_api_t *const a = A;   /* one load: calls may change g */
    uint8_t *p = a->fb[SMETER_LINE];
    uint8_t *q = a->fb[SMETER_LINE + 1u];
    for (uint8_t i = 0u; i < 128u; i++)
        p[i] = 0u;

    const int dbm = g.smDbm;
    char s[TEXT_MAX + 5u];
    char *out = s;
    if (dbm > -100)
        *out++ = ' ';
    *out++ = '-';
    text(putu(out, (uint32_t)-dbm), T_DBM);
    a->print_tiny(s, 2u, SMETER_LINE * 8u + 1u, false, true);

    const uint8_t level = smeterLevel(dbm);
    out = s;
    if (level <= 9u) {
        *out++ = 'S';
        *out++ = (char)('0' + level);
    } else {
        *out++ = '+';
        out = putu(out, (uint32_t)(dbm + 93));
    }
    *out = '\0';
    a->print_normal(s, SMETER_TEXT_X, 0u, SMETER_LINE);

    for (uint8_t i = 0u; i < level; i++) {
        uint8_t *bar = p + SMETER_BAR_X + i * 5u;
        bar[0] = bar[3] = 0x3Eu;
        bar[1] = bar[2] = i < 9u ? 0x3Eu : 0x22u;
    }

    for (uint8_t i = 0u; i < 128u; i++) {
        q[i] = (uint8_t)(p[i] >> 4);
        p[i] = (uint8_t)(p[i] << 4);
    }
}

/* Every SMETER_EVERY_MS while receiving. A CW signal comes and goes with each
 * element, so the reading rises at once and falls by SMETER_FALL_DB per
 * update. Only the two S-meter lines go to the display. */
static void serviceSmeter(void)
{
    const app_api_t *const a = A;   /* one load: calls may change g */
    int dbm = a->rssi_dbm();
    if (dbm > SMETER_DBM_MAX)
        dbm = SMETER_DBM_MAX;
    const int fall = g.smDbm - SMETER_FALL_DB;
    if (dbm < fall)
        dbm = fall;
    if (dbm != g.smDbm) {
        g.smDbm = dbm;
        drawSmeter();
        a->blit_line(SMETER_LINE);
        a->blit_line(SMETER_LINE + 1u);
    }
}

static void drawMain(void)
{
    char s[TEXT_MAX], right[TEXT_MAX + 8u];
    drawMainStatus();

    drawBigFrequency(s);

    putText(s, T_MODE + g.mode * T_MODE_STRIDE);
    char *out = putText(right, T_SPEED);
    out = putu(out, g.wpm);
    *out = '\0';
    drawConfigTag(s, TAG_LEFT_X, 4u);
    drawConfigTag(right, TAG_RIGHT_X, 4u);

    out = putText(s, T_RX_PITCH);
    out = putu(out, g.rxPitchHz);
    *out = '\0';
    out = putText(right, T_BREAKIN);
    out = putu(out, g.breakInMs);
    *out = '\0';
    drawConfigTag(s, TAG_LEFT_X, 5u);
    drawConfigTag(right, TAG_RIGHT_X, 5u);

    putText(s, (uint16_t)(T_ORDER + g.reverse * T_ORDER_STRIDE));
    out = putText(right, T_XTAL);
    out = putu(out, g.lvl);
    *out = '\0';
    drawConfigTag(s, TAG_LEFT_X, 6u);
    drawSmeter();
    drawConfigTag(right, TAG_RIGHT_X, 6u);

    out = putText(right, T_LEAD);       /* "LEAD 500", between the two columns */
    out = putu(out, g.leadMs);
    *out = '\0';
    A->print_inverse(right, LEAD_X, 6u, false, true, LEAD_END);
}

/* MENU: the keys in two columns of capsules, as on CW Decode. Keying is
 * ignored while it is shown. */
static void drawHelp(void)
{
    char t[TEXT_MAX];
    drawMainStatus();
    /* T_HELP_KEYS: the left column (lines 1 to 6), then the right one. */
    for (uint8_t i = 0u; i < 12u; i++) {
        if (text(t, T_HELP_KEYS + i * T_HELP_KEYS_STRIDE)[0])
            drawConfigTag(t, i < 6u ? TAG_LEFT_X : HELP_RIGHT_X,
                          (uint8_t)(i < 6u ? i + 1u : i - 5u));
    }
}

static void draw(void)
{
    A->display_clear();
    if (g.help)
        drawHelp();
    else
        drawMain();
    A->blit_status();
    A->blit_full();
    g.redraw = false;
    g.statusRedraw = false;
}

static void redrawMainStatus(void)
{
    drawMainStatus();
    A->blit_status();
    g.statusRedraw = false;
}

/* The Tone1 frequency control word, as the driver's scale_freq. */
static uint16_t toneControlWord(uint16_t frequency)
{
    return (uint16_t)((frequency * 1353245u + (1u << 16)) >> 17);
}

#if CW_KEYER_USB
static uint32_t irqSave(void)
{
    uint32_t primask;
    __asm volatile ("mrs %0, primask\n cpsid i" : "=r" (primask) :: "memory");
    return primask;
}

static void irqRestore(uint32_t primask)
{
    __asm volatile ("msr primask, %0" :: "r" (primask) : "memory");
}

/* open: pull-up, then input mode, then USB clock off, as validated on the bench
 * with Key Probe 0.3; close puts the saved bits back. Read-modify-write of the
 * named bits only, IRQs masked. */
static void portSet(bool open)
{
    if (open == g.portOpen)
        return;
    const uint32_t irq = irqSave();
    if (open) {
        g.moder = GPIOA_MODER & USB_PINS;
        g.pupdr = GPIOA_PUPDR & USB_PINS;
        g.apbenr1 = RCC_APBENR1 & USBEN;
    }
    GPIOA_PUPDR = (GPIOA_PUPDR & ~USB_PINS) | (open ? USB_PULLUP : g.pupdr);
    GPIOA_MODER = (GPIOA_MODER & ~USB_PINS) | (open ? 0u : g.moder);
    RCC_APBENR1 = (RCC_APBENR1 & ~USBEN) | (open ? 0u : g.apbenr1);
    irqRestore(irq);
    g.portOpen = open;
}
#endif

/* CPU clock ticks since the previous call, from the 10 ms SysTick down-counter.
 * Valid while calls are less than 10 ms apart. */
static uint32_t ticksSince(void)
{
    const uint32_t now = SYST_VAL;
    const uint32_t prev = g.lastVal;
    g.lastVal = now;
    return prev >= now ? prev - now : prev + SYST_LOAD + 1u - now;
}

#if CW_KEYER_USB
__attribute__((noinline))
static uint8_t usbContacts(void)
{
    const uint32_t pins = ~GPIOA_IDR;
    return (uint8_t)(((pins >> PIN_DP) & 1u) | ((pins >> (PIN_DM - 1u)) & 2u));
}

/* No wait, TX setup or carrier here. Odd phases time only observed input.
 * A gap over 50 ms restarts the phase: an unobserved interval is not proof
 * of continuous contact. Partial contact restarts the five-second hold.
 * PTT cannot arm and must also be up for either release qualification. */
static bool armUsb(uint8_t key)
{
    if (A->api_size < 368u) return false;
    unsigned state = g.armState;
    if (state == 6u) return true;
    if (g.help) { g.armState = 0u; return false; }
    const uint32_t now = A->cycles_48mhz();
    if (now - g.lastVal > 2400000u) state &= ~1u;
    g.lastVal = now;
    /* TIP only, in both modes: a mono plug (RING grounded) can arm, and the
     * gesture does not depend on STRAIGHT / PADDLE. A paddle squeeze holds
     * TIP too, so it still arms. */
    const unsigned contacts = (usbContacts() & 1u) | (key == APP_KEY_PTT ? 4u : 0u);
    const unsigned target = (state >> 1) == 1u; /* hold phase: TIP closed */
    if (contacts != target) {
        g.armState = state & ~1u;
    } else if (!(state & 1u)) {
        g.armState = state + 1u;
        g.armSince = now + (state == 2u ? 240000000u : 960000u);
    } else if (app_cycles_reached(now, g.armSince)) {
        g.armState = state + 1u;
        g.padStable = 0u; /* No stale key may cross the final release. */
        g.statusRedraw = true;
    }
    return false; /* The transition to ARMED never keys in this iteration. */
}
#endif

/* Both contacts are sampled together, so a squeeze is visible. */
static uint8_t paddles(uint8_t key)
{
    uint8_t p = 0u;
#if CW_KEYER_USB
    (void)key;
    p = usbContacts();
#else
    if (key == KEY_SIDE1) {
        p = P_DIT;
    } else if (key == KEY_SIDE2) {
        p = P_DAH;
    }
#endif
    /* In the USB variant a straight key uses the tip only, so a mono plug
     * works. In the SIDE variant both keys remain parallel straight keys. */
    if (g.mode == MODE_STRAIGHT) {
#if CW_KEYER_USB
        return (uint8_t)(p & P_DIT);
#else
        return (uint8_t)(p != 0u);
#endif
    }
    return g.reverse ? (uint8_t)(((p & 1u) << 1) | (p >> 1)) : p;
}

/* A contact change reaches the straight-key and keyer-start decisions once it
 * has read the same on DEBOUNCE_POLLS + 2 consecutive polls: the change, the
 * DEBOUNCE_POLLS confirmations, then the poll that latches it. At one poll
 * per ~1.2 ms (keypad scan plus the 1 ms wait), that is about 4.8 ms. */
static uint8_t debounced(uint8_t p)
{
    if (p != g.padRaw) {
        g.padRaw = p;
        g.padPolls = 0u;
    } else if (g.padPolls < DEBOUNCE_POLLS) {
        g.padPolls++;
    } else {
        g.padStable = p;
    }
    return g.padStable;
}

#if IAMBIC_ENGINE
/* Two equal observations qualify active memory; starts retain the existing
 * USB confirmation/arming. A remembers isolated opposite taps. B additionally
 * remembers a squeeze during the mark, including both RF ramps. A squeeze
 * appearing only in the space does not queue a tail. No active element means
 * no memory, so PTT and the USB arming press cannot seed the next sequence. */
static void rememberPaddle(void)
{
    const uint8_t state = g.iambic;
    if (state < IAMBIC_A || !(state & 3u))
        return;
    const uint8_t p = paddles(APP_KEY_INVALID);
    if (p != g.padRaw) {
        g.padRaw = p;
        return;
    }
    if (p == ((state & 3u) ^ 3u) ||
        (p == 3u && (state & 36u) == 36u))
        g.iambic = state | 8u;
}
#endif

/* Called by keyOn only, after tx_state has allowed the transmission: key up the
 * carrier (tx_set_params also sets the TX channel's CTCSS/DCS), set the Tone1
 * generator up at the pitch with the tone off, as BK4819_TransmitTone does but
 * without its 50 ms tone burst, lift the TX mute for good and hold a silent
 * carrier (sub-audio only) for the lead time so a repeater is open before the first
 * mark. The mic ADC is off in the TX link, so nothing else modulates. */
static void prepareTx(void)
{
    const app_api_t *const a = A;   /* one load: calls may change g */
    a->audio_path(false);
    a->tx_set_params();
    a->led(false);
    ledTx(true);
    a->tx_mute(true);               /* while the tone path is set up */
    a->bk_write(REG_TONE, 0u);
    a->bk_write(REG_TONE_FREQ, toneControlWord(g.rxPitchHz));
    a->bk_write(REG_TX_LINK, TX_LINK_NO_MIC);
    a->set_af(AF_BEEP);             /* the local sidetone, silent while Tone1 is off */
    a->delay_ms(TONE_SETTLE_MS);
    a->tx_mute(false);
    g.sub = (a->bk_read(REG_SUBAUDIO) >> 15) & 1u;   /* set by tx_set_params, if the channel has one */
    a->delay_ms(g.leadMs);
    a->audio_path(g.speaker);
    g.txReady = true;
    g.denied = false;
    g.statusRedraw = true;
}

/* tx_state is asked before every mark: a refusal ends a prepared session,
 * or leaves the receiver as it is when none was prepared. */
static bool keyOn(void)
{
    if (A->tx_state() != 0u) {
        if (g.txReady)
            returnToRx();
        else
            g.redraw = true;
        g.denied = true;
        return false;
    }
    if (!g.txReady)
        prepareTx();
    A->bk_write(REG_TONE, TONE_ON(g.lvl));   /* the tone onto the carrier */
    g.keyDown = true;
    g.markMs = 0u;
    g.hangElapsedMs = 0u;
    return true;
}

static void keyOff(void)
{
    A->bk_write(REG_TONE, 0u);               /* sub-audio only */
    g.hangAt = A->ticks_ms();                /* the break-in delay starts now */
    g.keyDown = false;
}

static void disarm(void)
{
    if (g.keyDown)
        keyOff();
    if (g.txReady)
        returnToRx();
    g.denied = false;
    g.statusRedraw = true;
}

static void serviceOneMs(void)
{
    const app_api_t *const a = A;   /* one load: calls may change g */
    a->delay_ms(1u);
#if CW_KEYER_USB
    if (g.ampMs && --g.ampMs == 0u)
        a->audio_path(g.speaker);
    const uint16_t hangMs = g.breakInMs;
#else
    const uint16_t hangMs = g.breakInMs;
#endif
    /* hangElapsedMs needs no reset here: keyOn() zeroes it and it only counts
     * while the key is up. */
    if (g.keyDown && ++g.markMs >= MARK_MAX_MS) {
        keyOff();
        if (g.txReady)
            returnToRx();
        g.denied = true;
        g.statusRedraw = true;
    }
    /* The break-in delay by the clock: counting calls of this function would
     * run long, each pass also scans the keypad. */
    if (g.txReady && !g.keyDown && (uint32_t)(a->ticks_ms() - g.hangAt) >= hangMs) {
        returnToRx();
    }
    if (++g.serviceMs >= SERVICE_MS) {
        g.serviceMs = 0u;
        a->backlight_update();
        if (!g.txReady) {               /* the speaker and the green LED follow the squelch */
            const bool sq = (a->bk_read(REG_SQL) >> 1) & 1u;
            a->led(sq);
            a->audio_path(g.speaker && sq);
        }
        /* Receiving only: no RX while the carrier is up or during break-in.
         * The help page covers the S-meter lines. */
        if (!g.txReady && !g.help &&
#if CW_KEYER_USB
            g.armState == 6u &&
#endif
            (g.smMs = (uint8_t)(g.smMs + SERVICE_MS)) >= SMETER_EVERY_MS) {
            g.smMs = 0u;
            serviceSmeter();
        }
#if CW_KEYER_USB
        if (++g.batteryTicks >= BATTERY_MS / SERVICE_MS) {
            g.batteryTicks = 0u;
#else
        g.batteryMs = (uint16_t)(g.batteryMs + SERVICE_MS);
        if (g.batteryMs >= BATTERY_MS) {
            g.batteryMs = 0u;
#endif
            if (!g.txReady) {
                a->battery_sample();
                g.statusRedraw = true;
            }
            /* A sleeping overlay consumes the first SIDE press as a wake key.
             * Keep the keyer awake so a dit or dah is never discarded. */
            a->backlight_on();
        }
    }
}

/* Element wait. AUTO looks at paddles after the space; experimental A/B
 * also observes them during waits. EXIT aborts once read for UI_DEBOUNCE_MS of
 * waiting: while a SIDE contact bounces, the keypad scan can miss the zero
 * column and report another key of the same row (SIDE1: MENU, UP, DOWN or
 * EXIT; SIDE2: 1, 2, 3 or STAR), and a single such reading must not end
 * the app. */
static bool keyerWait(uint16_t ms)
{
    uint32_t left = ms * g.ticksPerMs;
    ticksSince();
    for (;;) {
        const uint8_t key = A->get_key();
#if IAMBIC_ENGINE
        rememberPaddle();
#endif
        const uint32_t spent = ticksSince();
        if (key != APP_KEY_EXIT) {
            g.exitTicks = 0u;
        } else if ((g.exitTicks += spent) >= UI_DEBOUNCE_MS * g.ticksPerMs) {
            g.running = false;
            return false;
        }
        if (spent >= left)
            return g.running;
        left -= spent;
        /* Poll without sleeping for the last millisecond: overshoot stays
         * below one keypad scan instead of a whole 1 ms step. */
        if (left > g.ticksPerMs)
            serviceOneMs();
    }
}

static void runPaddle(uint8_t p)
{
#if CW_KEYER_USB
    uint8_t last = 0u;
#endif
    g.exitTicks = 0u;
    while (p) {
#if CW_KEYER_USB
        const uint8_t el = p != (P_DIT | P_DAH) ? p : last == P_DIT ? P_DAH : P_DIT;
#else
        const uint8_t el = p;
#endif
#if IAMBIC_ENGINE
        g.iambic = (g.iambic & 48u) | el | 4u;
#endif
        if (!keyOn())
            break;
        const uint16_t dot = dotMs();
        const bool done = keyerWait((uint16_t)(el == P_DAH ? 3u * dot : dot));
        keyOff();
#if IAMBIC_ENGINE
        g.iambic &= (uint8_t)~4u;
#endif
        if (!done || !keyerWait(dot))
            break;
#if CW_KEYER_USB
        last = el;
#endif
#if IAMBIC_ENGINE
        p = g.iambic & 8u ? (el ^ 3u) : paddles(A->get_key());
#else
        p = paddles(A->get_key());
#endif
    }
#if IAMBIC_ENGINE
    g.iambic &= 48u;
#endif
}

/* One step up or down, refused when it would leave [lo, hi]: the bounded
 * settings and the frequency offset all follow this rule. */
static bool stepWithin(int16_t *value, int8_t direction, int16_t step,
                       int16_t lo, int16_t hi)
{
#if CW_KEYER_USB
    /* All callers stay in [-5010, 5010]; native width avoids narrowing
     * before the range check. The stored setting remains int16_t. */
    const int32_t next = (int32_t)*value + direction * step;
#else
    const int16_t next = (int16_t)(*value + direction * step);
#endif
    if (next < lo || next > hi)
        return false;
    *value = (int16_t)next; /* The checked bounds are int16_t. */
    return true;
}

static void adjustSetting(uint8_t key, int8_t direction)
{
    switch (key) {
        case APP_KEY_0:
            g.speaker = !g.speaker;
            A->audio_path(g.speaker);
            break;
        case APP_KEY_1:
            g.mode = (uint8_t)(g.mode ^ 1u);
            break;
        case APP_KEY_2: {
            int16_t wpm = g.wpm;
            if (!stepWithin(&wpm, direction, 1, WPM_MIN, WPM_MAX))
                return;
            g.wpm = (uint8_t)wpm;
            break; }
        case APP_KEY_3:
            if (!stepWithin((int16_t *)&g.rxPitchHz, direction, RX_PITCH_STEP,
                            RX_PITCH_MIN, RX_PITCH_MAX))
                return;
            if (g.txReady)
                returnToRx();       /* the next session primes the new tone */
            break;
        case APP_KEY_4:
            if (!stepWithin((int16_t *)&g.breakInMs, direction, BREAKIN_STEP,
                            BREAKIN_MIN, BREAKIN_MAX))
                return;
            break;
        case APP_KEY_5:
            g.reverse = !g.reverse;
            break;
        case APP_KEY_6: {
            int16_t lvl = g.lvl;
            if (!stepWithin(&lvl, direction, LVL_STEP, LVL_MIN, LVL_MAX))
                return;
            g.lvl = (uint8_t)lvl;
            if (g.txReady)
                returnToRx();       /* the next session primes the new level */
            break; }
        case APP_KEY_7:                 /* lead time: read at the next session */
            if (!stepWithin((int16_t *)&g.leadMs, direction, LEAD_STEP, 0, LEAD_MAX))
                return;
            break;
        default:
            return;
    }
    g.redraw = true;
}

#if CW_KEYER_USB
static void handleUiKeyDirection(uint8_t key, int8_t direction)
#else
static void handleUiKey(uint8_t key)
#endif
{
    if (g.help) {
        if (key == APP_KEY_EXIT || key == APP_KEY_MENU) {
            g.help = false;
            g.redraw = true;
        }
        return;
    }

    switch (key) {
#if IAMBIC_ENGINE
        case APP_KEY_8:
            setIambicMode(g.iambic < IAMBIC_B ? g.iambic + 16u : IAMBIC_AUTO);
            g.fArm = false;
            g.redraw = true;
            break;
#endif
        case APP_KEY_EXIT:
            g.running = false;
            break;
        case APP_KEY_MENU:
            disarm();   /* ends a break-in hang: no keying behind the help */
            g.fArm = false;
            g.help = true;
            g.redraw = true;
            break;
        case APP_KEY_F:
            g.fArm = !g.fArm;
            g.statusRedraw = true;
            break;
        case APP_KEY_0: case APP_KEY_1: case APP_KEY_2: case APP_KEY_3:
        case APP_KEY_4: case APP_KEY_5: case APP_KEY_6: case APP_KEY_7:
            adjustSetting(key, g.fArm ? -1 : 1);
            g.fArm = false;
            g.statusRedraw = true;
            break;
        default:
            break;
    }
}

#if CW_KEYER_USB
static inline void handleUiKey(uint8_t key)
{
    handleUiKeyDirection(key, A->nav_dir(key));
}
#endif

static void resetUiInput(void)
{
    g.uiCandidate = APP_KEY_INVALID;
#if !CW_KEYER_USB
    g.uiHandled = false;
#endif
#if !CW_KEYER_USB
    g.navRepeatAt = 0u;
#endif
}

static void handleUiInput(uint8_t key)
{
    const uint32_t now = A->ticks_ms();
    const int8_t direction = A->nav_dir(key);
    if (key != g.uiCandidate) {
        g.uiCandidate = key;
        g.uiCandidateAt = now;
        g.uiHandled = false;
    #if !CW_KEYER_USB
    g.navRepeatAt = 0u;
#endif
        return;
    }
    if (!g.uiHandled) {
        if ((uint32_t)(now - g.uiCandidateAt) < UI_DEBOUNCE_MS)
            return;
        A->backlight_on();
#if CW_KEYER_USB
        handleUiKeyDirection(key, direction);
#else
        handleUiKey(key);
#endif
        g.uiHandled = true;
        if (direction != 0)
            g.navRepeatAt = now + NAV_REPEAT_DELAY_MS;
        return;
    }
    if (direction != 0 && (int32_t)(now - g.navRepeatAt) >= 0) {
        A->backlight_on();
#if CW_KEYER_USB
        handleUiKeyDirection(key, direction);
#else
        handleUiKey(key);
#endif
        g.navRepeatAt = now + NAV_REPEAT_MS;
    }
}

static void loadConfig(void)
{
    config_t cfg;
    A->cfg_load((uint8_t *)&cfg, sizeof(cfg));
    /* Any other magic, including a 0.2 config (0xCA), starts from the
     * defaults. */
    if (cfg.magic == CFG_MAGIC &&
        cfg.wpm >= WPM_MIN && cfg.wpm <= WPM_MAX &&
        cfg.mode <= MODE_PADDLE && cfg.reverse <= 1u) {
        g.wpm = cfg.wpm;
        g.mode = cfg.mode;
        g.reverse = cfg.reverse;
    } else {
        g.wpm = WPM_DEFAULT;
        g.mode = MODE_STRAIGHT;
        g.reverse = false;
    }
    g.rxPitchHz = cfg.magic == CFG_MAGIC &&
        cfg.rxPitchHz >= RX_PITCH_MIN && cfg.rxPitchHz <= RX_PITCH_MAX
        ? cfg.rxPitchHz : RX_PITCH_DEFAULT;
    g.breakInMs = cfg.magic == CFG_MAGIC &&
        cfg.breakInMs >= BREAKIN_MIN && cfg.breakInMs <= BREAKIN_MAX
        ? cfg.breakInMs : BREAKIN_DEFAULT;
    g.speaker = cfg.magic == CFG_MAGIC && cfg.speaker <= 1u
        ? cfg.speaker : true;
    g.lvl = cfg.magic == CFG_MAGIC && cfg.lvl >= LVL_MIN && cfg.lvl <= LVL_MAX
        ? cfg.lvl : LVL_DEFAULT;
    g.leadMs = cfg.magic == CFG_MAGIC && cfg.leadMs <= LEAD_MAX
        ? cfg.leadMs : LEAD_DEFAULT;
}

static void saveConfig(void)
{
    const config_t cfg = {
        CFG_MAGIC, g.wpm, g.mode, (uint8_t)g.reverse, g.rxPitchHz, g.breakInMs,
        (uint8_t)g.speaker, g.lvl, g.leadMs
    };
    A->cfg_save((const uint8_t *)&cfg, sizeof(cfg));
}

__attribute__((section(".text.entry"), used))
void app_main(const app_api_t *api)
{
    A = api;
#if CW_KEYER_USB
    g.armState = 0u; /* Never restored from configuration. */
#endif
    g.running = true;
    g.redraw = true;
    g.statusRedraw = false;
    g.smDbm = SMETER_DBM_START;
    resetUiInput();
    loadConfig();
#if CW_KEYER_USB
    portSet(true);
#endif
    g.ticksPerMs = (uint32_t)A->uidivmod(SYST_LOAD + 1u, 10u);
    A->backlight_on();
    configureFmRx();
    draw();

    while (g.running) {
        uint8_t key = A->get_key();
        if (key == APP_KEY_SAVER) {
            resetUiInput();
            serviceOneMs();
            continue;
        }
        if (key == APP_KEY_WAKE)
            key = APP_KEY_INVALID;

        /* A denied key-down is latched until every keying control is released;
         * otherwise a held PTT would call tx_state and repaint every millisecond. */
        if (g.denied) {
            if (key == APP_KEY_PTT || paddles(key)) {
                resetUiInput();
                serviceOneMs();
                continue;
            }
            g.denied = false;
#if CW_KEYER_USB
            /* Refusal bypassed debounce while held: discard its stale closure. */
            g.padStable = 0u;
#endif
            g.statusRedraw = true;
        }

        /* Keying is ignored while the help page is shown: PTT and the
         * paddle contacts then only reach the help key handler. */
        const uint8_t raw = paddles(key);
        uint8_t pad = debounced(raw);
        /* Paddle start on the first closed reading. On USB-C it is confirmed
         * 200 us later (a spike is not a contact); SIDE keys come from the
         * debounced keypad scan. Bounce no longer matters once an element
         * runs: the paddles are read again after the space. */
        if (g.mode != MODE_STRAIGHT && raw && !pad) {
#if CW_KEYER_USB
            const uint32_t t = A->cycles_48mhz();
            while (A->cycles_48mhz() - t < CONFIRM_CYCLES)
                ;
            if (paddles(key) == raw)
#endif
                pad = raw;
        }
#if CW_KEYER_USB
        const bool keying = armUsb(key) && !g.help;
#else
        const bool keying = !g.help;
#endif
        const bool straight = keying &&
            (key == APP_KEY_PTT || (g.mode == MODE_STRAIGHT && pad));
        if (straight) {
            resetUiInput();
            if (!g.keyDown)
                keyOn();
        } else if (g.keyDown) {
            keyOff();
            resetUiInput();
        } else if (keying && g.mode != MODE_STRAIGHT && pad) {
            resetUiInput();
            A->backlight_on();
            runPaddle(pad);
            g.padRaw = g.padStable = g.padPolls = 0u;   /* no stale restart */
        } else if (key != APP_KEY_INVALID) {
            handleUiInput(key);
        } else {
            resetUiInput();
        }

        if (g.redraw && !g.keyDown)
            draw();
        else if (g.statusRedraw && !g.keyDown)
            redrawMainStatus();
        serviceOneMs();
    }

    disarm();
#if CW_KEYER_USB
    portSet(false);
    g.armState = 0u;
#endif
    saveConfig();
    A->set_af(APP_AF_MUTE);
    A->audio_path(false);
    A->led(false);
}
