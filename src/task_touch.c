/* task_touch.c - touchscreen + blue user button input task.
 *
 *  - Drag inside the 3D view  -> rotate the camera (view yaw / pitch)
 *  - Buttons along the bottom -> ZOOM+, ZOOM-, RESET, CAL
 *  - Tap on the plot           -> switch it between angles and rates
 *  - Blue USER button (PA0)   -> CAL, via interrupt + queue
 * Every press is also logged on the UART, so you can check calibration.
 * Polling at 50 Hz is plenty for a finger, and simpler than the touch IRQ. */
#include "app.h"
#include "board.h"
#include "touch.h"
#include "fmt.h"
#include "task.h"

enum { BTN_ZOOM_IN, BTN_ZOOM_OUT, BTN_RESET, BTN_CAL, BTN_COUNT };

/* Blue button: send a calibrate command straight from the interrupt. */
void EXTI0_IRQHandler(void)
{
    static TickType_t last;
    BaseType_t woke = pdFALSE;
    EXTI->PR = EXTI_PR_PR0;

    TickType_t now = xTaskGetTickCountFromISR();
    if (now - last > pdMS_TO_TICKS(300)) {          /* ignore contact bounce */
        int cmd = CMD_CALIBRATE;
        xQueueSendFromISR(cmd_queue, &cmd, &woke);
        last = now;
    }
    portYIELD_FROM_ISR(woke);
}

static void button_irq_init(void)
{
    pin_setup(GPIOA, 0, PIN_IN, 0, 0);              /* board has an external pull-down */
    SYSCFG->EXTICR[0] = (SYSCFG->EXTICR[0] & ~SYSCFG_EXTICR1_EXTI0) | SYSCFG_EXTICR1_EXTI0_PA;
    EXTI->RTSR |= EXTI_RTSR_TR0;
    EXTI->IMR  |= EXTI_IMR_MR0;
    NVIC_SetPriority(EXTI0_IRQn, 7);
    NVIC_EnableIRQ(EXTI0_IRQn);
}

static const char *btn_name[BTN_COUNT] = { "ZOOM+", "ZOOM-", "RESET", "CAL" };

static void on_button(int b)
{
    int cmd;

    xSemaphoreTake(view_mutex, portMAX_DELAY);
    switch (b) {
    case BTN_ZOOM_IN:
        g_view.zoom *= ZOOM_STEP;
        if (g_view.zoom > ZOOM_MAX) g_view.zoom = ZOOM_MAX;
        break;
    case BTN_ZOOM_OUT:
        g_view.zoom /= ZOOM_STEP;
        if (g_view.zoom < ZOOM_MIN) g_view.zoom = ZOOM_MIN;
        break;
    case BTN_RESET: {                               /* camera back to default ... */
        int rates = g_view.plot_rates;
        g_view = VIEW_DEFAULT;
        g_view.plot_rates = rates;                  /* (keep the plot mode) */
        break;
    }
    }
    g_view.pressed = b;
    xSemaphoreGive(view_mutex);

    if (b == BTN_RESET)     { cmd = CMD_RESET;     xQueueSend(cmd_queue, &cmd, 0); } /* ... and re-zero */
    if (b == BTN_CAL)       { cmd = CMD_CALIBRATE; xQueueSend(cmd_queue, &cmd, 0); }
}

void touch_task(void *arg)
{
    int was_down = 0, dragging = 0, lx = 0, ly = 0, x, y;

    button_irq_init();

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(20));
        int down = touch_read(&x, &y);

        if (down && !was_down) {                                /* finger just landed */
            char s[48], *p = s;
            p = put_str(p, "touch x=");
            p = put_int(p, x, 0);
            p = put_str(p, " y=");
            p = put_int(p, y, 0);

            if (y >= BTN_Y) {
                int b = x * BTN_COUNT / LCD_W;
                on_button(b);
                p = put_str(p, " -> button ");
                p = put_str(p, btn_name[b]);
            } else if (y >= PLOT_Y && y < PLOT_Y + PLOT_H) {
                xSemaphoreTake(view_mutex, portMAX_DELAY);
                g_view.plot_rates = !g_view.plot_rates;
                xSemaphoreGive(view_mutex);
                p = put_str(p, " -> plot mode");
            } else {
                dragging = (y >= VIEW_Y && y < VIEW_Y + VIEW_H);
                if (dragging) p = put_str(p, " -> drag");
            }
            *p++ = '\n';
            *p = 0;
            app_log(s);
        } else if (down && dragging) {                          /* finger moving */
            int dx = x - lx, dy = y - ly;
            if (dx > -40 && dx < 40 && dy > -40 && dy < 40) {   /* skip glitches */
                xSemaphoreTake(view_mutex, portMAX_DELAY);
                g_view.yaw   += dx * DRAG_DEG_PER_PX;
                g_view.pitch += dy * DRAG_DEG_PER_PX;
                if (g_view.pitch >  89) g_view.pitch =  89;
                if (g_view.pitch < -89) g_view.pitch = -89;
                xSemaphoreGive(view_mutex);
            }
        } else if (!down && was_down) {                         /* finger lifted */
            dragging = 0;
            xSemaphoreTake(view_mutex, portMAX_DELAY);
            g_view.pressed = -1;
            xSemaphoreGive(view_mutex);
        }

        if (down) { lx = x; ly = y; }
        was_down = down;

        /* finger position for the on-screen marker */
        xSemaphoreTake(view_mutex, portMAX_DELAY);
        g_view.touching = down;
        g_view.touch_x = x;
        g_view.touch_y = y;
        xSemaphoreGive(view_mutex);
    }
}
