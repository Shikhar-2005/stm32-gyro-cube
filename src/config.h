/* config.h - every tunable number of the project in one place. */
#ifndef CONFIG_H
#define CONFIG_H

/* ---- clocks ---- */
#define SYSCLK_HZ        168000000u    /* HSE 8 MHz -> PLL -> 168 MHz */
#define APB1_HZ          (SYSCLK_HZ / 4)
#define APB2_HZ          (SYSCLK_HZ / 2)

/* ---- gyroscope (I3G4250D) ---- */
#define GYRO_ODR_HZ      200.0f        /* output data rate set in CTRL_REG1 */
#define GYRO_DPS_PER_LSB 0.0175f       /* +-500 dps full scale: 17.5 mdps/LSB */

/* Gyro axis -> screen axis mapping. Screen frame: X right, Y up, Z out of
 * the screen towards you. AXIS_SRC_n picks which gyro axis (0=X,1=Y,2=Z)
 * feeds screen axis n; flip a sign if the cube turns the wrong way. */
#define AXIS_SRC_X       0
#define AXIS_SRC_Y       1
#define AXIS_SRC_Z       2
#define AXIS_SIGN_X      (+1.0f)
#define AXIS_SIGN_Y      (+1.0f)
#define AXIS_SIGN_Z      (+1.0f)

/* ---- drift handling ---- */
#define CAL_SAMPLES        400         /* 2 s at 200 Hz to measure bias */
#define CAL_MAX_MOTION_DPS 5.0f        /* restart calibration if (max - min) of an axis exceeds this */
#define DEADBAND_DPS       0.25f       /* |rate| below this is treated as 0 */
#define STILL_DPS          1.0f        /* "board is still" threshold ...        */
#define STILL_TIME_S       1.0f        /* ... held for this long -> track bias   */
#define BIAS_TRACK_ALPHA   0.002f      /* slow bias follow rate while still      */

/* ---- display / UI ---- */
#define LCD_W            240
#define LCD_H            320
#define RENDER_PERIOD_MS 33            /* ~30 frames per second */

#define ZOOM_MIN         0.4f
#define ZOOM_MAX         3.0f
#define ZOOM_STEP        1.2f          /* multiply / divide per tap */
#define DRAG_DEG_PER_PX  0.6f          /* view rotation per pixel of drag */
#define POINTER_AXIS     1             /* board axis shown as the pointing marker:
                                          0 = X (right edge), 1 = Y (USB end), 2 = Z (out of screen) */

/* Screen layout (portrait, ST-LINK USB connector at the top) */
#define TEXT_Y           0             /* 4 text lines of 10 px            */
#define VIEW_Y           42            /* 3D view area                     */
#define VIEW_H           160
#define PLOT_Y           204           /* real-time plot area              */
#define PLOT_H           72
#define BTN_Y            280           /* button row                       */
#define BTN_H            40

#define PLOT_LEN         LCD_W         /* one sample per pixel column      */
#define PLOT_DECIMATE    4             /* 200 Hz / 4 = 50 Hz -> 4.8 s window */
#define PLOT_RANGE_DPS   250.0f        /* rate plot spans +-this many dps   */
#define PLOT_RANGE_DEG   180.0f        /* angle plot spans +-this many deg  */

/* ---- touchscreen calibration (raw STMPE811 12-bit values) ----
 * Set TOUCH_DEBUG to 1 to print raw values to the UART, then tap the
 * screen corners and tune these if taps land in the wrong place. */
#define TOUCH_DEBUG      0
#define TOUCH_RAW_X_MIN  285
#define TOUCH_RAW_X_MAX  3870
#define TOUCH_RAW_Y_MIN  360
#define TOUCH_RAW_Y_MAX  3880
#define TOUCH_INVERT_X   1
#define TOUCH_INVERT_Y   1

#endif
