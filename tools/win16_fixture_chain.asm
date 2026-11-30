; SPDX-License-Identifier: GPL-2.0-or-later
; The 16-bit fixtures of one measuring boot of Windows 98 SE under QEMU, one
; after the other (started from run= of WIN.INI as C:\MEAS\CHAIN16.EXE,
; COM1 the serial port QEMU writes into a file): GDIENT16, CCTL16 and
; MMSYS16 from C:\MEAS, each started with WinExec and waited for until its
; module is gone, at most two minutes, so that one that faults leaves the
; others their turn (they open COM1 for each line). Then MEASURE_DONE on
; COM1.
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:
section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack

; KERNEL 1, USER 2
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro
%macro CALLM 2-*
%rotate 2
%rep %0 - 2
        push %1
%rotate 1
%endrep
        API %1, %2
%endmacro
%macro K 1-*
        CALLM 1, %{1:-1}
%endmacro
%macro U 1-*
        CALLM 2, %{1:-1}
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        push di
        API 2, 5                        ; InitApp
        mov si, programs
.next:  cmp byte [si], 0
        je .done
        mov [path], si
.skip:  lodsb
        or al, al
        jnz .skip
        mov [module], si
.skip2: lodsb
        or al, al
        jnz .skip2
        push si
        K 166, ds, word [path], word 1  ; WinExec
        cmp ax, 32
        jb .gone
        U 13                            ; GetTickCount
        mov [start], ax
        mov [start + 2], dx
.wait:  U 109, ds, word msg, word 0, word 0, word 0, word 1   ; PeekMessage
        or ax, ax
        jz .yield
        U 114, ds, word msg             ; DispatchMessage
.yield: K 29                            ; Yield
        K 47, ds, word [module]         ; GetModuleHandle
        or ax, ax
        jz .gone
        U 13
        sub ax, [start]
        sbb dx, [start + 2]
        or dx, dx
        jnz .gone
        cmp ax, 60000
        jb .wait
        ; the second minute
        U 13
        mov [start], ax
        mov [start + 2], dx
.wait2: K 29
        U 109, ds, word msg, word 0, word 0, word 0, word 1
        K 47, ds, word [module]
        or ax, ax
        jz .gone
        U 13
        sub ax, [start]
        cmp ax, 60000
        jb .wait2
.gone:  pop si
        jmp .next
.done:  K 85, ds, word comname, word 1  ; _lopen(COM1, OF_WRITE)
        cmp ax, -1
        je .exit
        mov [com], ax
        K 86, ax, ds, word measured, word 14
        K 81, word [com]
.exit:  mov ax, 4c00h
        int 21h
code_end:

section data
com      dw 0
path     dw 0
module   dw 0
start    dd 0
msg      times 18 db 0
comname  db 'COM1', 0
measured db 'MEASURE_DONE', 13, 10
; the program and its module name, in pairs
programs db 'C:\MEAS\GDIENT16.EXE', 0, 'GDIENT16', 0
         db 'C:\MEAS\CCTL16.EXE', 0, 'CCTL16', 0
         db 'C:\MEAS\MMSYS16.EXE', 0, 'MMSYS16', 0
         db 0
data_end:

section fix
fix_end:
