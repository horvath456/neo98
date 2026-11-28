; SPDX-License-Identifier: GPL-2.0-or-later
; MDI children of a 16-bit program, each made by WM_MDICREATE from its own
; MDICREATESTRUCT, as Program Manager makes its group windows: the
; structure lies in the caller's stack frame or data, a new one for each
; child, and lParam carries the program's data for that child. The window
; procedure of the children reads lParam back at WM_CREATE through
; CREATESTRUCT.lpCreateParams, which names the caller's MDICREATESTRUCT.
;
; The program makes CHILDREN children from as many structures, lParam
; 5A01h, 5A02h and so on, and writes into C:\MDICRE16.TXT, as words, the
; number of WM_CREATE its children saw and the lParam each one read, then
; ends. tools/test_win16_mdi_create_host.py; the New Executable is made as
; for tools/layer_win16_fixture.asm.
        bits 16
CHILDREN equ 12
MDICREATE equ 26                        ; bytes of the 16-bit MDICREATESTRUCT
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
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        mov ax, [instance]
        mov [wc_instance], ax
        mov word [wc_procedure], frame_procedure
        mov [wc_procedure + 2], cs
        mov word [wc_class], frame_class
        mov [wc_class + 2], ds
        push ds
        push word wc
        API 2, 57                       ; RegisterClass
        mov word [wc_procedure], child_procedure
        mov word [wc_class], child_class
        push ds
        push word wc
        API 2, 57                       ; RegisterClass
        push ds
        push word frame_class
        push ds
        push word frame_class           ; the title
        push word 0x12cf                ; WS_OVERLAPPEDWINDOW WS_VISIBLE WS_CLIPCHILDREN
        push word 0
        push word 40                    ; x
        push word 40                    ; y
        push word 480                   ; width
        push word 360                   ; height
        push word 0                     ; no parent
        push word 0                     ; no menu
        push word [instance]
        push word 0
        push word 0                     ; no creation parameter
        API 2, 41                       ; CreateWindow
        mov [frame], ax
        push ds
        push word client_class
        push word 0
        push word 0                     ; no title
        push word 0x5200                ; WS_CHILD WS_VISIBLE WS_CLIPCHILDREN
        push word 0
        push word 0
        push word 0
        push word 460
        push word 320
        push word [frame]
        push word 1                     ; the child id
        push word [instance]
        push ds
        push word client_create         ; CLIENTCREATESTRUCT
        API 2, 41                       ; CreateWindow
        mov [client], ax
; One MDICREATESTRUCT after the other, each in its own place.
        mov si, structures
        mov cx, CHILDREN
        mov di, 0x5a01
make:   push cx
        mov word [si], child_class      ; szClass
        mov [si + 2], ds
        mov word [si + 4], child_class  ; szTitle
        mov [si + 6], ds
        mov ax, [instance]
        mov [si + 8], ax                ; hOwner
        mov word [si + 10], 0x8000      ; x, y, cx and cy: CW_USEDEFAULT
        mov word [si + 12], 0x8000
        mov word [si + 14], 0x8000
        mov word [si + 16], 0x8000
        mov word [si + 18], 0           ; style
        mov word [si + 20], 0
        mov [si + 22], di               ; lParam
        mov word [si + 24], 0
        push word [client]
        push word 0x220                 ; WM_MDICREATE
        push word 0
        push ds
        push si
        API 2, 111                      ; SendMessage
        add si, MDICREATE
        inc di
        pop cx
        loop make
        push ds
        push word fout
        push word 0
        API 1, 83                       ; _lcreat
        mov si, ax
        push si
        push ds
        push word created
        push word results_end - created
        API 1, 86                       ; _lwrite
        push si
        API 1, 81                       ; _lclose
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $
; The frame hands every message on to DefFrameProc.
frame_procedure:
        push bp
        mov bp, sp
        push word [bp + 14]             ; hwnd
        push word [client]
        push word [bp + 12]             ; message
        push word [bp + 10]             ; wParam
        push word [bp + 8]              ; lParam, high word
        push word [bp + 6]              ; lParam, low word
        API 2, 445                      ; DefFrameProc
        pop bp
        retf 10
; A child keeps the lParam of its MDICREATESTRUCT at WM_CREATE and hands
; every message on to DefMDIChildProc.
child_procedure:
        push bp
        mov bp, sp
        cmp word [bp + 12], 1           ; WM_CREATE
        jne .default
        les bx, [bp + 6]                ; the CREATESTRUCT
        les bx, [es:bx]                 ; its lpCreateParams: the MDICREATESTRUCT
        mov ax, [es:bx + 22]            ; lParam, low word
        mov bx, [created]
        cmp bx, CHILDREN
        jae .default
        shl bx, 1
        mov [read + bx], ax
        inc word [created]
.default:
        push word [bp + 14]
        push word [bp + 12]
        push word [bp + 10]
        push word [bp + 8]
        push word [bp + 6]
        API 2, 447                      ; DefMDIChildProc
        pop bp
        retf 10
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
instance dw 0
frame    dw 0
client   dw 0
wc:      dw 0                           ; style
wc_procedure dd 0
         dw 0, 0                        ; no class or window extra bytes
wc_instance dw 0
         dw 0, 0                        ; no icon, no cursor
         dw 13                          ; COLOR_APPWORKSPACE + 1
         dd 0                           ; no class menu
wc_class dw 0, 0
frame_class  db 'MdiCreate16', 0
child_class  db 'MdiChild16', 0
client_class db 'MDICLIENT', 0
client_create dw 0, 100                 ; no window menu, the first child id
fout     db 'C:\MDICRE16.TXT', 0
created  dw 0                           ; WM_CREATE seen by the children
read     times CHILDREN dw 0            ; the lParam each one read
results_end:
structures times CHILDREN * MDICREATE db 0
         times 64 db 0
data_end:

section fix
fix_end:
