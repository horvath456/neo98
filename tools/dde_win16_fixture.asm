; SPDX-License-Identifier: GPL-2.0-or-later
; Copyright (C) 2026 Andreas Horvath
; A 16-bit DDE client that speaks the bare messages, the way an installer of
; Windows 3.1 has Program Manager make its group: WM_DDE_INITIATE to all
; windows, WM_DDE_EXECUTE with a global block, WM_DDE_REQUEST, and
; WM_DDE_TERMINATE. It does so with the services NEODDEML, NEORAW and
; NEORAW16 (tools/dde_partner_fixture.c, and this program started with a
; parameter) and writes a record of eight words and 32 bytes of text for each
; into C:\DDE16.BIN; see tools/test_win16_dde_host.py for their meaning.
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
%macro POST 3                           ; PostMessage(server, message, client, MAKELONG(low, high))
        push word [server]
        push word %1
        push word [window]
        push word %3                    ; the high word of lParam
        push word %2                    ; the low word
        API 2, 110
%endmacro

section code
code_start:
        mov [prefix], es
        API 1, 91                       ; InitTask
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        mov es, [prefix]
        mov al, [es:80h]                ; the length of the command tail
        mov [tail], al
        mov ax, [instance]
        mov [wc_instance], ax
        mov word [wc_procedure], procedure
        mov [wc_procedure + 2], cs
        mov [wc_class + 2], ds
        push ds
        push word wc
        API 2, 57                       ; RegisterClass
        push ds
        push word class
        push ds
        push word class
        push word 0x00cf                ; WS_OVERLAPPEDWINDOW, not shown
        push word 0
        times 4 push word 10
        push word 0
        push word 0
        push word [instance]
        push word 0
        push word 0
        API 2, 41                       ; CreateWindow
        mov [window], ax
        push ds
        push word item
        API 2, 268                      ; GlobalAddAtom
        mov [item_atom], ax
        push ds
        push word service2
        API 2, 268
        mov [service16], ax
        cmp byte [tail], 1
        ja near serve
        ; The second instance of this program is the 16-bit partner.
        push ds
        push word myself
        push word 0
        API 1, 166                      ; WinExec
        mov si, 20
.wait:  call pump
        push word 100
        call pause
        dec si
        jnz .wait

        ; A procedure that takes its data segment from AX, called through
        ; MakeProcInstance with the DS of somebody else, as a library calls it.
        push cs
        push word exported
        push word [instance]
        API 1, 51                       ; MakeProcInstance
        mov [thunk], ax
        mov [thunk + 2], dx
        mov ds, [prefix]
        call far [ss:thunk]
        push ss
        pop ds
        mov [found_marker], ax

        mov word [service], service0
        call converse
        mov word [service], service1
        call converse
        mov word [service], service2
        call converse
        push ds
        push word fout
        push word 0
        API 1, 83                       ; _lcreat
        mov si, ax
        push si
        push ds
        push word results
        push word results_end - results
        API 1, 86                       ; _lwrite
        push si
        API 1, 81                       ; _lclose
quit:   mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; One conversation; the record goes to [record].
converse:
        mov word [server], 0
        mov word [acked], 0
        mov word [ended], 0
        push ds
        push word [service]
        API 2, 268
        mov [service_atom], ax
        push word -1                    ; HWND_BROADCAST
        push word 0x3e0                 ; WM_DDE_INITIATE
        push word [window]
        push word [service_atom]        ; the topic has the name of the service
        push word [service_atom]
        mov word [phase], 1
        API 2, 111                      ; SendMessage
        mov word [phase], 2
        mov bx, [record]
        cmp word [server], 0
        je near .none
        mov word [bx], 1                ; a server answered during the broadcast
        push word [server]
        API 2, 224                      ; GetWindowTask
        push ax
        API 1, 320                      ; IsTask
        or ax, ax
        jz .notask
        inc word [tasks]
.notask:
        ; WM_DDE_EXECUTE
        push word 0x2042                ; GMEM_DDESHARE GMEM_MOVEABLE GMEM_ZEROINIT
        push word 0
        push word 64
        API 1, 15                       ; GlobalAlloc
        mov [commands], ax
        push ax
        API 1, 18                       ; GlobalLock
        mov es, dx
        mov di, ax
        mov si, command
        mov cx, command_end - command
        cld
        rep movsb
        push word [commands]
        API 1, 19                       ; GlobalUnlock
        POST 0x3e8, 0, [commands]
        mov word [awaited], acked
        call until
        mov bx, [record]
        mov ax, [status]
        mov [bx + 2], ax                ; the status of WM_DDE_ACK
        mov ax, [answer]
        cmp ax, [commands]
        jne .other
        mov word [bx + 4], 1            ; the block the client posted
.other: push word [commands]
        API 1, 17                       ; GlobalFree
        mov bx, [record]
        mov [bx + 6], ax                ; 0: freed
        ; WM_DDE_REQUEST
        mov word [acked], 0
        POST 0x3e6, 1, [item_atom]      ; CF_TEXT
        mov word [awaited], acked
        call until
        mov bx, [record]
        mov ax, [answer]
        cmp ax, [item_atom]
        jne .item
        mov word [bx + 8], 1            ; the item asked for
.item:  mov ax, [data_status]
        mov [bx + 10], ax               ; the flags of DDEDATA
        mov ax, [data_format]
        mov [bx + 12], ax
        cmp word [service], service1
        jne .nopicture
        call picture
.nopicture:
        POST 0x3e1, 0, 0                ; WM_DDE_TERMINATE
        mov word [awaited], ended
        call until
        mov bx, [record]
        mov ax, [ended]
        mov [bx + 14], ax               ; 1: the server terminated too
.none:  add word [record], 48
        ret

; Asks NEORAW for a CF_METAFILEPICT, notes what its handles name here, and
; pokes the picture back; the block of WM_DDE_DATA serves for that.
picture:
        mov word [acked], 0
        mov word [keep], 1
        POST 0x3e6, 3, [item_atom]      ; WM_DDE_REQUEST, CF_METAFILEPICT
        mov word [awaited], acked
        call until
        mov word [keep], 0
        cmp word [kept], 0
        je .out
        push word [kept]
        API 1, 18                       ; GlobalLock
        mov es, dx
        mov bx, ax
        mov word [es:bx], 0x2000        ; fRelease
        push word [es:bx + 4]           ; the METAFILEPICT
        push word [kept]
        API 1, 19                       ; GlobalUnlock
        API 1, 18
        or dx, dx
        jz .out
        mov es, dx
        mov bx, ax
        mov ax, [es:bx]
        mov [found_picture], ax         ; mm
        mov ax, [es:bx + 2]
        mov [found_picture + 2], ax     ; xExt
        mov ax, [es:bx + 4]
        mov [found_picture + 4], ax     ; yExt
        push word [es:bx + 6]
        API 1, 18
        or dx, dx
        jz .out
        mov es, dx
        mov bx, ax
        mov ax, [es:bx]
        mov [found_picture + 6], ax     ; mtType
        mov ax, [es:bx + 2]
        mov [found_picture + 8], ax     ; mtHeaderSize
        POST 0x3e7, [kept], [item_atom] ; WM_DDE_POKE
.out:   ret

; The prologue the linker writes for an exported procedure.
exported:
        push ds
        pop ax
        nop
        inc bp
        push bp
        mov bp, sp
        push ds
        mov ds, ax
        mov ax, [marker]
        pop ds
        pop bp
        dec bp
        retf

; Waits up to six seconds for the word [awaited] points to.
until:  mov si, 120
.more:  call pump
        mov bx, [awaited]
        cmp word [bx], 0
        jne .done
        push word 50
        call pause
        dec si
        jnz .more
.done:  ret

pump:   push ds
        push word message
        push word 0
        push word 0
        push word 0
        push word 1                     ; PM_REMOVE
        API 2, 109                      ; PeekMessage
        or ax, ax
        jz .empty
        push ds
        push word message
        API 2, 114                      ; DispatchMessage
        jmp pump
.empty: ret

; pause(milliseconds)
pause:  push bp
        mov bp, sp
        API 2, 13                       ; GetTickCount
        mov di, ax
.more:  call pump
        API 1, 29                       ; Yield
        API 2, 13
        sub ax, di
        cmp ax, [bp + 4]
        jb .more
        pop bp
        ret 2

; The 16-bit partner: a window that serves NEORAW16 until it is told to end.
serve:  mov byte [serving], 1
        mov si, 1200
.more:  push word 50
        call pause
        cmp word [ended], 0
        jne near quit
        dec si
        jnz .more
        jmp quit

; LRESULT FAR PASCAL procedure(HWND, UINT, WPARAM, LPARAM)
procedure:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        mov ax, [bp + 12]
        cmp ax, 0x3e0
        je near .initiate
        cmp ax, 0x3e1
        je near .terminate
        cmp ax, 0x3e4
        je near .ack
        cmp ax, 0x3e5
        je near .data
        cmp ax, 0x3e6
        je near .request
        cmp ax, 0x3e8
        je near .execute
.default:
        push word [bp + 14]             ; hwnd
        push word [bp + 12]             ; message
        push word [bp + 10]             ; wParam
        push word [bp + 8]
        push word [bp + 6]
        API 2, 107                      ; DefWindowProc
        jmp .leave
.zero:  xor ax, ax
        xor dx, dx
.leave: pop di
        pop si
        pop ds
        pop bp
        retf 10
.ack:   cmp word [phase], 1
        jne .posted
        mov ax, [bp + 10]
        cmp word [server], 0
        jne .zero
        mov [server], ax
        jmp .zero
.posted:
        mov ax, [bp + 6]
        mov [status], ax
        mov ax, [bp + 8]
        mov [answer], ax
        mov word [acked], 1
        jmp .zero
.data:  mov ax, [bp + 8]
        mov [answer], ax
        cmp word [keep], 0
        je .text
        mov ax, [bp + 6]
        mov [kept], ax
        jmp .nodata
.text:
        push word [bp + 6]
        API 1, 18                       ; GlobalLock
        or dx, dx
        jz .nodata
        mov es, dx
        mov bx, ax
        mov ax, [es:bx]
        mov [data_status], ax
        mov ax, [es:bx + 2]
        mov [data_format], ax
        mov si, [record]
        mov cx, 31
.copy:  mov al, [es:bx + 4]
        mov [si + 16], al
        inc bx
        inc si
        or al, al
        loopnz .copy
        push word [bp + 6]
        API 1, 19                       ; GlobalUnlock
        push word [bp + 6]
        API 1, 17                       ; GlobalFree, as fRelease says
.nodata:
        mov word [acked], 1
        jmp .zero
.terminate:
        mov word [ended], 1
        cmp byte [serving], 0
        je .zero
        push word [bp + 10]
        push word 0x3e1
        push word [bp + 14]
        push word 0
        push word 0
        API 2, 110
        jmp .zero
; The server's side.
.initiate:
        cmp byte [serving], 0
        je .zero
        mov ax, [bp + 6]
        cmp ax, [service16]
        jne .zero
        push word [bp + 10]
        push word 0x3e4                 ; the answer is sent, with both atoms
        push word [bp + 14]
        push word [bp + 8]
        push word [bp + 6]
        API 2, 111
        jmp .zero
.execute:
        push word [bp + 8]
        API 1, 18                       ; GlobalLock
        or dx, dx
        jz .refuse
        mov es, dx
        mov di, ax
        mov si, command
        mov cx, command_end - command
        cld
        repe cmpsb
        mov si, 0x8000                  ; fAck: the commands are what was sent
        je .checked
.refuse:
        xor si, si
.checked:
        push word [bp + 8]
        API 1, 19
        push word [bp + 10]
        push word 0x3e4
        push word [bp + 14]
        push word [bp + 8]              ; the block goes back to the client
        push si
        API 2, 110
        jmp .zero
.request:
        push word 0x2042
        push word 0
        push word 64
        API 1, 15                       ; GlobalAlloc
        mov [commands], ax
        push ax
        API 1, 18
        mov es, dx
        mov di, ax
        mov word [es:di], 0x3000        ; fResponse, fRelease
        mov ax, [bp + 6]
        mov [es:di + 2], ax
        add di, 4
        mov si, reply
        mov cx, reply_end - reply
        cld
        rep movsb
        push word [commands]
        API 1, 19
        push word [bp + 10]
        push word 0x3e5                 ; WM_DDE_DATA
        push word [bp + 14]
        push word [bp + 8]
        push word [commands]
        API 2, 110
        jmp .zero
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
prefix   dw 0
instance dw 0
window   dw 0
server   dw 0
phase    dw 0
service  dw 0
service_atom dw 0
service16 dw 0
item_atom dw 0
commands dw 0
acked    dw 0
ended    dw 0
status   dw 0
answer   dw 0
data_status dw 0
data_format dw 0
awaited  dw 0
keep     dw 0
kept     dw 0
thunk    dd 0
marker   dw 0x1234
record   dw results
tail     db 0
serving  db 0
message  times 32 db 0
wc:      dw 0                           ; style
wc_procedure dd 0
         dw 0, 0                        ; no class or window extra bytes
wc_instance dw 0
         dw 0, 0                        ; no icon, no cursor
         dw 6                           ; COLOR_WINDOW + 1
         dd 0                           ; no class menu
wc_class dw class, 0
class    db 'Dde16', 0
service0 db 'NEODDEML', 0
service1 db 'NEORAW', 0
service2 db 'NEORAW16', 0
item     db 'Groups', 0
command  db '[CreateGroup("Neo98 Test")]', 0
command_end:
reply    db 'Main from sixteen', 0
reply_end:
myself   db 'C:\DDE16.EXE serve', 0
fout     db 'C:\DDE16.BIN', 0
results  times 144 db 0
; Behind the records: what the procedure behind MakeProcInstance found in its
; data, the servers whose task IsTask knows, and the picture of NEORAW.
found_marker dw 0
tasks    dw 0
found_picture times 5 dw 0
results_end:
         times 64 db 0
data_end:

section fix
fix_end:
