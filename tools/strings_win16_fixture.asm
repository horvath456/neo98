; SPDX-License-Identifier: GPL-2.0-or-later
; The string functions of the 16-bit KERNEL and USER
; (tools/test_strings_win16_host.py).
;
; upper / lower       AnsiUpper and AnsiLower of every character, in the form
;                     of a far pointer whose high word is zero: the low byte
;                     of each answer in hex, then the high bytes of AX and DX
;                     of the answer for 61h with ABh in the high byte
; ustr / lstr         AnsiUpper and AnsiLower of the string of the characters
;                     1 to 255: the string afterwards in hex, and whether DX:AX
;                     is the pointer
; ubuf / lbuf         AnsiUpperBuff and AnsiLowerBuff of the same 255 bytes
; rank / ranki        for each character 1 to 255, how many characters
;                     lstrcmp (lstrcmpi) puts before it, in hex
; equal / equali      for each character, how many characters compare equal
; pair                lstrcmp and lstrcmpi of pairs of strings
; null                lstrcmp and lstrcmpi with a null pointer
; copy                lstrcpy, lstrcat, lstrlen and lstrcpyn: answers and the
;                     buffer, with null pointers and a selector that is none
; next                AnsiNext and AnsiPrev
;
; Each line goes to C:\STR16.TXT and, when it opens, to COM1; the last is
; DONE16. Under QEMU the program then starts C:\MEAS\MEAS98.EXE when it is
; there, which ends the measurement.
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

; KERNEL 1, USER 2
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro

; Pushes a far pointer to DS:%1.
%macro FAR 1
        push ds
        push word %1
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        FAR fout
        push word 0
        API 1, 83                       ; _lcreat
        mov [file], ax
        FAR comname
        push word 1                     ; OF_WRITE
        API 1, 85                       ; _lopen
        mov [com], ax

; ------------------------------------------------------- upper / lower
        mov si, t_upper
        mov word [fn], 0
        call chars
        mov si, t_lower
        mov word [fn], 1
        call chars

; ------------------------------------------------------- ustr / lstr
        call fill
        FAR text
        API 2, 431                      ; AnsiUpper
        mov si, t_ustr
        call dump_text
        call fill
        FAR text
        API 2, 432                      ; AnsiLower
        mov si, t_lstr
        call dump_text
        call fill
        FAR text
        push word 255
        API 2, 437                      ; AnsiUpperBuff
        mov si, t_ubuf
        call dump_buff
        call fill
        FAR text
        push word 255
        API 2, 438                      ; AnsiLowerBuff
        mov si, t_lbuf
        call dump_buff

; ------------------------------------------------------- rank / equal
        mov word [cmpfn], 0
        mov si, t_rank
        mov bx, t_equal
        call ranks
        mov word [cmpfn], 1
        mov si, t_ranki
        mov bx, t_equali
        call ranks

; ------------------------------------------------------- pair
        mov bx, pairs
.pair:  mov si, [bx]
        or si, si
        jz .paired
        mov di, [bx + 2]
        push bx
        push si
        push di
        FAR si
        FAR di
        API 2, 430                      ; lstrcmp
        mov [n1], ax
        FAR si
        FAR di
        API 2, 471                      ; lstrcmpi
        mov [n2], ax
        pop di
        pop si
        push word [n2]
        push word [n1]
        FAR di
        FAR si
        FAR f_pair
        FAR line
        API 2, 420                      ; wsprintf
        add sp, 20
        call put
        pop bx
        add bx, 4
        jmp .pair
.paired:

; ------------------------------------------------------- null
        push word 0
        push word 0
        FAR s_a
        API 2, 430                      ; lstrcmp(NULL, "a")
        mov [n1], ax
        FAR s_a
        push word 0
        push word 0
        API 2, 430                      ; lstrcmp("a", NULL)
        mov [n2], ax
        push word 0
        push word 0
        push word 0
        push word 0
        API 2, 430                      ; lstrcmp(NULL, NULL)
        mov [n3], ax
        push word 0
        push word 0
        FAR s_a
        API 2, 471                      ; lstrcmpi(NULL, "a")
        mov [n4], ax
        FAR s_a
        push word 0
        push word 0
        API 2, 471                      ; lstrcmpi("a", NULL)
        push ax
        push word [n4]
        push word [n3]
        push word [n2]
        push word [n1]
        FAR f_null
        FAR line
        API 2, 420
        add sp, 18
        call put

; ------------------------------------------------------- copy
        call clear
        FAR buffer
        FAR s_hello
        API 1, 88                       ; lstrcpy
        mov [n1], ax
        mov [n2], dx
        FAR buffer
        FAR s_world
        API 1, 89                       ; lstrcat
        mov [n3], ax
        mov [n4], dx
        FAR buffer
        API 1, 90                       ; lstrlen
        push ax
        push word [n3]
        push word [n4]
        push word buffer
        push ds
        push word [n1]
        push word [n2]
        FAR f_copy1
        FAR line
        API 2, 420
        add sp, 22
        call put
        ; lstrcpyn with the counts 0, 1, 2, 5 and 9 into a cleared buffer
        mov bx, counts
.n:     mov cx, [bx]
        cmp cx, 0xffff
        je .nd
        push bx
        push cx
        call clear
        pop cx
        push cx
        FAR buffer
        FAR s_hello
        push cx
        API 1, 353                      ; lstrcpyn
        mov [n1], ax
        mov [n2], dx
        mov si, buffer
        call hex8
        pop cx
        push word [n1]
        push word [n2]
        FAR hexout
        push cx
        FAR f_cpyn
        FAR line
        API 2, 420
        add sp, 18
        call put
        pop bx
        add bx, 2
        jmp .n
.nd:    ; null pointers and a selector that is none
        push word 0
        push word 0
        API 1, 90                       ; lstrlen(NULL)
        mov [n1], ax
        push word 0xfff7
        push word 0
        API 1, 90                       ; lstrlen(bad)
        mov [n2], ax
        call clear
        FAR buffer
        push word 0
        push word 0
        API 1, 88                       ; lstrcpy(buffer, NULL)
        mov [n3], ax
        mov [n4], dx
        push word 0
        push word 0
        FAR s_hello
        API 1, 88                       ; lstrcpy(NULL, "hello")
        mov [n5], ax
        mov [n6], dx
        FAR buffer
        push word 0
        push word 0
        API 1, 89                       ; lstrcat(buffer, NULL)
        mov [n7], ax
        mov [n8], dx
        FAR buffer
        FAR s_hello
        push word 0
        API 1, 353                      ; lstrcpyn(buffer, "hello", 0)
        push dx
        push ax
        push word [n8]
        push word [n7]
        push word [n6]
        push word [n5]
        push word [n4]
        push word [n3]
        push word [n2]
        push word [n1]
        FAR f_copy2
        FAR line
        API 2, 420
        add sp, 28
        call put
        mov si, buffer
        call hex8
        FAR hexout
        FAR f_after
        FAR line
        API 2, 420
        add sp, 12
        call put

; ------------------------------------------------------- next
        FAR s_ab
        API 2, 472                      ; AnsiNext("ab")
        mov [n1], ax
        FAR s_ab + 2
        API 2, 472                      ; AnsiNext at the terminator
        mov [n2], ax
        FAR s_ab
        FAR s_ab
        API 2, 473                      ; AnsiPrev(s, s)
        mov [n3], ax
        FAR s_ab
        FAR s_ab + 2
        API 2, 473                      ; AnsiPrev(s, s + 2)
        push ax
        push word [n3]
        push word [n2]
        push word [n1]
        push word s_ab
        FAR f_next
        FAR line
        API 2, 420
        add sp, 18
        call put

; ---------------------------------------------------------------- done
        mov si, done
        call put_text
        push word [file]
        API 1, 81                       ; _lclose
        FAR next
        FAR ofs
        push word 0x4000                ; OF_EXIST
        API 1, 74                       ; OpenFile
        cmp ax, -1
        je quit
        cmp word [com], -1
        je .start
        push word [com]
        API 1, 81                       ; _lclose
.start: FAR next
        push word 1                     ; SW_SHOWNORMAL
        API 1, 166                      ; WinExec
quit:   mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; AnsiUpper ([fn] 0) or AnsiLower (1) of 0:(ABh << 8 | c) for every c, and
; the answer for 61h (41h); SI the title.
chars:  mov di, hexout
        call title
        mov word [ch16], 0
.c:     push di
        push word 0
        mov ax, [ch16]
        mov ah, 0xab
        push ax
        cmp word [fn], 0
        jne .l
        API 2, 431                      ; AnsiUpper
        cmp word [ch16], 0x61
        jmp .k
.l:     API 2, 432                      ; AnsiLower
        cmp word [ch16], 0x41
.k:     jne .w
        mov [n1], ax
        mov [n2], dx
.w:     pop di
        call hexal
        inc word [ch16]
        cmp word [ch16], 256
        jb .c
        mov byte [di], 0
        push word [n2]
        push word [n1]
        FAR hexout
        FAR f_chars
        FAR line
        API 2, 420
        add sp, 16
        call put
        ret

; The characters 1 to 255 and the terminator into text.
fill:   mov di, text
        mov al, 1
.f:     mov [di], al
        inc di
        inc al
        jnz .f
        mov byte [di], 0
        ret

; Writes "SI=" then the 255 bytes of text in hex and whether DX:AX = text.
dump_text:
        mov [n1], ax
        mov [n2], dx
        mov di, hexout
        call title
        push si
        mov si, text
        mov cx, 255
.d:     lodsb
        call hexal
        loop .d
        pop si
        mov byte [di], 0
        xor ax, ax
        cmp word [n1], text
        jne .x
        mov bx, ds
        cmp [n2], bx
        jne .x
        inc ax
.x:     push ax
        FAR hexout
        FAR f_text
        FAR line
        API 2, 420
        add sp, 14
        call put
        ret
dump_buff:
        mov [n2], ax
        mov [n1], ax
        mov di, hexout
        call title
        push si
        mov si, text
        mov cx, 255
.d:     lodsb
        call hexal
        loop .d
        pop si
        mov byte [di], 0
        push word [n1]
        FAR hexout
        FAR f_text
        FAR line
        API 2, 420
        add sp, 14
        call put
        ret

; For each c in 1..255: how many d in 1..255 lstrcmp ([cmpfn] 0) or
; lstrcmpi (1) puts below it, and how many it finds equal. SI the title of
; the first line, BX that of the second.
ranks:  mov di, hexout2
        push si
        mov si, bx
        call title
        pop si
        mov [out2], di
        mov di, hexout
        call title
        mov byte [c1], 1
.c:     mov word [below], 0
        mov word [same], 0
        mov byte [c2], 1
.d:     push di
        FAR c2
        FAR c1
        cmp word [cmpfn], 0
        jne .i
        API 2, 430                      ; lstrcmp(d, c)
        jmp .r
.i:     API 2, 471                      ; lstrcmpi(d, c)
.r:     pop di
        or ax, ax
        jnz .ne
        inc word [same]
        jmp .nx
.ne:    jns .nx
        inc word [below]
.nx:    inc byte [c2]
        jnz .d
        mov ax, [below]
        call hexal
        push di
        mov di, [out2]
        mov ax, [same]
        call hexal
        mov [out2], di
        pop di
        inc byte [c1]
        jnz .c
        mov byte [di], 0
        mov di, [out2]
        mov byte [di], 0
        FAR hexout
        FAR f_line
        FAR line
        API 2, 420
        add sp, 12
        call put
        FAR hexout2
        FAR f_line
        FAR line
        API 2, 420
        add sp, 12
        call put
        ret

; Copies the zero-terminated title at SI to DI and adds "=".
title:  lodsb
        or al, al
        jz .e
        mov [di], al
        inc di
        jmp title
.e:     mov byte [di], '='
        inc di
        ret

; Two hex digits of AL at DI.
hexal:  push ax
        push bx
        mov bx, ax
        shr al, 4
        call .d
        mov al, bl
        and al, 15
        call .d
        pop bx
        pop ax
        ret
.d:     add al, '0'
        cmp al, '9'
        jbe .s
        add al, 'a' - '9' - 1
.s:     mov [di], al
        inc di
        ret

; The first eight bytes at SI in hex into hexout.
hex8:   mov di, hexout
        mov cx, 8
.h:     lodsb
        call hexal
        loop .h
        mov byte [di], 0
        ret

clear:  mov di, buffer
        mov cx, 16
        mov al, '#'
.c:     mov [di], al
        inc di
        loop .c
        ret

put:    mov si, line
put_text:
        FAR si
        API 1, 90                       ; lstrlen
        mov cx, ax
        push cx
        push word [file]
        FAR si
        push cx
        API 1, 86                       ; _lwrite
        pop cx
        cmp word [com], -1
        je .done
        push word [com]
        FAR si
        push cx
        API 1, 86                       ; _lwrite
.done:  ret
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
instance dw 0
file     dw 0
com      dw 0
fn       dw 0
ch16     dw 0
cmpfn    dw 0
n1       dw 0
n2       dw 0
n3       dw 0
n4       dw 0
n5       dw 0
n6       dw 0
n7       dw 0
n8       dw 0
below    dw 0
same     dw 0
save_si  dw 0
out2     dw 0
c1       db 0, 0
c2       db 0, 0
ofs      times 136 db 0
counts   dw 0, 1, 2, 5, 9, 0xffff
next     db 'C:\MEAS\MEAS98.EXE', 0
fout     db 'C:\STR16.TXT', 0
comname  db 'COM1', 0
done     db 'DONE16', 13, 10, 0
t_upper  db 'upper', 0
t_lower  db 'lower', 0
t_ustr   db 'ustr', 0
t_lstr   db 'lstr', 0
t_ubuf   db 'ubuf', 0
t_lbuf   db 'lbuf', 0
t_rank   db 'rank', 0
t_ranki  db 'ranki', 0
t_equal  db 'equal', 0
t_equali db 'equali', 0
s_a      db 'a', 0
s_ab     db 'ab', 0
s_hello  db 'hello', 0
s_world  db 'World', 0
p1a      db 'a', 0
p1b      db 'A', 0
p2a      db 'Ab', 0
p2b      db 'aB', 0
p3a      db 'abc', 0
p3b      db 'ab', 0
p4a      db 0
p5a      db 'co-op', 0
p5b      db 'coop', 0
p6a      db 'A1', 0
p6b      db 'a1', 0
p7a      db 0xe9, 0
p7b      db 'E', 0
p8a      db 'Stra', 0xdf, 'e', 0
p8b      db 'STRASSE', 0
p9a      db 'a_b', 0
p9b      db 'aBc', 0
p10a     db 0xc4, 'b', 0
p10b     db 0xe4, 'B', 0
p11a     db 'x', 0xff, 0
p11b     db 'x', 0x9f, 0
p12a     db 'Z', 0
p12b     db 0xc0, 0
pairs    dw p1a, p1b, p1b, p1a, p2a, p2b, p2b, p2a, p3a, p3b, p3b, p3a, p4a, p4a, p4a, p1a
         dw p5a, p5b, p6a, p6b, p7a, p7b, p8a, p8b, p9a, p9b, p10a, p10b, p11a, p11b, p12a, p12b, 0
f_chars  db '%s,ax61=%04x,dx61=%04x', 13, 10, 0
f_text   db '%s,pointer=%d', 13, 10, 0
f_line   db '%s', 13, 10, 0
f_pair   db 'pair "%s" "%s" cmp=%d cmpi=%d', 13, 10, 0
f_null   db 'null cmp(0,a)=%d cmp(a,0)=%d cmp(0,0)=%d cmpi(0,a)=%d cmpi(a,0)=%d', 13, 10, 0
f_copy1  db 'copy cpy=%04x:%04x buffer=%04x:%04x cat=%04x:%04x len=%d', 13, 10, 0
f_cpyn   db 'cpyn n=%d buffer=%s answer=%04x:%04x', 13, 10, 0
f_copy2  db 'copy len(0)=%d len(bad)=%d ax,dx: cpy(b,0)=%04x,%04x cpy(0,s)=%04x,%04x cat(b,0)=%04x,%04x cpyn0=%04x,%04x', 13, 10, 0
f_after  db 'copy after=%s', 13, 10, 0
f_next   db 'next s=%04x next=%04x atend=%04x prev(s,s)=%04x prev(s,s+2)=%04x', 13, 10, 0
buffer   times 32 db 0
text     times 260 db 0
hexout   times 600 db 0
hexout2  times 600 db 0
line     times 700 db 0
data_end:

section fix
fix_end:
