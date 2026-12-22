#ifndef FAKE_ST7565_H
#define FAKE_ST7565_H
#include <stdint.h>
#define LCD_WIDTH   128
#define FRAME_LINES 7
extern uint8_t gFrameBuffer[FRAME_LINES][LCD_WIDTH];
#endif
