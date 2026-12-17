/* uart.h - blocking debug output on the ST-LINK virtual COM port. */
#ifndef UART_H
#define UART_H

void uart_init(void);
void uart_putc(char c);
void uart_puts(const char *s);   /* '\n' is sent as "\r\n" */

#endif
