#include <stdint.h>
#define FLASH ((const uint8_t *)0x40000000u)
void PY25Q16_ReadBufferSafe(uint32_t a, void *p, uint32_t n)
{
    uint8_t *d = p;
    for (uint32_t i = 0; i < n; i++) d[i] = FLASH[a + i];
}
void *memcpy(void *d, const void *s, unsigned n){ uint8_t *a=d; const uint8_t *b=s; while(n--) *a++=*b++; return d; }
void *memset(void *d, int v, unsigned n){ uint8_t *a=d; while(n--) *a++=(uint8_t)v; return d; }
int memcmp(const void *x, const void *y, unsigned n){ const uint8_t *a=x,*b=y; while(n--){ if(*a!=*b) return *a-*b; a++; b++; } return 0; }