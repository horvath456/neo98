; SPDX-License-Identifier: GPL-2.0-or-later
; A program that keeps the time by timer 0's interrupts plus its counter, as
; DJGPP's uclock and games with a fast timer do (tools/test_dos_pit_counter.py).
;
; Timer 0 runs at 4096 counts a period (291 Hz) with a handler that counts
; its interrupts. With interrupts off the program latches the counter, reads
; the controller's request register and the count of interrupts: the time is
; that count of periods, plus the counts the counter has come in this one,
; plus one period when the counter went round and its interrupt still waits
; (requested, not yet served). The time must never go back. It did when the
; counter went round inside a block of the dynamic core, before the event of
; the interrupt had run (the counter round, nothing requested), and when the
; recompiler of Apple silicon kept the interrupt waiting after STI (still
; requested past half the period, so taken for the next one).
;
; The exit code: 42 when the time went on for 600 periods without going
; back; 50h when it went back; 51h when no interrupt came.
bits 16
org 0x100

%define DIV 4096
%define PERIODS 600

start:
    cld
    ; The handler on INT 8, the old one kept.
    mov ax, 0x3508
    int 0x21
    mov [old8], bx
    mov [old8 + 2], es
    mov dx, timer
    mov ax, 0x2508
    int 0x21
    cli
    mov al, 0x34                ; counter 0, low then high byte, mode 2
    out 0x43, al
    mov ax, DIV
    out 0x40, al
    mov al, ah
    out 0x40, al
    sti
    xor ebp, ebp                ; the last time
    mov cx, 0xffff              ; to give up when no interrupt comes
.loop:
    cli
    xor al, al                  ; latch counter 0
    out 0x43, al
    in al, 0x40
    mov bl, al
    in al, 0x40
    mov bh, al
    mov al, 0x0a                ; the request register
    out 0x20, al
    in al, 0x20
    mov dl, al
    mov eax, [periods]
    sti
    mov esi, eax
    shl eax, 12                 ; periods * DIV
    movzx ebx, bx
    neg ebx
    add ebx, DIV                ; the counts come in this period
    add eax, ebx
    test dl, 1
    jz .no_request
    cmp ebx, DIV / 2
    jae .no_request
    add eax, DIV                ; round, its interrupt still to come
.no_request:
    cmp eax, ebp
    jb .back
    mov ebp, eax
    cmp esi, PERIODS
    jae .done
    test esi, esi
    jnz .loop
    loop .loop
    mov al, 0x51
    jmp .end
.back:
    mov al, 0x50
    jmp .end
.done:
    mov al, 42
.end:
    push ax
    cli
    mov al, 0x34                ; the BIOS's 18.2 a second again
    out 0x43, al
    xor al, al
    out 0x40, al
    out 0x40, al
    push ds
    lds dx, [old8]
    mov ax, 0x2508
    int 0x21
    pop ds
    sti
    pop ax
    mov ah, 0x4c
    int 0x21

timer:
    push ax
    inc dword [cs:periods]
    mov al, 0x20
    out 0x20, al
    pop ax
    iret

old8: dd 0
periods: dd 0
