.section .text.start, "ax"
.global _start
_start:
    adrp    x0, _stack_top
    add     x0, x0, :lo12:_stack_top
    mov     sp, x0
    bl      main
    /* PSCI SYSTEM_OFF via HVC (QEMU -M virt boots -kernel at EL1,
       PSCI conduit is HVC) — cleanly terminates QEMU */
    ldr     x0, =0x84000008
    hvc     #0
1:  wfe
    b       1b
