; $Id$
; BIOS boot sector for the guest CPUID vendor regression test.
; SPDX-License-Identifier: GPL-3.0-only
; nasm -f bin tstCpuVendor.asm -o probe.raw
; Report CPUID(0) and CPUID(80000000h) via COM1, then wait for poweroff.

bits 16
org 0x7c00
    xor ax,ax
    mov ds,ax
    cld
    mov dx,0x3fb
    mov al,3
    out dx,al
    xor eax,eax
    call show
    mov eax,0x80000000
    call show
stop:
    hlt
    jmp stop

show:
    xor ecx,ecx
    cpuid
    mov [buf],ebx
    mov [buf+4],edx
    mov [buf+8],ecx
    mov si,buf
    mov cx,13
next:
    mov dx,0x3fd
    in al,dx
    test al,0x20
    jz next
    mov dx,0x3f8
    lodsb
    out dx,al
    loop next
    ret
buf: times 12 db 0
    db 10
times 510-($-$$) db 0
dw 0xaa55
