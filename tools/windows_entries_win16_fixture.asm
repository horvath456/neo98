; SPDX-License-Identifier: GPL-2.0-or-later
; Entries of the 16-bit SHELL, USER and KEYBOARD that Windows 98's own
; 16-bit programs reach (tools/test_windows_entries_win16_host.py,
; src/win16_windows_entries.inc).
;
; kbcp     KEYBOARD.132 GetKBCodePage
; env      SHELL.38 FindEnvironmentString for "windir", "WINDIR", a name
;          that is not there and one longer than 27h characters
; drop     SHELL.11 DragQueryFile, SHELL.13 DragQueryPoint and SHELL.12
;          DragFinish on a drop handle of the 16-bit layout (wSize 8) with
;          three names, an existing short one, an existing long one and a
;          missing one; with fInNonClientArea set; and of the 32-bit layout
;          (pFiles 20); GlobalSize of the handle after DragFinish
; monitor  USER.295 to 298: the monitor of a point on the screen, of one far
;          off with and without MONITOR_DEFAULTTOPRIMARY, of a rectangle and
;          of the desktop window; GetMonitorInfo with 28h, 48h and 20h bytes
;          and with a handle that is none, its rectangles compared with the
;          screen's metrics and with SPI_GETWORKAREA
; spi32    USER.828 SystemParametersInfo32: SPI_GETWORKAREA into four longs,
;          compared with the 16-bit answer; 2000h, the foreground lock
; charset  USER.831 TranslateCharsetInfo from a character set, a code page
;          and a locale
; header   USER.372 GetInternalIconHeader of an animated and of a plain icon
; extract  SHELL.39 InternalExtractIcon of PROGMAN.EXE: the count, three
;          icons from the first, two from far behind the last
;
; Each line goes to C:\W16ENTRY.TXT and, when it opens, to COM1; the last is
; DONE16. Under QEMU the program then starts C:\MEAS\HOOKTYPE.EXE when it is
; there (tools/hook_types_fixture.c), which ends the measurement.
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

; KERNEL 1, USER 2, SHELL 3, KEYBOARD 4
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro

; wsprintf into `line` with the format at %1 and %2 argument words already
; pushed (the last argument first), then the line goes out.
%macro PRINT 2
        push ds
        push word %1
        push ds
        push word line
        API 2, 420                      ; wsprintf, cdecl
        add sp, 8 + 2 * %2
        call put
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

; ---------------------------------------------------------------- kbcp
        API 4, 132                      ; GetKBCodePage
        push ax
        PRINT f_kbcp, 1

; ----------------------------------------------------------------- env
        mov si, n_windir
        call env_one
        mov si, n_windir_upper
        call env_one
        mov si, n_missing
        call env_one
        mov si, n_long
        call env_one

; ---------------------------------------------------------------- drop
        push word 0x42                  ; GMEM_MOVEABLE | GMEM_ZEROINIT
        push word 0
        push word 256
        API 1, 15                       ; GlobalAlloc
        mov [drop], ax
        push ax
        API 1, 18                       ; GlobalLock
        mov es, dx
        mov di, ax
        mov word [es:di], 8             ; wSize
        mov word [es:di + 2], 5         ; pt.x
        mov word [es:di + 4], 6         ; pt.y
        mov word [es:di + 6], 0         ; fInNonClientArea
        add di, 8
        mov si, names16
        mov cx, names16_end - names16
        rep movsb
        push word [drop]
        API 1, 19                       ; GlobalUnlock
        ; the count, the length of the first, each name, a cut copy, one too far
        push word [drop]
        push word 0xffff
        push word 0
        push word 0
        push word 0
        API 3, 11                       ; DragQueryFile(h, -1, NULL, 0)
        mov [n1], ax
        push word [drop]
        push word 0
        push word 0
        push word 0
        push word 0
        API 3, 11                       ; DragQueryFile(h, 0, NULL, 0)
        push ax
        push word [n1]
        PRINT f_drop_count, 2
        mov word [index], 0
.names: push word [drop]
        push word [index]
        push ds
        push word name
        push word 128
        API 3, 11                       ; DragQueryFile(h, i, name, 128)
        push ds
        push word name
        push ax
        push word [index]
        PRINT f_drop_name, 4
        inc word [index]
        cmp word [index], 3
        jb .names
        mov byte [name], 'q'
        mov byte [name + 1], 0
        push word [drop]
        push word 1
        push ds
        push word name
        push word 6
        API 3, 11                       ; DragQueryFile(h, 1, name, 6)
        push ds
        push word name
        push ax
        PRINT f_drop_cut, 3
        mov byte [name], 'q'
        mov byte [name + 1], 0
        push word [drop]
        push word 3
        push ds
        push word name
        push word 128
        API 3, 11                       ; DragQueryFile(h, 3, name, 128)
        push ds
        push word name
        push ax
        PRINT f_drop_past, 3
        call point
        push word [drop]
        API 1, 18                       ; GlobalLock
        mov es, dx
        mov bx, ax
        mov word [es:bx + 6], 1         ; fInNonClientArea
        push word [drop]
        API 1, 19                       ; GlobalUnlock
        call point
        ; the 32-bit layout: pFiles, pt as two longs, fNC, fWide
        push word [drop]
        API 1, 18                       ; GlobalLock
        mov es, dx
        mov di, ax
        mov word [es:di], 20
        mov word [es:di + 2], 0
        mov word [es:di + 4], -7
        mov word [es:di + 6], -1
        mov word [es:di + 8], 9
        mov word [es:di + 10], 0
        mov word [es:di + 12], 0
        mov word [es:di + 14], 0
        mov word [es:di + 16], 0
        mov word [es:di + 18], 0
        add di, 20
        mov si, names32
        mov cx, names32_end - names32
        rep movsb
        push word [drop]
        API 1, 19                       ; GlobalUnlock
        push word [drop]
        push word 0xffff
        push word 0
        push word 0
        push word 0
        API 3, 11                       ; DragQueryFile(h, -1, NULL, 0)
        mov [n1], ax
        push word [drop]
        push word 0
        push ds
        push word name
        push word 128
        API 3, 11                       ; DragQueryFile(h, 0, name, 128)
        push ds
        push word name
        push ax
        push word [n1]
        PRINT f_drop32, 4
        call point
        push word [drop]
        API 1, 18                       ; GlobalLock
        mov es, dx
        mov bx, ax
        mov word [es:bx + 12], 1        ; fNC
        push word [drop]
        API 1, 19                       ; GlobalUnlock
        call point
        push word [drop]
        API 3, 12                       ; DragFinish
        push word [drop]
        API 1, 20                       ; GlobalSize
        push dx
        push ax
        PRINT f_drop_finish, 2

; ------------------------------------------------------------- monitor
        push word 0                     ; SM_CXSCREEN
        API 2, 179                      ; GetSystemMetrics
        mov [screen_cx], ax
        push word 1                     ; SM_CYSCREEN
        API 2, 179
        mov [screen_cy], ax
        push word 0x30                  ; SPI_GETWORKAREA
        push word 0
        push ds
        push word work16
        push word 0
        API 2, 483                      ; SystemParametersInfo
        ; MonitorFromPoint(pt, flags): x, then y, then the flags
        push word 10
        push word 10
        push word 0
        API 2, 295
        mov [hmon], ax
        push word -5000
        push word -5000
        push word 0
        API 2, 295
        mov [m_far], ax
        push word -5000
        push word -5000
        push word 1                     ; MONITOR_DEFAULTTOPRIMARY
        API 2, 295
        mov [m_primary], ax
        push ds
        push word rect16
        push word 0
        API 2, 296                      ; MonitorFromRect
        mov [m_rect], ax
        API 2, 286                      ; GetDesktopWindow
        push ax
        push word 0
        API 2, 297                      ; MonitorFromWindow
        mov [m_window], ax
        ; each answer as "same" when it is the monitor of the point
        mov ax, [hmon]
        mov cx, 4
        mov si, m_far
        mov di, same
.same:  mov bx, [si]
        cmp bx, ax
        mov byte [di], 's'
        je .next
        mov byte [di], '0'
        or bx, bx
        jz .next
        mov byte [di], 'x'
.next:  add si, 2
        inc di
        loop .same
        mov cx, 4
        mov si, same + 3
.char:  mov al, [si]
        xor ah, ah
        push ax
        dec si
        loop .char
        push word [hmon]
        PRINT f_monitor, 5
        mov word [info], 0x28
        call monitor_info
        mov word [info], 0x48
        call monitor_info
        push ds
        push word info + 0x28
        PRINT f_device, 2
        mov word [info], 0x20
        call monitor_info
        push word 0x1234
        push ds
        push word info
        API 2, 298                      ; GetMonitorInfo of no monitor
        push ax
        PRINT f_info_none, 1

; --------------------------------------------------------------- spi32
        push word 0                     ; SPI_GETWORKAREA as a long
        push word 0x30
        push word 0
        push ds
        push word work32
        push word 0
        API 2, 828                      ; SystemParametersInfo32
        mov [n1], ax
        ; the same rectangle as the 16-bit one, in longs
        xor bx, bx
%assign k 0
%rep 4
        mov ax, [work16 + 2 * k]
        cwd
        cmp ax, [work32 + 4 * k]
        jne .differ
        cmp dx, [work32 + 4 * k + 2]
        jne .differ
%assign k k + 1
%endrep
        mov bx, 1
.differ:
        mov [n2], bx
        push word 0
        push word 0x2000                ; SPI_GETFOREGROUNDLOCKTIMEOUT
        push word 0
        push ds
        push word long_value
        push word 0
        API 2, 828
        push word [long_value + 2]
        push word [long_value]
        push ax
        push word [n2]
        push word [n1]
        PRINT f_spi32, 5

; ------------------------------------------------------------- charset
        push word 0
        push word 238                   ; EASTEUROPE_CHARSET
        push ds
        push word charset
        push word 0
        push word 1                     ; TCI_SRCCHARSET
        call charset_line
        push word 0
        push word 1252
        push ds
        push word charset
        push word 0
        push word 2                     ; TCI_SRCCODEPAGE
        call charset_line
        push word 0
        push word 0x0419                ; Russian
        push ds
        push word charset
        push word 0
        push word 0x1000                ; TCI_SRCLOCALE
        call charset_line

; -------------------------------------------------------------- header
        push ds
        push word animated
        push ds
        push word copied
        API 2, 372                      ; GetInternalIconHeader
        mov [n1], ax
        push ds
        push word plain
        push ds
        push word copied
        API 2, 372
        mov byte [copied + 12], 0
        push ds
        push word copied
        push ax
        push word [n1]
        PRINT f_header, 4

; ------------------------------------------------------------- extract
        push word [instance]
        push ds
        push word progman
        push word 0xffff
        push word 1
        API 3, 39                       ; InternalExtractIcon(h, file, -1, 1)
        mov [block], ax
        or ax, ax
        jz .none
        push ax
        API 1, 18                       ; GlobalLock
        mov es, dx
        mov bx, ax
        mov ax, [es:bx]
        mov [n1], ax
        push word [block]
        API 1, 17                       ; GlobalFree
.none:  push word [n1]
        PRINT f_extract_count, 1
        mov word [first], 0
        mov word [wanted], 3
        call extract
        mov word [first], 100
        mov word [wanted], 2
        call extract

; ---------------------------------------------------------------- done
        mov si, done
        call put_text
        push word [file]
        API 1, 81                       ; _lclose
        ; Under QEMU the 32-bit fixture follows and ends the measurement.
        push ds
        push word hooktype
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
        push word hooktype
        push word 1                     ; SW_SHOWNORMAL
        API 1, 166                      ; WinExec
quit:   mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; env_one: FindEnvironmentString of the name at ds:si, the value or "-".
env_one:
        push si
        push ds
        push si
        API 3, 38                       ; FindEnvironmentString
        pop si
        mov cx, ax
        or cx, dx
        jnz .found
        mov ax, dash
        mov dx, ds
.found: push dx
        push ax
        push ds
        push si
        PRINT f_env, 4
        ret

; point: DragQueryPoint of the drop handle, the answer and the point.
point:  mov word [pt], 0x5555
        mov word [pt + 2], 0x5555
        push word [drop]
        push ds
        push word pt
        API 3, 13                       ; DragQueryPoint
        push word [pt + 2]
        push word [pt]
        push ax
        PRINT f_drop_point, 3
        ret

; monitor_info: GetMonitorInfo of the monitor into `info` (cbSize set),
; the rectangles as "screen", "work" or their numbers, and the flags.
monitor_info:
        mov di, info + 4
        mov cx, 16 + 4                  ; two RECTs and the flags as words
        mov ax, 0x5555
        push ds
        pop es
        rep stosw
        push word [hmon]
        push ds
        push word info
        API 2, 298                      ; GetMonitorInfo
        mov [n1], ax
        ; rcMonitor: 0, 0, the screen's size
        mov byte [kind], 'r'
        cmp word [info + 4], 0
        jne .work
        cmp word [info + 8], 0
        jne .work
        mov ax, [screen_cx]
        cmp [info + 12], ax
        jne .work
        mov ax, [screen_cy]
        cmp [info + 16], ax
        jne .work
        mov byte [kind], 's'
.work:  mov byte [kind + 1], 'r'
        mov ax, [work16]
        cmp [info + 20], ax
        jne .out
        mov ax, [work16 + 2]
        cmp [info + 24], ax
        jne .out
        mov ax, [work16 + 4]
        cmp [info + 28], ax
        jne .out
        mov ax, [work16 + 6]
        cmp [info + 32], ax
        jne .out
        mov byte [kind + 1], 'w'
.out:   push word [info + 38]
        push word [info + 36]
        push word [info + 22]
        push word [info + 20]
        push word [info + 6]
        push word [info + 4]
        mov al, [kind + 1]
        xor ah, ah
        push ax
        mov al, [kind]
        push ax
        push word [n1]
        push word [info]
        PRINT f_info, 10
        ret

; charset_line: TranslateCharsetInfo with the six words on the stack under
; the return address; ciCharset, ciACP and the first long of fsCsb.
charset_line:
        pop word [back]
        mov di, charset
        mov cx, 16
        mov ax, 0x5555
        push ds
        pop es
        rep stosw
        API 2, 831                      ; TranslateCharsetInfo
        push word [charset + 26]
        push word [charset + 24]
        push word [charset + 4]
        push word [charset]
        push ax
        PRINT f_charset, 5
        jmp [back]

; extract: InternalExtractIcon of PROGMAN.EXE from `first`, `wanted` icons;
; the size of the block and which words are icons.
extract:
        push word [instance]
        push ds
        push word progman
        push word [first]
        push word [wanted]
        API 3, 39                       ; InternalExtractIcon
        mov [block], ax
        mov word [n1], 0
        mov word [n2], 0
        mov word [n3], 0
        or ax, ax
        jz .print
        push ax
        API 1, 20                       ; GlobalSize
        mov [n1], ax
        push word [block]
        API 1, 18                       ; GlobalLock
        mov es, dx
        mov si, ax
        xor bx, bx
        mov cx, [wanted]
.word:  mov ax, [es:si]
        or ax, ax
        jz .skip
        inc word [n2]
        push es
        push si
        push cx
        push ax
        API 2, 457                      ; DestroyIcon
        add [n3], ax
        pop cx
        pop si
        pop es
.skip:  add si, 2
        loop .word
        push word [block]
        API 1, 17                       ; GlobalFree
.print: push word [n3]
        push word [n2]
        push word [n1]
        push word [block]
        call nonzero
        push word [wanted]
        push word [first]
        PRINT f_extract, 6
        ret

; nonzero: the word under the return address becomes 1 when it is not zero.
nonzero:
        pop word [back]
        pop ax
        or ax, ax
        jz .zero
        mov ax, 1
.zero:  push ax
        jmp [back]

; put: the line written by wsprintf; put_text: the text at ds:si.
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
drop     dw 0
index    dw 0
block    dw 0
first    dw 0
wanted   dw 0
back     dw 0
hmon     dw 0
m_far    dw 0
m_primary dw 0
m_rect   dw 0
m_window dw 0
same     db 0, 0, 0, 0, 0, 0
kind     db 0, 0, 0, 0
n1       dw 0
n2       dw 0
n3       dw 0
pt       dw 0, 0
screen_cx dw 0
screen_cy dw 0
rect16   dw 0, 0, 10, 10
work16   dw 0, 0, 0, 0
work32   dd 0, 0, 0, 0
long_value dd 0
info     times 0x48 db 0
charset  times 32 db 0
copied   times 16 db 0
animated db 'anih', 'abcdefgh'
plain    db 'ABCDEFGHIJKL'
ofs      times 136 db 0
names16  db 'C:\WINDOWS\WIN.INI', 0
         db 'C:\Program Files\Accessories\WORDPAD.EXE', 0
         db 'C:\NO SUCH FILE.TXT', 0, 0
names16_end:
names32  db 'C:\WINDOWS\WIN.INI', 0, 0
names32_end:
name     times 132 db 0
n_windir db 'windir', 0
n_windir_upper db 'WINDIR', 0
n_missing db 'NOSUCHVARIABLE', 0
n_long   db 'AVERYLONGNAMEOFANENVIRONMENTVARIABLETHATISLONG', 0
dash     db '-', 0
progman  db 'C:\WINDOWS\PROGMAN.EXE', 0
hooktype db 'C:\MEAS\HOOKTYPE.EXE', 0
fout     db 'C:\W16ENTRY.TXT', 0
comname  db 'COM1', 0
done     db 'DONE16', 13, 10, 0
f_kbcp   db 'kbcp=%u', 13, 10, 0
f_env    db 'env %s=%s', 13, 10, 0
f_drop_count db 'drop.count=%u,first=%u', 13, 10, 0
f_drop_name db 'drop.name%u=%u:%s', 13, 10, 0
f_drop_cut db 'drop.cut=%u:%s', 13, 10, 0
f_drop_past db 'drop.past=%u:%s', 13, 10, 0
f_drop_point db 'drop.point=%u,%d,%d', 13, 10, 0
f_drop32 db 'drop32.count=%u,name=%u:%s', 13, 10, 0
f_drop_finish db 'drop.finish=%lu', 13, 10, 0
f_monitor db 'monitor=%x,far=%c,primary=%c,rect=%c,window=%c', 13, 10, 0
f_info   db 'info.%x=%u,%c%c,left=%ld,workleft=%ld,flags=%lu', 13, 10, 0
f_device db 'info.device=%s', 13, 10, 0
f_info_none db 'info.none=%u', 13, 10, 0
f_spi32  db 'spi32.work=%u,same=%u,lock=%u,%lu', 13, 10, 0
f_charset db 'charset=%u,%u,%u,%lx', 13, 10, 0
f_header db 'header.animated=%u,plain=%u,%s', 13, 10, 0
f_extract_count db 'extract.count=%u', 13, 10, 0
f_extract db 'extract.%u.%u=%u,size=%u,icons=%u,destroyed=%u', 13, 10, 0
line     times 300 db 0
data_end:

section fix
fix_end:
