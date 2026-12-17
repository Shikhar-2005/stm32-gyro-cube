/* task_sensor.c - sensor acquisition task (highest priority).
 *
 * The gyro raises its INT2 pin when a new sample is ready (200x per second).
 * That edge fires the EXTI2 interrupt, whose only job is to give a
 * semaphore. The task sleeps on that semaphore, so it uses no CPU while
 * waiting and wakes within microseconds of new data. Work is kept OUT of
 * the ISR: an ISR should be short, and SPI reads are done in the task. */
#include "app.h"
#include "board.h"
#include "gyro.h"
#include "task.h"

void EXTI2_IRQHandler(void)
{
    BaseType_t woke = pdFALSE;
    EXTI->PR = EXTI_PR_PR2;                        /* acknowledge the interrupt */
    xSemaphoreGiveFromISR(gyro_drdy_sem, &woke);
    portYIELD_FROM_ISR(woke);                      /* switch to the task right away */
}

static void drdy_irq_init(void)
{
    SYSCFG->EXTICR[0] = (SYSCFG->EXTICR[0] & ~SYSCFG_EXTICR1_EXTI2) | SYSCFG_EXTICR1_EXTI2_PA;
    EXTI->RTSR |= EXTI_RTSR_TR2;                   /* rising edge */
    EXTI->IMR  |= EXTI_IMR_MR2;
    NVIC_SetPriority(EXTI2_IRQn, 6);               /* allowed to call FreeRTOS FromISR APIs */
    NVIC_EnableIRQ(EXTI2_IRQn);
}

void sensor_task(void *arg)
{
    gyro_sample_t s;
    drdy_irq_init();

    for (;;) {
        /* Wait for the data-ready interrupt. The 20 ms timeout is a safety
         * net: the DRDY pin stays high until the data is read, so if an edge
         * was ever missed there would be no new edge - we then read anyway. */
        if (xSemaphoreTake(gyro_drdy_sem, pdMS_TO_TICKS(20)) != pdTRUE &&
            !gyro_data_ready())
            continue;

        gyro_read(s.raw);
        s.cycles = cycles_now();

        /* Hand the sample over. Don't block: if the orientation task is
         * behind, dropping one sample is better than stalling acquisition. */
        xQueueSend(gyro_queue, &s, 0);
    }
}
