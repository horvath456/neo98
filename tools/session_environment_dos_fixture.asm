; SPDX-License-Identifier: GPL-2.0-or-later
; The environment of a DOS program in an MS-DOS window
; (tools/session_environment_fixture.c starts it and passes the lines on).
;
; Writes C:\MEAS\DOSENV.TXT:
;   env=NAME=value      every string of its environment block (PSP:2Ch)
;   envsize=N           the size of that block's memory, from its arena
;                       header (paragraphs times 16)
;   envused=N           the bytes its strings take, with the closing zero
;   program=PATH        the path DOS puts behind the strings
;   parent=NAME         the owner name of the parent's arena header
;   penvsize=N          the size of the parent's environment block
;   penv=NAME=value     every string of the parent's environment
;   end
;
;   nasm -f bin -o DOSENV.COM tools/session_environment_dos_fixture.asm
        org 100h
        bits 16
start:
        mov ah, 3Ch                     ; create the file
        xor cx, cx
        mov dx, outname
        int 21h
        jc quit
        mov [handle], ax

        mov ax, [2Ch]                   ; the environment block
        mov [envseg], ax
        mov si, envtag
        call strings                    ; env= lines; DI = bytes used
        mov [used], di
        mov si, sizetag
        mov ax, [envseg]
        call arena                      ; envsize=
        mov si, usedtag
        mov ax, [used]
        call number_line
        ; The program's path: after the closing zero a word count, then the path.
        mov si, progtag
        call text
        push ds
        mov ds, [envseg]
        mov si, [cs:used]
        add si, 2
        call text_far
        pop ds
        call newline

        ; The parent: the PSP at 16h, its arena header one paragraph below it.
        mov ax, [16h]
        mov [parentpsp], ax
        mov si, parenttag
        call text
        mov ax, [parentpsp]
        dec ax
        push ds
        mov ds, ax
        mov si, 8
        mov cx, 8
.name:  lodsb
        or al, al
        jz .named
        call put_char
        loop .name
.named: pop ds
        call newline
        push es
        mov es, [parentpsp]
        mov ax, [es:2Ch]
        pop es
        or ax, ax
        jz finish
        mov [envseg], ax
        mov si, psizetag
        call arena
        mov si, penvtag
        call strings

finish:
        mov si, endtag
        call text
        call newline
        mov ah, 3Eh
        mov bx, [handle]
        int 21h
quit:
        mov ax, 4C00h
        int 21h

; The strings of the block at [envseg], each as a line behind the tag at SI.
; DI returns the offset of the closing zero plus one.
strings:
        mov [tag], si
        xor di, di
.next:  push ds
        mov ds, [envseg]
        cmp byte [di], 0
        pop ds
        je .done
        mov si, [tag]
        call text
.char:  push ds
        mov ds, [envseg]
        mov al, [di]
        pop ds
        inc di
        or al, al
        jz .line
        call put_char
        jmp .char
.line:  call newline
        cmp di, 8000h
        jb .next
.done:  inc di
        ret

; The size of the block whose segment is in AX, from its arena header, as a
; line behind the tag at SI.
arena:
        dec ax
        push es
        mov es, ax
        mov ax, [es:3]
        pop es
        mov cl, 4
        shl ax, cl
number_line:
        push ax
        call text
        pop ax
        call number
        jmp newline

; AX in decimal.
number:
        mov bx, 10
        xor cx, cx
.div:   xor dx, dx
        div bx
        push dx
        inc cx
        or ax, ax
        jnz .div
.out:   pop ax
        add al, '0'
        call put_char
        loop .out
        ret

; The zero-terminated text at DS:SI.
text:
        lodsb
        or al, al
        jz .end
        call put_char
        jmp text
.end:   ret
text_far:
        lodsb
        or al, al
        jz .end
        call put_char
        jmp text_far
.end:   ret

newline:
        mov al, 13
        call put_char
        mov al, 10
put_char:
        push ax
        push bx
        push cx
        push dx
        push ds
        push cs
        pop ds
        mov [char], al
        mov ah, 40h
        mov bx, [handle]
        mov cx, 1
        mov dx, char
        int 21h
        pop ds
        pop dx
        pop cx
        pop bx
        pop ax
        ret

outname   db 'C:\MEAS\DOSENV.TXT', 0
envtag    db 'env=', 0
sizetag   db 'envsize=', 0
usedtag   db 'envused=', 0
progtag   db 'program=', 0
parenttag db 'parent=', 0
psizetag  db 'penvsize=', 0
penvtag   db 'penv=', 0
endtag    db 'end', 0
handle    dw 0
envseg    dw 0
parentpsp dw 0
used      dw 0
tag       dw 0
char      db 0
