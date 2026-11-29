; SPDX-License-Identifier: GPL-2.0-or-later
; A 16-bit program's windows of CW_USEDEFAULT and COMMCTRL's CreateMappedBitmap
; with CMB_MASKED (tools/test_win16_default_window_host.py).
;
; Writes C:\MEAS\W16.TXT:
;   env=NAME=value      every string of GetDOSEnvironment's block
;   screen=W,H work=L,T,R,B
;   win.N=L,T,R,B zoomed=Z visible=V     CreateWindow of class "STATIC"
;                       with CW_USEDEFAULT (8000h) in the cases below, the
;                       window's place and size; destroyed after each
;   masked WxH ... / maskedleft / maskedright   COMMCTRL's
;                       CreateMappedBitmap(PIFMGR, 100, CMB_MASKED, NULL, 0):
;                       its size and the colours of both halves
;   end
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

; A far call the loader fills in: module 1 is KERNEL, 2 is USER, 3 is GDI,
; 4 is COMMCTRL.
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        push ds
        push word outname
        push word 0
        API 1, 83                       ; _lcreat
        mov [outfile], ax

        ; The environment.
        API 1, 131                      ; GetDOSEnvironment
        mov [env], ax
        mov [env + 2], dx
.envline:
        les si, [env]
        cmp byte [es:si], 0
        je .envdone
        push es
        push si
        push ds
        push word f_env
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 12
        mov si, line
        call put
        les di, [env]
        mov cx, 0ffffh
        xor al, al
        cld
        repne scasb
        mov [env], di
        jmp .envline
.envdone:

        ; The screen and the work area.
        push word 48                    ; SPI_GETWORKAREA
        push word 0
        push ds
        push word work
        push word 0
        API 2, 483                      ; SystemParametersInfo
        push word [work + 6]
        push word [work + 4]
        push word [work + 2]
        push word [work]
        push word 1                     ; SM_CYSCREEN
        API 2, 179                      ; GetSystemMetrics
        push ax
        push word 0                     ; SM_CXSCREEN
        API 2, 179
        push ax
        push ds
        push word f_screen
        push ds
        push word line
        API 2, 420
        add sp, 20
        mov si, line
        call put

        ; The windows: style (dword), x, y, cx, cy for each case.
        mov si, cases
.case:  cmp word [si], 0ffffh
        je .cases_done
        mov [case_at], si
        push ds
        push word class_name
        push ds
        push word title
        push dword [si]                 ; style
        push word [si + 4]              ; x
        push word [si + 6]              ; y
        push word [si + 8]              ; cx
        push word [si + 10]             ; cy
        push word 0                     ; parent
        push word 0                     ; menu
        push word [instance]
        push dword 0
        API 2, 41                       ; CreateWindow
        mov [window], ax
        push ax
        push ds
        push word rect
        API 2, 32                       ; GetWindowRect
        push word [window]
        API 2, 49                       ; IsWindowVisible
        push ax
        push word [window]
        API 2, 272                      ; IsZoomed
        push ax
        push word [rect + 6]
        push word [rect + 4]
        push word [rect + 2]
        push word [rect]
        inc word [number]
        push word [number]
        push ds
        push word f_window
        push ds
        push word line
        API 2, 420
        add sp, 22
        mov si, line
        call put
        push word [window]
        API 2, 53                       ; DestroyWindow
        mov si, [case_at]
        add si, 12
        jmp .case
.cases_done:

        ; CreateMappedBitmap with CMB_MASKED.
        push ds
        push word pifmgr
        API 1, 95                       ; LoadLibrary
        mov [library], ax
        cmp ax, 32
        jb .vxd
        push ax
        push word 100
        push word 2                     ; CMB_MASKED
        push dword 0
        push word 0
        API 4, 8                        ; CreateMappedBitmap
        mov [bitmap], ax
        mov word [column_from], 0
        mov word [column_to], 7fffh
        mov bx, l_masked
        call census
        mov ax, [bm + 2]
        shr ax, 1
        mov [column_to], ax
        mov bx, l_left
        call census
        mov ax, [column_to]
        mov [column_from], ax
        mov word [column_to], 7fffh
        mov bx, l_right
        call census
        cmp word [bitmap], 0
        je .vxd
        push word [bitmap]
        API 3, 69                       ; DeleteObject

        ; Function 107h of the SHELL VxD.
.vxd:   jmp .end
        xor di, di
        mov es, di
        mov bx, 17h
        mov ax, 1684h
        int 2Fh
        mov [entry], di
        mov [entry + 2], es
        mov ax, di
        mov bx, es
        or ax, bx
        jz .end
        mov si, devices
.device:
        movzx eax, word [si]
        cmp ax, 0fffeh
        je .end
        mov [device], ax
        mov [device_at], si
        xor ebx, ebx
        xor ecx, ecx
        mov edx, 107h
        push ds
        call far [entry]
        pop ds
        pushf
        pop word [flags]
        and word [flags], 1
        mov [r_eax], eax
        mov [r_edx], edx
        push dword [r_edx]
        push dword [r_eax]
        push word [flags]
        push word [device]
        push ds
        push word f_vxd
        push ds
        push word line
        API 2, 420
        add sp, 20
        mov si, line
        call put
        mov si, [device_at]
        add si, 2
        jmp .device

.end:   mov si, s_end
        call put
        push word [outfile]
        API 1, 81                       ; _lclose
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; census: the colours of the columns [column_from], [to) of [bitmap], a line behind
; the label at ds:bx.
census: mov [label], bx
        push ds
        pop es
        mov di, counts
        mov cx, 8
        xor ax, ax
        rep stosw
        mov word [bm + 2], 0
        mov word [bm + 4], 0
        cmp word [bitmap], 0
        je .line
        push word [bitmap]
        push word 14
        push ds
        push word bm
        API 3, 82                       ; GetObject
        push word 0
        API 3, 52                       ; CreateCompatibleDC
        mov [dc], ax
        push ax
        push word [bitmap]
        API 3, 45                       ; SelectObject
        mov [old], ax
        mov word [y], 0
.row:   mov ax, [y]
        cmp ax, [bm + 4]
        jge .rows
        mov ax, [column_from]
        mov [x], ax
.col:   mov ax, [x]
        cmp ax, [bm + 2]
        jge .next
        cmp ax, [column_to]
        jge .next
        push word [dc]
        push word [x]
        push word [y]
        API 3, 83                       ; GetPixel
        and dx, 0ffh
        mov si, colours
        xor bx, bx
.find:  cmp bx, 7
        je .count
        cmp ax, [si]
        jne .other
        cmp dx, [si + 2]
        je .count
.other: add si, 4
        inc bx
        jmp .find
.count: shl bx, 1
        inc word [counts + bx]
        inc word [x]
        jmp .col
.next:  inc word [y]
        jmp .row
.rows:  push word [dc]
        push word [old]
        API 3, 45                       ; SelectObject
        push word [dc]
        API 3, 68                       ; DeleteDC
.line:  mov si, counts + 14
        mov cx, 8
.push:  push word [si]
        sub si, 2
        loop .push
        push word [bm + 4]
        push word [bm + 2]
        push ds
        push word [label]
        push ds
        push word f_census
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 32
        mov si, line
        call put
        ret

; put: the zero-ended text at ds:si into the file.
put:    push ds
        push si
        API 1, 90                       ; lstrlen
        push word [outfile]
        push ds
        push si
        push ax
        API 1, 86                       ; _lwrite
        ret
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
outfile  dw 0
instance dw 0
env      dw 0, 0
window   dw 0
number   dw 0
case_at  dw 0
entry    dw 0, 0
device   dw 0
device_at dw 0
flags    dw 0
r_eax    dd 0
r_edx    dd 0
library  dw 0
bitmap   dw 0
column_from dw 0
column_to dw 0
label    dw 0
dc       dw 0
old      dw 0
x        dw 0
y        dw 0
counts   times 8 dw 0
bm       times 8 dw 0
rect     times 4 dw 0
work     times 4 dw 0
outname  db 'C:\MEAS\W16.TXT', 0
class_name db 'STATIC', 0
title    db 'W16', 0
pifmgr   db 'PIFMGR.DLL', 0
f_env    db 'env=%s', 13, 10, 0
f_screen db 'screen=%d,%d work=%d,%d,%d,%d', 13, 10, 0
f_window db 'win.%d=%d,%d,%d,%d zoomed=%d visible=%d', 13, 10, 0
f_census db '%s %dx%d black %u grey %u light %u white %u blue %u magenta %u navy %u other %u', 13, 10, 0
f_vxd    db 'vxd107.%04x=carry %u eax %08lx edx %08lx', 13, 10, 0
s_end    db 'end', 13, 10, 0
l_masked db 'masked', 0
l_left   db 'maskedleft', 0
l_right  db 'maskedright', 0
colours  dd 000000h, 808080h, 0c0c0c0h, 0ffffffh, 0ff0000h, 0ff00ffh, 800000h
; style, x, y, cx, cy
cases    dd 00cf0000h
         dw 8000h, 0, 8000h, 0          ; 1 all default
         dd 00cf0000h
         dw 8000h, 0, 8000h, 0          ; 2 the next step
         dd 00cf0000h
         dw 8000h, 0, 300, 200          ; 3 default place, own size
         dd 00cf0000h
         dw 100, 100, 8000h, 0          ; 4 own place, default size
         dd 80c00000h
         dw 8000h, 8000h, 8000h, 8000h  ; 5 a pop-up with a caption
         dd 00cf0000h
         dw 8000h, 8000h, 8000h, 8000h  ; 6 every field default
         dd 00cf0000h
         dw 100, 8000h, 300, 8000h      ; 7 default y and cy only
         dd 10cf0000h
         dw 8000h, 3, 8000h, 0          ; 8 visible, y = SW_SHOWMAXIMIZED
         dd 10cf0000h
         dw 8000h, 0, 8000h, 0          ; 9 visible, y = 0
         dd 10cf0000h
         dw 8000h, 8000h, 300, 200      ; 10 visible, default y, own size
         dw 0ffffh
devices  dw 0ch, 0dh, 17h, 1, 0ah, 0eh, 26h, 0, 0fffeh
line     times 1100 db 0
         times 512 db 0
data_end:

section fix
fix_end:
