; SPDX-License-Identifier: GPL-2.0-or-later
; C:\MEAS\DOSMODE.COM of tools/dos_mode_fixture.c: run by DOSSTART.BAT when
; Windows restarts in MS-DOS mode, it writes what it finds as name=value
; lines to COM1 and to the end of C:\MEAS\DOSMODE.OUT. The first character
; of the command tail is the phase (1, 2), which names the lines
; "mode.p1." and "mode.p2.":
;
;   version   INT 21h AX=3000h: AL.AH, and AX=3306h: BL.BH and DL, DH
;   video     the mode (40:49h), the rows (40:84h plus one), the columns,
;             the cursor's row and column (40:50h)
;   dir       the current drive and directory
;   windows   INT 2Fh AX=1600h's AX, AX=160Ah's AX, BX and CX (hexadecimal)
;   screen.NN every row of the text screen up to the cursor's row, as it
;             was when the program started (blanks at the end left out)
;   env       every string of the environment
bits 16
org 0x100

start:
    mov al, [0x82]
    mov [phase], al
    ; COM1 and the file: either may be missing.
    mov dx, com_name
    mov ax, 0x3d01
    int 0x21
    jnc .com
    mov ax, 0xffff
.com:
    mov [com], ax
    mov dx, out_name
    mov ax, 0x3d01
    int 0x21
    jnc .opened
    mov dx, out_name
    xor cx, cx
    mov ah, 0x3c
    int 0x21
    jnc .opened
    mov ax, 0xffff
.opened:
    mov [file], ax
    cmp ax, 0xffff
    je .versions
    mov bx, ax
    xor cx, cx
    xor dx, dx
    mov ax, 0x4202
    int 0x21

    ; version
.versions:
    call head
    mov si, name_version
    call copy
    mov ax, 0x3000
    int 0x21
    push ax
    xor ah, ah
    call decimal
    mov al, '.'
    stosb
    pop ax
    mov al, ah
    xor ah, ah
    call decimal
    mov al, ' '
    stosb
    mov ax, 0x3306
    xor bx, bx
    xor dx, dx
    int 0x21
    push dx
    push bx
    xor ah, ah
    mov al, bl
    call decimal
    mov al, '.'
    stosb
    pop bx
    xor ah, ah
    mov al, bh
    call decimal
    mov al, ' '
    stosb
    pop dx
    push dx
    xor ah, ah
    mov al, dl
    call decimal
    mov al, ' '
    stosb
    pop dx
    xor ah, ah
    mov al, dh
    call hex
    call line

    ; video
    call head
    mov si, name_video
    call copy
    push es
    mov ax, 0x40
    mov es, ax
    mov al, [es:0x49]
    mov [mode], al
    mov al, [es:0x84]
    mov [rows], al
    mov ax, [es:0x4a]
    mov [cols], ax
    mov ax, [es:0x50]
    mov [cursor], ax
    pop es
    xor ah, ah
    mov al, [mode]
    call decimal
    mov al, ' '
    stosb
    xor ah, ah
    mov al, [rows]
    inc ax
    call decimal
    mov al, 'x'
    stosb
    mov ax, [cols]
    call decimal
    mov al, ' '
    stosb
    xor ah, ah
    mov al, [cursor + 1]
    call decimal
    mov al, ','
    stosb
    xor ah, ah
    mov al, [cursor]
    call decimal
    call line

    ; windows
    call head
    mov si, name_windows
    call copy
    mov ax, 0x1600
    int 0x2f
    call word_hex
    mov al, ' '
    stosb
    xor bx, bx
    xor cx, cx
    mov ax, 0x160a
    int 0x2f
    push cx
    push bx
    call word_hex
    mov al, ' '
    stosb
    pop ax
    call word_hex
    mov al, ' '
    stosb
    pop ax
    call word_hex
    call line

    ; dir
    call head
    mov si, name_dir
    call copy
    mov ah, 0x19
    int 0x21
    add al, 'A'
    stosb
    mov ax, '\:'
    xchg al, ah
    stosw
    mov si, di
    xor dl, dl
    mov ah, 0x47
    int 0x21
    mov di, si
.dir_end:
    cmp byte [di], 0
    je .dir_done
    inc di
    jmp .dir_end
.dir_done:
    call line

    ; screen.NN, rows 0 to the cursor's row
    xor bx, bx
.screen_row:
    xor ah, ah
    mov al, [cursor + 1]
    cmp bx, ax
    ja .screen_done
    cmp bx, 60
    jae .screen_done
    push bx
    call head
    mov si, name_screen
    call copy
    pop bx
    push bx
    mov ax, bx
    mov cl, 10
    div cl
    add ax, '00'
    stosw
    mov al, '='
    stosb
    ; the row's characters from B800:row*cols*2
    mov ax, [cols]
    mul bx
    shl ax, 1
    mov si, ax
    mov cx, [cols]
    mov dx, di                      ; where the row's text begins
    push ds
    mov ax, 0xb800
    mov ds, ax
.cell:
    lodsw
    stosb
    loop .cell
    pop ds
.trim:
    cmp di, dx
    je .trimmed
    cmp byte [di - 1], ' '
    jne .trimmed
    dec di
    jmp .trim
.trimmed:
    call line
    pop bx
    inc bx
    jmp .screen_row
.screen_done:

    ; env
    push es
    mov ax, [0x2c]
    mov [env], ax
    pop es
    xor si, si
.env_string:
    push ds
    mov ds, [env]
    cmp byte [si], 0
    pop ds
    je .env_done
    push si
    call head
    mov si, name_env
    call copy
    pop si
    push ds
    mov ds, [cs:env]
.env_char:
    lodsb
    or al, al
    jz .env_end
    stosb
    jmp .env_char
.env_end:
    pop ds
    push si
    call line
    pop si
    jmp .env_string
.env_done:
    mov bx, [file]
    cmp bx, 0xffff
    je .exit
    mov ah, 0x3e
    int 0x21
.exit:
    mov ax, 0x4c00
    int 0x21

; "mode.pN." at the start of the buffer.
head:
    mov di, buffer
    mov si, name_head
    call copy
    mov al, [phase]
    stosb
    mov al, '.'
    stosb
    ret

; The buffer to its end at DI, with CR LF, to COM1 and the file.
line:
    mov ax, 0x0a0d
    stosw
    mov cx, di
    sub cx, buffer
    mov dx, buffer
    mov bx, [com]
    cmp bx, 0xffff
    je .file
    push cx
    mov ah, 0x40
    int 0x21
    pop cx
.file:
    mov bx, [file]
    cmp bx, 0xffff
    je .done
    mov dx, buffer
    mov ah, 0x40
    int 0x21
.done:
    ret

; Copies the text at SI (ending in 0) to DI.
copy:
    lodsb
    or al, al
    jz .done
    stosb
    jmp copy
.done:
    ret

; AX as a decimal number at DI.
decimal:
    mov bx, 10
    xor cx, cx
.divide:
    xor dx, dx
    div bx
    push dx
    inc cx
    or ax, ax
    jnz .divide
.digit:
    pop ax
    add al, '0'
    stosb
    loop .digit
    ret

; AX as four hexadecimal digits at DI.
word_hex:
    push ax
    mov al, ah
    call hex
    pop ax
    jmp hex

; AL as two hexadecimal digits at DI.
hex:
    push ax
    shr al, 4
    call .nibble
    pop ax
    and al, 15
.nibble:
    add al, '0'
    cmp al, '9'
    jbe .put
    add al, 7
.put:
    stosb
    ret

com_name db 'COM1', 0
out_name db 'C:\MEAS\DOSMODE.OUT', 0
name_head db 'mode.p', 0
name_version db 'version=', 0
name_video db 'video=', 0
name_dir db 'dir=', 0
name_windows db 'windows=', 0
name_screen db 'screen.', 0
name_env db 'env=', 0
phase db '0'
mode db 0
rows db 0
cols dw 0
cursor dw 0
com dw 0xffff
file dw 0xffff
env dw 0
buffer:
