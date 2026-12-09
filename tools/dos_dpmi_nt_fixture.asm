; SPDX-License-Identifier: GPL-2.0-or-later
; A DPMI client whose start leaves NT (nested task, bit 14 of FLAGS) set in
; real mode (tools/test_dos_dpmi_nt_native.py).
;
; HOLLER.EXE tells a 286 from a 386 by setting the top four bits of FLAGS
; with POPF: a 386 keeps them, so NT stays set. In real mode NT does
; nothing; in protected mode the next IRET returns to a task instead. Its
; game's handler of an interrupt that came in real mode, as the mouse's
; does, ended in "Task switch CS Type".
;
; The program sets NT as that test does and switches to protected mode,
; where FLAGS must be without NT. It takes INT 9 with a handler that notes
; the flags of its frame and returns with IRET, and raises INT 9 in real
; mode through 0300h with NT in the flags of real mode.
;
; The exit code: 42 when the handler ran once, without NT in its frame;
; 1-3 when the switch to protected mode failed; 50h when NT was still set
; after the switch; 51h when the frame of the handler carried NT; 52h when
; the handler did not run once.
bits 16
org 0x100

%define RM_FLAGS 0x20
%define RM_SIZE 0x32
%define NT 0x4000

start:
    cld
    ; A .COM owns all memory: keep 64 KB, the rest for the host.
    mov bx, 0x1000
    mov ah, 0x4a
    int 0x21
    ; The test for a 286: the top four bits of FLAGS set.
    pushf
    pop ax
    or ax, 0xf000
    push ax
    popf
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
    pushf
    pop ax
    test ax, NT
    jz .clear
    mov byte [entry_nt], 1
    and ax, ~NT             ; so that the handler is tested on its own
    push ax
    popf
.clear:
    mov ax, 0x0205
    mov bl, 9
    mov cx, cs
    mov dx, handler
    int 0x31
    ; INT 9 in real mode, NT set there.
    push ds
    pop es
    mov di, regs
    mov word [regs + RM_FLAGS], NT | 2
    mov ax, 0x0300
    mov bx, 9
    xor cx, cx
    int 0x31
    mov al, 0x50
    cmp byte [entry_nt], 0
    jne .end
    mov al, 0x51
    cmp byte [frame_nt], 0
    jne .end
    mov al, 0x52
    cmp word [count], 1
    jne .end
    mov al, 42
.end:
    mov ah, 0x4c
    int 0x21

; INT 9: counted, the flags of its frame noted, back with IRET.
handler:
    push bp
    mov bp, sp
    push ds
    mov ds, [cs:dsel]
    inc word [count]
    test word [bp + 6], NT  ; IP, CS, FLAGS above BP
    jz .clean
    mov byte [frame_nt], 1
.clean:
    pop ds
    pop bp
    iret

entry: dd 0
dsel: dw 0
count: dw 0
entry_nt: db 0
frame_nt: db 0
regs: times RM_SIZE db 0
