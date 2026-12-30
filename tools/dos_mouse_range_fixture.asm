; SPDX-License-Identifier: GPL-2.0-or-later
; The place of the mouse at the edges (tools/test_dos_mouse_range_host.py):
; in text mode with the range Borland C++ sets, 0 to 632 and 0 to 192, the
; first pixels of the last cells; with "G" on the command line in mode 12h
; with the driver's own range. Each key notes the place of function 3, Enter
; writes C:\RANGE.TXT (a line with X and Y for each key) and ends.
;
;   nasm -f bin -o RANGE.COM tools/dos_mouse_range_fixture.asm
        cpu 386
        org 0x100

start:  cmp byte [0x82], 'G'
        jne .text
        mov ax, 0x0012
        int 0x10
        xor ax, ax
        int 0x33
        jmp .keys
.text:  mov ax, 0x0003
        int 0x10
        xor ax, ax
        int 0x33
        mov ax, 7
        xor cx, cx
        mov dx, 632
        int 0x33
        mov ax, 8
        xor cx, cx
        mov dx, 192
        int 0x33
        mov ax, 1
        int 0x33
.keys:  mov di, text
.next:  xor ah, ah
        int 0x16
        cmp al, 13
        je .done
        mov ax, 3
        int 0x33
        mov ax, cx
        push dx
        call number
        mov al, ' '
        stosb
        pop ax
        call number
        mov ax, 0x0a0d
        stosw
        jmp .next
.done:  mov ah, 0x3c
        xor cx, cx
        mov dx, name
        int 0x21
        mov bx, ax
        mov ah, 0x40
        mov dx, text
        mov cx, di
        sub cx, dx
        int 0x21
        mov ah, 0x3e
        int 0x21
        mov ax, 0x4c00
        int 0x21

number: mov bx, 10
        xor cx, cx
.more:  xor dx, dx
        div bx
        push dx
        inc cx
        or ax, ax
        jnz .more
.out:   pop ax
        add al, '0'
        stosb
        loop .out
        ret

name:   db 'C:\RANGE.TXT', 0
text:
