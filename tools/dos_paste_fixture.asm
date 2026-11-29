; SPDX-License-Identifier: GPL-2.0-or-later
; What Paste of the MS-DOS window types, as a DOS program reads it
; (tools/test_dos_paste_host.py, tools/dos_paste_fixture.c). The first
; letter of the command tail names the way of reading:
;
;   K  INT 16h AH=00h, polled with AH=01h
;   E  INT 16h AH=10h, polled with AH=11h
;   D  INT 21h AH=08h, polled with AH=0Bh
;   R  INT 21h AH=3Fh from handle 0, the line input of the console
;   H  INT 16h AH=00h with an IRQ1 handler of its own before the BIOS's,
;      as EDIT and other full screen programs have one
;   C  no keys: C:\PASTE.OUT gets the current folder as text
;   Q  the Close of the window (INT 2Fh AX=168Fh), below
;   F  the text screen white until a key
;   P  a line of text, then a key ends it
;
; A W after the letter makes it ask the BIOS for keys two seconds more
; after the last one, as a program that goes on reading does; an S waits
; two BIOS ticks after each key (K and E) and asks two seconds more, as a
; slow program does.
;
; It reads until '~', or until no key came for ten seconds (thirty before
; the first), and writes C:\PASTE.OUT: "PST1", the mode letter, a byte 0,
; the number of entries (word), the IRQ1 calls seen (word, H only), the BIOS
; ticks from the first key to the last (dword), the BIOS shift flags at the
; first key and at the end (bytes), then the entries:
; words of ASCII code and scan code for K, E and H, bytes for D and R. The
; file is written as PASTE.TMP and renamed, so whoever waits for it never
; reads half of it.
bits 16
org 0x100

start:
    mov si, 0x81
.skip:
    lodsb
    cmp al, ' '
    je .skip
    cmp al, 9
    je .skip
    and al, 0xdf
    mov [mode], al
    lodsb
    and al, 0xdf
    mov [second], al
    cmp al, 'S'
    jne .not_slow
    mov byte [slow], 1
    mov al, 'W'
.not_slow:
    cmp al, 'W'
    jne .no_linger
    mov byte [linger], 1
.no_linger:
    cmp byte [mode], 'C'
    je folder
    cmp byte [mode], 'Q'
    je close_aware
    cmp byte [mode], 'F'
    je fill
    cmp byte [mode], 'P'
    je print
    mov di, buffer
    call ticks
    mov [last], ax
    mov word [quiet], 546          ; thirty seconds before the first key
    cmp byte [mode], 'H'
    jne .ready
    mov ax, 0x3509
    int 0x21
    mov [old9], bx
    mov [old9 + 2], es
    mov dx, irq1
    mov ax, 0x2509
    int 0x21
    push ds
    pop es
.ready:
    cmp byte [mode], 'D'
    je dos_loop
    cmp byte [mode], 'R'
    je line_loop

; K, E and H: the BIOS.
bios_loop:
    mov ah, 0x01
    cmp byte [mode], 'E'
    jne .poll
    mov ah, 0x11
.poll:
    int 0x16
    jnz .key
    call idle
    jc done
    jmp bios_loop
.key:
    mov ah, 0x00
    cmp byte [mode], 'E'
    jne .read
    mov ah, 0x10
.read:
    int 0x16
    stosw
    call got
    cmp al, '~'
    je done
    cmp byte [slow], 0
    je .fast
    ; S: two ticks between the keys, as a slow program reads.
    push ax
    call ticks
    mov [pause], ax
.pause:
    mov ax, 0x1680
    int 0x2f
    call ticks
    sub ax, [pause]
    cmp ax, 2
    jb .pause
    pop ax
.fast:
    cmp di, buffer_end
    jae done
    jmp bios_loop

; D: INT 21h AH=08h, a character without echo.
dos_loop:
    mov ah, 0x0b
    int 0x21
    or al, al
    jnz .key
    call idle
    jc done
    jmp dos_loop
.key:
    mov ah, 0x08
    int 0x21
    stosb
    call got
    cmp al, '~'
    je done
    cmp di, buffer_end
    jae done
    jmp dos_loop

; R: INT 21h AH=3Fh from the console, which returns a line at a time.
line_loop:
    mov ah, 0x0b
    int 0x21
    or al, al
    jnz .key
    call idle
    jc done
    jmp line_loop
.key:
    mov ah, 0x3f
    xor bx, bx
    mov cx, 256
    mov dx, di
    int 0x21
    jc done
    or ax, ax
    jz done
    mov cx, ax
    mov si, di
    add di, ax
    push cx
    mov al, 0
    call got_n
    pop cx
.find:
    lodsb
    cmp al, '~'
    je done
    loop .find
    cmp di, buffer_end - 256
    jae done
    jmp line_loop

; A key was read: count it and keep the time. got_n with CX entries.
got:
    mov cx, 1
got_n:
    push ax
    push dx
    add [count], cx
    call ticks
    mov [last], ax
    mov [last_tick], ax
    mov [last_tick + 2], dx
    cmp word [first_seen], 0
    jne .seen
    mov word [first_seen], 1
    mov [first_tick], ax
    mov [first_tick + 2], dx
    call shift_flags
    mov [flags_first], al
.seen:
    mov word [quiet], 182          ; ten seconds between keys
    pop dx
    pop ax
    ret

; No key: carry when the quiet time has passed. Gives the time slice away
; as an idle DOS program does under Windows.
idle:
    call ticks
    sub ax, [last]
    cmp ax, [quiet]
    ja .over
    mov ax, 0x1680
    int 0x2f
    clc
    ret
.over:
    stc
    ret

; AL the BIOS shift flags (0040:0017).
shift_flags:
    push es
    xor ax, ax
    mov es, ax
    mov al, [es:0x417]
    pop es
    ret

; DX:AX the BIOS tick count.
ticks:
    push es
    xor ax, ax
    mov es, ax
    cli
    mov ax, [es:0x46c]
    mov dx, [es:0x46e]
    sti
    pop es
    ret

irq1:
    inc word [cs:irqs]
    jmp far [cs:old9]

done:
    cmp byte [linger], 0
    je .unhook
    ; W: the program asks the BIOS for keys two seconds more, as one that
    ; goes on reading does.
    call ticks
    mov [last], ax
.linger:
    mov ah, 0x01
    int 0x16
    call ticks
    sub ax, [last]
    cmp ax, 36
    jb .linger
.unhook:
    cmp byte [mode], 'H'
    jne .write
    push ds
    lds dx, [old9]
    mov ax, 0x2509
    int 0x21
    pop ds
.write:
    call shift_flags
    mov [flags_end], al
    mov ax, [last_tick]
    mov dx, [last_tick + 2]
    sub ax, [first_tick]
    sbb dx, [first_tick + 2]
    mov [elapsed], ax
    mov [elapsed + 2], dx
    mov ah, 0x3c
    xor cx, cx
    mov dx, temporary
    int 0x21
    jc .end
    mov bx, ax
    mov ah, 0x40
    mov cx, 16
    mov dx, header
    int 0x21
    mov ah, 0x40
    mov cx, di
    sub cx, buffer
    mov dx, buffer
    int 0x21
    mov ah, 0x3e
    int 0x21
    mov ah, 0x41
    mov dx, finished
    int 0x21
    push ds
    pop es
    mov ah, 0x56
    mov dx, temporary
    mov di, finished
    int 0x21
.end:
    mov ax, 0x4c00
    int 0x21

; C: the current folder, "C:\WINDOWS", as the text of C:\PASTE.OUT.
folder:
    mov ah, 0x19
    int 0x21
    add al, 'A'
    mov [buffer], al
    mov byte [buffer + 1], ':'
    mov byte [buffer + 2], '\'
    mov ah, 0x47
    xor dl, dl
    mov si, buffer + 3
    int 0x21
    mov di, buffer
.end:
    cmp byte [di], 0
    je .write
    inc di
    jmp .end
.write:
    mov ah, 0x3c
    xor cx, cx
    mov dx, temporary
    int 0x21
    jc .exit
    mov bx, ax
    mov ah, 0x40
    mov cx, di
    sub cx, buffer
    mov dx, buffer
    int 0x21
    mov ah, 0x3e
    int 0x21
    mov ah, 0x41
    mov dx, finished
    int 0x21
    push ds
    pop es
    mov ah, 0x56
    mov dx, temporary
    mov di, finished
    int 0x21
.exit:
    mov ax, 0x4c00
    int 0x21

; Q: a program that knows the Close of its window (INT 2Fh AX=168Fh, as
; EDIT): what Windows answers to 1600h (its version), 1700h (the clipboard
; of WINOLDAP) and to the enable call, then it asks whether Close was chosen
; until it was, and acknowledges it and ends (QC: cancels it, and ends at
; "~"). C:\PASTE.OUT gets eight words: 1600h, 1700h, enable, the answer of
; the query that saw the Close, the Closes seen, acknowledge, cancel, and
; the queries made. FFFFh for a call not made.
close_aware:
    mov ax, 0x1600
    int 0x2f
    mov [q_values], ax
    mov ax, 0x1700
    int 0x2f
    mov [q_values + 2], ax
    mov ax, 0x168f
    mov dx, 0x0001
    int 0x2f
    mov [q_values + 4], ax
    call ticks
    mov [last], ax
.poll:
    mov ah, 0x01
    int 0x16
    jz .no_key
    mov ah, 0x00
    int 0x16
    cmp al, '~'
    je .write
.no_key:
    inc word [q_values + 14]
    mov ax, 0x168f
    mov dx, 0x0100
    int 0x2f
    or ax, ax
    jz .requested
    call ticks
    sub ax, [last]
    cmp ax, 1092                   ; a minute
    ja .write
    mov ax, 0x1680
    int 0x2f
    jmp .poll
.requested:
    mov [q_values + 6], ax
    inc word [q_values + 8]
    cmp byte [second], 'C'
    jne .acknowledge
    cmp word [q_values + 12], 0xffff
    jne .acknowledge
    mov ax, 0x168f
    mov dx, 0x0300
    int 0x2f
    mov [q_values + 12], ax
    jmp .poll
.acknowledge:
    mov ax, 0x168f
    mov dx, 0x0200
    int 0x2f
    mov [q_values + 10], ax
.write:
    mov di, q_values + 16
    mov si, q_values
    jmp write_raw

; F: the text screen white, full blocks on white, the cursor off, until a
; key; for where the window draws the text.
fill:
    push es
    mov ax, 0xb800
    mov es, ax
    xor di, di
    mov ax, 0x7fdb
    mov cx, 80 * 25
    rep stosw
    pop es
    mov ah, 0x01
    mov cx, 0x2000
    int 0x10
    mov ah, 0x00
    int 0x16
    mov ax, 0x4c00
    int 0x21

; P: a line on the screen, then a key ends it.
print:
    mov ah, 0x09
    mov dx, printed
    int 0x21
    mov ah, 0x00
    int 0x16
    mov ax, 0x4c00
    int 0x21
printed: db 'PASTEDOS was here', 13, 10, '$'

; C:\PASTE.OUT gets the bytes from SI to DI.
write_raw:
    push si
    mov ah, 0x3c
    xor cx, cx
    mov dx, temporary
    int 0x21
    pop si
    jc .exit
    mov bx, ax
    mov ah, 0x40
    mov cx, di
    sub cx, si
    mov dx, si
    int 0x21
    mov ah, 0x3e
    int 0x21
    mov ah, 0x41
    mov dx, finished
    int 0x21
    push ds
    pop es
    mov ah, 0x56
    mov dx, temporary
    mov di, finished
    int 0x21
.exit:
    mov ax, 0x4c00
    int 0x21

temporary: db 'C:\PASTE.TMP', 0
finished: db 'C:\PASTE.OUT', 0
header: db 'PST1'
mode: db 0, 0
count: dw 0
irqs: dw 0
elapsed: dd 0
flags_first: db 0
flags_end: db 0
old9: dd 0
linger: db 0
second: db 0
q_values: dw 0xffff, 0xffff, 0xffff, 0xffff, 0, 0xffff, 0xffff, 0
slow: db 0
pause: dw 0
last: dw 0
quiet: dw 0
first_seen: dw 0
first_tick: dd 0
last_tick: dd 0

align 16
buffer:
buffer_end equ 0xf000
