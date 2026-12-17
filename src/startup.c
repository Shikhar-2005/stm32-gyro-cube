/* startup.c - vector table and reset handler (replaces ST's assembly file).
 *
 * On reset the Cortex-M4 loads the stack pointer from vector[0] and jumps
 * to vector[1] (Reset_Handler). We copy .data from flash to RAM, clear
 * .bss, enable the FPU and call main(). */
#include <stdint.h>
#include "stm32f4xx.h"

extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
int main(void);

void Default_Handler(void)
{
    __disable_irq();
    for (;;) { }   /* unexpected interrupt: halt here (inspect with a debugger) */
}

/* Fault handler: blink nothing, just stop - a debugger shows SCB->CFSR. */
void HardFault_Handler(void) { Default_Handler(); }

/* Handlers implemented elsewhere. FreeRTOS supplies the first three
 * (mapped from vPortSVCHandler etc. in FreeRTOSConfig.h). */
void SVC_Handler(void)     __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void)  __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));
void EXTI0_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));
void EXTI2_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));
void LTDC_IRQHandler(void)  __attribute__((weak, alias("Default_Handler")));

void Reset_Handler(void)
{
    uint32_t *src = &_sidata, *dst = &_sdata;
    while (dst < &_edata) *dst++ = *src++;
    for (dst = &_sbss; dst < &_ebss; ) *dst++ = 0;

    SCB->CPACR |= (0xFu << 20);           /* full access to FPU (CP10, CP11) */
    __DSB(); __ISB();

    main();
    for (;;) { }
}

/* Vector table: 16 core exceptions + 91 STM32F429 interrupts.
 * Only the entries we use are filled in; everything else -> Default_Handler. */
#define N_VECTORS (16 + 91)
typedef void (*vector_t)(void);

#pragma GCC diagnostic ignored "-Woverride-init"   /* we override the default range below */
__attribute__((section(".isr_vector"), used))
const vector_t vector_table[N_VECTORS] = {
    [2 ... N_VECTORS - 1] = Default_Handler,   /* everything defaults to the trap */
    [0]  = (vector_t)&_estack,
    [1]  = Reset_Handler,
    [3]  = HardFault_Handler,
    [11] = SVC_Handler,
    [14] = PendSV_Handler,
    [15] = SysTick_Handler,
    [16 + EXTI0_IRQn] = EXTI0_IRQHandler, /* user button PA0 */
    [16 + EXTI2_IRQn] = EXTI2_IRQHandler, /* gyro data-ready PA2 */
    [16 + LTDC_IRQn]  = LTDC_IRQHandler,  /* frame-buffer swap done */
};
