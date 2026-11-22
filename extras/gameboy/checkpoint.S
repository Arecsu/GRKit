/* SPDX-License-Identifier: MIT */
.syntax unified
.arm
.text
.balign 4

/* Save the callee-preserved registers for the module's soft-float ABI. */
.global gameboy_checkpoint
.type gameboy_checkpoint,%function
gameboy_checkpoint:
    stmia r0, {r4-r11,sp,lr}
    mov r0, #0
    bx lr
.size gameboy_checkpoint, .-gameboy_checkpoint

.global gameboy_escape
.type gameboy_escape,%function
gameboy_escape:
    ldmia r0, {r4-r11,sp,lr}
    mov r0, #1
    bx lr
.size gameboy_escape, .-gameboy_escape
