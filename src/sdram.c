/* sdram.c - 8 MB external SDRAM (IS42S16400J) on FMC bank 2 at 0xD0000000.
 *
 * The chip has no idea of "being ready" by itself: after power-up the FMC
 * must send it a fixed command sequence (clock enable, precharge all,
 * auto-refresh, load mode register) and then refresh it periodically. */
#include "sdram.h"
#include "board.h"

/* FMC pins, all alternate function 12, listed per port as a bit mask */
static void sdram_pins(void)
{
    static const struct { GPIO_TypeDef *port; uint16_t mask; } pins[] = {
        { GPIOB, (1u << 5) | (1u << 6) },                              /* SDCKE1, SDNE1 */
        { GPIOC, (1u << 0) },                                          /* SDNWE */
        { GPIOD, (1u << 0) | (1u << 1) | (1u << 8) | (1u << 9) | (1u << 10) |
                 (1u << 14) | (1u << 15) },                            /* D2,D3,D13-D15,D0,D1 */
        { GPIOE, (1u << 0) | (1u << 1) | 0xFF80 },                     /* NBL0/1, D4-D12 */
        { GPIOF, 0x003F | (1u << 11) | 0xF000 },                       /* A0-A5, SDNRAS, A6-A9 */
        { GPIOG, (1u << 0) | (1u << 1) | (1u << 4) | (1u << 5) |
                 (1u << 8) | (1u << 15) },                             /* A10,A11,BA0,BA1,SDCLK,SDNCAS */
    };
    for (unsigned i = 0; i < sizeof pins / sizeof pins[0]; i++)
        for (int pin = 0; pin < 16; pin++)
            if (pins[i].mask & (1u << pin))
                pin_setup(pins[i].port, pin, PIN_AF, 12, 0);
}

static void sdram_cmd(uint32_t mode, uint32_t refresh_count, uint32_t mode_reg)
{
    FMC_Bank5_6->SDCMR = mode | FMC_SDCMR_CTB2 |
                         ((refresh_count - 1) << FMC_SDCMR_NRFS_Pos) |
                         (mode_reg << FMC_SDCMR_MRD_Pos);
    while (FMC_Bank5_6->SDSR & FMC_SDSR_BUSY) { }
}

void sdram_init(void)
{
    sdram_pins();
    RCC->AHB3ENR |= RCC_AHB3ENR_FMCEN;

    /* Control: 8 column bits, 12 row bits, 16-bit bus, 4 internal banks,
     * CAS latency 3, SDRAM clock = HCLK/2 = 84 MHz, 1 cycle read pipe.
     * SDCLK/RBURST/RPIPE are only read from bank-1's register, so write both. */
    uint32_t sdcr = (0u << FMC_SDCR1_NC_Pos) | (1u << FMC_SDCR1_NR_Pos) |
                    (1u << FMC_SDCR1_MWID_Pos) | FMC_SDCR1_NB | (3u << FMC_SDCR1_CAS_Pos) |
                    (2u << FMC_SDCR1_SDCLK_Pos) | (1u << FMC_SDCR1_RPIPE_Pos);
    FMC_Bank5_6->SDCR[0] = sdcr;
    FMC_Bank5_6->SDCR[1] = sdcr;

    /* Timing in SDRAM clock cycles (each field stores value - 1):
     * TMRD 2, TXSR 7, TRAS 4, TRC 7, TWR 2, TRP 2, TRCD 2 */
    uint32_t sdtr = (1u << 0) | (6u << 4) | (3u << 8) | (6u << 12) |
                    (1u << 16) | (1u << 20) | (1u << 24);
    FMC_Bank5_6->SDTR[0] = sdtr;
    FMC_Bank5_6->SDTR[1] = sdtr;

    sdram_cmd(1, 1, 0);           /* 1: clock configuration enable       */
    delay_ms(1);                  /*    wait >= 100 us for power-up       */
    sdram_cmd(2, 1, 0);           /* 2: precharge all banks              */
    sdram_cmd(3, 4, 0);           /* 3: 4 auto-refresh cycles            */
    sdram_cmd(4, 1, 0x0230);      /* 4: mode reg: burst 1, CAS 3, single write burst */

    /* Refresh every 64 ms / 4096 rows = 15.6 us -> 15.6 us * 84 MHz - 20 = 1292 */
    FMC_Bank5_6->SDRTR = 1292u << FMC_SDRTR_COUNT_Pos;
}

int sdram_test(void)
{
    /* Write a pattern to every word of the first 1 MB (the framebuffers),
     * using 16-bit writes like the graphics code does, then read it back. */
    volatile uint16_t *mem = (uint16_t *)SDRAM_BASE;
    const uint32_t n = (1024 * 1024) / 2;
    int errors = 0;

    for (uint32_t i = 0; i < n; i++) mem[i] = (uint16_t)(i * 40503u + 7);
    for (uint32_t i = 0; i < n; i++)
        if (mem[i] != (uint16_t)(i * 40503u + 7)) errors++;
    return errors;
}
