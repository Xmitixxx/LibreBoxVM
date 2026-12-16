/* $Id$ */
/* SPDX-License-Identifier: GPL-3.0-only */
/* MIDR probe for QEMU virt. Compile with clang -march=armv8-a -c for
   arm-none-eabi and aarch64-none-elf, extract .text with llvm-objcopy -O binary.
   PL011 is at 0x09000000 and PSCI SYSTEM_OFF is 0x84000008. */
.text
.global _start
_start:
#ifdef __aarch64__
    mrs x2, midr_el1
    mov x1, #0x9000000
    .rept 4
    strb w2, [x1]
    lsr w2,w2,#8
    .endr
    mov x0,#8
    movk x0,#0x8400,lsl #16
    hvc #0
#else
    mrc p15,0,r2,c0,c0,0
    mov r1,#0x9000000
    .rept 4
    strb r2,[r1]
    lsr r2,r2,#8
    .endr
    mov r0,#8
    movt r0,#0x8400
    hvc #0
#endif
    b .
