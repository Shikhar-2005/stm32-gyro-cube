/* touch.h - STMPE811 resistive touchscreen (polled I2C). */
#ifndef TOUCH_H
#define TOUCH_H

int touch_init(void);              /* 0 = OK, -1 = controller not found        */
int touch_read(int *x, int *y);    /* 1 + screen position if pressed, else 0   */

#endif
