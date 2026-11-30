; SPDX-License-Identifier: GPL-2.0-or-later
; GrayString (USER.185) and DrawState (USER.449) of a 16-bit program with an
; output procedure: USER calls the procedure, Pascal, with the program's own
; lData.
;
; GrayString(hdc, 0, gray, 12345678h, 5, 10, 10, 30, 12)
; DrawState(hdc, 0, state, 9ABC0DEFh, 7, 10, 10, 30, 12, DST_COMPLEX)
; DrawState(..., DST_COMPLEX | DSS_DISABLED)
;
; C:\DS16OUT.TXT holds 32 bytes: for GrayString the answer, the call count,
; the lData and nCount the procedure got; for each DrawState the answer, the
; call count, lData, wData, cx and cy. tools/test_win16_draw_state_host.py; the
; New Executable is made as for tools/layer_win16_fixture.asm.
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        push di                         ; the instance
        API 2, 5                        ; InitApp
        push word 0
        API 2, 66                       ; GetDC(0)
        mov [hdc], ax
        ; GrayString(hdc, 0, gray, 12345678h, 5, 10, 10, 30, 12)
        push word [hdc]
        push word 0
        push cs
        push word gray
        push word 1234h
        push word 5678h
        push word 5
        push word 10
        push word 10
        push word 30
        push word 12
        API 2, 185
        mov [out_gray], ax
        ; DrawState(hdc, 0, state, 9ABC0DEFh, 7, 10, 10, 30, 12, flags)
        mov word [slot], out_state
        push word [hdc]
        push word 0
        push cs
        push word state
        push word 9abch
        push word 0defh
        push word 7
        push word 10
        push word 10
        push word 30
        push word 12
        push word 0                     ; DST_COMPLEX
        API 2, 449
        mov [out_state], ax
        mov word [slot], out_disabled
        push word [hdc]
        push word 0
        push cs
        push word state
        push word 9abch
        push word 0defh
        push word 7
        push word 10
        push word 10
        push word 30
        push word 12
        push word 20h                   ; DST_COMPLEX | DSS_DISABLED
        API 2, 449
        mov [out_disabled], ax
        push word 0
        push word [hdc]
        API 2, 68                       ; ReleaseDC
        push ds
        push word fout
        push word 0
        API 1, 83                       ; _lcreat
        mov si, ax
        push si
        push ds
        push word out_gray
        push word 32
        API 1, 86                       ; _lwrite
        push si
        API 1, 81                       ; _lclose
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; BOOL FAR PASCAL gray(HDC, DWORD lpData, int nCount): the stack is the
; program's, DGROUP.
gray:
        push bp
        mov bp, sp
        push ds
        push ss
        pop ds
        inc word [out_gray + 2]
        mov ax, [bp + 8]
        mov [out_gray + 4], ax
        mov ax, [bp + 10]
        mov [out_gray + 6], ax
        mov ax, [bp + 6]
        mov [out_gray + 8], ax
        mov ax, 1
        pop ds
        pop bp
        retf 8

; BOOL FAR PASCAL state(HDC, LPARAM lData, WPARAM wData, int cx, int cy)
state:
        push bp
        mov bp, sp
        push ds
        push bx
        push ss
        pop ds
        mov bx, [slot]
        inc word [bx + 2]
        mov ax, [bp + 12]
        mov [bx + 4], ax
        mov ax, [bp + 14]
        mov [bx + 6], ax
        mov ax, [bp + 10]
        mov [bx + 8], ax
        mov ax, [bp + 8]
        mov [bx + 10], ax
        mov ax, [bp + 6]
        mov [bx + 12], ax
        mov ax, 1
        pop bx
        pop ds
        pop bp
        retf 12
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
fout    db 'C:\DS16OUT.TXT', 0
hdc     dw 0
slot    dw 0
out_gray     times 10 db 0              ; answer, calls, lData, nCount
out_state    times 14 db 0              ; answer, calls, lData, wData, cx, cy
out_disabled times 8 db 0               ; answer, calls, lData (the rest past 32)
        times 64 db 0
data_end:

section fix
fix_end:
