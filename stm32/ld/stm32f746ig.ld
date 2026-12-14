/* STM32F746IG: 1 MB flash, 320 KB RAM (DTCM 64 KB + SRAM1 240 KB + SRAM2 16 KB, contiguous),
 * 8 MB SDRAM on FMC bank 2 (only used with WITH_DISPLAY; everything there is NOLOAD). */
ENTRY(Reset_Handler)

_estack = ORIGIN(RAM) + LENGTH(RAM);
_Min_Heap_Size = 0x2000;
_Min_Stack_Size = 0x2000;

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 1024K
  RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 320K
  SDRAM (xrw) : ORIGIN = 0xD0000000, LENGTH = 8M
}

SECTIONS
{
  .isr_vector : { . = ALIGN(4); KEEP(*(.isr_vector)) . = ALIGN(4); } >FLASH

  .text :
  {
    . = ALIGN(4);
    *(.text) *(.text*) *(.glue_7) *(.glue_7t) *(.eh_frame)
    KEEP(*(.init)) KEEP(*(.fini))
    . = ALIGN(4);
    _etext = .;
  } >FLASH

  .rodata : { . = ALIGN(4); *(.rodata) *(.rodata*) . = ALIGN(4); } >FLASH
  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >FLASH
  .ARM : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } >FLASH

  .preinit_array : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } >FLASH
  .init_array : { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .); } >FLASH
  .fini_array : { PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .); } >FLASH

  /* First thing in RAM, so it lands in DTCM (0x20000000-0x2000FFFF), which the D-cache doesn't
   * cover: the J-Link reads the RTT log straight from RAM and would see stale cached data. */
  .dtcm (NOLOAD) : { . = ALIGN(8); *(.rtt) *(.rtt*) *(.dtcm) *(.dtcm*) . = ALIGN(8); } >RAM

  _sidata = LOADADDR(.data);
  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data) *(.data*) *(.RamFunc) *(.RamFunc*)
    . = ALIGN(4);
    _edata = .;
  } >RAM AT> FLASH

  /* A kids' firmware's apps' own variables (each app's kidsapp_A.o: CMakeLists.txt): in SDRAM at the heap's start
   * (src/kids/kids_mem.h), not RAM: several apps' don't fit it together, and only one runs at a time. Zeroed by
   * src/kids/kids_main.c before the app starts; the heap begins after them. (Here, ahead of .bss, so they go here.) */
  .kids_apps 0xD00C0000 (NOLOAD) :
  {
    . = ALIGN(32);
    __kids_apps_start = .;
    *kidsapp_*.o(.bss .bss* COMMON)
    . = ALIGN(32);
    __kids_apps_end = .;
  } >SDRAM

  .bss :
  {
    . = ALIGN(4);
    _sbss = .; __bss_start__ = _sbss;
    *(.bss) *(.bss*) *(COMMON)
    . = ALIGN(4);
    _ebss = .; __bss_end__ = _ebss;
  } >RAM

  ._user_heap_stack :
  {
    . = ALIGN(8);
    PROVIDE(end = .); PROVIDE(_end = .);
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >RAM

  /* (the clock firmware's framebuffer: at the start of SDRAM, whatever .kids_apps has) */
  .sdram ORIGIN(SDRAM) (NOLOAD) : { . = ALIGN(32); *(.sdram) *(.sdram*) } >SDRAM

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
