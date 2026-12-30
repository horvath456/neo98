; SPDX-License-Identifier: GPL-2.0-or-later
; The driver request READ LONG (128) of the CD-ROM drive, as the 16-bit half
; of SafeDisc sends it: INT 2Fh AX=1510h through DPMI 0300h, with the request
; header and the buffer in memory from GlobalDosAlloc. Reads one sector as
; data, one raw, then the sector with the wrong checksum both ways, and writes
; for each the status word, the count and the first 20 bytes of the buffer to
; C:\READLONG.BIN. The test puts the two sector numbers behind the mark SECT.
; tools/test_host_cd_bad_sectors.py; the New Executable is made as for
; tools/clock_start_win16_fixture.asm.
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

section code
code_start:
        API 1, 91                       ; InitTask
        push di
        API 2, 5                        ; InitApp
        push word 0
        push word 4096
        API 1, 184                      ; GlobalDosAlloc
        mov [sel], ax
        mov [para], dx
        push ds
        push word fout
        push word 0
        API 1, 83                       ; _lcreat
        mov [file], ax
        xor si, si
next:
        mov es, [sel]                   ; the request header at 0, the buffer at 256
        xor di, di
        mov cx, 1024
        xor ax, ax
        cld
        rep stosw
        mov byte [es:0], 27
        mov byte [es:2], 128
        mov byte [es:13], 0             ; logical block numbers
        mov word [es:14], 256
        mov ax, [para]
        mov [es:16], ax
        mov word [es:18], 1             ; one sector
        mov bx, si
        and bx, 2                       ; requests 2 and 3: the bad sector
        shl bx, 1
        mov ax, [sectors + bx]
        mov [es:20], ax
        mov ax, si
        and al, 1                       ; requests 1 and 3: raw
        mov [es:24], al

        push ds
        pop es
        mov di, regs
        mov cx, 25
        xor ax, ax
        rep stosw
        mov word [regs + 1ch], 1510h
        mov word [regs + 18h], 3        ; D:
        mov ax, [para]
        mov [regs + 22h], ax            ; ES:BX, the header
        mov ax, 0300h
        mov bx, 2fh
        xor cx, cx
        mov di, regs
        int 31h

        mov es, [sel]
        mov ax, [es:3]
        mov [res], ax
        mov ax, [es:18]
        mov [res + 2], ax
        xor bx, bx
copy:   mov al, [es:bx + 256]
        mov [res + 4 + bx], al
        inc bx
        cmp bx, 20
        jb copy
        push word [file]
        push ds
        push word res
        push word 24
        API 1, 86                       ; _lwrite
        inc si
        cmp si, 4
        jb next
        push word [file]
        API 1, 81                       ; _lclose
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
fout    db 'C:\READLONG.BIN', 0
sel     dw 0
para    dw 0
file    dw 0
        db 'SECT'
sectors dd 0, 0                         ; the good one, the bad one
res     times 24 db 0
regs    times 50 db 0
        times 512 db 0
data_end:

section fix
fix_end:
