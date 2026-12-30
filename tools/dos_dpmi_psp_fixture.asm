; SPDX-License-Identifier: GPL-2.0-or-later
; The PSP functions of INT 21h in protected mode (tools/test_dos_borland_native.py):
; 51h and 62h answer a selector, of another program's PSP as well, and 50h
; takes it back. Borland's RTM.EXE keeps the answer of 51h around its calls
; of DOS and sets it with 50h; with the selector taken for a segment, DOS went
; on with a PSP in the middle of its own data.
;
; The exit code: 42 when all is right; 1-3 when the switch to protected mode
; failed; 10h 51h gave no selector of this program's PSP; 11h DOS has another
; PSP after 50h with that selector; 12h 51h or 62h gave no selector of the
; other PSP; 13h DOS did not get its PSP back.
bits 16
org 0x100

%define RM_EBX 0x10
%define RM_EAX 0x1c
%define RM_SIZE 0x32

start:
    cld
    mov [psp], cs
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
    jnc pm_start
.fail:
    mov ah, 0x4c
    int 0x21

pm_start:
    ; This program's PSP: a selector with its base.
    mov ah, 0x51
    int 0x21
    mov [own], bx
    mov cx, [psp]
    call is_base
    mov al, 0x10
    jne exit
    ; Back with 50h: DOS has the same segment as before.
    mov bx, [own]
    mov ah, 0x50
    int 0x21
    mov ax, 0x6200
    call real
    mov bx, [rm + RM_EBX]
    cmp bx, [psp]
    mov al, 0x11
    jne exit
    ; Another program's PSP, set in real mode as RTM.EXE's loader does.
    mov bx, [psp]
    add bx, 0x20
    mov [other], bx
    mov ax, 0x5000
    call real
    mov ah, 0x51
    int 0x21
    push bx
    mov cx, [other]
    call is_base
    pop dx
    jne .other
    mov ah, 0x62
    int 0x21
    cmp bx, dx
.other:
    pushf
    mov bx, [own]           ; the end needs this program's PSP
    mov ah, 0x50
    int 0x21
    popf
    mov al, 0x12
    jne exit
    mov ax, 0x6200
    call real
    mov bx, [rm + RM_EBX]
    cmp bx, [psp]
    mov al, 0x13
    jne exit
    mov al, 42
exit:
    mov ah, 0x4c
    int 0x21

; ZF: the base of selector BX is segment CX times 16.
is_base:
    push cx
    mov ax, 6
    int 0x31
    pop bx
    jc .no
    mov ax, bx
    shl bx, 4
    shr ax, 12
    cmp bx, dx
    jne .end
    cmp ax, cx
.end:
    ret
.no:
    or sp, sp               ; no selector: not zero
    ret

; INT 21h of real mode with AX and BX; the registers after it in rm.
real:
    push es
    push ds
    pop es
    mov di, rm
    push ax
    xor ax, ax
    mov cx, RM_SIZE / 2
    rep stosw
    pop ax
    mov [rm + RM_EAX], ax
    mov [rm + RM_EBX], bx
    mov di, rm
    mov ax, 0x0300
    mov bx, 0x21
    xor cx, cx
    int 0x31
    pop es
    ret

psp:    dw 0
own:    dw 0
other:  dw 0
entry:  dd 0
rm:     times RM_SIZE db 0
