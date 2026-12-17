/* gyro.h - I3G4250D gyroscope driver (polled SPI). */
#ifndef GYRO_H
#define GYRO_H

#include <stdint.h>

#define GYRO_ID_I3G4250D  0xD3   /* this board (MB1075 rev E and later) */
#define GYRO_ID_L3GD20    0xD4   /* older board revisions               */

int  gyro_init(void);            /* returns WHO_AM_I, or -1 if no gyro  */
void gyro_read(int16_t raw[3]);  /* raw X, Y, Z counts                  */
int  gyro_data_ready(void);      /* level of the data-ready pin         */

#endif
