/* touch.c - STMPE811 resistive touch controller on I2C3 (address 0x41).
 * SCL = PA8, SDA = PC9 (AF4). Polled, 100 kHz.
 *
 * A resistive panel is two resistive sheets; pressing connects them. The
 * STMPE811 drives a voltage across one sheet and measures it on the other
 * with its 12-bit ADC, giving a raw X and Y (0..4095) that we map to pixels. */
#include "touch.h"
#include "board.h"
#include "uart.h"
#include "fmt.h"

#define ADDR        (0x41 << 1)
#define TIMEOUT     20000

/* ---------- I2C3 (STM32F4 "v1" I2C peripheral, polled) ---------- */

static int wait_flag(volatile uint32_t *reg, uint32_t mask)
{
    for (int t = 0; t < TIMEOUT; t++) {
        if (*reg & mask) return 0;
        if (I2C3->SR1 & I2C_SR1_AF) {          /* device did not acknowledge */
            I2C3->SR1 &= ~I2C_SR1_AF;
            break;
        }
    }
    I2C3->CR1 |= I2C_CR1_STOP;
    return -1;
}

static int start(uint8_t addr)
{
    I2C3->CR1 |= I2C_CR1_START;
    if (wait_flag(&I2C3->SR1, I2C_SR1_SB)) return -1;
    I2C3->DR = addr;
    return wait_flag(&I2C3->SR1, I2C_SR1_ADDR);
}

static int i2c_write(uint8_t reg, uint8_t val)
{
    if (start(ADDR)) return -1;
    (void)I2C3->SR2;                            /* reading SR1 then SR2 clears ADDR */
    I2C3->DR = reg;
    if (wait_flag(&I2C3->SR1, I2C_SR1_TXE)) return -1;
    I2C3->DR = val;
    if (wait_flag(&I2C3->SR1, I2C_SR1_BTF)) return -1;
    I2C3->CR1 |= I2C_CR1_STOP;
    return 0;
}

static int i2c_read(uint8_t reg, uint8_t *buf, int n)
{
    /* 1. write the register address */
    if (start(ADDR)) return -1;
    (void)I2C3->SR2;
    I2C3->DR = reg;
    if (wait_flag(&I2C3->SR1, I2C_SR1_BTF)) return -1;

    /* 2. repeated start in read mode. The hardware needs ACK/STOP set at
     *    precise moments for the last bytes (reference manual RM0090 27.3.3) */
    if (start(ADDR | 1)) return -1;

    if (n == 1) {
        I2C3->CR1 &= ~I2C_CR1_ACK;
        (void)I2C3->SR2;
        I2C3->CR1 |= I2C_CR1_STOP;
        if (wait_flag(&I2C3->SR1, I2C_SR1_RXNE)) return -1;
        buf[0] = I2C3->DR;
    } else if (n == 2) {
        I2C3->CR1 |= I2C_CR1_POS;
        I2C3->CR1 &= ~I2C_CR1_ACK;
        (void)I2C3->SR2;
        if (wait_flag(&I2C3->SR1, I2C_SR1_BTF)) return -1;
        I2C3->CR1 |= I2C_CR1_STOP;
        buf[0] = I2C3->DR;
        buf[1] = I2C3->DR;
        I2C3->CR1 &= ~I2C_CR1_POS;
    } else {
        int i = 0;
        I2C3->CR1 |= I2C_CR1_ACK;
        (void)I2C3->SR2;
        while (n - i > 3) {
            if (wait_flag(&I2C3->SR1, I2C_SR1_RXNE)) return -1;
            buf[i++] = I2C3->DR;
        }
        if (wait_flag(&I2C3->SR1, I2C_SR1_BTF)) return -1;
        I2C3->CR1 &= ~I2C_CR1_ACK;              /* NACK the last byte */
        buf[i++] = I2C3->DR;
        if (wait_flag(&I2C3->SR1, I2C_SR1_BTF)) return -1;
        I2C3->CR1 |= I2C_CR1_STOP;
        buf[i++] = I2C3->DR;
        if (wait_flag(&I2C3->SR1, I2C_SR1_RXNE)) return -1;
        buf[i] = I2C3->DR;
    }
    while (I2C3->CR1 & I2C_CR1_STOP) { }        /* let the stop condition finish */
    return 0;
}

static void i2c3_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_I2C3EN;
    pin_setup(GPIOA, 8, PIN_AF, 4, PIN_OPEN_DRAIN | PIN_PULL_UP);
    pin_setup(GPIOC, 9, PIN_AF, 4, PIN_OPEN_DRAIN | PIN_PULL_UP);

    I2C3->CR1 = I2C_CR1_SWRST;                  /* clean state, even after a debugger reset */
    I2C3->CR1 = 0;
    I2C3->CR2 = APB1_HZ / 1000000u;             /* peripheral clock in MHz (42) */
    I2C3->CCR = APB1_HZ / (2u * 100000u);       /* 100 kHz standard mode */
    I2C3->TRISE = APB1_HZ / 1000000u + 1;       /* max rise time 1000 ns */
    I2C3->CR1 = I2C_CR1_PE;
}

/* ---------- STMPE811 ---------- */

int touch_init(void)
{
    uint8_t id[2];

    i2c3_init();
    if (i2c_read(0x00, id, 2)) return -1;       /* CHIP_ID = 0x0811 */
    if (id[0] != 0x08 || id[1] != 0x11) return -1;

    i2c_write(0x03, 0x02);  delay_ms(10);       /* SYS_CTRL1: soft reset            */
    i2c_write(0x04, 0x0C);                      /* SYS_CTRL2: ADC + touch clocks on  */
    i2c_write(0x20, 0x49);                      /* ADC_CTRL1: 80 clk sample, 12 bit  */
    delay_ms(2);
    i2c_write(0x21, 0x01);                      /* ADC_CTRL2: ADC clock 3.25 MHz     */
    i2c_write(0x17, 0x00);                      /* GPIO_AF: pins used for touch      */
    i2c_write(0x41, 0x9A);                      /* TSC_CFG: 4 avg, 500us delay/settle */
    i2c_write(0x4A, 0x01);                      /* FIFO threshold = 1                */
    i2c_write(0x4B, 0x01);                      /* FIFO reset ...                    */
    i2c_write(0x4B, 0x00);                      /* ... and release                   */
    i2c_write(0x56, 0x07);                      /* Z data format                     */
    i2c_write(0x58, 0x01);                      /* touch drive current 50 mA         */
    i2c_write(0x40, 0x01);                      /* TSC_CTRL: enable, X/Y/Z mode      */
    i2c_write(0x0B, 0xFF);                      /* clear all interrupt flags         */
    return 0;
}

static int map(int raw, int lo, int hi, int size, int invert)
{
    int v = (raw - lo) * size / (hi - lo);
    if (v < 0) v = 0;
    if (v > size - 1) v = size - 1;
    return invert ? size - 1 - v : v;
}

int touch_read(int *x, int *y)
{
    static int last_x, last_y, valid;
    uint8_t ctrl, count, d[4];

    if (i2c_read(0x40, &ctrl, 1) || !(ctrl & 0x80)) { /* bit 7 = touch detected */
        valid = 0;                                     /* forget the old position */
        return 0;
    }

    if (i2c_read(0x4C, &count, 1) == 0 && count > 0 && i2c_read(0xD7, d, 4) == 0) {
        int raw_x = (d[0] << 4) | (d[1] >> 4);          /* 12-bit X, 12-bit Y, 8-bit Z */
        int raw_y = ((d[1] & 0x0F) << 8) | d[2];
        i2c_write(0x4B, 0x01);                          /* empty the FIFO: we only want */
        i2c_write(0x4B, 0x00);                          /* the newest sample            */

#if TOUCH_DEBUG
        char s[32], *p = s;
        p = put_str(p, "touch raw ");
        p = put_int(p, raw_x, 5);
        p = put_int(p, raw_y, 5);
        *p++ = '\n'; *p = 0;
        uart_puts(s);
#endif
        last_x = map(raw_x, TOUCH_RAW_X_MIN, TOUCH_RAW_X_MAX, LCD_W, TOUCH_INVERT_X);
        last_y = map(raw_y, TOUCH_RAW_Y_MIN, TOUCH_RAW_Y_MAX, LCD_H, TOUCH_INVERT_Y);
        valid = 1;
    }
    if (!valid) return 0;     /* pressed, but no fresh sample measured yet */
    *x = last_x;
    *y = last_y;
    return 1;
}
