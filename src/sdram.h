/* sdram.h - external SDRAM used for the LCD framebuffers. */
#ifndef SDRAM_H
#define SDRAM_H

#define SDRAM_BASE  0xD0000000u
#define SDRAM_SIZE  (8u * 1024 * 1024)

void sdram_init(void);
int  sdram_test(void);   /* returns number of bad words in the first 1 MB (0 = OK) */

#endif
