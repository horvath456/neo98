; SPDX-License-Identifier: GPL-2.0-or-later
; What the 16-bit setup toolkit of Microsoft and the game SimTower ask of
; KERNEL, GDI and USER (tools/test_win16_modules_host.py). Built four times:
;
;   (nothing)  MODS16.EXE, the program that asks
;   KID        KID16.EXE, which only stands in C:\M16\SUB: it writes its
;              current directory into C:\M16\KID.BIN and stays until
;              C:\M16\GO.BIN is there
;   OUTER      OUTER16.DLL, which imports INNER16: its LibMain adds the
;              global atom "M16 OUTER", but only when it finds "M16 INNER"
;   INNER      INNER16.DLL, which imports OUTER16 again: its LibMain adds the
;              global atom "M16 INNER"
;
; The lines of C:\M16\RESULT.TXT (and COM1; the last is MEASURE_DONE):
;
;   start      the current directory made C:\M16 through KERNEL (412), then
;              C:\M16\SUB through DOS (3Bh), then
;              WinExec("KID16.EXE") by its bare name: 1 for an instance, and
;              the current directory of this program afterwards
;   kid        the current directory KID16 has
;   other      GetModuleHandle("KID16") while it runs (1 for a handle) and
;              GetModuleUsage of that; both again when it is gone
;   library    LoadLibrary of OUTER16 (1 for an instance), then the two atoms
;   resources  how many of 200 resources FindResource finds one after the
;              other; the size of FindResource(1000, "clut"), whose type has a
;              name in the name table only; the same for the resource "picture"
;              of type 10
;   dib        CreateDIBSection (GDI.489) of 640 x 400 with 256 colours: the
;              offset of the pointer, the limit of its selector, the limit of
;              the fourth selector, and two pixels written through the second
;              and the fourth; then whether the second selector still reads
;              when the bitmap is deleted
;   topmost    a hidden window with a window procedure of the program after
;              SetWindowPos with HWND_TOPMOST and SWP_SHOWWINDOW, after
;              HWND_NOTOPMOST with SWP_HIDEWINDOW, and after DeferWindowPos as
;              at first: 10h for visible, 8 for topmost
;   descriptor the program gives its own code segment the default size of 32
;              bits with DPMI 000Ch and goes on in it (1), then 16 bits again
;              (1); then the byte a loaded selector reads, before and after
;              DPMI 0007h moves its base by one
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
%macro FARDATA 1
        push ds
        push word %1
%endmacro

; KERNEL 1, USER 2, and GDI or the other library 3
section code
code_start:
%ifdef INNER
        jmp short .start                ; LibMain
        nop
        mov ax, 1234h                   ; Answer, exported at 3
        retf
        API 3, 1                        ; Answer of OUTER16, never called
.start: FARDATA inner
        API 2, 268                      ; GlobalAddAtom
        mov ax, 1
        retf
%elifdef OUTER
        jmp short .start                ; LibMain
        nop
        mov ax, 4321h                   ; Answer, exported at 3
        retf
.start: API 3, 1                        ; Answer of INNER16
        cmp ax, 1234h
        jne .late
        FARDATA inner
        API 2, 270                      ; GlobalFindAtom
        or ax, ax
        jz .late
        FARDATA outer
        API 2, 268                      ; GlobalAddAtom
.late:  mov ax, 1
        retf
%else
        API 1, 91                       ; InitTask
        mov [instance], di
        push word 0
        API 1, 30                       ; WaitEvent(0)
        push word [instance]
        API 2, 5                        ; InitApp
%ifdef KID
        mov si, folder
        call where
        FARDATA kidfile
        push word 0
        API 1, 83                       ; _lcreat
        mov si, ax
        push si
        FARDATA folder
        push word 64
        API 1, 86                       ; _lwrite
        push si
        API 1, 81                       ; _lclose
        call now
.stay:  FARDATA gofile
        push word 0
        API 1, 85                       ; _lopen
        cmp ax, -1
        jne quit
        call late
        jb .stay
%else
        FARDATA outname
        push word 0
        API 1, 83                       ; _lcreat
        mov [outfile], ax
        FARDATA comname
        push word 1                     ; OF_WRITE
        API 1, 85                       ; _lopen
        mov [com], ax

; ---- start
        push ds
        push word main_folder
        API 1, 412                      ; SetCurrentDirectory
        mov ah, 3bh
        mov dx, sub_folder
        API 1, 102                      ; DOS3Call: change directory
        FARDATA kidname
        push word 1
        API 1, 166                      ; WinExec
        call instance_flag
        push ax
        mov si, folder
        call where
        pop ax
        FARDATA folder
        push ax
        FARDATA f_start
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 14
        call put_line

; ---- kid
        mov word [folder], '?'
        call now
.read:  API 1, 29                       ; Yield
        FARDATA kidfile
        push word 0
        API 1, 85                       ; _lopen
        cmp ax, -1
        je .again
        mov si, ax
        push si
        FARDATA folder
        push word 64
        API 1, 82                       ; _lread
        push ax
        push si
        API 1, 81                       ; _lclose
        pop ax
        cmp ax, 64
        je .read_it
.again: call late
        jb .read
.read_it:
        FARDATA folder
        FARDATA f_kid
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 12
        call put_line

; ---- other
        FARDATA kidmodule
        API 1, 47                       ; GetModuleHandle
        mov [other], ax
        call instance_flag
        mov [found_open], ax
        push word [other]
        API 1, 48                       ; GetModuleUsage
        mov [usage_open], ax
        FARDATA gofile
        push word 0
        API 1, 83                       ; _lcreat
        push ax
        API 1, 81                       ; _lclose
        call now
.gone:  API 1, 29                       ; Yield
        FARDATA kidmodule
        API 1, 47                       ; GetModuleHandle
        mov [found_gone], ax
        or ax, ax
        jz .away
        call late
        jb .gone
.away:  push word [other]
        API 1, 48                       ; GetModuleUsage
        push ax
        push word [found_gone]
        push word [usage_open]
        push word [found_open]
        FARDATA f_other
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 16
        call put_line

; ---- library
        FARDATA outer_file
        API 1, 95                       ; LoadLibrary
        call instance_flag
        mov [found_open], ax
        FARDATA inner
        API 2, 270                      ; GlobalFindAtom
        call flag
        mov [usage_open], ax
        FARDATA outer
        API 2, 270                      ; GlobalFindAtom
        call flag
        push ax
        push word [usage_open]
        push word [found_open]
        FARDATA f_library
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 14
        call put_line

; ---- resources
        xor di, di
        mov si, 200
.find:  push word [instance]
        push word 0
        push si
        push word 0
        push word 10
        API 1, 60                       ; FindResource
        call flag
        add di, ax
        dec si
        jnz .find
        push word [instance]
        FARDATA picture
        push word 0
        push word 10
        API 1, 60                       ; FindResource
        push word [instance]
        push ax
        API 1, 65                       ; SizeofResource
        push dx
        push ax
        push word [instance]
        push word 0
        push word 1000
        FARDATA clut
        API 1, 60                       ; FindResource
        push word [instance]
        push ax
        API 1, 65                       ; SizeofResource
        push dx
        push ax
        push di
        FARDATA f_resources
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 18
        call put_line

; ---- dib
        push word 0
        API 3, 52                       ; CreateCompatibleDC
        mov [dc], ax
        push ax
        FARDATA bmi
        push word 0                     ; DIB_RGB_COLORS
        FARDATA bits_far
        push dword 0
        push dword 0
        API 3, 489                      ; CreateDIBSection
        mov [bitmap], ax
        push word [dc]
        push ax
        API 3, 45                       ; SelectObject
        mov [old], ax
        mov bx, [bits_far + 2]
        lsl eax, ebx
        mov [limit_first], eax
        add bx, 24
        xor eax, eax
        lsl eax, ebx
        mov [limit_last], eax
        lea ax, [bx - 16]
        verw ax                         ; the second selector
        jnz .drawn
        push es
        mov es, ax
        mov byte [es:0], 1              ; byte 65536: row 102 from below, 256
        mov es, bx
        mov byte [es:59391], 1          ; the last byte: the top right corner
        pop es
.drawn: push word [dc]
        push word 639
        push word 0
        API 3, 83                       ; GetPixel
        push dx
        push ax
        push word [dc]
        push word 256
        push word 297
        API 3, 83                       ; GetPixel
        push dx
        push ax
        push word [dc]
        push word [old]
        API 3, 45                       ; SelectObject
        push word [bitmap]
        API 3, 69                       ; DeleteObject
        push word [dc]
        API 3, 68                       ; DeleteDC
        pop dword [pixel]
        pop dword [corner]
        mov bx, [bits_far + 2]
        add bx, 8
        xor ax, ax
        verr bx
        jnz .freed
        inc ax
.freed: push ax
        push dword [corner]
        push dword [pixel]
        push dword [limit_last]
        push dword [limit_first]
        push word [bits_far]
        FARDATA f_dib
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 28
        call put_line

; ---- topmost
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
        push word 50
        push word 50
        push word 100
        push word 100
        push dword 0
        push word [instance]
        push dword 0
        API 2, 41                       ; CreateWindow
        mov [hwnd], ax
        push ax
        push word -1                    ; HWND_TOPMOST
        push dword 0
        push dword 0
        push word 53h                   ; NOSIZE, NOMOVE, NOACTIVATE, SHOWWINDOW
        API 2, 232                      ; SetWindowPos
        call shown
        mov [top_set], ax
        push word [hwnd]
        push word -2                    ; HWND_NOTOPMOST
        push dword 0
        push dword 0
        push word 93h                   ; NOSIZE, NOMOVE, NOACTIVATE, HIDEWINDOW
        API 2, 232                      ; SetWindowPos
        call shown
        mov [top_reset], ax
        push word 1
        API 2, 259                      ; BeginDeferWindowPos
        push ax
        push word [hwnd]
        push word -1
        push dword 0
        push dword 0
        push word 53h
        API 2, 260                      ; DeferWindowPos
        push ax
        API 2, 261                      ; EndDeferWindowPos
        call shown
        push ax
        push word [top_reset]
        push word [top_set]
        push word [hwnd]
        API 2, 53                       ; DestroyWindow
        FARDATA f_topmost
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 14
        call put_line

; ---- descriptor
        push ds
        pop es
        mov di, descriptor
        mov bx, cs
        mov ax, 000bh
        int 31h
        or byte [descriptor + 6], 40h
        mov ax, 000ch
        int 31h
        xor ax, ax                      ; the same bytes for both sizes: a
        mov ah, 80h                     ; carry in 16-bit code only
        add ax, ax
        jc short .narrow
        bits 32
        inc word [wide]
        and byte [descriptor + 6], 0bfh
        mov ax, 000ch
        int 31h
        bits 16
        xor ax, ax
        mov ah, 80h
        add ax, ax
        adc word [back], 0
        jmp short .bases
.narrow:
        and byte [descriptor + 6], 0bfh
        mov ax, 000ch
        int 31h
.bases: xor ax, ax
        mov cx, 1
        int 31h                         ; one descriptor
        mov si, ax
        mov bx, ds
        mov ax, 6
        int 31h                         ; the base of the data
        add dx, digits
        adc cx, 0
        mov bx, si
        mov ax, 7
        int 31h
        push cx
        push dx
        xor cx, cx
        mov dx, 15
        mov ax, 8
        int 31h                         ; its limit
        mov es, si
        pop dx
        pop cx
        xor ax, ax
        mov al, [es:0]
        push ax
        add dx, 1
        adc cx, 0
        mov ax, 7
        int 31h
        pop dx
        xor ax, ax
        mov al, [es:0]
        push ds
        pop es
        push ax
        push dx
        push word [back]
        push word [wide]
        mov ax, 1
        int 31h                         ; the descriptor is free again
        FARDATA f_descriptor
        FARDATA line
        API 2, 420                      ; wsprintf
        add sp, 16
        call put_line

        mov si, s_done
        call put
        push word [outfile]
        API 1, 81                       ; _lclose
%endif
quit:   mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; where: the current directory, without drive and first backslash, at ds:si.
where:  mov ah, 47h
        xor dl, dl
        API 1, 102                      ; DOS3Call
        ret
; now, late: below is set until 20 seconds after now.
now:    API 2, 13                       ; GetTickCount
        mov [t0], ax
        ret
late:   API 1, 29                       ; Yield
        API 2, 13                       ; GetTickCount
        sub ax, [t0]
        cmp ax, 20000
        ret
%ifndef KID
; shown: 10h for a visible window, 8 for a topmost one.
shown:  push word [hwnd]
        push word -20                   ; GWL_EXSTYLE
        API 2, 135                      ; GetWindowLong
        and ax, 8
        push ax
        push word [hwnd]
        API 2, 49                       ; IsWindowVisible
        call flag
        shl ax, 4
        pop dx
        or ax, dx
        ret
; The window procedure: DefWindowProc, reached with a far jump.
procedure:
        db 0eah, 0ffh, 0ffh, 0, 0
[section fix]
        dw procedure + 1 - code_start, 2, 107
section code
; instance_flag: 1 for a handle in AX, else the error number in it.
instance_flag:
        cmp ax, 32
        jbe .is
        mov ax, 1
.is:    ret
; flag: 1 for anything but zero in AX.
flag:   or ax, ax
        jz .is
        mov ax, 1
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
%endif
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
instance dw 0
outfile  dw 0
com      dw -1
t0       dw 0
other    dw 0
found_open dw 0
usage_open dw 0
found_gone dw 0
dc       dw 0
bitmap   dw 0
old      dw 0
bits_far dw 0, 0
limit_first dd 0
limit_last dd 0
pixel    dd 0
corner   dd 0
hwnd     dw 0
top_set  dw 0
top_reset dw 0
descriptor times 8 db 0
wide     dw 0
back     dw 0
digits   db '12'
wc       dw 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, class_name, 0
class_name db 'M16', 0
inner    db 'M16 INNER', 0
outer    db 'M16 OUTER', 0
outname  db 'C:\M16\RESULT.TXT', 0
comname  db 'COM1', 0
kidfile  db 'C:\M16\KID.BIN', 0
gofile   db 'C:\M16\GO.BIN', 0
main_folder db 'C:\M16', 0
sub_folder db 'C:\M16\SUB', 0
kidname  db 'KID16.EXE', 0
kidmodule db 'KID16', 0
outer_file db 'C:\M16\OUTER16.DLL', 0
clut     db 'clut', 0
picture  db 'picture', 0
f_start  db 'start|%u|%s', 13, 10, 0
f_kid    db 'kid|%s', 13, 10, 0
f_other  db 'other|%u,%u|%u,%u', 13, 10, 0
f_library db 'library|%u|inner %u|outer %u', 13, 10, 0
f_resources db 'resources|%u|clut %lu|picture %lu', 13, 10, 0
f_dib    db 'dib|offset %u|limits %lu,%lu|pixels %06lx,%06lx|deleted %u', 13, 10, 0
f_topmost db 'topmost|%x|%x|%x', 13, 10, 0
f_descriptor db 'descriptor|%u,%u|%c,%c', 13, 10, 0
s_done   db 'done', 13, 10, 'MEASURE_DONE', 13, 10, 0
bmi      dd 40, 640, 400
         dw 1, 8
         dd 0, 0, 0, 0, 2, 0
         dd 0, 00ff0000h                ; black and red
folder   times 68 db 0
line     times 200 db 0
data_end:

section fix
fix_end:
