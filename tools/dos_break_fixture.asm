; SPDX-License-Identifier: GPL-2.0-or-later
; Ctrl+Break and Ctrl+C in a DOS program (tools/test_dos_break_host.py).
;
; Without an argument it takes INT 1Bh, waits for Break, and notes what INT 9
; left; then it starts itself once for each letter of `kinds` and notes how
; that program ended (INT 21h function 4Dh). The answers go to C:\BREAK.TXT:
;   hook AX FF         the key behind Break in the keyboard's buffer, 0040:0071
;   L TTCC             the program of kind L: how it ended (TT), its code (CC)
; The kinds: L writes dots for ever; R reads a key and has an INT 23h that
; ends the program (carry and RETF); C has one that goes on (no carry and
; RETF), I one with IRET, and both end with the next key as their code; K
; reads a line with function 0Ah, F one with function 3Fh.
;
;   nasm -f bin -o BREAK.COM tools/dos_break_fixture.asm
        cpu 386
        org 0x100

start:  mov al, [0x82]
        cmp byte [0x80], 2
        jb parent
        jmp child

parent: mov sp, stack_end
        mov bx, (stack_end - start + 0x10f) / 16 + 1
        mov ah, 0x4a
        int 0x21
        mov ax, 0x351b
        int 0x21
        mov [old_1b], bx
        mov [old_1b + 2], es
        mov ax, 0x251b
        mov dx, on_break
        int 0x21
.wait:  cmp byte [broken], 0
        je .wait
        xor ah, ah
        int 0x16
        call hex4
        mov [hook_ax], ebx
        push es
        push 0x40
        pop es
        mov al, [es:0x71]
        pop es
        call hex4
        shr ebx, 16
        mov [hook_71], bx
        ; Without its own handler again: DOS has the key.
        push ds
        lds dx, [old_1b]
        mov ax, 0x251b
        int 0x21
        pop ds
        mov si, kinds
.next:  lodsb
        or al, al
        jz .done
        mov [tail + 2], al
        mov [line], al
        push si
        push cs
        pop es
        mov [block + 4], cs
        mov dx, itself
        mov bx, block
        mov ax, 0x4b00
        int 0x21
        push cs
        pop ds
        mov ah, 0x4d
        int 0x21
        call hex4
        mov [line_ax], ebx
        call append
        pop si
        jmp .next
.done:  mov ah, 0x3c
        xor cx, cx
        mov dx, result
        int 0x21
        mov bx, ax
        mov ah, 0x40
        mov dx, text
        mov cx, [text_end]
        sub cx, text
        int 0x21
        mov ah, 0x3e
        int 0x21
        mov ax, 0x4c00
        int 0x21

append: mov di, [text_end]
        mov cx, line_end - line
        mov si, line
        push cs
        pop es
        rep movsb
        mov [text_end], di
        ret

; AX as four hexadecimal digits in EBX, the first in the lowest byte.
hex4:   mov cx, 4
.digit: rol ax, 4
        push ax
        and al, 15
        add al, '0'
        cmp al, '9'
        jbe .put
        add al, 7
.put:
        shr ebx, 8
        push ebx
        mov bp, sp
        mov [bp + 3], al
        pop ebx
        pop ax
        loop .digit
        ret

on_break:
        mov byte [cs:broken], 1
        iret

child:  cmp al, 'L'
        je .dots
        cmp al, 'K'
        je .line
        cmp al, 'F'
        je .file
        mov dx, ends
        cmp al, 'R'
        je .handler
        mov dx, goes_on
        cmp al, 'C'
        je .handler
        mov dx, returns
.handler:
        mov ax, 0x2523
        int 0x21
        mov ah, 0x08
        int 0x21
        mov ah, 0x4c
        int 0x21
.dots:  mov ah, 0x02
        mov dl, '.'
        int 0x21
        jmp .dots
.line:  mov ah, 0x0a
        mov dx, buffer
        mov byte [buffer], 40
        int 0x21
        mov ax, 0x4c55
        int 0x21
.file:  mov ah, 0x3f
        xor bx, bx
        mov cx, 40
        mov dx, buffer
        int 0x21
        mov ax, 0x4c56
        int 0x21

ends:   stc
        retf
goes_on:
        clc
        retf
returns:
        iret

old_1b: dd 0
broken: db 0
itself: db 'C:\BREAK.COM', 0
result: db 'C:\BREAK.TXT', 0
tail:   db 2, ' ?', 13
kinds:  db 'LRCIKF', 0
block:  dw 0, tail, 0, 0x5c, 0, 0x6c, 0
line:   db '? '
line_ax: db '????', 13, 10
line_end:
text_end: dw text_more
text:   db 'hook '
hook_ax: db '???? '
hook_71: db '??', 13, 10
text_more:
        times 100 db 0
buffer: times 48 db 0
        times 512 db 0
stack_end:
