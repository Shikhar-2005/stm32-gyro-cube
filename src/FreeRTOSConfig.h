/* FreeRTOSConfig.h - kernel settings for this project. */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#define configCPU_CLOCK_HZ                  168000000
#define configTICK_RATE_HZ                  1000        /* 1 ms tick */
#define configUSE_PREEMPTION                1           /* higher priority task runs at once */
#define configMAX_PRIORITIES                6
#define configMINIMAL_STACK_SIZE            128         /* words (= 512 bytes) */
#define configMAX_TASK_NAME_LEN             10
#define configUSE_16_BIT_TICKS              0
#define configIDLE_SHOULD_YIELD             1
#define configUSE_MUTEXES                   1
#define configUSE_COUNTING_SEMAPHORES       0
#define configUSE_RECURSIVE_MUTEXES         0
#define configQUEUE_REGISTRY_SIZE           0

/* No heap at all: every task, queue and semaphore is created from static
 * memory we provide, so there is no malloc and no fragmentation. */
#define configSUPPORT_STATIC_ALLOCATION     1
#define configSUPPORT_DYNAMIC_ALLOCATION    0

#define configUSE_IDLE_HOOK                 0
#define configUSE_TICK_HOOK                 0
#define configCHECK_FOR_STACK_OVERFLOW      2           /* calls vApplicationStackOverflowHook */
#define configUSE_MALLOC_FAILED_HOOK        0
#define configUSE_TIMERS                    0
#define configUSE_CO_ROUTINES               0

#define INCLUDE_vTaskDelay                  1
#define INCLUDE_vTaskDelayUntil             1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_vTaskSuspend                0
#define INCLUDE_vTaskDelete                 0
#define INCLUDE_vTaskPrioritySet            0
#define INCLUDE_uxTaskPriorityGet           0

/* Interrupt priorities. STM32 uses 4 priority bits (0 = highest, 15 = lowest).
 * ISRs that call FreeRTOS "...FromISR" functions must have a priority
 * number >= 5 (i.e. equal or LOWER urgency than this limit). */
#define configPRIO_BITS                     4
#define configKERNEL_INTERRUPT_PRIORITY     (15 << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (5 << (8 - configPRIO_BITS))

#define configASSERT(x)  if (!(x)) { taskDISABLE_INTERRUPTS(); for (;;) { } }

/* Map the FreeRTOS port's handlers onto the vector table names */
#define vPortSVCHandler     SVC_Handler
#define xPortPendSVHandler  PendSV_Handler
#define xPortSysTickHandler SysTick_Handler

#endif
