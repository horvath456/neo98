; SPDX-License-Identifier: GPL-2.0-or-later
; Two DPMI clients, one started by the other, both with a handler of INT 9
; in protected mode (tools/test_dos_dpmi_nested_irq_native.py).
;
; DJGPP's start takes the keyboard's interrupt for Ctrl+C in every program,
; so HOLLER.EXE starting HOLLERC.EXE had two: the host took the vector of
; real mode for the first client, and the second found the host's own entry
; there as the vector before it. A key pressed while the second ran went to
; its handler, on to the host's default (real mode), into the host's entry
; and back to the same handler, round and round: the program hung, and its
; Sound Blaster repeated the last of its buffer.
;
; Without a command tail the program is the first client: it takes INT 9,
; starts itself with "C" through 0300h (INT 21h AX=4B00h) and ends with the
; exit code of the second. With "C" it is the second client: it takes INT 9
; with a handler that counts and passes the interrupt on, and raises INT 9
; once. The handler has to run once.
;
; The exit code: 42 when the handler ran once; 1-3 when the switch to
; protected mode failed; 60h when the handler ran more than five times (the
; interrupt came back to it), 61h when it did not run once; 70h when the
; start of the second client failed.
bits 16
org 0x100

%define RM_EDX 0x14
%define RM_EBX 0x10
%define RM_EAX 0x1c
%define RM_FLAGS 0x20
%define RM_ES 0x22
%define RM_DS 0x24
%define RM_SIZE 0x32

start:
    cld
    mov [psp], cs
    mov si, 0x81
.skip:
    lodsb
    cmp al, ' '
    je .skip
    and al, 0xdf
    mov [mode], al
    ; A .COM owns all memory: keep 64 KB, the rest for the host and the child.
    mov bx, 0x1000
    mov ah, 0x4a
    int 0x21
    mov ax, 0x1687
    int 0x2f
    test ax, ax
    mov al, 1
    jnz .fail
    mov [entry], di
    mov [entry + 2], es
    or si, si
    jz .no_data
    mov bx, si
    mov ah, 0x48
    int 0x21
    mov al, 2
    jc .fail
    mov es, ax
.no_data:
    xor ax, ax              ; a 16-bit client
    call far [entry]
    mov al, 3
    jc .fail
    jmp pm_start
.fail:
    mov ah, 0x4c
    int 0x21

; Protected mode: CS, DS and SS selectors of this segment.
pm_start:
    mov [dsel], ds
    ; INT 9 of protected mode: the one before, then this program's handler.
    mov ax, 0x0204
    mov bl, 9
    int 0x31
    mov [before], dx
    mov [before + 2], cx
    mov ax, 0x0205
    mov bl, 9
    mov cx, cs
    mov dx, handler
    int 0x31
    cmp byte [mode], 'C'
    je second

    ; The first client starts the second and ends with its code.
    mov ax, [psp]
    mov [block + 4], ax     ; the command tail
    mov [block + 8], ax     ; FCB 1
    mov [block + 12], ax    ; FCB 2
    mov di, regs
    call clear_regs
    mov dword [regs + RM_EAX], 0x4b00
    mov word [regs + RM_EDX], name
    mov word [regs + RM_EBX], block
    mov ax, [psp]
    mov [regs + RM_DS], ax
    mov [regs + RM_ES], ax
    call real_int21
    mov al, 0x70
    test byte [regs + RM_FLAGS], 1
    jnz .end
    mov di, regs
    call clear_regs
    mov dword [regs + RM_EAX], 0x4d00
    call real_int21
    mov al, [regs + RM_EAX]
.end:
    mov ah, 0x4c
    int 0x21

; The second client raises the interrupt once.
second:
    int 9
    mov al, 42
    cmp word [count], 1
    je .end
    mov al, 0x61
.end:
    mov ah, 0x4c
    int 0x21

; INT 21h of real mode through 0300h with the structure at regs.
real_int21:
    push ds
    pop es
    mov di, regs
    mov ax, 0x0300
    mov bx, 0x21
    xor cx, cx
    int 0x31
    ret

clear_regs:
    push ds
    pop es
    mov cx, RM_SIZE / 2
    xor ax, ax
    rep stosw
    ret

; INT 9: counted, then passed on to the handler before (the host's default,
; which takes it to real mode).
handler:
    push ds
    mov ds, [cs:dsel]
    inc word [count]
    cmp word [count], 5
    ja .round
    pop ds
    jmp far [cs:before]
.round:
    mov ax, 0x4c60
    int 0x21

psp: dw 0
mode: db 0
entry: dd 0
dsel: dw 0
before: dd 0
count: dw 0
name: db 'DPMINEST.COM', 0
tail: db 2, ' C', 0x0d
block:
    dw 0                    ; the environment of the parent
    dw tail, 0              ; the command tail
    dw 0x5c, 0              ; FCB 1
    dw 0x6c, 0              ; FCB 2
regs: times RM_SIZE db 0
