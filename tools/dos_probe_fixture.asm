; SPDX-License-Identifier: GPL-2.0-or-later
; A DOS program for the measurements of the MS-DOS window
; (tools/dos_auto_font_fixture.c, tools/dos_pif_search_fixture.c,
; tools/dos_menu_keys_fixture.c, tools/dos_settings_effect_fixture.c). The
; first letter of the command tail says what it does:
;
;   G  the text screen white, then mode 13h white, then mode 12h white,
;      each until a key; C:\PROBE.OUT says which ("T", "13", "12")
;   W  a line of text, then it waits for "~"
;   S  writes down the BIOS shift flags whenever they change and every key
;      it reads (INT 16h AH=10h), until "~" or a minute without a key;
;      C:\SHIFT.OUT: "SHF1", the number of entries (word), then entries of
;      four bytes: 1, the flags of 40:17h, of 40:18h, 0 for a change of the
;      flags; 2, 0, ASCII code, scan code for a key
;   M  the memory it is given, into C:\MEMORY.OUT as text: INT 12h, the
;      largest block of INT 21h AH=48h, XMS (INT 2Fh AX=4300h and the
;      driver's function 08h), EMS (INT 67h AH=42h), DPMI (INT 2Fh
;      AX=1687h), the size of the environment; then it waits for "~"
;   R  the text screen it is given, into C:\ROWS.OUT as text: the rows and
;      columns of the BIOS (40:84h plus one, 40:4Ah), the height of a
;      character (40:85h), the video mode (40:49h), and INT 10h AX=1130h's
;      rows and height, INT 2Fh AX=1600h's AX and AX=160Ah's AX, BX and CX
;      (in decimal); then it waits for "~"
;
; Files are written as *.TMP and renamed, so whoever waits for one never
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
    cmp al, 'G'
    je graphics
    cmp al, 'S'
    je shift_log
    cmp al, 'M'
    je memory
    cmp al, 'R'
    je screen_rows
    jmp wait_line

; ---------------------------------------------------------------- G
graphics:
    ; The text screen: every cell a full block, bright white on black.
    mov ax, 0xb800
    mov es, ax
    xor di, di
    mov ax, 0x0fdb
    mov cx, 80 * 25
    rep stosw
    push ds
    pop es
    mov dx, text_mode
    mov cx, 1
    call state
    call key
    ; Mode 13h: 320 x 200 in colour 15, white in its first palette.
    mov ax, 0x0013
    int 0x10
    mov ax, 0xa000
    mov es, ax
    xor di, di
    mov ax, 0x0f0f
    mov cx, 32000
    rep stosw
    push ds
    pop es
    mov dx, mode_13
    mov cx, 2
    call state
    call key
    ; Mode 12h: 640 x 480 in 16 colours, every plane set: colour 15.
    mov ax, 0x0012
    int 0x10
    mov dx, 0x3c4
    mov ax, 0x0f02                  ; map mask: all planes
    out dx, ax
    mov ax, 0xa000
    mov es, ax
    xor di, di
    mov ax, 0xffff
    mov cx, 19200
    rep stosw
    push ds
    pop es
    mov dx, mode_12
    mov cx, 2
    call state
    call key
    mov ax, 0x0003
    int 0x10
    jmp exit

; C:\PROBE.OUT with the CX bytes at DX.
state:
    push cx
    push dx
    mov dx, probe_tmp
    mov ah, 0x3c
    xor cx, cx
    int 0x21
    pop dx
    pop cx
    jc .done
    mov bx, ax
    mov ah, 0x40
    int 0x21
    mov ah, 0x3e
    int 0x21
    mov dx, probe_out
    mov ah, 0x41
    int 0x21
    mov dx, probe_tmp
    mov di, probe_out
    mov ah, 0x56
    int 0x21
.done:
    ret

; A key, by INT 16h AH=00h.
key:
    mov ah, 0x00
    int 0x16
    ret

; ---------------------------------------------------------------- W
wait_line:
    mov dx, waiting
    mov ah, 0x09
    int 0x21
.again:
    call key
    cmp al, '~'
    jne .again
    jmp exit

; ---------------------------------------------------------------- S
shift_log:
    mov di, buffer
    mov byte [flags], 0xff
    call ticks
    mov [last], ax
.loop:
    push ds
    mov ax, 0x40
    mov ds, ax
    mov al, [0x17]
    mov ah, [0x18]
    pop ds
    cmp al, [flags]
    jne .changed
    cmp ah, [flags + 1]
    je .keys
.changed:
    mov [flags], ax
    mov byte [di], 1
    mov [di + 1], ax
    mov byte [di + 3], 0
    add di, 4
    inc word [entries]
.keys:
    mov ah, 0x11
    int 0x16
    jz .idle
    mov ah, 0x10
    int 0x16
    mov byte [di], 2
    mov byte [di + 1], 0
    mov [di + 2], ax
    add di, 4
    inc word [entries]
    push ax
    call ticks
    mov [last], ax
    pop ax
    cmp al, '~'
    je .write
    cmp di, buffer_end
    jae .write
    jmp .loop
.idle:
    mov ax, 0x1680                  ; give the time slice back
    int 0x2f
    call ticks
    sub ax, [last]
    cmp ax, 1092                    ; a minute without a key
    jb .loop
.write:
    mov dx, shift_tmp
    mov ah, 0x3c
    xor cx, cx
    int 0x21
    jc exit
    mov bx, ax
    mov dx, shift_head
    mov cx, 6
    mov ah, 0x40
    int 0x21
    mov dx, buffer
    mov cx, di
    sub cx, buffer
    mov ah, 0x40
    int 0x21
    mov ah, 0x3e
    int 0x21
    mov dx, shift_out
    mov ah, 0x41
    int 0x21
    mov dx, shift_tmp
    mov di, shift_out
    mov ah, 0x56
    int 0x21
    jmp exit

; The low word of the BIOS ticks.
ticks:
    push ds
    mov ax, 0x40
    mov ds, ax
    mov ax, [0x6c]
    pop ds
    ret

; ---------------------------------------------------------------- M
memory:
    mov di, buffer
    ; INT 12h: the conventional memory in KB.
    mov si, name_int12
    call copy
    int 0x12
    call decimal
    call newline
    ; The largest block DOS gives this program now, in paragraphs: a .COM
    ; owns all memory, so it keeps its 64 KB and gives back the rest first.
    mov bx, 0x1000
    mov ah, 0x4a
    int 0x21
    mov si, name_block
    call copy
    mov bx, 0xffff
    mov ah, 0x48
    int 0x21
    mov ax, bx
    call decimal
    call newline
    ; XMS: the driver, then the free memory it reports in KB.
    mov si, name_xms
    call copy
    mov ax, 0x4300
    int 0x2f
    cmp al, 0x80
    jne .no_xms
    mov ax, 0x4310
    int 0x2f
    mov [xms], bx
    mov [xms + 2], es
    push ds
    pop es
    mov ah, 0x08
    call far [xms]
    push dx
    call decimal                    ; the largest block
    mov al, ','
    stosb
    pop ax
    call decimal                    ; all of it
    jmp .xms_done
.no_xms:
    mov al, '-'
    stosb
.xms_done:
    call newline
    ; EMS: a driver whose device is EMMXXXX0, its pages of 16 KB.
    mov si, name_ems
    call copy
    mov dx, emm_name
    mov ax, 0x3d00
    int 0x21
    jc .no_ems
    mov bx, ax
    mov ah, 0x3e
    int 0x21
    mov ah, 0x42
    int 0x67
    or ah, ah
    jnz .no_ems
    push dx
    mov ax, bx
    call decimal                    ; free pages
    mov al, ','
    stosb
    pop ax
    call decimal                    ; all pages
    jmp .ems_done
.no_ems:
    mov al, '-'
    stosb
.ems_done:
    call newline
    ; DPMI: present when AX comes back 0 (with its entry in ES:DI).
    mov si, name_dpmi
    call copy
    push es
    push di
    mov ax, 0x1687
    int 0x2f
    pop di
    pop es
    or ax, ax
    mov al, '0'
    jnz .no_dpmi
    mov al, '1'
.no_dpmi:
    stosb
    call newline
    ; The environment: the size of its memory block, in bytes.
    mov si, name_env
    call copy
    mov ax, [0x2c]
    dec ax
    push es
    mov es, ax
    mov ax, [es:3]
    pop es
    mov cl, 4
    shl ax, cl
    call decimal
    call newline
    mov dx, memory_tmp
    mov ah, 0x3c
    xor cx, cx
    int 0x21
    jc .wait
    mov bx, ax
    mov dx, buffer
    mov cx, di
    sub cx, buffer
    mov ah, 0x40
    int 0x21
    mov ah, 0x3e
    int 0x21
    mov dx, memory_out
    mov ah, 0x41
    int 0x21
    mov dx, memory_tmp
    mov di, memory_out
    mov ah, 0x56
    int 0x21
.wait:
    jmp wait_line

; ---------------------------------------------------------------- R
screen_rows:
    ; The BIOS data first (ES is the buffer's segment for STOSB after).
    push es
    mov ax, 0x40
    mov es, ax
    mov al, [es:0x84]
    mov [bios_rows], al
    mov ax, [es:0x4a]
    mov [bios_cols], ax
    mov ax, [es:0x85]
    mov [bios_char], ax
    mov al, [es:0x49]
    mov [bios_mode], al
    pop es
    mov di, buffer
    mov si, name_rows
    call copy
    xor ah, ah
    mov al, [bios_rows]
    inc ax
    call decimal
    mov si, name_cols
    call copy
    mov ax, [bios_cols]
    call decimal
    mov si, name_char
    call copy
    mov ax, [bios_char]
    call decimal
    mov si, name_mode
    call copy
    xor ah, ah
    mov al, [bios_mode]
    call decimal
    mov si, name_font
    call copy
    push es
    push bp
    mov ax, 0x1130
    xor bx, bx
    xor dx, dx
    xor cx, cx
    int 0x10
    pop bp
    pop es
    push cx
    xor dh, dh
    inc dx
    mov ax, dx
    call decimal
    mov al, 'x'
    stosb
    pop ax
    call decimal
    mov si, name_enhanced
    call copy
    mov ax, 0x1600
    int 0x2f
    call decimal
    mov si, name_version
    call copy
    xor bx, bx
    xor cx, cx
    mov ax, 0x160a
    int 0x2f
    push cx
    push bx
    call decimal
    mov al, ' '
    stosb
    pop ax
    call decimal
    mov al, ' '
    stosb
    pop ax
    call decimal
    call newline
    mov dx, rows_tmp
    mov ah, 0x3c
    xor cx, cx
    int 0x21
    jc .wait
    mov bx, ax
    mov dx, buffer
    mov cx, di
    sub cx, buffer
    mov ah, 0x40
    int 0x21
    mov ah, 0x3e
    int 0x21
    mov dx, rows_out
    mov ah, 0x41
    int 0x21
    mov dx, rows_tmp
    mov di, rows_out
    mov ah, 0x56
    int 0x21
.wait:
    jmp wait_line

; Copies the text at SI (ending in 0) to DI.
copy:
    lodsb
    or al, al
    jz .done
    stosb
    jmp copy
.done:
    ret

newline:
    mov ax, 0x0a0d
    stosw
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

exit:
    mov ax, 0x4c00
    int 0x21

text_mode db 'T'
mode_13 db '13'
mode_12 db '12'
probe_out db 'C:\PROBE.OUT', 0
probe_tmp db 'C:\PROBE.TMP', 0
shift_out db 'C:\SHIFT.OUT', 0
shift_tmp db 'C:\SHIFT.TMP', 0
memory_out db 'C:\MEMORY.OUT', 0
memory_tmp db 'C:\MEMORY.TMP', 0
rows_out db 'C:\ROWS.OUT', 0
rows_tmp db 'C:\ROWS.TMP', 0
name_rows db 'rows ', 0
bios_rows db 0
bios_mode db 0
bios_cols dw 0
bios_char dw 0
name_cols db ' cols ', 0
name_char db ' char ', 0
name_mode db ' mode ', 0
name_font db ' font ', 0
name_enhanced db ' 1600 ', 0
name_version db ' 160a ', 0
emm_name db 'EMMXXXX0', 0
waiting db 'Waiting for a key', 13, 10, '$'
name_int12 db 'int12=', 0
name_block db 'block=', 0
name_xms db 'xms=', 0
name_ems db 'ems=', 0
name_dpmi db 'dpmi=', 0
name_env db 'environment=', 0
shift_head db 'SHF1'
entries dw 0
flags dw 0
last dw 0
xms dd 0
end_of_program:
buffer:
    times 4096 db 0
buffer_end:
