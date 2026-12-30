/* DIAG-01 executable link candidate; export disabled pending hardware review.
 * No C calls before data/bss initialization. NMI/fault never returns.
 */
.syntax unified
.cpu cortex-m4
#ifdef RT_PRODUCTION_FPU
.fpu fpv4-sp-d16
#endif
.thumb
/* Stack-independent external-low requests, only for known F423.
 * This is a GPIO containment attempt, not a physical RF-off guarantee. */
.macro change addr, mask, value
 ldr r0, =\addr
 ldr r1,[r0]
 ldr r2, =\mask
 bic r1,r1,r2
 ldr r2, =\value
 orr r1,r1,r2
 str r1,[r0]
.endm
.macro low port, pins, fields, mode, drive
 ldr r0, =\port
 ldr r1,[r0,#0x1c]
 tst r1,#0x10000
 beq .Lunlocked\@
 ldr r2, =\pins
 tst r1,r2
 bne .Lskip\@
.Lunlocked\@:
 ldr r1, =\pins
 str r1,[r0,#0x28]
 change (\port+4), \pins, 0
 change (\port+12), \fields, 0
 change (\port+8), \fields, \drive
 change \port, \fields, \mode
.Lskip\@:
.endm

/* GPIO readback is required before any independent UART request. */
.macro expect addr, mask, value
 ldr r0, =\addr
 ldr r1,[r0]
 ldr r2, =\mask
 and r1,r1,r2
 ldr r2, =\value
 cmp r1,r2
 bne.w .Lreject
.endm
.macro verify_low port,pins,fields,mode,drive
 expect (\port+0x14),\pins,0
 expect (\port+4),\pins,0
 expect (\port+12),\fields,0
 expect (\port+8),\fields,\drive
 expect \port,\fields,\mode
.endm
/* UART only on exact known nominal 48 MHz PLL or undivided HICK8.
 * Unknown inherited clocks are left alone. No RAM, stack, RX or DMA.
 */
.macro uart_mark byte
 ldr r0, =0x40011400
 movw r1,#8192
.Lwait\@:
 ldr r2,[r0]
 tst r2,#0x80
 bne .Lsend\@
 subs r1,#1
 bne .Lwait\@
 b.w .Luart_done
.Lsend\@:
 .if \byte == 0
 mov r2,r12
 .else
 movs r2,#\byte
 .endif
 str r2,[r0,#4]
.endm

/* Stackless, fixed shutdown frames only; external LOW already verified.
 * No register reads, no frequency/power configuration. */
.macro rf_pin port, bit, high
 change (\port+4),(1<<\bit),0
 change (\port+12),(3<<(2*\bit)),0
 change (\port+8),(3<<(2*\bit)),(2<<(2*\bit))
 ldr r0, =\port
 movw r1,#(1<<\bit)
 .if \high
 str r1,[r0,#0x18]
 .else
 str r1,[r0,#0x28]
 .endif
 change \port,(3<<(2*\bit)),(1<<(2*\bit))
.endm
.macro rf_wait
 movw r3,#1000
.Lrfwait\@:
 subs r3,#1
 bne .Lrfwait\@
.endm
/* Reload only an inherited non-windowed watchdog with a known minimum
 * period; never enable, unlock or change its configuration. */
.macro early_wd
 ldr r0, =0x40023840
 ldr r1,[r0]
 tst r1,#0x800
 beq .Lwdind\@
 ldr r0, =0x40002c00
 ldr r1,[r0]
 tst r1,#0x80
 bne .Lwdskip\@
.Lwdind\@:
 ldr r0, =0x40003000
 ldr r1,[r0,#12]
 tst r1,#7
 bne .Lwdskip\@
 ldr r1,[r0,#16]
 ubfx r1,r1,#0,#12
 movw r2,#4095
 cmp r1,r2
 bne .Lwdskip\@
 ldr r1,[r0,#4]
 and r1,r1,#7
 cmp r1,#6
 bhi .Lwdskip\@
 ldr r2,[r0,#8]
 ubfx r2,r2,#0,#12
 adds r2,#1
 lsls r2,r2,r1
 cmp r2,#1024
 blo .Lwdskip\@
 movw r1,#0xaaaa
 str r1,[r0]
.Lwdskip\@:
.endm
.macro rf_frame cs, cm, ck, km, data, dm, frame
 early_wd
 ldr r4, =\cs
 ldr r5, =\ck
 ldr r6, =\data
 movw r7,#\cm
 movw r8,#\km
 movw r9,#\dm
 ldr r10, =(\frame<<8)
 movw r11,#24
 str r7,[r4,#0x18]
 str r8,[r5,#0x28]
 rf_wait
 str r7,[r4,#0x28]
.Lrfbit\@:
 str r8,[r5,#0x28]
 lsls r10,r10,#1
 ite cs
 strcs r9,[r6,#0x18]
 strcc r9,[r6,#0x28]
 rf_wait
 str r8,[r5,#0x18]
 rf_wait
 subs r11,#1
 bne .Lrfbit\@
 str r7,[r4,#0x18]
 rf_wait
 str r8,[r5,#0x28]
 str r9,[r6,#0x28]
.endm

.section .vectors,"a",%progbits
.balign 512
#ifdef RT_PRODUCTION_FPU
.word _boot_stack_top
#else
.word _stack_top
#endif
.word Reset_Handler
.rept 126
.word Fault_Handler
.endr
.section .text.Reset_Handler,"ax",%progbits
.global Reset_Handler
.thumb_func
Reset_Handler:
 cpsid i
 mrs r0, ipsr
 cmp r0,#0
 bne .Lterminal
 mrs r0, control
 tst r0, #3
 bne .Lterminal
#ifdef RT_PRODUCTION_FPU
 ldr r0, =_boot_stack_top
#else
 ldr r0, =_stack_top
#endif
 msr msp, r0
 ldr r0, =0xe000ed08
 ldr r1, =0x08002800
 str r1, [r0]
 dsb
 isb
 /* Exact MCU identity before peripheral writes. */
 ldr r0, =0xe0042000
 ldr r1, [r0]
 ldr r2, =0x700a3243
 cmp r1, r2
 beq 1f
 ldr r2, =0x700a3246
 cmp r1, r2
 bne .Lterminal
1:
 ldr r0, =0xe0042020
 ldr r1, [r0]
 ldr r2, =0xff07
 ands r1, r2
 cmp.w r1, #0x1200
 bne .Lterminal
 ldr r0, =0x1ffff7e0
 ldrh r1, [r0]
 cmp.w r1, #256
 bne .Lterminal
 /* Stop inherited DMA before touching C RAM. */
 ldr r0, =0x40023830
 ldr r1, [r0]
 ldr r2, =0x01400000
 bics r1,r2
 str r1,[r0]
 ldr r0, =0x40023810
 ldr r1,[r0]
 orrs r1,r2
 str r1,[r0]
 ldr r0, =0x40023834
 ldr r1,[r0]
 bic r1,r1,#0x80
 str r1,[r0]
 ldr r0, =0x40023814
 ldr r1,[r0]
 orr r1,r1,#0x80
 str r1,[r0]
 dsb
 ldr r0, =0x40023830
 ldr r1,[r0]
 tst r1,r2
 bne Fault_Handler
 ldr r0, =0x40023810
 ldr r1,[r0]
 ands r1,r2
 cmp r1,r2
 bne Fault_Handler
 ldr r0, =0x40023834
 ldr r1,[r0]
 tst r1,#0x80
 bne Fault_Handler
 ldr r0, =0x40023814
 ldr r1,[r0]
 tst r1,#0x80
 beq Fault_Handler
 /* Preserve external-low containment before clocks; report rejection
    independently of the RF readback gate on this exact MCU profile. */
 bl Early_Low
 mov r6,r0
 early_wd
 bl Early_HICK8
 cmp r0,#0
 bne Fault_Handler
 mov.w r12,#50
 bl Early_Fault_UART
 cmp r6,#0
 bne .Llow_reject
 /* PA9 is the stock keyboard backlight, not the RF path. Optional visible
    milestone; a locked PA9 is skipped, never unlock GPIO. */
 ldr r0, =0x4002001c
 ldr r1,[r0]
 tst r1,#0x10000
 beq .Lkeylight
 tst r1,#0x200
 bne .Lkeylight_done
.Lkeylight:
 rf_pin 0x40020000,9,1
.Lkeylight_done:
 mov.w r12,#51
 bl Early_Fault_UART
 bl Early_RF_Off
 cmp r0,#0
 bne Fault_Handler
 mov.w r12,#52
 bl Early_Fault_UART
#ifdef RT_PRODUCTION_FPU
 /* Loader still sees its stock MSP. Identity, DMA stop and RF containment
    have succeeded. Stackless address-pattern readback of free upper SRAM
    before using it as MSP; do not touch future .noinit or static objects. */
 early_wd
 ldr r0, =_boot_stack_top
 ldr r1, =_end
 cmp r0,r1
 it lo
 movlo r0,r1
 ldr r2, =_stack_top
 ldr r4, =0x5a39c671
 mov r3,r0
.Lram_fill:
 cmp r3,r2
 bhs .Lram_check_start
 eor r5,r3,r4
 str r5,[r3],#4
 b .Lram_fill
.Lram_check_start:
 dsb
 mov r3,r0
.Lram_check:
 cmp r3,r2
 bhs .Lram_invert_start
 eor r5,r3,r4
 ldr r6,[r3]
 cmp r5,r6
 bne Fault_Handler
 mvn r5,r5
 str r5,[r3],#4
 b .Lram_check
.Lram_invert_start:
 dsb
 mov r3,r0
.Lram_invert_check:
 cmp r3,r2
 bhs .Lram_msp
 eor r5,r3,r4
 mvn r5,r5
 ldr r6,[r3],#4
 cmp r5,r6
 bne Fault_Handler
 b .Lram_invert_check
.Lram_msp:
 msr msp,r2
 dsb
 isb
 early_wd
#endif
 /* RAM initialization. */
 ldr r0, =_sidata
 ldr r1, =_sdata
 ldr r2, =_edata
2:
 cmp r1,r2
 bhs 3f
 ldr r3,[r0],#4
 str r3,[r1],#4
 b 2b
3:
 ldr r1, =_sbss
 ldr r2, =_ebss
 movs r3,#0
4:
 cmp r1,r2
 bhs 5f
 str r3,[r1],#4
 b 4b
5:
#ifdef RT_PRODUCTION_FPU
 /* FPU enabled only after identity/RF containment and RAM initialization.
    Eager automatic exception context: reserve the extended frame in the
    existing stack, do not inherit lazy state or rounding from the loader. */
 ldr r0, =0xe000ed88 /* CPACR */
 ldr r1, [r0]
 orr r1,r1,#0x00f00000
 str r1,[r0]
 dsb
 isb
 ldr r1,[r0]
 and r1,r1,#0x00f00000
 cmp r1,#0x00f00000
 bne Fault_Handler
 ldr r0, =0xe000ef34 /* FPCCR */
 ldr r1,[r0]
 tst r1,#1 /* LSPACT */
 bne Fault_Handler
 bic r1,r1,#0x40000000 /* LSPEN = 0 */
 orr r1,r1,#0x80000000 /* ASPEN = 1 */
 str r1,[r0]
 movs r1,#0
 ldr r0, =0xe000ef3c /* FPDSCR: IEEE rounding, no flush-to-zero */
 str r1,[r0]
 dsb
 isb
 vmsr fpscr,r1
 mrs r0,control
 bic r0,r0,#4 /* start with no active thread FP context */
 msr control,r0
 isb
#endif
 mov.w r12,#53
 bl Early_Fault_UART
 bl bsp_target_boot
 cmp r0,#0
 bne Fault_Handler
6:
 bl bsp_target_service
 cmp r0,#0
 bne Fault_Handler
 b 6b
 .Llow_reject:
 mov.w r12,#69
 bl Early_Fault_UART
 b .Lterminal
.global Fault_Handler
.thumb_func
Fault_Handler:
 cpsid i
 /* Independent attempt, no stack or initialized RAM needed. */
 bl Early_Low
 cmp r0,#0
 bne .Lterminal
#ifdef RT_PRODUCTION_FAULT_LOG
 ldr r0, =0xe000ed28
 ldr r1,[r0]
 ldr r0, =rt_crash_fault
 str r1,[r0]
#endif
 bl Early_RF_Off
 mov.w r12,#70
 bl Early_Fault_UART
.Lterminal:
 b .Lterminal
.global Early_Low
.thumb_func
Early_Low:
 ldr r0, =0xe0042000
 ldr r1,[r0]
 ldr r2, =0x700a3243
 cmp r1,r2
 beq .Lpid
 ldr r2, =0x700a3246
 cmp r1,r2
 bne .Lreject
.Lpid:
 ldr r0, =0xe0042020
 ldr r1,[r0]
 ldr r2, =0xff07
 and r1,r1,r2
 cmp.w r1,#0x1200
 bne .Lreject
 ldr r0, =0x1ffff7e0
 ldrh r1,[r0]
 cmp.w r1,#256
 bne .Lreject
 ldr r0, =0x40023870
 ldr r1,[r0]
 tst r1,#1
 bne .Lreject
 change 0x40023830, 0, 0x27
 ldr r0, =0x40023830
 ldr r1,[r0]
 and r1,r1,#0x27
 cmp r1,#0x27
 bne .Lreject
 dsb
 low 0x40020800, 0x8030, 0xc0000f00, 0x40000500, 0x80000a00
 low 0x40020400, 0x0800, 0x00c00000, 0x00400000, 0x00800000
 low 0x40021400, 0x0100, 0x00030000, 0x00010000, 0x00020000
 low 0x40020000, 0x0010, 0x00000300, 0x00000100, 0x00000200
 dsb
 isb
 verify_low 0x40020800,0x8030,0xc0000f00,0x40000500,0x80000a00
 verify_low 0x40020400,0x800,0xc00000,0x400000,0x800000
 verify_low 0x40021400,0x100,0x30000,0x10000,0x20000
 verify_low 0x40020000,0x10,0x300,0x100,0x200
 movs r0,#0
 bx lr
.Lreject:
 movs r0,#1
 bx lr
 .ltorg
.global Early_Fault_UART
.thumb_func
Early_Fault_UART:
 /* Exact identity is checked by caller. On explicit external-low rejection
    this TX-only diagnostic reports error; it never enables RF or other IO.
    Do not change clock profile on an exception. */
 ldr r0, =0x40023800
 ldr r1,[r0,#8]
 ldr r2, =0xe0ff
 tst r1,r2
 beq .Lhick
 ldr r2, =0xfcff
 and r1,r1,r2
 ldr r2, =0x100a
 cmp r1,r2
 bne .Luart_done
 ldr r1,[r0]
 ldr r2, =0x03000003
 and r1,r1,r2
 cmp r1,r2
 bne .Luart_done
 ldr r1,[r0,#4]
 ldr r2, =0x00477fcf
 and r1,r1,r2
 ldr r2, =0x31801
 cmp r1,r2
 bne .Luart_done
 ldr r1,[r0,#0xa0]
 and r1,r1,#0x5000
 cmp r1,#0x1000
 bne .Luart_done
 movw r3,#417
 b .Luart_config
.Lhick:
 ldr r1,[r0]
 and r1,r1,#3
 cmp r1,#3
 bne .Luart_done
 ldr r1,[r0,#0xa0]
 tst r1,#0x4000
 bne .Luart_done
 ldr r1,[r0,#0xa4]
 ldr r2, =0x70000
 tst r1,r2
 bne .Luart_done
 movs r3,#70
.Luart_config:
 ldr r1,[r0,#0x34]
 tst r1,#0x80
 bne .Luart_done
 change 0x40023830,0,1
 ldr r0, =0x40023830
 ldr r1,[r0]
 tst r1,#1
 beq .Luart_done
 dsb
 ldr r0, =0x4002001c
 ldr r1,[r0]
 tst r1,#0x10000
 beq .Ltx_ok
 tst r1,#0x800
 bne .Luart_done
.Ltx_ok:
 change 0x40023844,0,0x20
 change 0x40023824,0,0x20
 change 0x40023824,0x20,0
 ldr r0, =0x40011400
 movs r1,#0
 str r1,[r0,#12]
 str r1,[r0,#16]
 str r1,[r0,#20]
 str r3,[r0,#8]
 movw r1,#0x2008
 str r1,[r0,#12]
 change 0x40020004,0x800,0
 change 0x40020008,0xc00000,0x400000
 change 0x4002000c,0xc00000,0
 change 0x40020024,0xf000,0x8000
 change 0x40020000,0xc00000,0x800000
 dsb
 cmp r12,#70
 beq .Lfault_text
 cmp r12,#69
 beq .Llow_text
 uart_mark 66
 uart_mark 48
 uart_mark 0
 b .Lnewline
.Llow_text:
 uart_mark 69
 uart_mark 48
 uart_mark 51
 b .Lnewline
.Lfault_text:
 uart_mark 68
 uart_mark 73
 uart_mark 65
 uart_mark 71
 uart_mark 48
 uart_mark 49
 uart_mark 32
 uart_mark 70
 uart_mark 65
 uart_mark 85
 uart_mark 76
 uart_mark 84
.Lnewline:
 uart_mark 13
 uart_mark 10
 ldr r0, =0x40011400
 movw r1,#65535
.Ltc:
 ldr r2,[r0]
 tst r2,#0x40
 bne .Luart_done
 subs r1,#1
 bne .Ltc
.Luart_done:
 bx lr
.ltorg

.section .text.Early_RF_Off,"ax",%progbits
.global Early_RF_Off
.thumb_func
Early_RF_Off:
 /* Private ABI: clobbers r0-r11; called only from reset/fault ASM.
    Check all bus locks before taking ownership. */
 ldr r0, =0x4002001c
 ldr r1,[r0]
 tst r1,#0x10000
 beq 1f
 tst r1,#0x100
 bne .Lrfbad
1:
 ldr r0, =0x4002081c
 ldr r1,[r0]
 tst r1,#0x10000
 beq 2f
 tst r1,#0x3c0
 bne .Lrfbad
2:
 ldr r0, =0x4002141c
 ldr r1,[r0]
 tst r1,#0x10000
 beq 3f
 tst r1,#0x40
 bne .Lrfbad
3:
 /* Release both bidirectional data pins, deassert CS before clock/data. */
 change 0x40020800,0xc3000,0
 rf_pin 0x40020000,8,1
 rf_pin 0x40020800,7,1
 rf_pin 0x40021400,6,0
 rf_pin 0x40020800,8,0
 rf_pin 0x40020800,9,0
 rf_pin 0x40020800,6,0
 dsb
 rf_frame 0x40020000,0x100,0x40021400,0x40,0x40020800,0x200,0x330000
 rf_frame 0x40020000,0x100,0x40021400,0x40,0x40020800,0x200,0x36007f
 rf_frame 0x40020000,0x100,0x40021400,0x40,0x40020800,0x200,0x300000
 rf_frame 0x40020000,0x100,0x40021400,0x40,0x40020800,0x200,0x371d00
 rf_frame 0x40020800,0x80,0x40020800,0x100,0x40020800,0x40,0x330000
 rf_frame 0x40020800,0x80,0x40020800,0x100,0x40020800,0x40,0x36007f
 rf_frame 0x40020800,0x80,0x40020800,0x100,0x40020800,0x40,0x300000
 rf_frame 0x40020800,0x80,0x40020800,0x100,0x40020800,0x40,0x371d00
 dsb
 movs r0,#0
 bx lr
.Lrfbad:
 movs r0,#1
 bx lr
.ltorg

/* HICK8 bootstrap: preserve PLL, HEXT, Flash/PWC, APB1 and watchdog policy.
 * Sequence independently implemented from pinned public AT32 startup evidence.
 * Entry after identity, DMA/OTG stop and verified external-low containment. */
.macro hick_poll addr, mask, value
 ldr r0, =\addr
 ldr r2, =\mask
 ldr r3, =\value
 ldr r1, =100000
.Lhp\@:
 ldr r4,[r0]
 and r4,r4,r2
 cmp r4,r3
 beq .Lhpok\@
 subs r1,#1
 bne .Lhp\@
 b.w .Lhbad
.Lhpok\@:
.endm
.section .text.Early_HICK8,"ax",%progbits
.thumb_func
Early_HICK8:
 change 0x400238a4,0x30,0x30
 change 0x40023800,0,1
 hick_poll 0x40023800,2,2
 change 0x400238a4,0x70000,0x40000
 .rept 40
 nop
 .endr
 dsb
 isb
 change 0x400238a0,0x4000,0
 change 0x40023808,3,0
 hick_poll 0x40023808,12,0
 change 0x40023808,0xe0f0,0
 change 0x400238a4,0x70000,0
 .rept 40
 nop
 .endr
 dsb
 isb
 change 0x400238a4,0x30,0
 hick_poll 0x40023800,3,3
 hick_poll 0x40023808,0xe0ff,0
 hick_poll 0x400238a0,0x4000,0
 hick_poll 0x400238a4,0x70030,0
 movs r0,#0
 bx lr
.Lhbad:
 movs r0,#1
 bx lr
.ltorg

