/* board.c - system clock (168 MHz), GPIO helper, cycle-counter delays. */
#include "board.h"

static void clock_init(void)
{
    /* 1. Start the 8 MHz external crystal (HSE) */
    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY)) { }

    /* 2. Voltage regulator scale 1 (needed above 144 MHz) */
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR |= PWR_CR_VOS;

    /* 3. Flash needs 5 wait states at 168 MHz / 3.3 V; enable caches + prefetch */
    FLASH->ACR = FLASH_ACR_LATENCY_5WS | FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_PRFTEN;

    /* 4. Main PLL: 8 MHz / M(8) = 1 MHz -> x N(336) = 336 MHz
     *    -> / P(2) = 168 MHz SYSCLK,  / Q(7) = 48 MHz (USB, unused) */
    RCC->PLLCFGR = (8u << RCC_PLLCFGR_PLLM_Pos) | (336u << RCC_PLLCFGR_PLLN_Pos) |
                   (0u << RCC_PLLCFGR_PLLP_Pos) /* P = 2 */ |
                   RCC_PLLCFGR_PLLSRC_HSE | (7u << RCC_PLLCFGR_PLLQ_Pos);
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) { }

    /* 5. Bus prescalers: AHB 168, APB1 42, APB2 84 MHz; switch to PLL */
    RCC->CFGR = RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2 | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) { }
}

void board_init(void)
{
    clock_init();

    /* Cycle counter for timestamps and short delays */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    /* Clock all GPIO ports A..G (cheap, and saves bookkeeping in every driver) */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN |
                    RCC_AHB1ENR_GPIODEN | RCC_AHB1ENR_GPIOEEN | RCC_AHB1ENR_GPIOFEN |
                    RCC_AHB1ENR_GPIOGEN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;   /* needed for EXTI pin routing */

    pin_setup(GPIOG, 13, PIN_OUT, 0, 0);
    pin_setup(GPIOG, 14, PIN_OUT, 0, 0);
}

void pin_setup(GPIO_TypeDef *port, int pin, int mode, int af, int flags)
{
    uint32_t two = 2u * pin;

    port->MODER   = (port->MODER   & ~(3u << two)) | ((uint32_t)mode << two);
    port->OSPEEDR |= (3u << two);                               /* very high speed */
    port->OTYPER  = (port->OTYPER  & ~(1u << pin)) | ((flags & PIN_OPEN_DRAIN) ? (1u << pin) : 0);
    port->PUPDR   = (port->PUPDR   & ~(3u << two)) | ((flags & PIN_PULL_UP) ? (1u << two) : 0);

    if (mode == PIN_AF) {   /* AFR[0] holds pins 0-7, AFR[1] pins 8-15, 4 bits each */
        uint32_t shift = 4u * (pin & 7);
        port->AFR[pin >> 3] = (port->AFR[pin >> 3] & ~(0xFu << shift)) | ((uint32_t)af << shift);
    }
}

void delay_us(uint32_t us)
{
    uint32_t start = cycles_now();
    uint32_t ticks = us * (SYSCLK_HZ / 1000000u);
    while ((cycles_now() - start) < ticks) { }   /* unsigned math handles wrap-around */
}
