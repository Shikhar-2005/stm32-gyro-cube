/* gfx.h - minimal 2D drawing on the LCD back buffer. */
#ifndef GFX_H
#define GFX_H

#include <stdint.h>

/* 8-bit r,g,b -> RGB565 */
#define RGB(r, g, b)  (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

#define C_BLACK   RGB(0, 0, 0)
#define C_WHITE   RGB(255, 255, 255)
#define C_GREY    RGB(90, 90, 90)
#define C_DARK    RGB(30, 30, 40)
#define C_RED     RGB(255, 60, 60)
#define C_GREEN   RGB(60, 255, 60)
#define C_BLUE    RGB(80, 140, 255)
#define C_YELLOW  RGB(255, 220, 0)
#define C_CYAN    RGB(0, 220, 220)

#define FONT_W 6    /* 5 px glyph + 1 px gap */
#define FONT_H 8

/* Lines and text are clipped to this rectangle (default: whole screen). */
void gfx_clip(int x0, int y0, int x1, int y1);
void gfx_clip_off(void);

void gfx_fill(int x, int y, int w, int h, uint16_t c);    /* DMA2D accelerated */
void gfx_rect(int x, int y, int w, int h, uint16_t c);    /* outline */
void gfx_line(int x0, int y0, int x1, int y1, uint16_t c);
void gfx_text(int x, int y, const char *s, uint16_t c, int scale);

#endif
