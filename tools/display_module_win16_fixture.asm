; SPDX-License-Identifier: GPL-2.0-or-later
; The file of the DISPLAY module, as a 16-bit program asks for it:
; GetModuleHandle("DISPLAY") (KERNEL.47) and GetModuleFileName (KERNEL.49).
; Display_SetMode of SETUPX compares that file with the driver the
; registry names for the display adapter.
;
; C:\DISPMOD.TXT holds the name GetModuleFileName wrote, 80 bytes.
; tools/test_display_change_host.py; the New Executable is made as for
; tools/layer_win16_fixture.asm.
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
        push ds
        push word display
        API 1, 47                       ; GetModuleHandle
        push ax
        push ds
        push word file
        push word 80
        API 1, 49                       ; GetModuleFileName
        push ds
        push word fout
        push word 0
        API 1, 83                       ; _lcreat
        mov si, ax
        push si
        push ds
        push word file
        push word 80
        API 1, 86                       ; _lwrite
        push si
        API 1, 81                       ; _lclose
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
display  db 'DISPLAY', 0
fout     db 'C:\DISPMOD.TXT', 0
file     times 80 db 0
         times 64 db 0
data_end:

section fix
fix_end:
