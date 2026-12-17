/* board.h - clock setup, GPIO helper, delays and cycle counter. */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>
#include "stm32f4xx.h"
#include "config.h"

/* GPIO pin modes (values match the MODER register encoding) */
enum { PIN_IN = 0, PIN_OUT = 1, PIN_AF = 2, PIN_ANALOG = 3 };
/* extra flags for pin_setup() */
#define PIN_OPEN_DRAIN  0x1   /* open-drain output (I2C)  */
#define PIN_PULL_UP     0x2

void board_init(void);                  /* clocks, cycle counter, LEDs */
void pin_setup(GPIO_TypeDef *port, int pin, int mode, int af, int flags);

static inline void pin_high(GPIO_TypeDef *p, int pin) { p->BSRR = 1u << pin; }
static inline void pin_low (GPIO_TypeDef *p, int pin) { p->BSRR = 1u << (pin + 16); }
static inline int  pin_read(GPIO_TypeDef *p, int pin) { return (p->IDR >> pin) & 1; }

/* CPU cycle counter (DWT): 168 counts per microsecond, wraps every ~25 s */
static inline uint32_t cycles_now(void) { return DWT->CYCCNT; }
void delay_us(uint32_t us);             /* busy wait - use only at init time */
static inline void delay_ms(uint32_t ms) { delay_us(ms * 1000u); }

/* user LEDs: LD3 green PG13, LD4 red PG14 */
static inline void led_green(int on) { on ? pin_high(GPIOG, 13) : pin_low(GPIOG, 13); }
static inline void led_red(int on)   { on ? pin_high(GPIOG, 14) : pin_low(GPIOG, 14); }

#endif
