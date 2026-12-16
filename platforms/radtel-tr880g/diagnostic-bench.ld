/* Experimental DIAG01 only: match public working stock 1.16 MSP/reset entry. */
ENTRY(Reset_Handler)
MEMORY {
 FLASH (rx) : ORIGIN = 0x08002800, LENGTH = 246K
 RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 48K
}
_stack_top = 0x200099C8;
_stack_limit = _stack_top - 4096;
SECTIONS {
 .vectors : { KEEP(*(.vectors)) } > FLASH
 .text 0x08002AC0 : { KEEP(*(.text.Reset_Handler)) *(.text*) *(.rodata*) KEEP(*(.init)) KEEP(*(.fini)) } > FLASH
 .ARM.extab : { *(.ARM.extab*) } > FLASH
 .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH
 .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT> FLASH
 _sidata = LOADADDR(.data);
 .bss (NOLOAD) : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
 .noinit (NOLOAD) : { *(.noinit*) . = ALIGN(8); _end = .; } > RAM
 PROVIDE(end = _end);
 ASSERT(_end <= _stack_limit, "RT880G RAM/stack budget exceeded")
 ASSERT(ADDR(.vectors) == 0x08002800, "Unexpected vector origin")
 ASSERT((Reset_Handler & ~1) == 0x08002AC0, "Stock-compatible reset entry mismatch")
 ASSERT(LOADADDR(.data)+SIZEOF(.data) <= ORIGIN(FLASH)+LENGTH(FLASH), "Flash budget exceeded")
}
