/* Deliberately inert cross-link entry. No GPIO, no target diagnostic execution. */
.syntax unified
.cpu cortex-m4
.thumb
.section .vectors,"a",%progbits
.balign 4
.word _stack_top
.word Reset_Handler
.rept 14
.word Fault_Handler
.endr
.section .text.Reset_Handler,"ax",%progbits
.global Reset_Handler
.thumb_func
Reset_Handler:
 cpsid i
 b Fault_Handler
.global Fault_Handler
.thumb_func
Fault_Handler:
 b Fault_Handler
