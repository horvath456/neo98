; SPDX-License-Identifier: GPL-2.0-or-later
; The number of items a list box of a 16-bit program holds
; (tools/test_listbox_limits_host.py).
;
; list16   LB_ADDSTRING of "x" into a list box until the answer is LB_ERR or
;          LB_ERRSPACE, at most 40000 times: how many went in, the answer
;          that ended it, LB_GETCOUNT; then LB_INSERTSTRING at the top, and
;          LB_ADDSTRING again after LB_DELETESTRING of one item
;
; Each line goes to C:\LBLIM16.TXT and, when it opens, to COM1; the last is
; DONE16. Under QEMU the program then starts C:\MEAS\LBLIM.EXE when it is
; there (tools/listbox_limits_fixture.c), which ends the measurement.
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

; KERNEL 1, USER 2
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro

%macro PRINT 2
        push ds
        push word %1
        push ds
        push word line
        API 2, 420                      ; wsprintf, cdecl
        add sp, 8 + 2 * %2
        call put
%endmacro

; SendMessage(list, %1, %2, far pointer DS:%3 or the long 0:%3 when %4 is 0)
%macro SEND 4
        push word [list]
        push word %1
        push word %2
%if %4
        push ds
%else
        push word 0
%endif
        push word %3
        API 2, 111                      ; SendMessage
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        push ds
        push word fout
        push word 0
        API 1, 83                       ; _lcreat
        mov [file], ax
        push ds
        push word comname
        push word 1                     ; OF_WRITE
        API 1, 85                       ; _lopen
        mov [com], ax

; -------------------------------------------------------------- list16
        push ds
        push word listbox_class
        push ds
        push word empty
        push word 0x8000                ; WS_POPUP
        push word 0
        push word 0
        push word 0
        push word 100
        push word 100
        push word 0
        push word 0
        push word [instance]
        push word 0
        push word 0
        API 2, 41                       ; CreateWindow
        mov [list], ax
        mov word [count], 0
.add:   SEND 0x401, 0, item, 1          ; LB_ADDSTRING
        mov [answer], ax
        cmp ax, 0xfffe
        jae .added
        inc word [count]
        cmp word [count], 40000
        jb .add
.added: SEND 0x40c, 0, 0, 0             ; LB_GETCOUNT
        mov [n1], ax
        SEND 0x402, 0, item, 1          ; LB_INSERTSTRING at the top
        mov [n2], ax
        SEND 0x403, 5, 0, 0             ; LB_DELETESTRING
        mov [n3], ax
        SEND 0x401, 0, item, 1          ; LB_ADDSTRING
        mov [n4], ax
        SEND 0x40c, 0, 0, 0             ; LB_GETCOUNT
        push ax
        push word [n4]
        push word [n3]
        push word [n2]
        push word [n1]
        push word [answer]
        push word [count]
        PRINT f_list16, 7
        push word [list]
        API 2, 53                       ; DestroyWindow

; ---------------------------------------------------------------- done
        mov si, done
        call put_text
        push word [file]
        API 1, 81                       ; _lclose
        push ds
        push word next
        push ds
        push word ofs
        push word 0x4000                ; OF_EXIST
        API 1, 74                       ; OpenFile
        cmp ax, -1
        je quit
        cmp word [com], -1
        je .start
        push word [com]
        API 1, 81                       ; _lclose
.start: push ds
        push word next
        push word 1                     ; SW_SHOWNORMAL
        API 1, 166                      ; WinExec
quit:   mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

put:    mov si, line
put_text:
        push ds
        push si
        API 1, 90                       ; lstrlen
        mov cx, ax
        push cx
        push word [file]
        push ds
        push si
        push cx
        API 1, 86                       ; _lwrite
        pop cx
        cmp word [com], -1
        je .done
        push word [com]
        push ds
        push si
        push cx
        API 1, 86                       ; _lwrite
.done:  ret
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
instance dw 0
file     dw 0
com      dw 0
list     dw 0
count    dw 0
answer   dw 0
n1       dw 0
n2       dw 0
n3       dw 0
n4       dw 0
ofs      times 136 db 0
listbox_class db 'LISTBOX', 0
empty    db 0
item     db 'x', 0
next     db 'C:\MEAS\LBLIM.EXE', 0
fout     db 'C:\LBLIM16.TXT', 0
comname  db 'COM1', 0
done     db 'DONE16', 13, 10, 0
f_list16 db 'list16.count=%u,answer=%d,getcount=%d,insert=%d,delete=%d,add=%d,count=%d', 13, 10, 0
line     times 300 db 0
data_end:

section fix
fix_end:
