/* gfx.c - pixels, lines (Bresenham), rectangles and 5x7 text. */
#include "gfx.h"
#include "lcd.h"

extern const uint8_t font5x7[96][5];

static int cx0 = 0, cy0 = 0, cx1 = LCD_W - 1, cy1 = LCD_H - 1;   /* clip rect */

void gfx_clip(int x0, int y0, int x1, int y1) { cx0 = x0; cy0 = y0; cx1 = x1; cy1 = y1; }
void gfx_clip_off(void) { gfx_clip(0, 0, LCD_W - 1, LCD_H - 1); }

static inline void pixel(int x, int y, uint16_t c)
{
    if (x >= cx0 && x <= cx1 && y >= cy0 && y <= cy1)
        lcd_back[y * LCD_W + x] = c;
}

void gfx_fill(int x, int y, int w, int h, uint16_t c)
{
    lcd_fill(lcd_back, x, y, w, h, c);
}

void gfx_rect(int x, int y, int w, int h, uint16_t c)
{
    gfx_line(x, y, x + w - 1, y, c);
    gfx_line(x, y + h - 1, x + w - 1, y + h - 1, c);
    gfx_line(x, y, x, y + h - 1, c);
    gfx_line(x + w - 1, y, x + w - 1, y + h - 1, c);
}

/* Bresenham: step along the longer axis one pixel at a time, and keep an
 * integer error term that says when to also step along the shorter axis. */
void gfx_line(int x0, int y0, int x1, int y1, uint16_t c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;   /* dy is negative */
    int err = dx + dy;

    for (;;) {
        pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Glyphs are 5 columns of 7 bits each (bit 0 = top row). */
void gfx_text(int x, int y, const char *s, uint16_t c, int scale)
{
    for (; *s; s++, x += FONT_W * scale) {
        int ch = (*s < 32 || *s > 127) ? '?' : *s;
        const uint8_t *g = font5x7[ch - 32];
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 7; row++)
                if (g[col] & (1u << row))
                    for (int i = 0; i < scale; i++)
                        for (int j = 0; j < scale; j++)
                            pixel(x + col * scale + i, y + row * scale + j, c);
    }
}
