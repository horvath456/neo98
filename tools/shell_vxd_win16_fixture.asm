; SPDX-License-Identifier: GPL-2.0-or-later
; The protected-mode entry of the SHELL VxD (device 17h) as PIFMGR.DLL uses
; it when it loads (tools/test_shell_vxd_host.py): `int 2Fh` AX=1684h
; BX=17h hands out the entry in ES:DI, and PIFMGR's LibEntry calls it far
; with EDX=104h, ECX the number it got back last (0 at first) and ES:EDI a
; buffer of 100 bytes, until the carry is set (PIFMGR then refuses to load)
; or ECX comes back 0 (done); a name at +14h of the buffer is a library of
; property sheets that PIFMGR loads (LoadPropertyLib).
;
; One line for the entry, one for each call (at most eight): the ECX sent,
; the carry, EAX, ECX and EDX that came back, the first 14h bytes of the
; buffer in hex and the name at 14h.
;
; Then the bitmap PIFMGR's LibEntry makes with COMMCTRL's CreateMappedBitmap
; (instance of PIFMGR, 100, no flags, no colour map): for LoadBitmap of the
; same resource and for CreateMappedBitmap, one line each with the size and
; how many of its pixels (GetPixel in a memory context) are black, grey,
; light grey, white, blue, magenta, navy (the highlight of the standard
; scheme) and anything else.
;
; Then function 107h for the device IDs 0Ch (VDD), 0Dh, 17h, 1, 0Ah, 0Eh,
; 26h and 0, one line each: the ID, the carry, EAX and EDX.
;
; Then MEASURE_DONE. Each line goes to C:\SHVXD16.TXT and, when it opens, to
; COM1 (the same program measures the real Windows).
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

; A far call the loader fills in: module 1 is KERNEL, 2 is USER, 3 is GDI,
; 4 is COMMCTRL.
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
        push ds
        push word outname
        push word 0
        API 1, 83                       ; _lcreat
        mov [outfile], ax
        push ds
        push word comname
        push word 1                     ; OF_WRITE
        API 1, 85                       ; _lopen
        mov [com], ax

        xor di, di
        mov es, di
        mov bx, 17h
        mov ax, 1684h
        int 2Fh
        mov [entry], di
        mov [entry + 2], es
        push word [entry]
        push word [entry + 2]
        push ds
        push word f_entry
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 12
        mov si, line
        call put
        mov ax, [entry]
        or ax, [entry + 2]
        jz done

        xor ecx, ecx
.call:  mov [sent], ecx
        push ds
        pop es
        mov di, buffer
        mov cx, 100
        xor al, al
        cld
        rep stosb
        mov ecx, [sent]
        mov edi, buffer
        mov eax, 0
        mov edx, 104h
        push ds
        call far [entry]
        pop ds
        pushf
        pop word [flags]
        mov [r_eax], eax
        mov [r_ecx], ecx
        mov [r_edx], edx
        and word [flags], 1

        ; the first 14h bytes in hex
        mov si, buffer
        mov di, hex
        mov cx, 14h
.hex:   lodsb
        mov ah, al
        shr al, 4
        call nibble
        mov al, ah
        and al, 0fh
        call nibble
        loop .hex
        mov byte [di], 0

        push ds
        push word buffer + 14h
        push ds
        push word hex
        push dword [r_edx]
        push dword [r_ecx]
        push dword [r_eax]
        push word [flags]
        push dword [sent]
        push ds
        push word f_call
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 34
        mov si, line
        call put

        inc word [count]
        cmp word [count], 8
        jae done
        test word [flags], 1
        jnz done
        mov ecx, [r_ecx]
        or ecx, ecx
        jnz .call

done:   push ds
        push word pifmgr
        API 1, 95                       ; LoadLibrary
        mov [library], ax
        cmp ax, 32
        jb .end
        push ax
        push word 0
        push word 100
        API 2, 175                      ; LoadBitmap
        mov bx, l_load
        call census
        push word [library]
        push word 100
        push word 0
        push dword 0
        push word 0
        API 4, 8                        ; CreateMappedBitmap
        mov bx, l_mapped
        call census
.end:   call vxd107
        mov si, s_done
        call put
        push word [outfile]
        API 1, 81                       ; _lclose
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; vxd107: function 107h of the entry for each device ID of the list, one
; line each: the ID, the carry, EAX and EDX that came back. PIFMGR's Screen
; page asks it for the VDD (0Ch) and compares the answer with 300h.
vxd107: mov ax, [entry]
        or ax, [entry + 2]
        jz .done
        mov si, devices
.device:
        movzx eax, word [si]
        cmp ax, 0fffeh
        je .done
        mov [device], ax
        mov [device_at], si
        xor ebx, ebx
        xor ecx, ecx
        mov edx, 107h
        push ds
        call far [entry]
        pop ds
        pushf
        pop word [flags]
        and word [flags], 1
        mov [r_eax], eax
        mov [r_edx], edx
        push dword [r_edx]
        push dword [r_eax]
        push word [flags]
        push word [device]
        push ds
        push word f_vxd
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 20
        mov si, line
        call put
        mov si, [device_at]
        add si, 2
        jmp .device
.done:  ret

; census: the line of the bitmap AX (label at ds:bx), which it deletes.
census: mov [bitmap], ax
        mov [label], bx
        push ds
        pop es
        mov di, counts
        mov cx, 8
        xor ax, ax
        rep stosw
        mov word [bm + 2], 0
        mov word [bm + 4], 0
        cmp word [bitmap], 0
        je .line
        push word [bitmap]
        push word 14
        push ds
        push word bm
        API 3, 82                       ; GetObject
        push word 0
        API 3, 52                       ; CreateCompatibleDC
        mov [dc], ax
        push ax
        push word [bitmap]
        API 3, 45                       ; SelectObject
        mov [old], ax
        mov word [y], 0
.row:   mov ax, [y]
        cmp ax, [bm + 4]
        jge .rows
        mov word [x], 0
.col:   mov ax, [x]
        cmp ax, [bm + 2]
        jge .next
        push word [dc]
        push word [x]
        push word [y]
        API 3, 83                       ; GetPixel
        and dx, 0ffh
        mov si, colours
        xor bx, bx
.find:  cmp bx, 7
        je .count
        cmp ax, [si]
        jne .other
        cmp dx, [si + 2]
        je .count
.other: add si, 4
        inc bx
        jmp .find
.count: shl bx, 1
        inc word [counts + bx]
        inc word [x]
        jmp .col
.next:  inc word [y]
        jmp .row
.rows:  push word [dc]
        push word [old]
        API 3, 45                       ; SelectObject
        push word [dc]
        API 3, 68                       ; DeleteDC
        push word [bitmap]
        API 3, 69                       ; DeleteObject
.line:  mov si, counts + 14
        mov cx, 8
.push:  push word [si]
        sub si, 2
        loop .push
        push word [bm + 4]
        push word [bm + 2]
        push ds
        push word [label]
        push ds
        push word f_census
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 32
        mov si, line
        call put
        ret

; nibble: the hex digit of AL (0..15) at ds:di.
nibble: add al, '0'
        cmp al, '9'
        jbe .digit
        add al, 'a' - '0' - 10
.digit: mov [di], al
        inc di
        ret

; put: the zero-ended text at ds:si into the file and COM1.
put:    push ds
        push si
        API 1, 90                       ; lstrlen
        mov cx, ax
        push cx
        push word [outfile]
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
outfile  dw 0
com      dw -1
entry    dw 0, 0
sent     dd 0
flags    dw 0
r_eax    dd 0
r_ecx    dd 0
r_edx    dd 0
count    dw 0
outname  db 'C:\SHVXD16.TXT', 0
comname  db 'COM1', 0
f_entry  db 'entry %04x:%04x', 13, 10, 0
f_call   db 'call ecx=%08lx carry=%u eax=%08lx ecx=%08lx edx=%08lx head=%s name=%s', 13, 10, 0
s_done   db 'MEASURE_DONE', 13, 10, 0
f_vxd    db 'vxd107.%04x=carry %u eax %08lx edx %08lx', 13, 10, 0
devices  dw 0ch, 0dh, 17h, 1, 0ah, 0eh, 26h, 0, 0fffeh
device   dw 0
device_at dw 0
f_census db '%s %dx%d black %u grey %u light %u white %u blue %u magenta %u navy %u other %u', 13, 10, 0
l_load   db 'loadbitmap', 0
l_mapped db 'mapped', 0
pifmgr   db 'PIFMGR.DLL', 0
colours  dd 000000h, 808080h, 0c0c0c0h, 0ffffffh, 0ff0000h, 0ff00ffh, 800000h
library  dw 0
bitmap   dw 0
label    dw 0
dc       dw 0
old      dw 0
x        dw 0
y        dw 0
counts   times 8 dw 0
bm       times 8 dw 0
hex      times 44 db 0
line     times 300 db 0
buffer   times 100 db 0
         times 512 db 0
data_end:

section fix
fix_end:
