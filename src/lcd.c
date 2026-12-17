/* lcd.c - 240x320 TFT: ILI9341 set-up over SPI, then LTDC + DMA2D.
 *
 * How the display works on this board:
 *  - The ILI9341 controller is configured once over SPI5 into "RGB interface"
 *    mode. After that we never talk to it again.
 *  - The STM32's LTDC peripheral continuously reads a framebuffer from SDRAM
 *    and streams the pixels to the panel over 18 parallel RGB wires plus
 *    HSYNC/VSYNC/DE/CLK, ~60 times per second, with no CPU involvement.
 *  - So "drawing" just means writing pixels into the framebuffer in memory.
 *  - Two framebuffers (double buffering): we draw the next frame into the
 *    hidden "back" buffer while the LTDC shows the "front" one, then swap
 *    during vertical blanking so the image never tears or flickers.
 *  - DMA2D is a 2D copy/fill engine: it clears rectangles much faster than
 *    a CPU loop and leaves the CPU free. */
#include "lcd.h"
#include "board.h"
#include "spi.h"
#include "sdram.h"
#include "FreeRTOS.h"
#include "semphr.h"

#define FB_BYTES  (LCD_W * LCD_H * 2)          /* RGB565 = 2 bytes per pixel */

uint16_t *lcd_back;                            /* buffer being drawn        */
static uint16_t *lcd_front;                    /* buffer being displayed    */
static SemaphoreHandle_t reload_sem;           /* given by the LTDC ISR     */
static StaticSemaphore_t reload_sem_mem;

/* ---------- ILI9341 over SPI (CS = PC2, D/C = PD13) ---------- */

static void ili_cmd(uint8_t cmd, const uint8_t *data, int n)
{
    pin_low(GPIOC, 2);
    pin_low(GPIOD, 13);                 /* D/C low = command */
    spi5_xfer(cmd);
    pin_high(GPIOD, 13);                /* D/C high = parameters */
    for (int i = 0; i < n; i++) spi5_xfer(data[i]);
    pin_high(GPIOC, 2);
}

static void ili9341_init(void)
{
    /* Each entry: command, number of parameters, parameters (ST's sequence
     * for this board's panel). 0xFF marks the end. */
    static const uint8_t seq[] = {
        0xCA, 3, 0xC3, 0x08, 0x50,
        0xCF, 3, 0x00, 0xC1, 0x30,                  /* power control B        */
        0xED, 4, 0x64, 0x03, 0x12, 0x81,            /* power-on sequence      */
        0xE8, 3, 0x85, 0x00, 0x78,                  /* driver timing A        */
        0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,      /* power control A        */
        0xF7, 1, 0x20,                              /* pump ratio             */
        0xEA, 2, 0x00, 0x00,                        /* driver timing B        */
        0xB1, 2, 0x00, 0x1B,                        /* frame rate             */
        0xB6, 2, 0x0A, 0xA2,                        /* display function       */
        0xC0, 1, 0x10,                              /* power control 1        */
        0xC1, 1, 0x10,                              /* power control 2        */
        0xC5, 2, 0x45, 0x15,                        /* VCOM 1                 */
        0xC7, 1, 0x90,                              /* VCOM 2                 */
        0x36, 1, 0xC8,                              /* memory access control  */
        0xF2, 1, 0x00,                              /* 3-gamma off            */
        0xB0, 1, 0xC2,                              /* RGB interface signals  */
        0xB6, 4, 0x0A, 0xA7, 0x27, 0x04,            /* display function       */
        0x2A, 4, 0x00, 0x00, 0x00, 0xEF,            /* columns 0..239         */
        0x2B, 4, 0x00, 0x00, 0x01, 0x3F,            /* rows 0..319            */
        0xF6, 3, 0x01, 0x00, 0x06,                  /* interface: RGB mode    */
        0x2C, 0,                                    /* memory write           */
        0x26, 1, 0x01,                              /* gamma curve 1          */
        0xE0, 15, 0x0F, 0x29, 0x24, 0x0C, 0x0E, 0x09, 0x4E, 0x78,
                  0x3C, 0x09, 0x13, 0x05, 0x17, 0x11, 0x00,   /* + gamma      */
        0xE1, 15, 0x00, 0x16, 0x1B, 0x04, 0x11, 0x07, 0x31, 0x33,
                  0x42, 0x05, 0x0C, 0x0A, 0x28, 0x2F, 0x0F,   /* - gamma      */
        0xFF
    };

    pin_setup(GPIOC, 2, PIN_OUT, 0, 0);  pin_high(GPIOC, 2);
    pin_setup(GPIOD, 13, PIN_OUT, 0, 0);

    for (const uint8_t *p = seq; *p != 0xFF; p += 2 + p[1])
        ili_cmd(p[0], p + 2, p[1]);

    ili_cmd(0x11, 0, 0);  delay_ms(120);   /* sleep out (needs 120 ms) */
    ili_cmd(0x29, 0, 0);                   /* display on               */
}

/* ---------- LTDC ---------- */

static void ltdc_pins(void)
{
    /* {port, pin, alternate function} - four pins use AF9 instead of AF14 */
    static const struct { GPIO_TypeDef *port; uint8_t pin, af; } p[] = {
        {GPIOA, 3, 14}, {GPIOA, 4, 14}, {GPIOA, 6, 14}, {GPIOA, 11, 14}, {GPIOA, 12, 14},
        {GPIOB, 0, 9},  {GPIOB, 1, 9},  {GPIOB, 8, 14}, {GPIOB, 9, 14},
        {GPIOB, 10, 14}, {GPIOB, 11, 14},
        {GPIOC, 6, 14}, {GPIOC, 7, 14}, {GPIOC, 10, 14},
        {GPIOD, 3, 14}, {GPIOD, 6, 14},
        {GPIOF, 10, 14},
        {GPIOG, 6, 14}, {GPIOG, 7, 14}, {GPIOG, 10, 9}, {GPIOG, 11, 14}, {GPIOG, 12, 9},
    };
    for (unsigned i = 0; i < sizeof p / sizeof p[0]; i++)
        pin_setup(p[i].port, p[i].pin, PIN_AF, p[i].af, 0);
}

static void ltdc_init(void)
{
    ltdc_pins();

    /* Pixel clock from PLLSAI: 1 MHz x 192 = 192 MHz / R(4) = 48 MHz / 8 = 6 MHz */
    RCC->PLLSAICFGR = (192u << RCC_PLLSAICFGR_PLLSAIN_Pos) | (7u << RCC_PLLSAICFGR_PLLSAIQ_Pos) |
                      (4u << RCC_PLLSAICFGR_PLLSAIR_Pos);
    RCC->DCKCFGR = (RCC->DCKCFGR & ~RCC_DCKCFGR_PLLSAIDIVR) | (2u << RCC_DCKCFGR_PLLSAIDIVR_Pos);
    RCC->CR |= RCC_CR_PLLSAION;
    while (!(RCC->CR & RCC_CR_PLLSAIRDY)) { }

    RCC->APB2ENR |= RCC_APB2ENR_LTDCEN;

    /* Timing, as cumulative pixel/line counts (value - 1):
     *   HSYNC 10, back porch 20, 240 active, front porch 10  -> 280 per line
     *   VSYNC  2, back porch  2, 320 active, front porch  4  -> 328 lines   */
    LTDC->SSCR = (9u << 16)   | 1u;      /* sync width                  */
    LTDC->BPCR = (29u << 16)  | 3u;      /* sync + back porch           */
    LTDC->AWCR = (269u << 16) | 323u;    /* + active area               */
    LTDC->TWCR = (279u << 16) | 327u;    /* + front porch = total       */
    LTDC->GCR  = 0;                      /* all sync signals active-low */
    LTDC->BCCR = 0;                      /* background colour black     */

    /* Layer 1: full screen, RGB565, framebuffer in SDRAM */
    LTDC_Layer1->WHPCR  = ((30u + LCD_W - 1) << 16) | 30u;   /* x: back porch + 1 ... */
    LTDC_Layer1->WVPCR  = ((4u + LCD_H - 1) << 16) | 4u;
    LTDC_Layer1->PFCR   = 2;                                 /* 2 = RGB565 */
    LTDC_Layer1->CACR   = 255;                               /* opaque */
    LTDC_Layer1->BFCR   = (4u << 8) | 5u;                    /* blend with constant alpha */
    LTDC_Layer1->CFBAR  = (uint32_t)lcd_front;
    LTDC_Layer1->CFBLR  = ((LCD_W * 2u) << 16) | (LCD_W * 2u + 3);   /* pitch | line length+3 */
    LTDC_Layer1->CFBLNR = LCD_H;
    LTDC_Layer1->CR     = LTDC_LxCR_LEN;

    LTDC->SRCR = LTDC_SRCR_IMR;          /* load the layer settings now */
    LTDC->GCR |= LTDC_GCR_LTDCEN;

    /* "Register reload done" interrupt -> tells lcd_swap() the swap happened */
    while (LTDC->SRCR & LTDC_SRCR_IMR) { }   /* wait for the immediate reload */
    LTDC->ICR = LTDC_ICR_CRRIF;              /* ...and drop its flag          */
    LTDC->IER = LTDC_IER_RRIE;
    NVIC_SetPriority(LTDC_IRQn, 6);      /* must be >= configMAX_SYSCALL_INTERRUPT_PRIORITY */
    NVIC_EnableIRQ(LTDC_IRQn);
}

void LTDC_IRQHandler(void)
{
    BaseType_t woke = pdFALSE;
    if (LTDC->ISR & LTDC_ISR_RRIF) {
        LTDC->ICR = LTDC_ICR_CRRIF;
        xSemaphoreGiveFromISR(reload_sem, &woke);
    }
    portYIELD_FROM_ISR(woke);
}

/* ---------- public ---------- */

void lcd_init(void)
{
    lcd_front = (uint16_t *)SDRAM_BASE;
    lcd_back  = (uint16_t *)(SDRAM_BASE + FB_BYTES);
    reload_sem = xSemaphoreCreateBinaryStatic(&reload_sem_mem);

    RCC->AHB1ENR |= RCC_AHB1ENR_DMA2DEN;
    lcd_fill(lcd_front, 0, 0, LCD_W, LCD_H, 0x0000);   /* start with black */

    ltdc_init();
    ili9341_init();
}

void lcd_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t color)
{
    if (w <= 0 || h <= 0) return;
    DMA2D->CR     = 3u << DMA2D_CR_MODE_Pos;                /* register-to-memory = fill */
    DMA2D->OPFCCR = 2;                                      /* output RGB565 */
    DMA2D->OCOLR  = color;
    DMA2D->OMAR   = (uint32_t)(fb + y * LCD_W + x);
    DMA2D->OOR    = LCD_W - w;                              /* pixels to skip per line */
    DMA2D->NLR    = ((uint32_t)w << 16) | (uint32_t)h;
    DMA2D->CR    |= DMA2D_CR_START;
    while (DMA2D->CR & DMA2D_CR_START) { }                  /* ~1 ms for a full screen */
}

void lcd_swap(void)
{
    LTDC_Layer1->CFBAR = (uint32_t)lcd_back;
    LTDC->SRCR = LTDC_SRCR_VBR;                   /* apply at next vertical blank */
    xSemaphoreTake(reload_sem, pdMS_TO_TICKS(50)); /* sleep until the ISR says done */

    uint16_t *t = lcd_front;                      /* old front becomes new back */
    lcd_front = lcd_back;
    lcd_back = t;
}
