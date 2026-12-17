/* task_orient.c - orientation processing task.
 *
 * A gyroscope measures angular RATE (deg/s), not angle. To get the angle we
 * integrate: angle += rate * dt, every sample. The catch is that any small
 * constant error in the rate (the "bias", a few deg/s on MEMS gyros) is also
 * integrated, so the angle slowly drifts even when the board is still.
 * Without an accelerometer/magnetometer nothing absolute can correct it, so:
 *   1. Calibration: hold still ~2 s, average the readings = bias, subtract it.
 *   2. Bias tracking: when the board looks still for a while, nudge the bias
 *      towards the current reading (follows slow temperature drift).
 *   3. Deadband: ignore tiny rates that are just noise.
 *   4. Reset: re-zero the orientation whenever you want. */
#include <math.h>
#include "app.h"
#include "board.h"
#include "quat.h"

#define DEG2RAD 0.01745329f

static quat_t q = QUAT_IDENTITY;
static float  bias[3];

/* calibration state */
static int   cal_count;                     /* -1 = not calibrating, else samples so far */
static float cal_sum[3], cal_min[3], cal_max[3];

static void cal_start(void)
{
    cal_count = 0;
    for (int i = 0; i < 3; i++) { cal_sum[i] = 0; cal_min[i] = 1e9f; cal_max[i] = -1e9f; }
}

/* returns 1 when calibration finished, -1 if it had to restart */
static int cal_add(const float dps[3])
{
    for (int i = 0; i < 3; i++) {
        cal_sum[i] += dps[i];
        if (dps[i] < cal_min[i]) cal_min[i] = dps[i];
        if (dps[i] > cal_max[i]) cal_max[i] = dps[i];
        if (cal_max[i] - cal_min[i] > CAL_MAX_MOTION_DPS) {   /* board moved */
            cal_start();
            return -1;
        }
    }
    if (++cal_count < CAL_SAMPLES) return 0;

    for (int i = 0; i < 3; i++) bias[i] = cal_sum[i] / CAL_SAMPLES;
    cal_count = -1;
    q = QUAT_IDENTITY;                       /* current pose becomes the zero point */
    return 1;
}

void orient_task(void *arg)
{
    gyro_sample_t s;
    uint32_t last_cycles = 0, rate_cycles = 0;
    int      rate_count = 0, plot_n = 0, restarts = 0;
    float    still_time = 0, hz = 0, plot_sum[3] = { 0 };

    cal_start();

    for (;;) {
        xQueueReceive(gyro_queue, &s, portMAX_DELAY);    /* sleep until a sample arrives */

        /* commands from touch / button (non-blocking check) */
        int cmd;
        while (xQueueReceive(cmd_queue, &cmd, 0) == pdTRUE) {
            if (cmd == CMD_CALIBRATE) cal_start();
            if (cmd == CMD_RESET)     q = QUAT_IDENTITY;
        }

        /* time since previous sample, from the CPU cycle counter */
        float dt = last_cycles ? (float)(s.cycles - last_cycles) / SYSCLK_HZ : 1.0f / GYRO_ODR_HZ;
        last_cycles = s.cycles;
        if (dt > 0.05f) dt = 0.05f;                       /* after a stall: don't jump */

        /* measured sample rate, updated once per second */
        if (!rate_cycles) rate_cycles = s.cycles;
        rate_count++;
        if (s.cycles - rate_cycles >= SYSCLK_HZ) {
            hz = rate_count * (float)SYSCLK_HZ / (float)(s.cycles - rate_cycles);
            rate_count = 0;
            rate_cycles = s.cycles;
        }

        /* raw counts -> deg/s, remapped to screen axes */
        float dps[3] = {
            AXIS_SIGN_X * s.raw[AXIS_SRC_X] * GYRO_DPS_PER_LSB,
            AXIS_SIGN_Y * s.raw[AXIS_SRC_Y] * GYRO_DPS_PER_LSB,
            AXIS_SIGN_Z * s.raw[AXIS_SRC_Z] * GYRO_DPS_PER_LSB,
        };

        float rate[3] = { 0, 0, 0 };
        if (cal_count >= 0) {
            if (cal_add(dps) < 0) restarts++;
        } else {
            int still = 1;
            for (int i = 0; i < 3; i++) {
                rate[i] = dps[i] - bias[i];
                if (fabsf(rate[i]) > STILL_DPS) still = 0;
            }

            still_time = still ? still_time + dt : 0;
            if (still_time > STILL_TIME_S)                /* slow bias tracking */
                for (int i = 0; i < 3; i++) bias[i] += BIAS_TRACK_ALPHA * (dps[i] - bias[i]);

            float w[3];
            for (int i = 0; i < 3; i++) {
                if (fabsf(rate[i]) < DEADBAND_DPS) rate[i] = 0;
                w[i] = rate[i] * DEG2RAD;
            }
            quat_integrate(&q, w, dt);
        }

        /* average PLOT_DECIMATE samples into one plot point */
        for (int i = 0; i < 3; i++) plot_sum[i] += rate[i];
        int push = (++plot_n == PLOT_DECIMATE);

        /* publish - hold the mutex only for this short copy */
        xSemaphoreTake(motion_mutex, portMAX_DELAY);
        for (int i = 0; i < 3; i++) {
            g_motion.rate[i] = rate[i];
            g_motion.bias[i] = bias[i];
        }
        quat_to_euler(&q, g_motion.euler);
        quat_to_matrix(&q, g_motion.m);
        g_motion.cal_percent  = cal_count >= 0 ? cal_count * 100 / CAL_SAMPLES : -1;
        g_motion.cal_restarts = restarts;
        g_motion.sample_hz    = hz;
        if (push) {
            for (int i = 0; i < 3; i++)
            {
                g_motion.plot_rate[i][g_motion.plot_head]  = (int16_t)(plot_sum[i] / PLOT_DECIMATE);
                g_motion.plot_angle[i][g_motion.plot_head] = (int16_t)g_motion.euler[i];
            }
            g_motion.plot_head = (g_motion.plot_head + 1) % PLOT_LEN;
        }
        xSemaphoreGive(motion_mutex);

        if (push) {
            plot_n = 0;
            plot_sum[0] = plot_sum[1] = plot_sum[2] = 0;
        }
    }
}
