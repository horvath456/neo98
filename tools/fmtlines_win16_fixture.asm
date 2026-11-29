; SPDX-License-Identifier: GPL-2.0-or-later
; EM_FMTLINES of a 16-bit program's edit (WM_USER+24, 418h), part of
; tools/test_fmtlines_host.py next to tools/fmtlines_fixture.c.
;
; A multi-line edit 100 pixels wide with WS_BORDER (a popup, so the program
; needs no window of its own) gets the text tools/fmtlines_fixture.c gives
; its edit, then EM_FMTLINES(TRUE) and EM_FMTLINES(FALSE). After each the
; program keeps the answer, GetWindowTextLength, EM_GETLINECOUNT
; (WM_USER+10), EM_LINEINDEX(1) (WM_USER+11) and GetWindowText (64 bytes).
;
; C:\FMTL16.TXT holds the two records, each four words and the text; the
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

; The record at %1: the answer in AX is stored by the caller; then the
; length, the lines, the start of line 1 and the text.
%macro STATE 1
        push word [edit]
        API 2, 38                       ; GetWindowTextLength
        mov [%1 + 2], ax
        push word [edit]
        push word 40ah                  ; EM_GETLINECOUNT
        push word 0
        push word 0
        push word 0
        API 2, 111                      ; SendMessage
        mov [%1 + 4], ax
        push word [edit]
        push word 40bh                  ; EM_LINEINDEX
        push word 1
        push word 0
        push word 0
        API 2, 111
        mov [%1 + 6], ax
        push word [edit]
        push ds
        push word %1 + 8
        push word 64
        API 2, 36                       ; GetWindowText
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        push ds
        push word klass
        push ds
        push word empty
        push word 9080h                 ; WS_POPUP | WS_VISIBLE | WS_BORDER
        push word 0044h                 ; ES_MULTILINE | ES_AUTOVSCROLL
        push word 10
        push word 10
        push word 100
        push word 150
        push word 0                     ; no parent
        push word 0                     ; no menu
        push word [instance]
        push word 0
        push word 0
        API 2, 41                       ; CreateWindow
        mov [edit], ax
        push ax
        push ds
        push word text
        API 2, 37                       ; SetWindowText
        push word [edit]
        push word 418h                  ; EM_FMTLINES
        push word 1
        push word 0
        push word 0
        API 2, 111                      ; SendMessage
        mov [on], ax
        STATE on
        push word [edit]
        push word 418h
        push word 0
        push word 0
        push word 0
        API 2, 111
        mov [off], ax
        STATE off
        push ds
        push word fout
        push word 0
        API 1, 83                       ; _lcreat
        mov [file], ax
        push ax
        push ds
        push word on
        push word records_end - on
        API 1, 86                       ; _lwrite
        push word [file]
        API 1, 81                       ; _lclose
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
klass   db 'EDIT', 0
empty   db 0
fout    db 'C:\FMTL16.TXT', 0
text    db 'one two three four five six', 13, 10, 'seven eight', 0
instance dw 0
edit    dw 0
file    dw 0
on      times 8 + 64 db 0
off     times 8 + 64 db 0
records_end:
        times 512 db 0
data_end:

section fix
fix_end:
