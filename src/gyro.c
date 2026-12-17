/* gyro.c - I3G4250D 3-axis gyroscope on SPI5 (CS = PC1, data-ready = PA2).
 *
 * SPI protocol of the chip: first byte = register address, with
 *   bit 7 = 1 for read, bit 6 = 1 to auto-increment the address
 * (so one transfer can read X, Y and Z = 6 bytes in a row). */
#include "gyro.h"
#include "board.h"
#include "spi.h"

#define REG_WHO_AM_I  0x0F
#define REG_CTRL1     0x20
#define REG_CTRL2     0x21
#define REG_CTRL3     0x22
#define REG_CTRL4     0x23
#define REG_CTRL5     0x24
#define REG_OUT_X_L   0x28

#define CS_LOW()   pin_low(GPIOC, 1)
#define CS_HIGH()  pin_high(GPIOC, 1)

static uint8_t read_reg(uint8_t reg)
{
    CS_LOW();
    spi5_xfer(0x80 | reg);
    uint8_t v = spi5_xfer(0x00);
    CS_HIGH();
    return v;
}

static void write_reg(uint8_t reg, uint8_t v)
{
    CS_LOW();
    spi5_xfer(reg);
    spi5_xfer(v);
    CS_HIGH();
}

int gyro_init(void)
{
    pin_setup(GPIOC, 1, PIN_OUT, 0, 0);
    CS_HIGH();
    pin_setup(GPIOA, 2, PIN_IN, 0, 0);          /* INT2 = data ready */

    uint8_t id = read_reg(REG_WHO_AM_I);
    if (id != GYRO_ID_I3G4250D && id != GYRO_ID_L3GD20)
        return -1;                              /* both chips share this register map */

    /* We configure the chip ourselves - in particular the high-pass filter
     * stays OFF: it would erase slow rotations, and we need them to integrate
     * the angle. Bias is removed in software instead. */
    write_reg(REG_CTRL2, 0x00);   /* high-pass filter settings (unused)          */
    write_reg(REG_CTRL3, 0x08);   /* data-ready signal on INT2 pin               */
    write_reg(REG_CTRL4, 0x10);   /* full scale +-500 dps (17.5 mdps per LSB)    */
    write_reg(REG_CTRL5, 0x00);   /* high-pass filter OFF, FIFO off              */
    write_reg(REG_CTRL1, 0x7F);   /* ODR 200 Hz, bandwidth 70 Hz, power on, XYZ  */
    return id;
}

void gyro_read(int16_t raw[3])
{
    uint8_t b[6];

    CS_LOW();
    spi5_xfer(0x80 | 0x40 | REG_OUT_X_L);      /* read, auto-increment */
    for (int i = 0; i < 6; i++) b[i] = spi5_xfer(0x00);
    CS_HIGH();

    for (int i = 0; i < 3; i++)                /* little-endian: low byte first */
        raw[i] = (int16_t)(b[2 * i] | (b[2 * i + 1] << 8));
}

int gyro_data_ready(void)
{
    return pin_read(GPIOA, 2);
}
