/* Linker script for STM32F429ZI: 2 MB flash, 192 KB SRAM (SRAM1+2+3).
 * The LCD framebuffers live in external SDRAM (0xD0000000) and are not
 * managed by the linker: lcd.c uses that address directly. */

ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 2048K
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 192K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);   /* initial main stack pointer */
_min_stack = 0x800;                    /* stack used before the scheduler starts */

SECTIONS
{
  .isr_vector : { KEEP(*(.isr_vector)) } > FLASH

  .text :
  {
    *(.text*)
    *(.rodata*)
    KEEP(*(.init)) KEEP(*(.fini))
    . = ALIGN(4);
  } > FLASH

  .ARM.exidx : { *(.ARM.exidx* .gnu.linkonce.armexidx.*) } > FLASH

  /* initialised data: stored in flash, copied to RAM by Reset_Handler */
  _sidata = LOADADDR(.data);
  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM AT > FLASH

  /* zero-initialised data: cleared by Reset_Handler */
  .bss (NOLOAD) :
  {
    . = ALIGN(4);
    _sbss = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } > RAM

  /* newlib's sbrk is unused (no malloc), but keep the symbol defined */
  end = _ebss;
  _end = _ebss;

  ASSERT(_ebss + _min_stack <= _estack, "Out of RAM")
}
