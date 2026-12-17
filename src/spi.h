/* spi.h - minimal polled SPI5 driver. */
#ifndef SPI_H
#define SPI_H

#include <stdint.h>

void    spi5_init(void);
uint8_t spi5_xfer(uint8_t out);   /* send one byte, return the byte received */

#endif
