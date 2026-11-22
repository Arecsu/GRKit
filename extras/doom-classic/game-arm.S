/* SPDX-License-Identifier: GPL-2.0-only */
.syntax unified
.arm
.fpu vfpv3-d16
.text
.align 2

/* unsigned game_call(void *stack_top, void *state, void *entry, void *arg).
 * The engine uses r9 as the static base for its writable image. */
.global game_call
.type game_call,%function
game_call:
    push {r4, r9, r12, lr}
    mov r4, sp
    bic sp, r0, #7
    mov r9, r1
    mov r0, r3
    blx r2
    mov sp, r4
    pop {r4, r9, r12, pc}
.size game_call, .-game_call

.global game_checkpoint
.type game_checkpoint,%function
game_checkpoint:
    stmia r0, {r4-r11}
    str sp, [r0, #32]
    str lr, [r0, #36]
    add r0, r0, #40
    vstmia r0, {d8-d15}
    mov r0, #0
    bx lr
.size game_checkpoint, .-game_checkpoint

.global game_escape
.type game_escape,%function
game_escape:
    add r1, r0, #40
    vldmia r1, {d8-d15}
    ldmia r0, {r4-r11}
    ldr sp, [r0, #32]
    ldr lr, [r0, #36]
    mov r0, #1
    bx lr
.size game_escape, .-game_escape

/* ARMv7-A requires software division. AAPCS division returns quotient in r0,
 * and the divmod variants additionally return remainder in r1. The zero
 * divisor case uses a zero quotient and the original numerator. */
.global __aeabi_uidiv, __aeabi_uidivmod
.type __aeabi_uidiv,%function
.type __aeabi_uidivmod,%function
__aeabi_uidiv:
__aeabi_uidivmod:
    mov r2, r0
    mov r0, #0
    cmp r1, #0
    beq 2f
    cmp r2, r1
    blo 2f
    clz ip, r2
    clz r3, r1
    sub ip, r3, ip
1:
    cmp r2, r1, lsl ip
    subhs r2, r2, r1, lsl ip
    adc r0, r0, r0
    subs ip, ip, #1
    bge 1b
2:
    mov r1, r2
    bx lr
.size __aeabi_uidivmod, .-__aeabi_uidivmod
.size __aeabi_uidiv, .-__aeabi_uidiv

.global __aeabi_idiv, __aeabi_idivmod
.type __aeabi_idiv,%function
.type __aeabi_idivmod,%function
__aeabi_idiv:
__aeabi_idivmod:
    push {r4-r6, lr}
    mov r4, r0
    eor r5, r0, r1
    cmp r0, #0
    rsblt r0, r0, #0
    cmp r1, #0
    rsblt r1, r1, #0
    bl __aeabi_uidivmod
    cmp r5, #0
    rsblt r0, r0, #0
    cmp r4, #0
    rsblt r1, r1, #0
    pop {r4-r6, pc}
.size __aeabi_idivmod, .-__aeabi_idivmod
.size __aeabi_idiv, .-__aeabi_idiv

.global __aeabi_memcpy, __aeabi_memcpy4, __aeabi_memcpy8
.type __aeabi_memcpy,%function
.type __aeabi_memcpy4,%function
.type __aeabi_memcpy8,%function
__aeabi_memcpy:
__aeabi_memcpy4:
__aeabi_memcpy8:
    cmp r2, #0
    bxeq lr
1:
    ldrb r3, [r1], #1
    strb r3, [r0], #1
    subs r2, r2, #1
    bne 1b
    bx lr
.size __aeabi_memcpy8, .-__aeabi_memcpy8
.size __aeabi_memcpy4, .-__aeabi_memcpy4
.size __aeabi_memcpy, .-__aeabi_memcpy

.section .note.GNU-stack,"",%progbits
