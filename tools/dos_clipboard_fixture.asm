; SPDX-License-Identifier: GPL-2.0-or-later
; The clipboard of WINOLDAP as a DOS program uses it, INT 2Fh AX=1700h to
; 170Ah (tools/dos_clipboard_fixture.c, tools/test_dos_clipboard_host.py).
; The first letter of the command tail says what it does:
;
;   R  reads: the version (1700h); open (1701h); the sizes (1704h) of
;      CF_TEXT, CF_OEMTEXT, CF_BITMAP and of format 300h; the data (1705h)
;      of CF_TEXT and CF_OEMTEXT; a second open; close (1708h) twice; a
;      size and the data without the clipboard open; compact (1709h);
;      device capabilities (170Ah) 2, 8, 10, 12, 14 and 24
;   O  opens, empties (1702h), sets CF_OEMTEXT (1703h) to OEM_TEXT, closes
;   A  the same with CF_TEXT and ANSI_TEXT
;   B  CF_TEXT and then CF_OEMTEXT, each its own text, in one open
;   N  sets CF_OEMTEXT without opening the clipboard first
;   E  opens, empties, closes
;
; C:\CLIP.OUT gets a line "name=AX" or "name=DX:AX" (hexadecimal) for every
; call, and for data the bytes ("name.data=" two hex digits a byte, at most
; 64). It is written as CLIP.TMP and renamed.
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
    mov di, report
    cmp al, 'R'
    je reads
    cmp al, 'O'
    je set_oem
    cmp al, 'A'
    je set_ansi
    cmp al, 'B'
    je set_both
    cmp al, 'N'
    je set_closed
    cmp al, 'E'
    je empty_only
    jmp write

; ---------------------------------------------------------------- R
reads:
    mov ax, 0x1700
    int 0x2f
    mov si, n_version
    call line_ax
    mov ax, 0x1701
    int 0x2f
    mov si, n_open
    call line_ax
    mov dx, 1
    mov si, n_size_text
    call size_of
    mov dx, 7
    mov si, n_size_oem
    call size_of
    mov dx, 2
    mov si, n_size_bitmap
    call size_of
    mov dx, 0x300
    mov si, n_size_other
    call size_of
    mov dx, 1
    mov si, n_data_text
    call data_of
    mov dx, 7
    mov si, n_data_oem
    call data_of
    mov ax, 0x1701
    int 0x2f
    mov si, n_open_again
    call line_ax
    mov ax, 0x1708
    int 0x2f
    mov si, n_close
    call line_ax
    mov ax, 0x1708
    int 0x2f
    mov si, n_close_again
    call line_ax
    mov dx, 1
    mov si, n_size_closed
    call size_of
    mov dx, 1
    mov si, n_data_closed
    call data_of
    mov si, 0
    mov cx, 0x1000
    mov ax, 0x1709
    int 0x2f
    mov si, n_compact
    call line_dx_ax
    mov bp, caps
.caps:
    mov dx, [bp]
    or dx, dx
    jz write
    mov ax, 0x170a
    int 0x2f
    push ax
    mov si, n_caps
    call copy
    mov ax, [bp]
    call hex_word
    mov al, '='
    stosb
    pop ax
    call hex_word
    call newline
    add bp, 2
    jmp .caps

; ---------------------------------------------------------------- O, A, B
set_oem:
    call open_empty
    mov dx, 7
    mov bx, oem_text
    mov cx, oem_text_end - oem_text
    mov si, n_set_oem
    call set_data
    call close
    jmp write

set_ansi:
    call open_empty
    mov dx, 1
    mov bx, ansi_text
    mov cx, ansi_text_end - ansi_text
    mov si, n_set_text
    call set_data
    call close
    jmp write

set_both:
    call open_empty
    mov dx, 1
    mov bx, ansi_text
    mov cx, ansi_text_end - ansi_text
    mov si, n_set_text
    call set_data
    mov dx, 7
    mov bx, oem_text
    mov cx, oem_text_end - oem_text
    mov si, n_set_oem
    call set_data
    call close
    jmp write

set_closed:
    mov dx, 7
    mov bx, oem_text
    mov cx, oem_text_end - oem_text
    mov si, n_set_oem
    call set_data
    jmp write

empty_only:
    call open_empty
    call close
    jmp write

open_empty:
    mov ax, 0x1701
    int 0x2f
    mov si, n_open
    call line_ax
    mov ax, 0x1702
    int 0x2f
    mov si, n_empty
    call line_ax
    ret

close:
    mov ax, 0x1708
    int 0x2f
    mov si, n_close
    call line_ax
    ret

; 1703h: format DX, the CX bytes at DS:BX; the line named SI.
set_data:
    push si
    push ds
    pop es
    xor si, si
    mov ax, 0x1703
    int 0x2f
    push ds
    pop es
    pop si
    call line_ax
    ret

; 1704h of format DX, the line named SI.
size_of:
    mov ax, 0x1704
    int 0x2f
    call line_dx_ax
    ret

; 1705h of format DX into the data buffer, the line named SI, then the
; first 64 bytes.
data_of:
    push si
    push dx
    ; the buffer cleared, so that what was not written shows
    push di
    mov di, data
    mov cx, 256
    mov al, 0xee
    rep stosb
    pop di
    pop dx
    push ds
    pop es
    mov bx, data
    mov ax, 0x1705
    int 0x2f
    push ds
    pop es
    pop si
    push si
    call line_ax
    pop si
    call copy
    mov si, n_data
    call copy
    mov si, data
    mov cx, 64
.byte:
    lodsb
    call hex_byte
    loop .byte
    call newline
    ret

; "name=AX", the name at SI.
line_ax:
    push ax
    call copy
    mov al, '='
    stosb
    pop ax
    call hex_word
    call newline
    ret

; "name=DX:AX", the name at SI.
line_dx_ax:
    push ax
    push dx
    call copy
    mov al, '='
    stosb
    pop ax
    call hex_word
    mov al, ':'
    stosb
    pop ax
    call hex_word
    call newline
    ret

; Copies the text at SI (ending in 0) to DI.
copy:
    push ax
.next:
    lodsb
    or al, al
    jz .done
    stosb
    jmp .next
.done:
    pop ax
    ret

newline:
    push ax
    mov ax, 0x0a0d
    stosw
    pop ax
    ret

hex_word:
    push ax
    mov al, ah
    call hex_byte
    pop ax
hex_byte:
    push ax
    shr al, 4
    call hex_digit
    pop ax
    push ax
    and al, 15
    call hex_digit
    pop ax
    ret
hex_digit:
    add al, '0'
    cmp al, '9'
    jbe .store
    add al, 'a' - '9' - 1
.store:
    stosb
    ret

write:
    mov dx, clip_tmp
    mov ah, 0x3c
    xor cx, cx
    int 0x21
    jc exit
    mov bx, ax
    mov dx, report
    mov cx, di
    sub cx, report
    mov ah, 0x40
    int 0x21
    mov ah, 0x3e
    int 0x21
    mov dx, clip_out
    mov ah, 0x41
    int 0x21
    mov dx, clip_tmp
    mov di, clip_out
    mov ah, 0x56
    int 0x21
exit:
    mov ax, 0x4c00
    int 0x21

clip_out db 'C:\CLIP.OUT', 0
clip_tmp db 'C:\CLIP.TMP', 0
; "DOS " and the OEM letters of a, o and u with diaeresis and sharp s, a
; box line, a line end, the end.
oem_text db 'DOS ', 0x84, 0x94, 0x81, 0xe1, ' ', 0xc4, 0xcd, 13, 10, 0
oem_text_end:
; "Ansi " and the ANSI letters of the same, a section sign, the end.
ansi_text db 'Ansi ', 0xe4, 0xf6, 0xfc, 0xdf, ' ', 0xa7, 0
ansi_text_end:
caps dw 2, 8, 10, 12, 14, 24, 0
n_version db 'version', 0
n_open db 'open', 0
n_open_again db 'open.again', 0
n_close db 'close', 0
n_close_again db 'close.again', 0
n_empty db 'empty', 0
n_size_text db 'size.text', 0
n_size_oem db 'size.oem', 0
n_size_bitmap db 'size.bitmap', 0
n_size_other db 'size.300', 0
n_size_closed db 'size.closed', 0
n_data_text db 'data.text', 0
n_data_oem db 'data.oem', 0
n_data_closed db 'data.closed', 0
n_data db '.data=', 0
n_set_oem db 'set.oem', 0
n_set_text db 'set.text', 0
n_compact db 'compact', 0
n_caps db 'caps.', 0
mode db 0
report:
    times 2048 db 0
data:
    times 256 db 0
