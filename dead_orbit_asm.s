.syntax unified
.cpu cortex-m4
.thumb
.text
.align 2
.global DO_SubtractOxygen
.type DO_SubtractOxygen, %function
.thumb_func
/* r0: remaining oxygen (0..100)
 * r1: amount to subtract (10, 20, or 40)
 * return r0: oxygen, saturated at 0
 * No extra stack or library use. */
DO_SubtractOxygen:
    subs r0, r0, r1
    bge 1f
    movs r0, #0
1:
    bx lr
.size DO_SubtractOxygen, .-DO_SubtractOxygen
