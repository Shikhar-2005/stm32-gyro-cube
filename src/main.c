/* main.c - hardware bring-up, RTOS objects, tasks, and a UART print task.
 *
 * Task priorities (higher number = more urgent):
 *   4 sensor   - must never miss a gyro sample
 *   3 orient   - integrates every sample
 *   2 touch    - 50 Hz input polling
 *   1 render   - uses all spare CPU for drawing
 *   1 print    - 5 Hz text to the UART
 *   0 idle     - FreeRTOS's own */
#include "app.h"
#include "board.h"
#include "uart.h"
#include "fmt.h"
#include "sdram.h"
#include "spi.h"
#include "lcd.h"
#include "gyro.h"
#include "touch.h"
#include "task.h"

/* ---------- shared data and RTOS objects (all statically allocated) ---------- */

motion_t          g_motion;
view_t            g_view;
SemaphoreHandle_t motion_mutex, view_mutex, gyro_drdy_sem, uart_mutex;
QueueHandle_t     gyro_queue, cmd_queue;

static StaticSemaphore_t motion_mutex_mem, view_mutex_mem, drdy_sem_mem, uart_mutex_mem;
static StaticQueue_t     gyro_queue_mem, cmd_queue_mem;
static uint8_t           gyro_queue_buf[16 * sizeof(gyro_sample_t)];
static uint8_t           cmd_queue_buf[4 * sizeof(int)];

/* A task needs a stack and a control block (TCB). This macro declares both
 * statically and creates the task. Stack size is in 32-bit words. */
#define START_TASK(fn, name, words, prio) do {                               \
        static StackType_t  stack_##fn[words];                               \
        static StaticTask_t tcb_##fn;                                        \
        xTaskCreateStatic(fn, name, words, NULL, prio, stack_##fn, &tcb_##fn); \
    } while (0)

/* ---------- UART print task ---------- */

void app_log(const char *line)
{
    xSemaphoreTake(uart_mutex, portMAX_DELAY);
    uart_puts(line);
    xSemaphoreGive(uart_mutex);
}

static void print_task(void *arg)
{
    motion_t *m = &g_motion;
    float e[3], r[3];
    int cal;
    char s[96], *p;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(200));

        xSemaphoreTake(motion_mutex, portMAX_DELAY);    /* copy only what we print */
        for (int i = 0; i < 3; i++) { e[i] = m->euler[i]; r[i] = m->rate[i]; }
        cal = m->cal_percent;
        xSemaphoreGive(motion_mutex);

        p = s;
        if (cal >= 0) {
            p = put_str(p, "calibrating ");
            p = put_int(p, cal, 3);
            p = put_str(p, "%");
        } else {
            p = put_str(p, "roll ");   p = put_fixed(p, e[0], 1, 7);
            p = put_str(p, " pitch "); p = put_fixed(p, e[1], 1, 7);
            p = put_str(p, " yaw ");   p = put_fixed(p, e[2], 1, 7);
            p = put_str(p, " | dps "); p = put_fixed(p, r[0], 1, 7);
            p = put_fixed(p, r[1], 1, 7);
            p = put_fixed(p, r[2], 1, 7);
        }
        *p++ = '\n';
        *p = 0;
        app_log(s);
    }
}

/* ---------- FreeRTOS hooks ---------- */

/* With static allocation, we must hand the kernel memory for its idle task. */
void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack, uint32_t *words)
{
    static StaticTask_t idle_tcb;
    static StackType_t  idle_stack[configMINIMAL_STACK_SIZE];
    *tcb = &idle_tcb;
    *stack = idle_stack;
    *words = configMINIMAL_STACK_SIZE;
}

void vApplicationStackOverflowHook(TaskHandle_t t, char *name)
{
    taskDISABLE_INTERRUPTS();
    led_red(1);
    uart_puts("\nSTACK OVERFLOW in task: ");
    uart_puts(name);
    for (;;) { }
}

/* ---------- main ---------- */

static void fail(const char *msg)      /* report on UART + red LED, keep going */
{
    uart_puts(msg);
    led_red(1);
}

int main(void)
{
    char s[40], *p;

    board_init();
    uart_init();
    uart_puts("\n\n=== Gyro 3D visualizer (FreeRTOS) ===\n");

    sdram_init();
    int bad = sdram_test();
    p = put_str(s, "SDRAM test: ");
    p = put_int(p, bad, 0);
    p = put_str(p, bad ? " errors - FAILED\n" : " errors\n");
    *p = 0;
    uart_puts(s);
    if (bad) led_red(1);

    spi5_init();
    lcd_init();
    uart_puts("LCD ok\n");

    int id = gyro_init();
    p = put_str(s, "gyro WHO_AM_I = ");
    p = put_int(p, id, 0);
    p = put_str(p, id == GYRO_ID_I3G4250D ? " (I3G4250D)\n" : "\n");
    *p = 0;
    uart_puts(s);
    if (id < 0) fail("GYRO NOT FOUND\n");

    if (touch_init() == 0) uart_puts("touch ok (STMPE811)\n");
    else                   fail("TOUCH NOT FOUND\n");

    /* RTOS objects */
    motion_mutex  = xSemaphoreCreateMutexStatic(&motion_mutex_mem);
    view_mutex    = xSemaphoreCreateMutexStatic(&view_mutex_mem);
    uart_mutex    = xSemaphoreCreateMutexStatic(&uart_mutex_mem);
    gyro_drdy_sem = xSemaphoreCreateBinaryStatic(&drdy_sem_mem);
    gyro_queue    = xQueueCreateStatic(16, sizeof(gyro_sample_t), gyro_queue_buf, &gyro_queue_mem);
    cmd_queue     = xQueueCreateStatic(4, sizeof(int), cmd_queue_buf, &cmd_queue_mem);

    g_view = VIEW_DEFAULT;
    g_motion.cal_percent = 0;
    led_green(1);

    START_TASK(sensor_task, "sensor", 256, 4);
    START_TASK(orient_task, "orient", 512, 3);
    START_TASK(touch_task,  "touch",  256, 2);
    START_TASK(render_task, "render", 512, 1);
    START_TASK(print_task,  "print",  256, 1);

    vTaskStartScheduler();      /* never returns */
    for (;;) { }
}
