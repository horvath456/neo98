; SPDX-License-Identifier: GPL-2.0-or-later
; What QuickTime 2.1 for Windows (16 bits) and its setup ask of KERNEL, USER,
; TOOLHELP and the display driver (tools/test_quicktime_win16_host.py). Built
; three times:
;
;   (nothing)  QT16.EXE, the program that asks
;   KID        QTKID16.EXE, a task that asks TOOLHELP for notifications and
;              ends through DOS (4Ch), as QTNOTIFY.EXE does
;   REFUSE     REFUSE16.DLL, whose LibMain answers zero
;
; The lines of C:\QT16\RESULT.TXT (and COM1; the last is MEASURE_DONE):
;
;   modules    GetModuleHandle("TIMER") is the code segment of the caller (1),
;              GetModuleHandle("MSDOS"), and of a name nobody has
;   driver     GetProcAddress(DISPLAY, 24), SetPaletteTranslate: 1 for an
;              address, and 1 when the stack is right after a call with a null
;              pointer
;   refuse     LoadLibrary of REFUSE16: 1 for an error (below 32)
;   stack      SwitchStackTo into a block of its own: 1 when SS is the block's,
;              1 when the local variable came along; SwitchStackBack: 1 when SS
;              and SP are the old ones, 1 when the variable is right
;   hooks      two WH_CALLWNDPROC hooks, the later one for all tasks, both pass
;              the record on with CallNextHookEx: how often each saw the
;              message 405h with the window, the word and the long it was sent
;              with, and the answer of SendMessage (1 for that of DefWindowProc)
;   exit       WinExec of QTKID16 (1 for an instance), and GetModuleHandle of it
;              when it is gone
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

; KERNEL 1, USER 2, TOOLHELP 3
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro
%macro FARDATA 1
        push ds
        push word %1
%endmacro

section code
code_start:
%ifdef REFUSE
        xor ax, ax                      ; LibMain
        retf
%else
        API 1, 91                       ; InitTask
        mov [instance], di
        push word 0
        API 1, 30                       ; WaitEvent(0)
        push word [instance]
        API 2, 5                        ; InitApp
%ifdef KID
        push word 0
        push cs
        push word notified
        push word 0                     ; NF_NORMAL
        API 3, 73                       ; NotifyRegister
        call now
.stay:  call late
        cmp ax, 1000
        jb .stay
        mov ax, 4c05h
        API 1, 102                      ; DOS3Call
        jmp $

; BOOL FAR PASCAL notified(WORD id, DWORD data): not mine
notified:
        xor ax, ax
        retf 6
%else
        FARDATA outname
        push word 0
        API 1, 83                       ; _lcreat
        mov [outfile], ax
        FARDATA comname
        push word 1                     ; OF_WRITE
        API 1, 85                       ; _lopen
        mov [com], ax

; ---- modules
        FARDATA nobody
        API 1, 47                       ; GetModuleHandle
        push ax
        FARDATA msdos
        API 1, 47
        push ax
        FARDATA timer
        API 1, 47
        mov dx, cs
        call same
        push ax
        FARDATA f_modules
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 14
        call put_line

; ---- driver
        FARDATA display
        API 1, 47                       ; GetModuleHandle
        push ax
        push word 0
        push word 24
        API 1, 50                       ; GetProcAddress
        mov [driver], ax
        mov [driver + 2], dx
        or ax, dx
        jz .no_driver
        mov si, sp
        push word 0
        push word 0
        call far [driver]
        mov ax, sp
        mov dx, si
        mov sp, si
        call same
        push ax
        push word 1
        jmp short .driver
.no_driver:
        push word 0
        push word 0
.driver:
        FARDATA f_driver
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 12
        call put_line

; ---- refuse
        FARDATA refuse
        API 1, 95                       ; LoadLibrary
        mov dx, 1
        cmp ax, 32
        jb .refused
        xor dx, dx
.refused:
        push dx
        FARDATA f_refuse
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 10
        call put_line

; ---- stack
        push word 42h                   ; GHND
        push word 0
        push word 8192
        API 1, 15                       ; GlobalAlloc
        push ax
        API 1, 18                       ; GlobalLock
        mov [block], dx
        call switched
        push word [stack_flags + 6]
        push word [stack_flags + 4]
        push word [stack_flags + 2]
        push word [stack_flags]
        FARDATA f_stack
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 16
        call put_line

; ---- hooks
        mov word [wc + 2], procedure
        mov [wc + 4], cs
        mov ax, [instance]
        mov [wc + 10], ax
        mov [wc + 24], ds
        FARDATA wc
        API 2, 57                       ; RegisterClass
        FARDATA class_name
        push dword 0
        push dword 80000000h            ; WS_POPUP
        push dword 0
        push word 100
        push word 100
        push dword 0
        push word [instance]
        push dword 0
        API 2, 41                       ; CreateWindow
        mov [hwnd], ax
        push word 4                     ; WH_CALLWNDPROC
        push cs
        push word hook_first
        push word [instance]
        API 1, 36                       ; GetCurrentTask
        push ax
        API 2, 291                      ; SetWindowsHookEx
        mov [first], ax
        mov [first + 2], dx
        push word 4
        push cs
        push word hook_second
        push word [instance]
        push word 0                     ; all tasks
        API 2, 291
        mov [second], ax
        mov [second + 2], dx
        push word [hwnd]
        push word 405h
        push word 1234h
        push dword 56789abch
        API 2, 111                      ; SendMessage
        cmp ax, 77h
        mov ax, 1
        je .answer
        xor ax, ax
.answer:
        push ax
        push dword [second]
        API 2, 292                      ; UnhookWindowsHookEx
        push dword [first]
        API 2, 292
        push word [second_seen]
        push word [first_seen]
        FARDATA f_hooks
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 14
        call put_line
        push word [hwnd]
        API 2, 53                       ; DestroyWindow

; ---- exit
        FARDATA kidname
        push word 1
        API 1, 166                      ; WinExec
        cmp ax, 32
        jbe .started
        mov ax, 1
.started:
        mov si, ax
        call now
.gone:  FARDATA kidmodule
        API 1, 47                       ; GetModuleHandle
        mov di, ax
        or ax, ax
        jz .away
        call late
        cmp ax, 15000
        jb .gone
.away:  push di
        push si
        FARDATA f_exit
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 12
        call put_line

        mov si, s_done
        call put
        push word [outfile]
        API 1, 81                       ; _lclose
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; switched: SwitchStackTo and SwitchStackBack around a local variable.
switched:
        push bp
        mov bp, sp
        sub sp, 4
        mov word [bp - 2], 4711h
        mov [old_ss], ss
        mov [old_sp], sp
        push word [block]
        push word 1f00h                 ; the bottom
        push word 100h                  ; the top
        API 1, 108                      ; SwitchStackTo
        mov ax, ss
        mov dx, [block]
        call same
        mov [stack_flags], ax
        mov ax, [bp - 2]
        mov dx, 4711h
        call same
        mov [stack_flags + 2], ax
        API 1, 109                      ; SwitchStackBack
        mov ax, ss
        mov dx, [old_ss]
        call same
        mov cx, ax
        mov ax, sp
        mov dx, [old_sp]
        call same
        and ax, cx
        mov [stack_flags + 4], ax
        mov ax, [bp - 2]
        mov dx, 4711h
        call same
        mov [stack_flags + 6], ax
        mov sp, bp
        pop bp
        ret

; The hooks: LRESULT FAR PASCAL hook(int code, WPARAM, LPARAM). The record of
; WH_CALLWNDPROC is lParam, wParam, message and window.
hook_first:
        push word first
        push word first_seen
        jmp short hook
hook_second:
        push word second
        push word second_seen
hook:   push bp
        mov bp, sp
        push ds
        push es
        push ss
        pop ds
        les bx, [bp + 10]
        cmp word [es:bx + 6], 405h
        jne .next
        cmp word [es:bx + 4], 1234h
        jne .next
        cmp dword [es:bx], 56789abch
        jne .next
        mov ax, [hwnd]
        cmp [es:bx + 8], ax
        jne .next
        mov bx, [bp + 2]
        inc word [bx]
.next:  mov bx, [bp + 4]
        push dword [bx]
        push word [bp + 16]
        push word [bp + 14]
        push dword [bp + 10]
        API 2, 293                      ; CallNextHookEx
        pop es
        pop ds
        pop bp
        add sp, 4
        retf 8

; The window procedure: 77h for 405h, DefWindowProc for the rest.
procedure:
        push bp
        mov bp, sp
        cmp word [bp + 12], 405h
        pop bp
        jne .default
        mov ax, 77h
        xor dx, dx
        retf 10
.default:
        db 0eah, 0ffh, 0ffh, 0, 0
[section fix]
        dw procedure.default + 1 - code_start, 2, 107
section code

; same: 1 in AX when it is DX.
same:   cmp ax, dx
        mov ax, 1
        je .is
        dec ax
.is:    ret
put_line:
        mov si, line
; put: the zero-ended text at ds:si into the file and COM1.
put:    push ds
        push si
        API 1, 90                       ; lstrlen
        mov di, ax
        push word [outfile]
        push ds
        push si
        push di
        API 1, 86                       ; _lwrite
        cmp word [com], -1
        je .done
        push word [com]
        push ds
        push si
        push di
        API 1, 86                       ; _lwrite
.done:  ret
%endif
; now, late: the milliseconds since now, in AX.
now:    API 2, 13                       ; GetTickCount
        mov [t0], ax
        ret
late:   API 1, 29                       ; Yield
        API 2, 13                       ; GetTickCount
        sub ax, [t0]
        ret
%endif
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
instance dw 0
outfile  dw 0
com      dw -1
t0       dw 0
driver   dd 0
block    dw 0
old_ss   dw 0
old_sp   dw 0
stack_flags dw 0, 0, 0, 0
hwnd     dw 0
first    dd 0
second   dd 0
first_seen dw 0
second_seen dw 0
wc       dw 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, class_name, 0
class_name db 'QT16', 0
timer    db 'TIMER', 0
msdos    db 'MSDOS', 0
nobody   db 'NOBODY', 0
display  db 'DISPLAY', 0
refuse   db 'C:\QT16\REFUSE16.DLL', 0
outname  db 'C:\QT16\RESULT.TXT', 0
comname  db 'COM1', 0
kidname  db 'C:\QT16\QTKID16.EXE', 0
kidmodule db 'QTKID16', 0
f_modules db 'modules|%u|%u|%u', 13, 10, 0
f_driver db 'driver|%u|%u', 13, 10, 0
f_refuse db 'refuse|%u', 13, 10, 0
f_stack  db 'stack|%u,%u|%u,%u', 13, 10, 0
f_hooks  db 'hooks|%u|%u|%u', 13, 10, 0
f_exit   db 'exit|%u|%u', 13, 10, 0
s_done   db 'done', 13, 10, 'MEASURE_DONE', 13, 10, 0
line     times 200 db 0
data_end:

section fix
fix_end:
