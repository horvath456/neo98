; SPDX-License-Identifier: GPL-2.0-or-later
; The registers of a DPMI client across the translation services 0300h,
; 0301h and 0302h (tools/test_dos_dpmi_registers_native.py). The DPMI
; specification answers only through the registers structure at ES:(E)DI:
; every register of the client comes back as it was, AX the function. DJGPP's
; __dpmi_int leaves its frame through EBP right after INT 31h, so a host that
; returns the registers of real mode sends a DJGPP program into its startup
; again (Holler 0.1.0 ended with exception 06h at 00A7:A700001Eh).
;
; The command tail: "X" a 32-bit client, otherwise a 16-bit one. The exit
; code: 42 when all calls kept the registers; 1-3 when the switch to
; protected mode failed; 10h + 8 * call + register when a register changed
; (call 0: 0300h with INT 21h AH=30h, 1: 0301h to a far procedure, 2: 0302h
; to an interrupt procedure; register 0-7: EAX EBX ECX EDX ESI EDI EBP ES);
; 30h + call when the call failed or real mode did not answer.
bits 16
org 0x100

%define RM_EAX 0x1c
%define RM_IP 0x2a
%define RM_CS 0x2c
%define RM_SIZE 0x32

start:
    cld
    mov [psp], cs
    ; A .COM owns all memory: keep 64 KB, the rest for the host's data.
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
    xor ax, ax
    cmp byte [0x81], ' '
    jne .tail
    cmp byte [0x82], 'X'
    jne .bits
    inc ax
    jmp .bits
.tail:
    cmp byte [0x81], 'X'
    jne .bits
    inc ax
.bits:
    call far [entry]
    mov al, 3
    jc .fail
    jmp pm_start
.fail:
    mov ah, 0x4c
    int 0x21

; Protected mode from here: CS, DS and SS selectors of this segment.
pm_start:
    mov [data_sel], ds
    xor bp, bp              ; the number of the call
.next:
    cmp bp, 3
    je .done
    call one_call
    inc bp
    jmp .next
.done:
    mov ax, 0x4c2a
    int 0x21

; The call BP with every register a pattern; the end with its code when a
; register changed.
one_call:
    mov di, rm
    mov cx, RM_SIZE
    xor al, al
    push ds
    pop es
    rep stosb
    mov ax, [psp]
    mov [rm + RM_CS], ax
    mov word [rm + RM_EAX], 0x3000
    mov si, bp
    shl si, 1
    mov ax, [targets + si]
    mov [rm + RM_IP], ax
    mov ax, [functions + si]
    mov [expect + 0], ax
    mov word [expect + 2], 0x1111
    mov dword [expect + 4], 0x22220021
    mov dword [expect + 8], 0x33330000
    mov dword [expect + 12], 0x44444444
    mov dword [expect + 16], 0x55555555
    mov dword [expect + 20], rm
    mov dword [expect + 24], 0x66666666
    mov [expect + 28], ds
    mov [number], bp
    mov eax, [expect + 0]
    mov ebx, [expect + 4]
    mov ecx, [expect + 8]
    mov edx, [expect + 12]
    mov esi, [expect + 16]
    mov edi, [expect + 20]
    mov ebp, [expect + 24]
    int 0x31
    ; Everything as it came back, before anything is compared.
    pushf
    push ds
    mov ds, [cs:data_sel]
    pop word [got_ds]
    pop word [got_flags]
    mov [got + 0], eax
    mov [got + 4], ebx
    mov [got + 8], ecx
    mov [got + 12], edx
    mov [got + 16], esi
    mov [got + 20], edi
    mov [got + 24], ebp
    mov [got + 28], es
    mov bp, [number]
    ; CF clear, DS kept, and real mode answered: DOS's version, or the
    ; procedure's mark.
    test word [got_flags], 1
    jnz .failed
    mov ax, [got_ds]
    cmp ax, [data_sel]
    jne .failed
    cmp word [rm + RM_EAX], 0x3000
    je .failed
    xor si, si
.compare:
    mov eax, [got + si]
    cmp si, 28
    jne .whole
    and eax, 0xffff
.whole:
    cmp eax, [expect + si]
    jne .changed
    add si, 4
    cmp si, 32
    jne .compare
    ret
.changed:
    shr si, 2
    mov ax, bp
    shl ax, 3
    add ax, si
    add al, 0x10
    jmp .end
.failed:
    mov ax, bp
    add al, 0x30
.end:
    mov ah, 0x4c
    int 0x21

; The procedures of real mode: every register changed, a mark in AX.
rm_far:
    call rm_trash
    retf
rm_iret:
    call rm_trash
    iret
rm_trash:
    mov eax, 0x0000beef
    mov ebx, 0xa1a1a1a1
    mov ecx, 0xa2a2a2a2
    mov edx, 0xa3a3a3a3
    mov esi, 0xa4a4a4a4
    mov edi, 0xa5a5a5a5
    mov ebp, 0xa6a6a6a6
    ret

got_ds dw 0
got_flags dw 0
number dw 0
functions dw 0x0300, 0x0301, 0x0302
targets dw 0, rm_far, rm_iret
psp dw 0
data_sel dw 0
entry dd 0
expect times 8 dd 0
got times 8 dd 0
rm times RM_SIZE db 0
