/* spi.c - SPI5, shared by the LCD controller (CS = PC2) and gyro (CS = PC1).
 * SCK PF7, MISO PF8, MOSI PF9 (AF5). APB2 = 84 MHz / 16 = 5.25 MHz.
 * Chip-selects are plain GPIOs driven by the device drivers. */
#include "spi.h"
#include "board.h"

void spi5_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_SPI5EN;
    pin_setup(GPIOF, 7, PIN_AF, 5, 0);
    pin_setup(GPIOF, 8, PIN_AF, 5, 0);
    pin_setup(GPIOF, 9, PIN_AF, 5, 0);

    /* Master, software slave management, baud = fPCLK/16, mode 3 (CPOL=1, CPHA=1).
     * Both the ILI9341 and the I3G4250D sample on the rising edge, so mode 3 suits both. */
    SPI5->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (3u << SPI_CR1_BR_Pos) |
                SPI_CR1_CPOL | SPI_CR1_CPHA;
    SPI5->CR1 |= SPI_CR1_SPE;
}

uint8_t spi5_xfer(uint8_t out)
{
    while (!(SPI5->SR & SPI_SR_TXE)) { }
    *(volatile uint8_t *)&SPI5->DR = out;          /* 8-bit write */
    while (!(SPI5->SR & SPI_SR_RXNE)) { }          /* every byte sent also clocks one in */
    return *(volatile uint8_t *)&SPI5->DR;
}
