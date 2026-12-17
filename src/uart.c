/* uart.c - USART1 on PA9 (TX) / PA10 (RX), 115200 8N1.
 * These pins go to the ST-LINK virtual COM port, so text appears on the
 * PC's "STLink Virtual COM Port" (check Device Manager for its COM number). */
#include "uart.h"
#include "board.h"

void uart_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    pin_setup(GPIOA, 9,  PIN_AF, 7, 0);       /* AF7 = USART1 */
    pin_setup(GPIOA, 10, PIN_AF, 7, PIN_PULL_UP);

    /* baud divider = f_APB2 / baud, rounded (16x oversampling, BRR = mantissa:fraction) */
    USART1->BRR = (APB2_HZ + 115200u / 2) / 115200u;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
}

void uart_putc(char c)
{
    while (!(USART1->SR & USART_SR_TXE)) { }   /* wait until the data register is free */
    USART1->DR = (uint8_t)c;
}

void uart_puts(const char *s)
{
    while (*s) {
        if (*s == '\n') uart_putc('\r');
        uart_putc(*s++);
    }
}
