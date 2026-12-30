/* Experimental DIAG01 only: match public working stock 1.16 MSP/reset entry. */
ENTRY(Reset_Handler)
MEMORY {
 FLASH (rx) : ORIGIN = 0x08002800, LENGTH = 230K
 NV (r) : ORIGIN = 0x0803C000, LENGTH = 16K
 RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 48K
}
_nv_start = ORIGIN(NV);
_nv_end = ORIGIN(NV)+LENGTH(NV);
_boot_stack_top = 0x200099C8;
/* Only explicit production link opts into the confirmed 48 KiB bank. */
_stack_top = DEFINED(rt_full_sram) ? ORIGIN(RAM)+LENGTH(RAM) : _boot_stack_top;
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
 ASSERT(_stack_top <= ORIGIN(RAM)+LENGTH(RAM) && (_stack_top & 7) == 0, "Stack outside SRAM or misaligned")
 ASSERT(_boot_stack_top == 0x200099C8, "Unexpected loader MSP")
 ASSERT(_end <= _stack_limit, "RT880G RAM/stack budget exceeded")
 ASSERT(ADDR(.vectors) == 0x08002800, "Unexpected vector origin")
 ASSERT((Reset_Handler & ~1) == 0x08002AC0, "Stock-compatible reset entry mismatch")
 ASSERT(LOADADDR(.data)+SIZEOF(.data) <= _nv_start, "Flash overlaps settings journal")
 ASSERT(_nv_start == 0x0803C000 && _nv_end == 0x08040000, "Invalid journal boundary")
}

