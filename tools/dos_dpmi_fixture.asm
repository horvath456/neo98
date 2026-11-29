; SPDX-License-Identifier: GPL-2.0-or-later
; The memory a DOS program is given in an MS-DOS window, and the DPMI host
; behind it (tools/test_dos_memory_host.py, docs/DOS-WINDOW-MEMORY.md),
; measured with the same program in Windows 98 SE and Windows 95 OSR2.
;
; C:\DPMI.OUT (written as DPMI.TMP and renamed) gets name=value lines, in
; hexadecimal unless the name ends in "_d":
;
;   memory: INT 12h, INT 15h AH=88h, the top of memory in the PSP, the
;   largest block of INT 21h AH=48h after the program gave back all but
;   64 KB, the XMS driver (version, HMA, free memory by 08h and 88h, an
;   allocation of the largest block), EMS, the DOS and Windows versions,
;   the environment (its block, the bytes in use, the strings);
;   DPMI: INT 2Fh AX=1687h, then a client of its own that switches to
;   protected mode (16-bit, or 32-bit when the command tail starts with
;   "X") and calls the functions of INT 31h a DOS extender uses: the
;   selectors it is given, descriptors, DOS memory, interrupt vectors,
;   exceptions, translation services (0300h to 0306h, a real-mode
;   callback), the version, memory blocks, interrupts and DOS calls made
;   in protected mode, the timer interrupt seen there, and the end by
;   INT 21h AH=4Ch.
;
; The command tail: "M" memory only, "D" memory and a 16-bit client, "X"
; memory and a 32-bit client. A second letter "W" waits for "~" before the
; end. A name after a space replaces DPMI in the files' names
; ("D MEMAUTO": C:\MEMAUTO.TMP and C:\MEMAUTO.OUT).
bits 16
org 0x100

%define RM_EDI 0x00
%define RM_ESI 0x04
%define RM_EBP 0x08
%define RM_EBX 0x10
%define RM_EDX 0x14
%define RM_ECX 0x18
%define RM_EAX 0x1c
%define RM_FLAGS 0x20
%define RM_ES 0x22
%define RM_DS 0x24
%define RM_FS 0x26
%define RM_GS 0x28
%define RM_IP 0x2a
%define RM_CS 0x2c
%define RM_SP 0x2e
%define RM_SS 0x30

; A line "name=" from the string at the label.
%macro NAME 1
    mov si, %1
    call put_name
%endmacro

start:
    cld
    mov [psp], cs
    mov si, 0x81
.skip:
    lodsb
    cmp al, ' '
    je .skip
    cmp al, 9
    je .skip
    and al, 0xdf
    mov [mode], al
    lodsb
    and al, 0xdf
    mov [wait_end], al
    ; The name of the files, when one follows.
    dec si
.name_skip:
    lodsb
    cmp al, 13
    je .named
    cmp al, ' '
    jne .name_skip
.name_space:
    lodsb
    cmp al, ' '
    je .name_space
    cmp al, 13
    je .named
    cmp al, 'A'
    jb .named
    mov di, out_tmp + 3
    mov bx, out_name + 3
    mov cx, 8
.name_char:
    mov [di], al
    mov [bx], al
    inc di
    inc bx
    lodsb
    cmp al, ' '
    jbe .name_end
    loop .name_char
.name_end:
    mov dword [di], '.TMP'
    mov byte [di + 4], 0
    mov dword [bx], '.OUT'
    mov byte [bx + 4], 0
.named:
    mov word [outp], buffer
    ; The file first, so every line can go out as it is made.
    mov dx, out_tmp
    xor cx, cx
    mov ah, 0x3c
    int 0x21
    jnc .opened
    mov ax, 0x4c01
    int 0x21
.opened:
    mov [fh], ax
    call memory
    cmp byte [mode], 'D'
    je .client
    cmp byte [mode], 'X'
    jne finish_rm
.client:
    jmp dpmi_client

; Closes the file, renames it and ends (real mode).
finish_rm:
    call flush
    mov bx, [fh]
    mov ah, 0x3e
    int 0x21
    mov dx, out_name
    mov ah, 0x41
    int 0x21
    push ds
    pop es
    mov dx, out_tmp
    mov di, out_name
    mov ah, 0x56
    int 0x21
    cmp byte [wait_end], 'W'
    jne .end
.key:
    mov ah, 0
    int 0x16
    cmp al, '~'
    jne .key
.end:
    mov ax, 0x4c00
    int 0x21

; ------------------------------------------------------------------ memory
memory:
    NAME n_int12
    int 0x12
    call hex16
    call newline
    NAME n_int15
    mov ah, 0x88
    clc
    int 0x15
    call hex16
    mov al, ','
    call putc
    mov ax, 0
    adc ax, 0
    call hex16
    call newline
    NAME n_top
    mov ax, [2]
    call hex16
    call newline
    NAME n_dosver
    mov ax, 0x3000
    int 0x21
    call hex16
    mov al, ','
    call putc
    mov ax, 0x3306
    xor bx, bx
    int 0x21
    mov ax, bx
    call hex16
    mov al, ','
    call putc
    mov ax, dx
    call hex16
    call newline
    NAME n_win
    mov ax, 0x1600
    int 0x2f
    xor ah, ah
    call hex16
    mov al, ','
    call putc
    mov ax, 0x160a
    xor bx, bx
    int 0x2f
    push bx
    call hex16
    mov al, ','
    call putc
    pop ax
    call hex16
    call newline
    ; The largest block, a .COM keeping 64 KB of what it owns.
    mov bx, 0x1000
    mov ah, 0x4a
    int 0x21
    NAME n_block
    mov bx, 0xffff
    mov ah, 0x48
    int 0x21
    mov ax, bx
    call hex16
    call newline
    call xms_report
    call ems_report
    call env_report
    ; DPMI: INT 2Fh AX=1687h with every register it answers.
    NAME n_1687
    mov ax, 0x1687
    xor bx, bx
    xor cx, cx
    xor dx, dx
    xor si, si
    xor di, di
    push es
    int 0x2f
    mov [entry], di
    mov [entry + 2], es
    mov [host_paras], si
    mov [have_dpmi], ax
    push es
    push di
    push si
    push dx
    push cx
    push bx
    call hex16                      ; AX
    mov al, ','
    call putc
    pop ax
    call hex16                      ; BX: flags, bit 0 32-bit programs
    mov al, ','
    call putc
    pop ax
    xor ah, ah
    call hex16                      ; CL: the processor
    mov al, ','
    call putc
    pop ax
    call hex16                      ; DX: the version
    mov al, ','
    call putc
    pop ax
    call hex16                      ; SI: paragraphs of the host's data
    mov al, ','
    call putc
    pop ax
    pop dx
    push ax
    mov ax, dx
    call hex16                      ; ES
    mov al, ':'
    call putc
    pop ax
    call hex16                      ; DI
    call newline
    pop es
    call flush
    ret

xms_report:
    NAME n_xms
    mov ax, 0x4300
    int 0x2f
    cmp al, 0x80
    je .there
    mov al, '-'
    call putc
    call newline
    ret
.there:
    push es
    mov ax, 0x4310
    int 0x2f
    mov [xms], bx
    mov [xms + 2], es
    pop es
    mov ah, 0x00
    call far [xms]
    push dx
    push bx
    call hex16                      ; version
    mov al, ','
    call putc
    pop ax
    call hex16                      ; revision
    mov al, ','
    call putc
    pop ax
    call hex16                      ; HMA there
    mov al, ','
    call putc
    mov ah, 0x08
    xor bl, bl
    call far [xms]
    mov [xms_largest], ax
    push bx
    push dx
    call hex16                      ; largest free block, KB
    mov al, ','
    call putc
    pop ax
    call hex16                      ; all free, KB
    mov al, ','
    call putc
    pop ax
    xor ah, ah
    call hex16                      ; BL
    call newline
    ; The 3.0 query with 32-bit sizes.
    NAME n_xms88
    mov ah, 0x88
    xor bl, bl
    xor ecx, ecx
    call far [xms]
    push ecx
    push edx
    push bx
    call hex32                      ; largest
    mov al, ','
    call putc
    pop ax
    xor ah, ah
    call hex16                      ; BL
    mov al, ','
    call putc
    pop eax
    call hex32                      ; all free
    mov al, ','
    call putc
    pop eax
    call hex32                      ; highest address
    call newline
    ; The largest block allocated, then freed.
    NAME n_xmsalloc
    mov ah, 0x09
    mov dx, [xms_largest]
    call far [xms]
    push bx
    push dx
    call hex16                      ; AX 1 when it worked
    mov al, ','
    call putc
    pop ax
    push ax
    call hex16                      ; the handle
    mov al, ','
    call putc
    pop dx
    pop ax
    xor ah, ah
    call hex16                      ; BL
    mov ah, 0x0a
    call far [xms]
    call newline
    ; The HMA: allocated by the program, as DOS=HIGH leaves it.
    NAME n_hma
    mov ah, 0x01
    mov dx, 0xffff
    call far [xms]
    push ax
    push bx
    call hex16
    mov al, ','
    call putc
    pop ax
    xor ah, ah
    call hex16
    pop ax
    cmp ax, 1
    jne .no_hma
    mov ah, 0x02
    call far [xms]
.no_hma:
    call newline
    ret

ems_report:
    NAME n_ems
    mov dx, emm_name
    mov ax, 0x3d00
    int 0x21
    jc .none
    mov bx, ax
    mov ah, 0x3e
    int 0x21
    mov ah, 0x46
    int 0x67
    push ax
    mov ah, 0x42
    int 0x67
    pop cx
    or ah, ah
    jnz .none
    push dx
    push bx
    mov ax, cx
    call hex16                      ; version
    mov al, ','
    call putc
    pop ax
    call hex16                      ; free pages
    mov al, ','
    call putc
    pop ax
    call hex16                      ; all pages
    call newline
    ret
.none:
    mov al, '-'
    call putc
    call newline
    ret

; The environment: the size of its block, the bytes in use up to the two
; zeros, and the strings, each followed by "|".
env_report:
    NAME n_env
    push es
    mov ax, [0x2c]
    push ax
    call hex16
    mov al, ','
    call putc
    pop ax
    dec ax
    mov es, ax
    mov ax, [es:3]
    shl ax, 4
    call hex16
    mov al, ','
    call putc
    mov ax, es
    inc ax
    mov es, ax
    xor bx, bx
.scan:
    cmp word [es:bx], 0
    je .end
    inc bx
    cmp bx, 0x7ff0
    jb .scan
.end:
    lea ax, [bx + 2]
    call hex16                      ; in use, with both zeros
    mov al, ','
    call putc
    mov ax, [es:bx + 2]
    call hex16                      ; the count before the program's name
    call newline
    NAME n_envtext
    xor bx, bx
.copy:
    mov al, [es:bx]
    inc bx
    or al, al
    jnz .char
    cmp byte [es:bx], 0
    je .done
    mov al, '|'
.char:
    call putc
    cmp bx, 400
    jb .copy
.done:
    call newline
    NAME n_progname
    add bx, 3
.name:
    mov al, [es:bx]
    or al, al
    jz .named
    call putc
    inc bx
    cmp bx, 600
    jb .name
.named:
    call newline
    pop es
    ret

; ------------------------------------------------------------------ DPMI
dpmi_client:
    cmp word [have_dpmi], 0
    je .there
    jmp finish_rm
.there:
    ; The host's data: SI paragraphs of DOS memory.
    mov bx, [host_paras]
    or bx, bx
    jz .no_data
    mov ah, 0x48
    int 0x21
    jnc .data
    NAME n_fail
    mov si, t_hostmem
    call puts
    call newline
    jmp finish_rm
.data:
    mov es, ax
.no_data:
    call flush
    xor ax, ax
    cmp byte [mode], 'X'
    jne .bits
    inc ax
.bits:
    mov [bits32], ax
    call far [entry]
    jnc pm_start
    push ax
    push ds
    pop es
    NAME n_fail
    mov si, t_switch
    call puts
    pop ax
    call hex16
    call newline
    jmp finish_rm

; Protected mode from here.
pm_start:
    mov [pm], byte 1
    mov [data_sel], ds
    mov ax, [bits32]
    mov [bits32_cs], ax
    mov [sel_cs], cs
    mov [sel_ds], ds
    mov [sel_ss], ss
    mov [sel_es], es
    pushf
    pop word [pm_flags]
    mov [pm_esp], esp
    push ds
    pop es
    NAME n_entry
    mov ax, [sel_cs]
    call hex16c
    mov ax, [sel_ds]
    call hex16c
    mov ax, [sel_ss]
    call hex16c
    mov ax, [sel_es]
    call hex16c
    mov eax, [pm_esp]
    call hex32c
    mov ax, [pm_flags]
    call hex16
    call newline
    ; The environment's selector in the PSP.
    NAME n_envsel
    push ds
    mov ds, [sel_es]
    mov ax, [0x2c]
    pop ds
    mov [sel_env], ax
    call hex16
    call newline
    ; Access rights and limits of the four and of the environment.
    NAME n_lar
    mov si, sel_cs
    mov cx, 5
.lar:
    lodsw
    push si
    push cx
    lar eax, ax
    jz .lar_ok
    mov eax, 0xffffffff
.lar_ok:
    call hex32c
    pop cx
    pop si
    loop .lar
    call newline
    NAME n_lsl
    mov si, sel_cs
    mov cx, 5
.lsl:
    lodsw
    push si
    push cx
    lsl eax, ax
    jz .lsl_ok
    mov eax, 0xffffffff
.lsl_ok:
    call hex32c
    pop cx
    pop si
    loop .lsl
    call newline
    NAME n_base
    mov si, sel_cs
    mov cx, 5
.base:
    lodsw
    push si
    push cx
    mov bx, ax
    mov ax, 0x0006
    int 0x31
    jnc .base_ok
    mov cx, 0xffff
    mov dx, cx
.base_ok:
    mov ax, cx
    shl eax, 16
    mov ax, dx
    call hex32c
    pop cx
    pop si
    loop .base
    call newline
    call flush
    ; 0400h: the version.
    NAME n_0400
    mov ax, 0x0400
    int 0x31
    push dx
    push cx
    push bx
    call hex16c
    pop ax
    call hex16c
    pop ax
    xor ah, ah
    call hex16c
    pop ax
    call hex16
    call newline
    ; 0500h: the free memory, twelve doublewords.
    NAME n_0500
    mov di, info
    mov cx, 24
    mov ax, 0xaaaa
    rep stosw
    mov di, info
    mov ax, 0x0500
    call int31_32
    call carry_ax
    mov si, info
    mov cx, 12
.info:
    lodsd
    push si
    push cx
    call hex32c
    pop cx
    pop si
    loop .info
    call newline
    call flush
    call descriptors
    call dos_memory
    call vectors
    call translation
    call memory_blocks
    call more_functions
    call pm_interrupts
    call exceptions
    call irq_hook
    ; The end: the file closed and renamed through the real mode, then
    ; INT 21h AH=4Ch in protected mode.
    call flush
    mov ax, [fh]
    mov [rm + RM_EBX], ax
    mov word [rm + RM_EAX], 0x3e00
    mov bl, 0x21
    call rm_int
    mov word [rm + RM_EAX], 0x4100
    mov word [rm + RM_EDX], out_name
    mov bl, 0x21
    call rm_int
    mov word [rm + RM_EAX], 0x5600
    mov word [rm + RM_EDX], out_tmp
    mov word [rm + RM_EDI], out_name
    mov bl, 0x21
    call rm_int
    cmp byte [wait_end], 'W'
    jne .end
.key:
    mov ah, 0
    int 0x16
    cmp al, '~'
    jne .key
.end:
    mov ax, 0x4c00
    int 0x21

; INT 31h with ES:DI or ES:EDI, as the client's size says.
int31_32:
    movzx edi, di
    movzx esi, si
    int 0x31
    ret

; Descriptors: 0000h, 0003h, 000Bh, 0006h to 0009h, 000Ah, 0001h, 0002h.
descriptors:
    NAME n_0000
    mov ax, 0x0000
    mov cx, 2
    int 0x31
    call carry_ax
    mov [new_sel], ax
    mov ax, 0x0003
    int 0x31
    mov [sel_step], ax
    call hex16
    call newline
    NAME n_000b
    mov bx, [new_sel]
    call descriptor
    call newline
    ; Base 12345h, limit 0FFFFFh, then rights F2h with the B bit.
    mov bx, [new_sel]
    mov cx, 0x0001
    mov dx, 0x2345
    NAME n_0007
    mov ax, 0x0007
    int 0x31
    call carry_ax
    mov bx, [new_sel]
    mov ax, 0x0006
    int 0x31
    mov ax, cx
    call hex16
    mov ax, dx
    call hex16
    call newline
    NAME n_0008
    mov bx, [new_sel]
    mov cx, 0x000f
    mov dx, 0xffff
    mov ax, 0x0008
    int 0x31
    call carry_ax
    mov bx, [new_sel]
    call descriptor
    call newline
    NAME n_0009
    mov bx, [new_sel]
    mov cx, 0x40f2
    mov ax, 0x0009
    int 0x31
    call carry_ax
    mov bx, [new_sel]
    call descriptor
    call newline
    ; A code selector of a limit too large for a byte-granular segment.
    NAME n_0008b
    mov bx, [new_sel]
    mov cx, 0x0010
    mov dx, 0x0000
    mov ax, 0x0008
    int 0x31
    call carry_ax
    mov bx, [new_sel]
    call descriptor
    call newline
    NAME n_000a
    mov bx, [sel_cs]
    mov ax, 0x000a
    int 0x31
    call carry_ax
    mov [alias_sel], ax
    mov bx, ax
    call descriptor
    call newline
    ; 000Ch: a descriptor written as a whole, then read.
    NAME n_000c
    mov bx, [new_sel]
    add bx, [sel_step]
    mov di, desc
    mov dword [di], 0x5678ffff
    mov dword [di + 4], 0x0000f234
    push ds
    pop es
    mov ax, 0x000c
    call int31_32
    call carry_ax
    mov bx, [new_sel]
    add bx, [sel_step]
    call descriptor
    call newline
    NAME n_0001
    mov bx, [alias_sel]
    mov ax, 0x0001
    int 0x31
    call carry_ax
    mov bx, [alias_sel]
    mov ax, 0x0001
    int 0x31
    call carry_ax                   ; freed twice
    mov bx, [new_sel]
    mov ax, 0x0001
    int 0x31
    call carry_ax
    mov bx, [new_sel]
    add bx, [sel_step]
    mov ax, 0x0001
    int 0x31
    call carry_ax
    call newline
    ; 0002h: the BIOS data and the colour screen, twice each.
    NAME n_0002
    mov bx, 0x0040
    mov ax, 0x0002
    int 0x31
    call carry_ax
    mov [bios_sel], ax
    mov bx, 0x0040
    mov ax, 0x0002
    int 0x31
    call carry_ax
    mov bx, 0xb800
    mov ax, 0x0002
    int 0x31
    call carry_ax
    mov bx, [bios_sel]
    call descriptor
    call newline
    ; 0004h, 0005h: a selector locked and unlocked (0.9, nothing done).
    NAME n_0004
    mov bx, [sel_ds]
    mov ax, 0x0004
    int 0x31
    call carry_ax
    mov bx, [sel_ds]
    mov ax, 0x0005
    int 0x31
    call carry_ax
    call newline
    ; 000Dh: the first of the reserved selectors, 0Ch.
    NAME n_000d
    mov bx, 0x000f
    mov ax, 0x000d
    int 0x31
    call carry_ax
    call newline
    call flush
    ret

; The eight bytes of the descriptor BX (000Bh), or the error.
descriptor:
    mov di, desc
    push ds
    pop es
    mov ax, 0x000b
    call int31_32
    jnc .got
    call carry_ax
    ret
.got:
    mov eax, [desc + 4]
    call hex32
    mov al, '.'
    call putc
    mov eax, [desc]
    call hex32
    ret

; DOS memory: 0100h, 0102h, 0101h, and the largest block.
dos_memory:
    NAME n_0100
    mov bx, 0x0010
    mov ax, 0x0100
    int 0x31
    push dx
    call carry_ax
    pop ax
    mov [dos_sel], ax
    call hex16c
    mov ax, [dos_sel]
    lsl eax, ax
    call hex32c
    mov bx, [dos_sel]
    mov ax, 0x0006
    int 0x31
    mov ax, cx
    call hex16
    mov ax, dx
    call hex16
    call newline
    NAME n_0102
    mov bx, 0x0020
    mov dx, [dos_sel]
    mov ax, 0x0102
    int 0x31
    call carry_ax
    mov ax, [dos_sel]
    lsl eax, ax
    call hex32
    call newline
    NAME n_0101
    mov dx, [dos_sel]
    mov ax, 0x0101
    int 0x31
    call carry_ax
    mov dx, [dos_sel]
    mov ax, 0x0101
    int 0x31
    call carry_ax
    call newline
    NAME n_0100max
    mov bx, 0xffff
    mov ax, 0x0100
    int 0x31
    push bx
    call carry_ax
    pop ax
    call hex16
    call newline
    call flush
    ret

; Interrupt vectors: 0200h, 0204h, 0202h.
vectors:
    NAME n_0200
    mov bl, 0x21
    mov ax, 0x0200
    int 0x31
    mov ax, cx
    call hex16
    mov al, ':'
    call putc
    mov ax, dx
    call hex16
    mov al, ','
    call putc
    mov bl, 0x08
    mov ax, 0x0200
    int 0x31
    mov ax, cx
    call hex16
    mov al, ':'
    call putc
    mov ax, dx
    call hex16
    call newline
    NAME n_0204
    mov si, vector_list
.next:
    lodsb
    cmp al, 0xff
    je .done
    push si
    mov bl, al
    mov ax, 0x0204
    xor edx, edx
    int 0x31
    mov ax, cx
    call hex16
    mov al, ':'
    call putc
    mov eax, edx
    call hex32c
    pop si
    jmp .next
.done:
    call newline
    NAME n_0202
    mov si, exception_list
.enext:
    lodsb
    cmp al, 0xff
    je .edone
    push si
    mov bl, al
    mov ax, 0x0202
    xor edx, edx
    int 0x31
    pushf
    mov ax, cx
    call hex16
    mov al, ':'
    call putc
    mov eax, edx
    call hex32
    popf
    mov al, ','
    jnc .ecarry
    mov al, '!'
.ecarry:
    call putc
    pop si
    jmp .enext
.edone:
    call newline
    call flush
    ret

; Translation services: 0300h to 0306h.
translation:
    call rm_clear
    NAME n_0300
    mov word [rm + RM_EAX], 0x3000
    mov bl, 0x21
    call rm_int
    call carry_ax
    mov ax, [rm + RM_EAX]
    call hex16c
    mov word [rm + RM_EAX], 0x6200
    mov bl, 0x21
    call rm_int
    mov ax, [rm + RM_EBX]
    call hex16c
    mov ax, [rm + RM_FLAGS]
    call hex16c
    mov ax, [rm + RM_SS]
    call hex16c
    mov ax, [rm + RM_SP]
    call hex16
    call newline
    NAME n_0301
    call rm_clear
    mov ax, [psp]
    mov [rm + RM_CS], ax
    mov word [rm + RM_IP], rm_far
    mov dword [rm + RM_EAX], 0x11110000
    mov ax, 0x0301
    xor bx, bx
    xor cx, cx
    push ds
    pop es
    mov di, rm
    call int31_32
    call carry_ax
    mov eax, [rm + RM_EAX]
    call hex32c
    mov ax, [rm + RM_DS]
    call hex16
    call newline
    NAME n_0302
    call rm_clear
    mov ax, [psp]
    mov [rm + RM_CS], ax
    mov word [rm + RM_IP], rm_iret
    mov ax, 0x0302
    xor bx, bx
    xor cx, cx
    push ds
    pop es
    mov di, rm
    call int31_32
    call carry_ax
    mov ax, [rm + RM_EBX]
    call hex16c
    mov ax, [rm + RM_FLAGS]
    call hex16
    call newline
    ; Arguments on the real-mode stack: 0301h with CX words copied.
    NAME n_0301s
    call rm_clear
    mov ax, [psp]
    mov [rm + RM_CS], ax
    mov word [rm + RM_IP], rm_args
    push ds
    pop es
    movzx edi, di
    mov di, rm
    mov ax, 0x0301
    xor bx, bx
    mov cx, 2
    push word 0x2222
    push word 0x1111
    int 0x31
    pop dx
    pop dx
    call carry_ax
    mov ax, [rm + RM_EAX]
    call hex16c
    mov ax, [rm + RM_EBX]
    call hex16c
    mov ax, [rm + RM_ECX]
    call hex16c
    mov ax, [rm + RM_EDX]
    call hex16
    call newline
    call flush
    ; 0303h: a real-mode callback, called through 0301h.
    NAME n_0303
    push ds
    pop es
    mov di, cb_regs
    push ds
    push cs
    pop ds
    mov si, pm_callback
    mov ax, 0x0303
    movzx esi, si
    movzx edi, di
    int 0x31
    pop ds
    mov [cb_seg], cx
    mov [cb_off], dx
    call carry_ax
    mov ax, [cb_seg]
    call hex16
    mov al, ':'
    call putc
    mov ax, [cb_off]
    call hex16
    mov al, ','
    call putc
    call rm_clear
    mov ax, [cb_seg]
    mov [rm + RM_CS], ax
    mov ax, [cb_off]
    mov [rm + RM_IP], ax
    mov dword [rm + RM_EAX], 0x00004242
    mov ax, 0x0301
    xor bx, bx
    xor cx, cx
    push ds
    pop es
    mov di, rm
    call int31_32
    call carry_ax
    mov ax, [cb_count]
    call hex16c
    mov ax, [cb_seen]
    call hex16c
    mov ax, [rm + RM_EAX]
    call hex16
    mov cx, [cb_seg]
    mov dx, [cb_off]
    mov ax, 0x0304
    int 0x31
    pushf
    push ax
    mov al, ','
    call putc
    pop ax
    popf
    call carry_ax
    call newline
    NAME n_0305
    mov ax, 0x0305
    int 0x31
    push di
    push si
    push cx
    push bx
    call hex16c
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16c
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16
    call newline
    NAME n_0306
    mov ax, 0x0306
    int 0x31
    push di
    push si
    push cx
    mov ax, bx
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16c
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16
    call newline
    call flush
    ret

; The real-mode side of 0301h and 0302h.
rm_far:
    mov ax, 0x1234
    mov [cs:rm_seen], ds
    retf
rm_iret:
    mov bx, 0x5678
    iret
rm_args:
    push bp
    mov bp, sp
    mov ax, [bp + 6]
    mov bx, [bp + 8]
    mov cx, [bp + 4]
    mov dx, [bp + 10]
    pop bp
    retf

; The protected-mode procedure of the real-mode callback: DS:SI the
; real-mode stack, ES:DI the registers. A far return is simulated.
pm_callback:
    push ax
    push ds
    mov ax, [cs:data_sel]
    mov ds, ax
    inc word [cb_count]
    mov ax, [es:di + RM_EAX]
    mov [cb_seen], ax
    pop ds
    mov word [es:di + RM_EAX], 0x4343
    cld
    lodsw
    mov [es:di + RM_IP], ax
    lodsw
    mov [es:di + RM_CS], ax
    add word [es:di + RM_SP], 4
    pop ax
    cmp word [cs:bits32_cs], 0
    jne .wide
    iret
.wide:
    o32 iret

; Memory blocks: 0501h, 0503h, 0502h, written through a selector.
memory_blocks:
    NAME n_0501
    mov bx, 0x0001
    xor cx, cx
    mov ax, 0x0501
    int 0x31
    push si
    push di
    push bx
    push cx
    call carry_ax
    pop cx
    pop bx
    mov [block_linear], cx
    mov [block_linear + 2], bx
    mov ax, bx
    call hex16
    mov ax, cx
    call hex16c
    pop di
    pop si
    mov [block_handle], di
    mov [block_handle + 2], si
    mov ax, si
    call hex16
    mov ax, di
    call hex16c
    ; Written through a selector of its own.
    mov ax, 0x0000
    mov cx, 1
    int 0x31
    mov [block_sel], ax
    mov bx, ax
    mov cx, [block_linear + 2]
    mov dx, [block_linear]
    mov ax, 0x0007
    int 0x31
    mov bx, [block_sel]
    xor cx, cx
    mov dx, 0xffff
    mov ax, 0x0008
    int 0x31
    push es
    mov es, [block_sel]
    mov word [es:0xfffe], 0x6789
    mov ax, [es:0xfffe]
    pop es
    call hex16c
    ; Resized to 128 KB.
    mov bx, 0x0002
    xor cx, cx
    mov si, [block_handle + 2]
    mov di, [block_handle]
    mov ax, 0x0503
    int 0x31
    push si
    push di
    push bx
    push cx
    call carry_ax
    pop cx
    pop bx
    mov ax, bx
    call hex16
    mov ax, cx
    call hex16c
    pop di
    pop si
    mov ax, si
    call hex16
    mov ax, di
    call hex16c
    ; Freed.
    mov ax, 0x0502
    int 0x31
    call carry_ax
    mov bx, [block_sel]
    mov ax, 0x0001
    int 0x31
    call newline
    ; Too large.
    NAME n_0501max
    mov bx, 0x7fff
    mov cx, 0
    mov ax, 0x0501
    int 0x31
    call carry_ax
    call newline
    call flush
    ret

; Functions a DOS extender asks about once: 0600h to 0604h, 0702h,
; 0703h, 0800h, 0900h to 0902h, 0A00h, 0B00h, 0E00h, and unknown ones.
more_functions:
    NAME n_0600
    mov si, simple_list
.next:
    lodsw
    or ax, ax
    jz .done
    push si
    mov bx, 0x0010
    xor cx, cx
    xor si, si
    mov di, 0x1000
    int 0x31
    call carry_ax
    pop si
    jmp .next
.done:
    call newline
    NAME n_0604
    mov ax, 0x0604
    int 0x31
    push cx
    push bx
    call carry_ax
    pop ax
    call hex16
    pop ax
    call hex16
    call newline
    NAME n_0800
    mov bx, 0x00f0
    xor cx, cx
    xor si, si
    mov di, 0x1000
    mov ax, 0x0800
    int 0x31
    push cx
    push bx
    call carry_ax
    pop ax
    call hex16
    pop ax
    call hex16
    call newline
    NAME n_0900
    mov ax, 0x0900
    int 0x31
    xor ah, ah
    call hex16c
    mov ax, 0x0902
    int 0x31
    xor ah, ah
    call hex16c
    mov ax, 0x0901
    int 0x31
    xor ah, ah
    call hex16c
    mov ax, 0x0902
    int 0x31
    xor ah, ah
    call hex16
    call newline
    NAME n_0a00
    mov si, vendor
    mov ax, 0x0a00
    movzx esi, si
    int 0x31
    push di
    push es
    call carry_ax
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16
    push ds
    pop es
    call newline
    NAME n_0b00
    mov bx, [block_linear + 2]
    mov cx, [block_linear]
    mov dx, 0x0101
    mov ax, 0x0b00
    int 0x31
    push bx
    call carry_ax
    pop bx
    mov ax, 0x0b01
    int 0x31
    call carry_ax
    call newline
    NAME n_0e00
    mov ax, 0x0e00
    int 0x31
    call carry_ax
    mov ax, 0x0e01
    mov bx, 0
    int 0x31
    call carry_ax
    mov ax, 0x0c00
    int 0x31
    call carry_ax
    mov ax, 0x0d00
    int 0x31
    call carry_ax
    mov ax, 0x0700
    int 0x31
    call carry_ax
    mov ax, 0x0401
    int 0x31
    call carry_ax
    mov ax, 0x0100
    mov bx, 0
    int 0x31
    call carry_ax
    mov ax, 0x0000
    mov cx, 0
    int 0x31
    call carry_ax
    call newline
    call flush
    ret

; Interrupts and DOS calls made in protected mode.
pm_interrupts:
    NAME n_int21
    mov ah, 0x2a
    int 0x21
    mov ax, cx
    call hex16c
    mov ax, 0x3521
    int 0x21
    mov ax, es
    call hex16
    mov al, ':'
    call putc
    mov ax, bx
    call hex16c
    push ds
    pop es
    ; A file named through DS:DX in protected mode.
    mov dx, xlat_name
    xor cx, cx
    mov ah, 0x3c
    int 0x21
    call carry_ax
    jc .no_file
    mov bx, ax
    mov ah, 0x3e
    int 0x21
.no_file:
    ; The PSP of the program, as DOS says in protected mode.
    mov ah, 0x62
    int 0x21
    mov ax, bx
    call hex16c
    ; INT 21h AH=09h with DS:DX in protected mode: the text shows only
    ; when the host translates.
    mov dx, dollar_text
    mov ah, 0x09
    int 0x21
    mov ah, 0x0f
    int 0x10
    xor ah, ah
    call hex16
    call newline
    ; The timer seen in protected mode, through the selector of 0002h.
    NAME n_timer
    push es
    mov es, [bios_sel]
    sti
    mov eax, [es:0x6c]
    mov edx, eax
    mov ecx, 0x2000000
.tick:
    cmp edx, [es:0x6c]
    jne .ticked
    a32 loop .tick
.ticked:
    pop es
    mov eax, ecx
    call hex32
    call newline
    call flush
    ret

; Exceptions: handlers of the program for 06h, 0Bh and 0Dh, an invalid
; opcode and a selector loaded that is beyond the table or not there, and
; the frame a handler is given.
exceptions:
    NAME n_0203
    mov si, fault_list
.save:
    lodsb
    cmp al, 0xff
    je .saved
    push si
    mov bl, al
    movzx di, al
    shl di, 3
    mov ax, 0x0202
    int 0x31
    mov [old_faults + di], edx
    mov [old_faults + di + 4], cx
    mov cx, cs
    movzx edx, byte [si - 1]
    shl dx, 4
    add dx, fault_entries - 0x60
    mov ax, 0x0203
    int 0x31
    call carry_ax
    pop si
    jmp .save
.saved:
    ud2                             ; 0F 0B, two bytes
    call fault_report
    mov ax, 0xfffc
    mov es, ax                      ; 8E C0, two bytes
    push ds
    pop es
    call fault_report
    mov si, fault_list
.restore:
    lodsb
    cmp al, 0xff
    je .restored
    push si
    mov bl, al
    movzx di, al
    shl di, 3
    mov edx, [old_faults + di]
    mov cx, [old_faults + di + 4]
    mov ax, 0x0203
    int 0x31
    pop si
    jmp .restore
.restored:
    call newline
    call flush
    ret
fault_report:
    mov ax, [gp_seen]
    call hex16c
    mov ax, [gp_vector]
    call hex16c
    mov word [gp_vector], 0
    mov ax, [gp_which]
    call hex16c
    mov ax, [gp_code]
    call hex16c
    mov ax, [gp_ret_cs]
    call hex16c
    mov ax, [gp_cs]
    call hex16c
    mov ax, [gp_ss]
    call hex16c
    mov word [gp_seen], 0
    mov word [gp_which], 0
    ret

; The entries of the handler, sixteen bytes each for 06h, 0Bh and 0Dh at
; fault_entries + 16 * (vector - 6).
%macro FAULT_ENTRY 1
    times fault_entries + 16 * (%1 - 6) - $ db 0x90
    push ds
    mov ds, [cs:data_sel]
    mov word [gp_vector], %1
    pop ds
    jmp fault_handler
%endmacro
fault_entries:
    FAULT_ENTRY 0x06
    FAULT_ENTRY 0x0b
    FAULT_ENTRY 0x0d

; The handler: a far return to the host, the error code, then the
; faulting CS:(E)IP, flags, (E)SP and SS, in words for a 16-bit client and
; doublewords for a 32-bit one. Every fault here is two bytes long; which
; one it was is told by the instruction's first bytes.
fault_handler:
    cmp word [cs:bits32_cs], 0
    jne .wide
    push bp
    mov bp, sp
    push ds
    push bx
    push es
    mov ds, [cs:data_sel]
    inc word [gp_seen]
    mov ax, [bp + 4]
    mov [gp_ret_cs], ax
    mov ax, [bp + 6]
    mov [gp_code], ax
    mov ax, [bp + 10]
    mov [gp_cs], ax
    mov ax, [bp + 16]
    mov [gp_ss], ax
    mov es, [bp + 10]
    mov bx, [bp + 8]
    mov ax, [es:bx]
    mov [gp_which], ax
    add word [bp + 8], 2
    pop es
    pop bx
    pop ds
    pop bp
    retf
.wide:
    push ebp
    mov ebp, esp
    push ds
    push ebx
    push es
    mov ds, [cs:data_sel]
    inc word [gp_seen]
    mov ax, [ebp + 8]
    mov [gp_ret_cs], ax
    mov ax, [ebp + 12]
    mov [gp_code], ax
    mov ax, [ebp + 20]
    mov [gp_cs], ax
    mov ax, [ebp + 32]
    mov [gp_ss], ax
    mov es, [ebp + 20]
    mov ebx, [ebp + 16]
    mov ax, [es:ebx]
    mov [gp_which], ax
    add dword [ebp + 16], 2
    pop es
    pop ebx
    pop ds
    pop ebp
    o32 retf

; The timer interrupt: a protected-mode handler of the program on 08h,
; counting, passing on to the one before.
irq_hook:
    NAME n_0205
    mov bl, 0x08
    mov ax, 0x0204
    int 0x31
    mov [old_irq], edx
    mov [old_irq + 4], cx
    mov [old_irq_far], dx
    mov [old_irq_far + 2], cx
    mov bl, 0x08
    mov cx, cs
    mov edx, irq_handler
    cmp word [bits32], 0
    je .narrow
    mov edx, irq_handler32
.narrow:
    mov ax, 0x0205
    int 0x31
    call carry_ax
    sti
    mov ecx, 0x4000000
.wait:
    cmp word [irq_count], 3
    jae .seen
    a32 loop .wait
.seen:
    mov bl, 0x08
    mov cx, [old_irq + 4]
    mov edx, [old_irq]
    mov ax, 0x0205
    int 0x31
    mov ax, [irq_count]
    call hex16
    call newline
    call flush
    ret
irq_handler:
    push ds
    mov ds, [cs:data_sel]
    inc word [irq_count]
    pop ds
    jmp far [cs:old_irq_far]
irq_handler32:
    push ds
    mov ds, [cs:data_sel]
    inc word [irq_count]
    pop ds
    o32 jmp far [cs:old_irq]

; ---------------------------------------------------------------- helpers
; A real-mode interrupt BL through 0300h with the registers of `rm`, DS
; and ES of the program.
rm_int:
    push es
    mov ax, [psp]
    mov [rm + RM_DS], ax
    mov [rm + RM_ES], ax
    mov word [rm + RM_SS], 0
    mov word [rm + RM_SP], 0
    push ds
    pop es
    xor bh, bh
    xor cx, cx
    mov di, rm
    mov ax, 0x0300
    call int31_32
    pop es
    ret
rm_clear:
    push es
    push ds
    pop es
    mov di, rm
    mov cx, 0x32 / 2
    xor ax, ax
    rep stosw
    pop es
    ret

; The buffer to the file: directly in real mode, through 0300h in
; protected mode.
flush:
    mov cx, [outp]
    sub cx, buffer
    jz .done
    cmp byte [pm], 0
    jne .pm
    mov bx, [fh]
    mov dx, buffer
    mov ah, 0x40
    int 0x21
    mov bx, [fh]
    mov ah, 0x68
    int 0x21
    jmp .done
.pm:
    push es
    push cx
    call rm_clear
    pop cx
    mov [rm + RM_ECX], cx
    mov ax, [fh]
    mov [rm + RM_EBX], ax
    mov word [rm + RM_EDX], buffer
    mov word [rm + RM_EAX], 0x4000
    mov bl, 0x21
    call rm_int
    mov ax, [fh]
    mov [rm + RM_EBX], ax
    mov word [rm + RM_EAX], 0x6800
    mov bl, 0x21
    call rm_int
    pop es
.done:
    mov word [outp], buffer
    ret

; "name=" for the string at SI.
put_name:
    call puts
    mov al, '='
    call putc
    ret
puts:
    lodsb
    or al, al
    jz .done
    call putc
    jmp puts
.done:
    ret
putc:
    push di
    mov di, [outp]
    cmp di, buffer_end
    jae .full
    mov [di], al
    inc word [outp]
.full:
    pop di
    ret
newline:
    mov al, 13
    call putc
    mov al, 10
    call putc
    ret
; The carry and AX after INT 31h: "AX," or "!AX," when it failed.
carry_ax:
    pushf
    push ax
    jnc .ok
    mov al, '!'
    call putc
.ok:
    pop ax
    push ax
    call hex16c
    pop ax
    popf
    ret
hex16c:
    call hex16
    mov al, ','
    jmp putc
hex32c:
    call hex32
    mov al, ','
    jmp putc
hex32:
    push eax
    shr eax, 16
    call hex16
    pop eax
hex16:
    push cx
    push ax
    mov cx, 4
.digit:
    rol ax, 4
    push ax
    and al, 15
    add al, '0'
    cmp al, '9'
    jbe .put
    add al, 'a' - '0' - 10
.put:
    call putc
    pop ax
    loop .digit
    pop ax
    pop cx
    ret

; ------------------------------------------------------------------- data
n_int12 db 'int12', 0
n_int15 db 'int15_88', 0
n_top db 'psp_top', 0
n_dosver db 'dos_version', 0
n_win db 'windows', 0
n_block db 'block', 0
n_xms db 'xms', 0
n_xms88 db 'xms_88', 0
n_xmsalloc db 'xms_alloc', 0
n_hma db 'hma', 0
n_ems db 'ems', 0
n_env db 'env', 0
n_envtext db 'env_text', 0
n_progname db 'env_program', 0
n_1687 db 'dpmi_1687', 0
n_fail db 'fail', 0
n_entry db 'pm_entry', 0
n_envsel db 'pm_env', 0
n_lar db 'pm_lar', 0
n_lsl db 'pm_lsl', 0
n_base db 'pm_base', 0
n_0400 db 'f0400', 0
n_0500 db 'f0500', 0
n_0000 db 'f0000', 0
n_000b db 'f000b', 0
n_0007 db 'f0007', 0
n_0008 db 'f0008', 0
n_0009 db 'f0009', 0
n_0008b db 'f0008_big', 0
n_000a db 'f000a', 0
n_000c db 'f000c', 0
n_0001 db 'f0001', 0
n_0002 db 'f0002', 0
n_0004 db 'f0004', 0
n_000d db 'f000d', 0
n_0100 db 'f0100', 0
n_0102 db 'f0102', 0
n_0101 db 'f0101', 0
n_0100max db 'f0100_max', 0
n_0200 db 'f0200', 0
n_0204 db 'f0204', 0
n_0202 db 'f0202', 0
n_0300 db 'f0300', 0
n_0301 db 'f0301', 0
n_0302 db 'f0302', 0
n_0301s db 'f0301_stack', 0
n_0303 db 'f0303', 0
n_0305 db 'f0305', 0
n_0306 db 'f0306', 0
n_0501 db 'f0501', 0
n_0501max db 'f0501_max', 0
n_0600 db 'f0600', 0
n_0604 db 'f0604', 0
n_0800 db 'f0800', 0
n_0900 db 'f0900', 0
n_0a00 db 'f0a00', 0
n_0b00 db 'f0b00', 0
n_0e00 db 'f_other', 0
n_int21 db 'pm_int21', 0
n_timer db 'pm_timer', 0
n_0203 db 'f0203', 0
n_0205 db 'f0205', 0
t_hostmem db 'host memory', 0
t_switch db 'switch,', 0
vendor db 'MS-DOS', 0
emm_name db 'EMMXXXX0', 0
xlat_name db 'C:\XLAT.TMP', 0
dollar_text db 'DPMI', 13, 10, '$'
out_tmp db 'C:\DPMI.TMP', 0, 0, 0, 0, 0
out_name db 'C:\DPMI.OUT', 0, 0, 0, 0, 0
; The interrupts whose protected-mode vectors are read, and the exceptions.
vector_list db 0x08, 0x09, 0x10, 0x1c, 0x21, 0x23, 0x24, 0x2f, 0x31, 0x33, 0x4b, 0x70, 0xff
exception_list db 0x00, 0x01, 0x06, 0x0d, 0x0e, 0x10, 0x1f, 0x20, 0xff
fault_list db 0x06, 0x0b, 0x0d, 0xff
simple_list dw 0x0600, 0x0601, 0x0602, 0x0603, 0x0702, 0x0703, 0
align 2
data_sel:
sel_ds_copy dw 0
bits32_cs dw 0
old_irq_far dd 0
psp dw 0
mode db 0
wait_end db 0
pm db 0
align 2
fh dw 0
outp dw 0
entry dd 0
host_paras dw 0
have_dpmi dw 0
bits32 dw 0
xms dd 0
xms_largest dw 0
sel_cs dw 0
sel_ds dw 0
sel_ss dw 0
sel_es dw 0
sel_env dw 0
pm_flags dw 0
pm_esp dd 0
new_sel dw 0
sel_step dw 0
alias_sel dw 0
bios_sel dw 0
dos_sel dw 0
cb_seg dw 0
cb_off dw 0
cb_count dw 0
cb_seen dw 0
rm_seen dw 0
block_linear dd 0
block_handle dd 0
block_sel dw 0
old_faults times 8 * 0x10 db 0
gp_seen dw 0
gp_which dw 0
gp_vector dw 0
gp_code dw 0
gp_ret_cs dw 0
gp_cs dw 0
gp_ss dw 0
old_irq dd 0, 0
irq_count dw 0
desc dd 0, 0
info times 48 db 0
rm times 0x32 db 0
cb_regs times 0x32 db 0
buffer times 2048 db 0
buffer_end:
