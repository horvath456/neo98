; SPDX-License-Identifier: GPL-2.0-or-later
; TOOLHELP's walk of the task list from a 16-bit program, part of
; tools/test_task_list_host.py.
;
; TaskFirst and TaskNext walk the tasks until FALSE (at most 100), and the
; walk counts the program's own task (GetCurrentTask) and whether its
; TASKENTRY names the program's instance (DI of InitTask), its module
; (GetModuleHandle) and its module name. TaskFindHandle(GetCurrentTask) gives
; the same task, and TaskFirst with a dwSize of 39 answers FALSE. The answers
; go as one line of text to C:\TASKLIST.TXT and, when the program runs in the
; real Windows under an emulator, to COM1, followed by MEASURE_DONE.
;
; The New Executable is made as for tools/layer_win16_fixture.asm.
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

; Writes the text at %1 with the length in CX to the file handle at %2.
%macro WRITE 2
        push word [%2]
        push ds
        push word %1
        push cx
        API 1, 86                       ; _lwrite
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        API 1, 36                       ; GetCurrentTask
        mov [task], ax
        push ds
        push word modname
        API 1, 47                       ; GetModuleHandle
        mov [module], ax
        mov word [entry], 40
        push ds
        push word entry
        API 3, 63                       ; TaskFirst
walk:   or ax, ax
        jz walked
        inc word [count]
        mov ax, [entry + 4]
        cmp ax, [task]
        jne next
        inc word [found]
        mov ax, [entry + 8]
        cmp ax, [instance]
        jne .module
        inc word [instance_ok]
.module:
        mov ax, [entry + 10]
        cmp ax, [module]
        jne .name
        inc word [module_ok]
.name:  push ds
        push word entry + 26
        push ds
        push word modname
        API 2, 430                      ; lstrcmp
        or ax, ax
        jnz next
        inc word [name_ok]
next:   cmp word [count], 100
        jae walked
        push ds
        push word entry
        API 3, 64                       ; TaskNext
        jmp walk
walked:
        mov word [other], 40
        push ds
        push word other
        push word [task]
        API 3, 65                       ; TaskFindHandle
        mov [find], ax
        mov ax, [other + 4]
        cmp ax, [task]
        jne .wrong
        mov ax, [other + 8]
        cmp ax, [instance]
        jne .wrong
        mov ax, [other + 10]
        cmp ax, [module]
        jne .wrong
        inc word [find_same]
.wrong: mov word [third], 39
        push ds
        push word third
        API 3, 63                       ; TaskFirst with a wrong size
        mov [short_size], ax
        ; Several tasks or one: what is counted beside the own one.
        mov ax, [count]
        sub ax, [found]
        mov [others], ax
        cmp ax, 0
        je .format
        mov word [others], 1
.format:
        push word [short_size]
        push word [find_same]
        push word [find]
        push word [name_ok]
        push word [module_ok]
        push word [instance_ok]
        push word [found]
        push word [others]
        push ds
        push word format
        push ds
        push word text
        API 2, 420                      ; wsprintf, cdecl
        add sp, 24
        mov [length], ax
        push ds
        push word fout
        push word 0
        API 1, 83                       ; _lcreat
        mov [file], ax
        mov cx, [length]
        WRITE text, file
        push word [file]
        API 1, 81                       ; _lclose
        push ds
        push word com
        push word 1                     ; OF_WRITE
        API 1, 85                       ; _lopen
        cmp ax, 0ffffh
        je .done
        mov [file], ax
        mov cx, [length]
        WRITE text, file
        mov cx, done_end - done_text
        WRITE done_text, file
        push word [file]
        API 1, 81                       ; _lclose
.done:  mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
modname db 'TASKLIST', 0
fout    db 'C:\TASKLIST.TXT', 0
com     db 'COM1', 0
format  db 'tasks=others %d,found %d,instance %d,module %d,name %d,find %d,same %d,size39 %d', 13, 10, 0
done_text db 'MEASURE_DONE', 13, 10
done_end:
instance dw 0
task    dw 0
module  dw 0
count   dw 0
found   dw 0
others  dw 0
instance_ok dw 0
module_ok dw 0
name_ok dw 0
find    dw 0
find_same dw 0
short_size dw 0
file    dw 0
length  dw 0
entry   times 40 db 0
other   times 40 db 0
third   times 40 db 0
text    times 160 db 0
        times 512 db 0
data_end:

section fix
fix_end:
