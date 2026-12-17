/* lcd.h - double-buffered 240x320 RGB565 display. */
#ifndef LCD_DRIVER_H
#define LCD_DRIVER_H

#include <stdint.h>
#include "config.h"

extern uint16_t *lcd_back;      /* draw here; becomes visible after lcd_swap() */

void lcd_init(void);            /* needs SDRAM and SPI5 initialised first      */
void lcd_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t color);  /* DMA2D */
void lcd_swap(void);            /* show lcd_back at next vsync (blocks, task only) */

#endif
