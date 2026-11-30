; SPDX-License-Identifier: GPL-2.0-or-later
; The string functions of the 16-bit KERNEL and USER as 16-bit code of
; Neo98's own (docs/WIN16-STRINGS.md). A 16-bit program calls these entries
; directly instead of a gate, so a call costs no trip into the host.
;
; tools/win16_string_code.py assembles this file with nasm into
; src/win16_string_code.h; src/ne_loader.cpp (Win16StringPointer) places the
; bytes in a code segment of each process and binds the imports and
; GetProcAddress of the ordinals below to them.
;
; KERNEL keeps its string functions from faulting: a general protection
; fault inside one ends the call with a zero answer. The entries below that
; do the same are listed in `recover`: Win16StringFault (src/ne_loader.cpp)
; sends a fault between `from` and `to` to the label `at`, which takes the
; frame down (push bp, mov bp,sp, push ds, push si, push di, as every entry
; here starts) and answers zero.
;
; USER compares and folds with tables of the system locale 409h (US
; English, the locale of the Windows 98 SE and 95 OSR2 drives); these are
; the same tables. With another system locale USER goes through
; CompareStringA and LCMapStringA instead, and Neo98 keeps the gates.
        bits 16
        org 0

; The directory the host reads: magic, the offsets of the entries, of the
; places to recover from a fault and of the four tables (upper, lower,
; weights, caseflag). Then per entry the module (1 KERNEL, 2 USER), the
; ordinal and the offset.
directory:
        db 'N98S'
        dw entries, recover, upper, lower, weights, caseflag
entries:
        dw (directory_end - entries - 2) / 6
        dw 1, 88, k_lstrcpy
        dw 1, 89, k_lstrcat
        dw 1, 90, k_lstrlen
        dw 1, 353, k_lstrcpyn
        dw 2, 430, u_lstrcmp
        dw 2, 471, u_lstrcmpi
        dw 2, 431, u_ansiupper
        dw 2, 432, u_ansilower
        dw 2, 472, u_ansinext
        dw 2, 473, u_ansiprev
directory_end:
; from, to, at: a fault at from <= IP < to continues at `at`.
recover:
        dw (recover_end - recover - 2) / 6
        dw k_lstrcpy, k_lstrcpy.end, k_lstrcpy.fail
        dw k_lstrcat, k_lstrcat.end, k_lstrcat.fail
        dw k_lstrlen, k_lstrlen.end, k_lstrlen.fail
        dw k_lstrcpyn, k_lstrcpyn.end, k_lstrcpyn.fail
        dw u_compare, u_compare.end, u_compare.fail
        dw u_ansiupper.check, u_ansiupper.checked, u_ansiupper.fail
        dw u_ansinext.check, u_ansinext.checked, u_ansinext.fail
        dw u_ansiprev.check, u_ansiprev.checked, u_ansiprev.fail
recover_end:

%macro ENTER 0
        push bp
        mov bp, sp
        push ds
        push si
        push di
%endmacro
%macro LEAVE 0
        lea sp, [bp - 6]
        pop di
        pop si
        pop ds
        pop bp
%endmacro

; ------------------------------------------------------------------ KERNEL
; lstrlen(string): the length without the terminator; 0 for a string it
; cannot read. DX is left as it was.
k_lstrlen:
        ENTER
        cld
        les di, [bp + 6]
        xor ax, ax
        mov cx, 0xffff
        repne scasb
        mov ax, cx
        not ax
        dec ax
        LEAVE
        retf 4
.end:
.fail:  LEAVE
        xor ax, ax
        retf 4

; lstrcpy(destination, source): DX:AX the destination. The source is
; measured first, then copied in words and a last byte; a fault ends the
; copy where it happened and answers 0:0.
k_lstrcpy:
        ENTER
        cld
        les di, [bp + 6]
        mov cx, 0xffff
        xor ax, ax
        repne scasb
        not cx
        lds si, [bp + 6]
        les di, [bp + 10]
        mov ax, di
        mov dx, es
        shr cx, 1
        rep movsw
        adc cx, cx
        rep movsb
        LEAVE
        retf 8
.end:
.fail:  LEAVE
        xor ax, ax
        cwd
        retf 8

; lstrcat(destination, source): DX:AX the destination. The scan of the
; destination goes on with the count the scan of the source left.
k_lstrcat:
        ENTER
        cld
        xor ax, ax
        mov cx, 0xffff
        les di, [bp + 6]
        repne scasb
        push cx
        les di, [bp + 10]
        push di
        repne scasb
        lds si, [bp + 6]
        pop ax
        pop cx
        not cx
        dec di
        shr cx, 1
        rep movsw
        adc cx, cx
        rep movsb
        mov dx, es
        LEAVE
        retf 8
.end:
.fail:  LEAVE
        xor ax, ax
        cwd
        retf 8

; lstrcpyn(destination, source, count): at most count - 1 characters and a
; terminator; DX:AX the destination, 0:0 for a count of zero. The count is
; compared unsigned.
k_lstrcpyn:
        ENTER
        mov bx, [bp + 6]
        or bx, bx
        jz .zero
        cld
        les di, [bp + 8]
        mov cx, 0xffff
        xor ax, ax
        repne scasb
        not cx
        lds si, [bp + 8]
        les di, [bp + 12]
        cmp cx, bx
        jbe .short
        mov cx, bx
.short: xor ax, ax
        dec cx
        shr cx, 1
        rep movsw
        adc cx, cx
        rep movsb
        stosb
        mov ax, [bp + 12]
        mov dx, es
        LEAVE
        retf 10
.end:
.zero:
.fail:  LEAVE
        xor ax, ax
        cwd
        retf 10

; -------------------------------------------------------------------- USER
; lstrcmp(first, second) and lstrcmpi(first, second): 1, -1 or 0. Characters
; are compared by their weight (`weight`): punctuation by its code, then the
; digits, then the letters, both cases of a letter one weight, accented
; capitals with their small letters. lstrcmpi stops there; lstrcmp then
; decides by the first pair of characters of one weight but another case
; (`caseflag`), a small letter above its capital. A string that ends first
; is below. A fault answers 0.
u_lstrcmp:
        ENTER
        sub sp, 8
        mov byte [bp - 11], 1
        jmp u_compare
u_lstrcmpi:
        ENTER
        sub sp, 8
        mov byte [bp - 11], 0
; [bp - 8] the first character's weight, [bp - 10] its case, [bp - 11] 1 for
; lstrcmp, [bp - 12] and [bp - 13] the cases of the first pair that decides.
u_compare:
        mov word [bp - 13], 0
        lds si, [bp + 10]
        les di, [bp + 6]
.next:  mov al, [si]
        mov dl, [es:di]
        inc si
        inc di
        or al, al
        jz .ended
        or dl, dl
        jz .ended
        cmp al, dl
        je .next
        xor bh, bh
        mov bl, al
        mov cl, [cs:caseflag + bx]
        mov [bp - 10], cl
        shl bx, 1
        mov ax, [cs:weights + bx]
        mov [bp - 8], ax
        xor bh, bh
        mov bl, dl
        mov ch, [cs:caseflag + bx]
        shl bx, 1
        mov ax, [cs:weights + bx]
        cmp ax, [bp - 8]
        jb .above
        ja .below
        cmp byte [bp - 11], 0
        je .next
        cmp cl, ch
        je .next
        mov bl, [bp - 12]
        or bl, [bp - 13]
        jnz .next
        mov [bp - 12], cl
        mov [bp - 13], ch
        jmp .next
.ended: or al, al
        jnz .above
        or dl, dl
        jnz .below
        mov bl, [bp - 12]
        cmp bl, [bp - 13]
        ja .above
        jb .below
        xor ax, ax
        jmp .done
.above: mov ax, 1
        jmp .done
.below: mov ax, -1
.done:  LEAVE
        retf 8
.end:
.fail:  LEAVE
        xor ax, ax
        retf 8

; AnsiUpper(string) and AnsiLower(string). A far pointer whose high word is
; zero is one character in its low byte: DX:AX is 0:the pointer with that
; byte folded. Otherwise the string is folded in place, its terminator
; included, and DX:AX is the pointer; a first byte that cannot be read
; answers 0:0, a fault further on is a fault.
u_ansiupper:
        ENTER
        mov bx, upper
        jmp fold
u_ansilower:
        ENTER
        mov bx, lower
fold:
        mov cx, [bp + 8]
        jcxz .character
.check: mov es, cx
        mov si, [bp + 6]
        mov al, [es:si]
.checked:
        les di, [bp + 6]
        inc cx
        jz .character
        mov si, di
.fold:  mov al, [es:si]
        inc si
        cs xlatb
        mov [es:di], al
        inc di
        or al, al
        jnz .fold
        mov ax, [bp + 6]
        mov dx, [bp + 8]
        LEAVE
        retf 4
.character:
        mov ax, [bp + 6]
        cs xlatb
        mov dx, [bp + 8]
        LEAVE
        retf 4
.fail:  LEAVE
        xor ax, ax
        cwd
        retf 4
u_ansiupper.check equ fold.check
u_ansiupper.checked equ fold.checked
u_ansiupper.fail equ fold.fail

; AnsiNext(string): the next character, the same pointer at the terminator.
u_ansinext:
        ENTER
.check: les di, [bp + 6]
        mov al, [es:di]
.checked:
        or al, al
        jz .at
        inc di
.at:    mov ax, di
        mov dx, es
        LEAVE
        retf 4
.fail:  LEAVE
        xor ax, ax
        cwd
        retf 4

; AnsiPrev(start, current): the character before current, start itself at
; the start; the offsets alone are compared, DX the selector of current.
u_ansiprev:
        ENTER
.check: les di, [bp + 10]
        mov al, [es:di]
        les di, [bp + 6]
        mov al, [es:di]
.checked:
        mov ax, [bp + 6]
        cmp ax, [bp + 10]
        je .at
        dec ax
.at:    mov dx, [bp + 8]
        LEAVE
        retf 8
.fail:  LEAVE
        xor ax, ax
        cwd
        retf 8

; ------------------------------------------------------------------ tables
; The capital of each character: a to z, the small letters with grave to
; o with diaeresis and o with stroke to thorn, s and z with caron, oe and y
; with diaeresis. Sharp s has none.
upper:
%assign c 0
%rep 256
 %if (c >= 61h && c <= 7Ah) || (c >= 0E0h && c <= 0F6h) || (c >= 0F8h && c <= 0FEh)
        db c - 20h
 %elif c == 9Ah || c == 9Ch
        db c - 10h
 %elif c == 0FFh
        db 9Fh
 %else
        db c
 %endif
 %assign c c + 1
%endrep
; The small letter of each character, the other way round.
lower:
%assign c 0
%rep 256
 %if (c >= 41h && c <= 5Ah) || (c >= 0C0h && c <= 0D6h) || (c >= 0D8h && c <= 0DEh)
        db c + 20h
 %elif c == 8Ah || c == 8Ch
        db c + 10h
 %elif c == 9Fh
        db 0FFh
 %else
        db c
 %endif
 %assign c c + 1
%endrep
; The weight of each character: the digits 100h to 109h, the letters of
; either case 111h to 12Ah, the accented capitals the weights of their
; small letters; every other character its code.
weights:
%assign c 0
%rep 256
 %if (c >= 30h && c <= 39h) || (c >= 41h && c <= 5Ah)
        dw c + 0D0h
 %elif c >= 61h && c <= 7Ah
        dw c + 0B0h
 %elif (c >= 0C0h && c <= 0D6h) || (c >= 0D8h && c <= 0DEh)
        dw c + 20h
 %else
        dw c
 %endif
 %assign c c + 1
%endrep
; The case of each character: 1 for the small letters of the ranges above,
; 0 for the capitals and digits; any other character carries the place of
; the range it sorts in front of (4 each), which no other character of its
; weight shares.
caseflag:
%assign c 0
%rep 256
 %if (c >= 61h && c <= 7Ah) || (c >= 0E0h && c <= 0F6h) || (c >= 0F8h && c <= 0FEh)
        db 1
 %elif (c >= 30h && c <= 39h) || (c >= 41h && c <= 5Ah) || (c >= 0C0h && c <= 0D6h) || (c >= 0D8h && c <= 0DEh)
        db 0
 %elif c < 30h
        db 0
 %elif c < 41h
        db 4
 %elif c < 61h
        db 8
 %elif c < 0C0h
        db 12
 %elif c < 0D8h
        db 16
 %elif c < 0E0h
        db 20
 %elif c < 0F8h
        db 24
 %else
        db 28
 %endif
 %assign c c + 1
%endrep
