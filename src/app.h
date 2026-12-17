/* app.h - data shared between the tasks, and the RTOS objects that guard it.
 *
 *   EXTI2 ISR --sem--> [sensor] --gyro_queue--> [orient] --motion+mutex--> [render]
 *   EXTI0 ISR (blue button) ----cmd_queue-------^                ^
 *   [touch] ----------cmd_queue (CAL/RESET)-----^    view+mutex--'
 */
#ifndef APP_H
#define APP_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "config.h"

/* one gyro reading, sensor task -> orientation task */
typedef struct {
    int16_t  raw[3];
    uint32_t cycles;          /* DWT timestamp when read */
} gyro_sample_t;

/* commands to the orientation task */
enum { CMD_CALIBRATE, CMD_RESET };

/* written by the orientation task, read by render/print (guard: motion_mutex) */
typedef struct {
    float rate[3];            /* bias-corrected angular rate, deg/s       */
    float bias[3];            /* current gyro bias estimate, deg/s        */
    float euler[3];           /* roll, pitch, yaw, deg                    */
    float m[3][3];            /* rotation matrix of the board             */
    int   cal_percent;        /* -1 = not calibrating, else 0..100        */
    int   cal_restarts;       /* calibration restarted because of motion  */
    float sample_hz;          /* measured gyro sample rate                */
    int16_t plot_angle[3][PLOT_LEN]; /* recent roll/pitch/yaw, deg (ring)  */
    int16_t plot_rate[3][PLOT_LEN];  /* recent rates, deg/s (same ring)    */
    int   plot_head;          /* index of the next (= oldest) entry       */
} motion_t;

/* written by the touch task, read by render (guard: view_mutex) */
typedef struct {
    float zoom;               /* 1.0 = default size                       */
    float yaw, pitch;         /* camera rotation set by dragging, deg     */
    int   pressed;            /* button being held (-1 = none)            */
    int   plot_rates;         /* 0 = plot angles, 1 = plot rates          */
    int   touching;           /* finger on screen? (for the marker)       */
    int   touch_x, touch_y;   /* where, in pixels                         */
} view_t;

#define VIEW_DEFAULT ((view_t){ .zoom = 1.0f, .yaw = -30.0f, .pitch = 20.0f, .pressed = -1 })

extern motion_t          g_motion;
extern view_t            g_view;
extern SemaphoreHandle_t motion_mutex, view_mutex, gyro_drdy_sem, uart_mutex;

/* print a line on the UART; several tasks print, so the mutex keeps
 * their lines from getting mixed together character by character */
void app_log(const char *line);
extern QueueHandle_t     gyro_queue, cmd_queue;

void sensor_task(void *arg);
void orient_task(void *arg);
void render_task(void *arg);
void touch_task(void *arg);

#endif
