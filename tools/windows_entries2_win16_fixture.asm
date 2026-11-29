; SPDX-License-Identifier: GPL-2.0-or-later
; More entries of the 16-bit KERNEL, USER and COMMCTRL that Windows 98's own
; 16-bit programs and libraries reach (tools/test_windows_entries_win16_host.py
; runs it after tools/windows_entries_win16_fixture.asm).
;
; size     GlobalSize of moveable and fixed blocks of 1 to 70000 bytes
; owner    KERNEL.404 FarGetOwner of a block of the program, as the program's
;          PDB, task, module or another word; KERNEL.403 FarSetOwner to the
;          module and back (COMPOBJ.DLL)
; props    USER.27 EnumProps of three properties, two by name and one by a
;          global atom: the order, the names (an atom as #n), the data, the
;          answer; and of a window without properties (OLESVR.DLL)
; wnet     USER.499 WNetErrorText of the errors 0 to 9, 50 and 2 (File
;          Manager), with a buffer of 80 and one of 6 bytes
; lib32    KERNEL.452, 453 and 486 (DESKCP16.DLL): USER32.DLL loaded, a
;          name it does not export (GetVersion is KERNEL32's) and another
;          not found, and freed
; updown   COMMCTRL.16 CreateUpDownControl (DINDI.DLL): the class of the
;          window, its range, position and parent (last: Neo98 stops there)
;
; Each line goes to C:\W16ENTR2.TXT and, when it opens, to COM1; the last is
; DONE16B. Under QEMU the program then starts C:\MEAS\ENTRY16.EXE when it is
; there.
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

; KERNEL 1, USER 2, COMMCTRL 3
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

; ---------------------------------------------------------------- size
        mov si, sizes
        mov word [flag], 2              ; GMEM_MOVEABLE
.size:  mov ax, [si]
        mov dx, [si + 2]
        or ax, dx
        jz .sized
        push word [flag]
        push word [si + 2]
        push word [si]
        API 1, 15                       ; GlobalAlloc
        mov [block], ax
        push ax
        API 1, 20                       ; GlobalSize
        mov [n1], ax
        mov [n2], dx
        push word [block]
        API 1, 17                       ; GlobalFree
        push si                         ; put takes SI
        push word [n2]
        push word [n1]
        push word [si + 2]
        push word [si]
        PRINT f_size_entry, 4
        pop si
        add si, 4
        jmp .size
.sized: cmp word [flag], 0
        je .owner
        mov word [flag], 0              ; GMEM_FIXED
        mov si, sizes_fixed
        jmp .size

; --------------------------------------------------------------- owner
.owner: push word 2
        push word 0
        push word 64
        API 1, 15                       ; GlobalAlloc
        mov [block], ax
        push ax
        API 1, 18                       ; GlobalLock: the selector in DX
        mov [selector], dx
        API 1, 37                       ; GetCurrentPDB
        mov [pdb], ax
        API 1, 36                       ; GetCurrentTask
        mov [task], ax
        push word 0
        push word [instance]
        API 1, 47                       ; GetModuleHandle(MAKEINTRESOURCE(instance))
        mov [module], ax
        push word [selector]
        API 1, 404                      ; FarGetOwner
        call owner_kind
        mov [kind1], al
        push word [selector]
        push word [module]
        API 1, 403                      ; FarSetOwner(selector, module)
        push word [selector]
        API 1, 404
        call owner_kind
        mov [kind2], al
        push word [selector]
        push word [pdb]
        API 1, 403                      ; and back to the PDB
        push word [selector]
        API 1, 404
        call owner_kind
        mov [kind3], al
        push word [block]
        API 1, 19                       ; GlobalUnlock
        push word [block]
        API 1, 17                       ; GlobalFree
        mov al, [kind3]
        xor ah, ah
        push ax
        mov al, [kind2]
        push ax
        mov al, [kind1]
        push ax
        PRINT f_owner, 3

; --------------------------------------------------------------- props
        push ds
        push word static_class
        push ds
        push word static_class
        push word 0x00cf                ; WS_OVERLAPPEDWINDOW, hidden
        push word 0
        push word 10
        push word 10
        push word 100
        push word 50
        push word 0
        push word 0
        push word [instance]
        push word 0
        push word 0
        API 2, 41                       ; CreateWindow("STATIC")
        mov [window], ax
        push ds
        push word gamma
        API 2, 268                      ; GlobalAddAtom
        mov [atom], ax
        push word [window]
        push ds
        push word alpha
        push word 0x11
        API 2, 26                       ; SetProp(window, "Alpha", 11h)
        push word [window]
        push word 0
        push word [atom]
        push word 0x33
        API 2, 26                       ; SetProp(window, MAKEINTATOM(gamma), 33h)
        push word [window]
        push ds
        push word beta
        push word 0x22
        API 2, 26                       ; SetProp(window, "Beta", 22h)
        mov byte [props], 0
        mov word [calls], 0
        push word [window]
        push cs
        push word prop_callback
        API 2, 27                       ; EnumProps
        push ds
        push word props
        push word [calls]
        push ax
        PRINT f_props, 4
        push word [window]
        push ds
        push word alpha
        API 2, 24                       ; RemoveProp
        push word [window]
        push ds
        push word beta
        API 2, 24
        push word [window]
        push word 0
        push word [atom]
        API 2, 24
        mov byte [props], 0
        mov word [calls], 0
        push word [window]
        push cs
        push word prop_callback
        API 2, 27                       ; EnumProps of none
        push word [calls]
        push ax
        PRINT f_props_none, 2
        push word [window]
        API 2, 53                       ; DestroyWindow
        push word [atom]
        API 2, 269                      ; GlobalDeleteAtom

; ---------------------------------------------------------------- wnet
        mov si, wnet_codes
.wnet:  mov ax, [si]
        cmp ax, 0xffff
        je .wnet_short
        mov byte [name], 0
        push ax
        push ds
        push word name
        push word 80
        API 2, 499                      ; WNetErrorText
        push si                         ; put takes SI
        push ds
        push word name
        push ax
        push word [si]
        PRINT f_wnet, 4
        pop si
        add si, 2
        jmp .wnet
.wnet_short:
        mov byte [name], 'q'
        mov byte [name + 1], 0
        push word 3
        push ds
        push word name
        push word 6
        API 2, 499
        push ds
        push word name
        push ax
        PRINT f_wnet_short, 3

; --------------------------------------------------------------- lib32
        push ds
        push word user32
        API 1, 452                      ; LoadLibrary32
        mov [lib], ax
        mov [lib + 2], dx
        push dx
        push ax
        push ds
        push word getversion
        API 1, 453                      ; GetProcAddress32
        mov [n1], ax
        or ax, dx
        mov [n1], ax
        push word [lib + 2]
        push word [lib]
        push ds
        push word nosuch
        API 1, 453
        or ax, dx
        mov [n2], ax
        push word [lib + 2]
        push word [lib]
        API 1, 486                      ; FreeLibrary32
        mov [n3], ax
        push word [n3]
        push word [n2]
        call nonzero
        push word [n1]
        call nonzero
        mov ax, [lib]
        or ax, [lib + 2]
        push ax
        call nonzero
        PRINT f_lib32, 4

; -------------------------------------------------------------- updown
        push ds
        push word static_class
        push ds
        push word static_class
        push word 0x00cf
        push word 0
        push word 10
        push word 10
        push word 200
        push word 80
        push word 0
        push word 0
        push word [instance]
        push word 0
        push word 0
        API 2, 41                       ; CreateWindow: the parent
        mov [window], ax
        push word 0x5000                ; WS_CHILD | WS_VISIBLE
        push word 0x0017                ; UDS_WRAP | SETBUDDYINT | ALIGNRIGHT | ARROWKEYS
        push word 5
        push word 6
        push word 20
        push word 22
        push word [window]
        push word 0x3f0
        push word [instance]
        push word 0
        push word 0x3f
        push word 2
        push word 7
        API 3, 16                       ; CreateUpDownControl
        mov [control], ax
        mov byte [name], 0
        or ax, ax
        jz .updown_print
        push ax
        push ds
        push word name
        push word 64
        API 2, 58                       ; GetClassName
        push word [control]
        push word 0x466                 ; UDM_GETRANGE
        push word 0
        push word 0
        push word 0
        API 2, 111                      ; SendMessage
        mov [n1], ax
        push word [control]
        push word 0x468                 ; UDM_GETPOS
        push word 0
        push word 0
        push word 0
        API 2, 111
        mov [n2], ax
        mov [n3], dx
        push word [control]
        API 2, 46                       ; GetParent
        mov bx, 0
        cmp ax, [window]
        jne .noparent
        mov bx, 1
.noparent:
        mov [n4], bx
.updown_print:
        push word [n4]
        push word [n3]
        push word [n2]
        push word [n1]
        push ds
        push word name
        push word [control]
        call nonzero
        PRINT f_updown, 7
        push word [window]
        API 2, 53                       ; DestroyWindow

; ---------------------------------------------------------------- done
        mov si, done
        call put_text
        push word [file]
        API 1, 81                       ; _lclose
        push ds
        push word entry16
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
        push word entry16
        push word 1                     ; SW_SHOWNORMAL
        API 1, 166                      ; WinExec
quit:   mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; owner_kind: AX is an owner; AL becomes p (the PDB), t (the task),
; m (the module), 0 (none) or x.
owner_kind:
        mov bx, ax
        mov al, 'p'
        cmp bx, [pdb]
        je .done
        mov al, 't'
        cmp bx, [task]
        je .done
        mov al, 'm'
        cmp bx, [module]
        je .done
        mov al, '0'
        or bx, bx
        jz .done
        mov al, 'x'
.done:  ret

; BOOL FAR PASCAL prop_callback(HWND, LPCSTR, HANDLE): the name (an atom as
; #n) and the data go into `props`, and TRUE goes on.
prop_callback:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        push ss
        pop ds
        inc word [calls]
        ; the name: a far pointer, or an atom in the low word
        mov ax, [bp + 8]
        mov dx, [bp + 10]
        or dx, dx
        jnz .name
        push word [bp + 6]
        push ds
        push word f_prop_atom
        push ds
        push word piece
        API 2, 420
        add sp, 10
        jmp .append
.name:  push word [bp + 6]
        push dx
        push ax
        push ds
        push word f_prop_name
        push ds
        push word piece
        API 2, 420
        add sp, 14
.append:
        push ds
        push word props
        push ds
        push word piece
        API 1, 89                       ; lstrcat
        mov ax, 1
        pop di
        pop si
        pop ds
        pop bp
        retf 8

; nonzero: the word under the return address becomes 1 when it is not zero.
nonzero:
        pop word [back]
        pop ax
        or ax, ax
        jz .zero
        mov ax, 1
.zero:  push ax
        jmp [back]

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
flag     dw 0
block    dw 0
selector dw 0
pdb      dw 0
task     dw 0
module   dw 0
window   dw 0
control  dw 0
atom     dw 0
calls    dw 0
back     dw 0
lib      dd 0
kind1    db 0
kind2    db 0
kind3    db 0
         db 0
n1       dw 0
n2       dw 0
n3       dw 0
n4       dw 0
sizes    dd 1, 4, 6, 15, 16, 17, 31, 32, 33, 48, 100, 256, 1000, 4096, 65535, 65536, 70000, 0
sizes_fixed dd 1, 6, 16, 17, 33, 100, 0
wnet_codes dw 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 50, 0xffff
ofs      times 136 db 0
props    times 200 db 0
piece    times 64 db 0
name     times 132 db 0
static_class db 'STATIC', 0
alpha    db 'Alpha', 0
beta     db 'Beta', 0
gamma    db 'Gamma', 0
user32   db 'USER32.DLL', 0
getversion db 'GetVersion', 0
nosuch   db 'NoSuchFunction', 0
entry16  db 'C:\MEAS\ENTRY16.EXE', 0
fout     db 'C:\W16ENTR2.TXT', 0
comname  db 'COM1', 0
done     db 'DONE16B', 13, 10, 0
f_size_entry db 'size %lu=%lu', 13, 10, 0
f_owner  db 'owner=%c,set=%c,back=%c', 13, 10, 0
f_props  db 'props=%d,calls=%u:%s', 13, 10, 0
f_props_none db 'props.none=%d,calls=%u', 13, 10, 0
f_prop_atom db ' #atom=%x', 0
f_prop_name db ' %s=%x', 0
f_wnet   db 'wnet %u=%u:%s', 13, 10, 0
f_wnet_short db 'wnet.short=%u:%s', 13, 10, 0
f_updown db 'updown=%u,class=%s,range=%x,pos=%x/%x,parent=%u', 13, 10, 0
f_lib32  db 'lib32=%u,proc=%u,none=%u,free=%u', 13, 10, 0
line     times 300 db 0
data_end:

section fix
fix_end:
