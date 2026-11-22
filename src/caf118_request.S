/* SPDX-License-Identifier: GPL-2.0-or-later */
.syntax unified
.arm
.text
.balign 4
.global caf118_request_original
.type caf118_request_original,%function
caf118_request_original:
    /* Exact displaced instructions from FF12FD64..FF12FD6C. None are
     * PC-relative; preserve the original frame and continue after them. */
    push {r3-r9,lr}
    mov r7,r0
    add r8,r2,#12
    ldr pc, =0xff12fd70
.size caf118_request_original, .-caf118_request_original
.balign 4
.global caf118_af_original
.type caf118_af_original,%function
caf118_af_original:
    push {r3-r7,lr}
    mov r4,r0
    /* Relocate the PC-relative load at 32214. Its original literal at 32418
     * is FFB68B38, the AF transition table. */
    ldr r0, =0xffb68b38
    ldr pc, =0x32218
.size caf118_af_original, .-caf118_af_original
