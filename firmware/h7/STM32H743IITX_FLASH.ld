ENTRY(Reset_Handler)
MEMORY {
  FLASH(rx) : ORIGIN = 0x08000000, LENGTH = 2048K
  RAM(xrw)  : ORIGIN = 0x24000000, LENGTH = 512K
  DTCM(xrw) : ORIGIN = 0x20000000, LENGTH = 128K
}
_estack = ORIGIN(DTCM) + LENGTH(DTCM);
SECTIONS {
 .isr_vector : { . = ALIGN(512); KEEP(*(.isr_vector)) } > FLASH
 .text : { *(.text*) *(.rodata*) *(.glue_7*) *(.init) *(.fini) . = ALIGN(4); } > FLASH
 .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FLASH
 .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH
 .preinit_array : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } > FLASH
 .init_array : { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array)) PROVIDE_HIDDEN(__init_array_end = .); } > FLASH
 .fini_array : { PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .); } > FLASH
 _sidata = LOADADDR(.data);
 .data : { . = ALIGN(4); _sdata = .; *(.data*) *(.RamFunc*) . = ALIGN(4); _edata = .; } > RAM AT> FLASH
 .bss (NOLOAD) : { . = ALIGN(8); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(8); _ebss = .; } > RAM
 .heap (NOLOAD) : { . = ALIGN(8); end = .; _end = .; . += 32768; __heap_end = .; } > RAM
 /DISCARD/ : { *(.note.GNU-stack) }
}
