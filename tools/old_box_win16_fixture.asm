; SPDX-License-Identifier: GPL-2.0-or-later
; Copyright (C) 2026 Andreas Horvath
; A program for Windows 3.10 that shows one message box with an icon and
; ends when it is answered. tools/test_old_program_box_host.py.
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
        push di
        API 2, 5                        ; InitApp
        push word 0
        push ds
        push word text
        push ds
        push word title
        push word 0x30                  ; MB_OK | MB_ICONEXCLAMATION
        API 2, 1                        ; MessageBox
        mov ax, 0x4c00
        API 1, 102                      ; DOS3Call
code_end:

section data
data_start:
        times 16 db 0                   ; the task's instance data
title   db 'OldBox', 0
text    db 'The first line of a text that is long enough.', 10, 10
        db 'And one more of them, wide enough to be measured.', 0
data_end:
section fix
fix_end:
