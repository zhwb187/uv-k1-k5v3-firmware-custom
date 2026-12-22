/* Host-side stubs for testing ime_cn.c / ime_cn_ui.c / cn_font.c in Unicorn (Cortex-M0+).
 * The flash image is mapped at 0x40000000; the UI functions only log what they were asked to draw. */
#include <stdint.h>
#include <stddef.h>
#include "driver/st7565.h"

#define FLASH ((const uint8_t *)0x40000000u)

uint8_t gFrameBuffer[FRAME_LINES][LCD_WIDTH];
char     gLog[1024];
unsigned gLogLen;

void PY25Q16_ReadBufferSafe(uint32_t a, void *p, uint32_t n)
{
    uint8_t *d = p;
    for (uint32_t i = 0; i < n; i++) d[i] = FLASH[a + i];
}

void *memcpy(void *d, const void *s, size_t n){ uint8_t *a=d; const uint8_t *b=s; while(n--) *a++=*b++; return d; }
void *memmove(void *d, const void *s, size_t n)
{
    uint8_t *a=d; const uint8_t *b=s;
    if (a < b) { while (n--) *a++ = *b++; }
    else { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}
void *memset(void *d, int v, size_t n){ uint8_t *a=d; while(n--) *a++=(uint8_t)v; return d; }
int memcmp(const void *x, const void *y, size_t n){ const uint8_t *a=x,*b=y; while(n--){ if(*a!=*b) return *a-*b; a++; b++; } return 0; }
size_t strlen(const char *s){ size_t n = 0; while (s[n]) n++; return n; }

static void put(char c) { if (gLogLen < sizeof(gLog) - 1) gLog[gLogLen++] = c; }
static void putnum(unsigned v)
{
    if (v >= 100) { put((char)('0' + (v >= 200 ? 2 : 1))); v -= (v >= 200 ? 200 : 100); put((char)('0' + (v >= 10 ? v / 10 : 0))); }
    else if (v >= 10) { unsigned t = 0; while (v >= 10) { v -= 10; t++; } put((char)('0' + t)); }
    if (v < 10) put((char)('0' + v));
}
static void log_call(char kind, const char *s, unsigned x, unsigned page)
{
    put(kind); put(':'); while (*s) put(*s++); put('@'); putnum(x); put(','); putnum(page); put(';');
}

void UI_PrintString(const char *s, uint8_t st, uint8_t en, uint8_t line, uint8_t w)
{ (void)en; (void)w; log_call('B', s, st, line); }
void UI_PrintStringSmallNormal(const char *s, uint8_t st, uint8_t en, uint8_t line)
{ (void)en; log_call('S', s, st, line); }
void UI_PrintStringSmallBufferNormal(const char *s, uint8_t *buf)
{ (void)s; (void)buf; /* blank glyphs: the test checks the geometry of the badge */ }
