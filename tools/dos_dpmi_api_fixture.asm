; SPDX-License-Identifier: GPL-2.0-or-later
; What the DPMI host of an MS-DOS window translates beyond the functions of
; files and directories, what it answers of DPMI 1.0 and virtual memory, how
; it ends a client that does not end with INT 21h AH=4Ch in protected mode,
; and the EMS driver of the box (tools/test_dos_dpmi_api_host.py,
; docs/DOS-WINDOW-MEMORY.md). The same program ran in Windows 98 SE; it is
; started by tools/dos_dpmi_api_fixture.c.
;
; The first letter of the command tail chooses:
;
;   A   a 16-bit DPMI client: virtual memory (0500h around a large block,
;       touched and locked), the functions of DPMI 1.0, INT 21h with
;       pointers (IOCTL, country, FCBs, long file names, EXEC of this
;       program as a child), INT 10h and INT 33h with pointers in protected
;       mode, and a mouse event handler set in protected mode;
;   B   the same as a 32-bit client ("BS": only an EXEC with the parameter
;       block of a 16-bit client; "AX" and "BX" only the mouse's handler and
;       EXEC);
;   M   the EMS driver, in real mode;
;   E   a parent in real mode: it starts this program as a child "Q" that
;       becomes a client, takes memory, descriptors and vectors and ends
;       the way the second letter says, then reports what is left and
;       becomes a client itself: N INT 21h AH=4Ch in protected mode, R the
;       same through 0300h in real mode, S after the raw switch to real
;       mode, Z INT 21h AH=00h, T INT 20h (both in protected mode), F a
;       selector that is not there, U an invalid instruction (both without
;       an exception handler);
;   R   DOS's own answers in real mode: the country information of 65xxh
;       and 6601h, 5E00h, the IOCTL calls 4408h, 4409h, 440Dh 0860h and
;       0866h for C:, 7303h, 71A0h, the handles of searches by long name
;       (714Eh) opened and closed in turn, 3000h, 3306h, and the mouse's
;       alternate handlers (0018h, 0019h) and 0014h;
;   L   the long file names in real mode on the drive of the second letter
;       ("LD"): 71A0h, a folder and a file made by their long names, found,
;       named in full, renamed, deleted;
;   C   the child of the EXEC of A and B: it writes its command tail, its
;       two FCBs and the start of its environment to C:\XCHILD.OUT and ends
;       with code 5Ah;
;   Q   the child of E.
;
; A, B, M and E write name=value lines to C:\NAME.TMP, renamed to
; C:\NAME.OUT at the end; NAME is the word after the letters ("A API16").
; Before the mouse test, A and B create C:\MOUSEGO.TMP and wait up to ten
; seconds for events: the launcher moves the mouse over the window then.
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

%macro NAME 1
    mov si, %1
    call put_name
%endmacro

; The registers of a call with their upper halves clear, as a 32-bit
; client must give them.
%macro CLR 0
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
%endmacro

; A pointer into the block of the tests: REG = the block's offset of LABEL.
%macro XP 2
    mov %1, [xo]
    add %1, %2 - xdata_start
%endmacro

; The interrupt with DS and ES the block's selector; what it wrote comes
; back into the program's copy.
%macro XINT 1
    push ds
    push es
    mov es, [xsel]
    mov ds, [xsel]
    int %1
    pop es
    pop ds
    call xrecv
%endmacro

start:
    cld
    mov [psp], cs
    ; A .COM keeps 64 KB, the rest for the host and the children.
    mov bx, 0x1000
    mov ah, 0x4a
    int 0x21
    call find_self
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
    mov [sub_mode], al
    cmp byte [mode], 'C'
    jne .not_child
    jmp exec_child
.not_child:
    cmp byte [mode], 'Q'
    jne .not_end_child
    jmp end_child
.not_end_child:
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
    mov dx, out_tmp
    xor cx, cx
    mov ah, 0x3c
    int 0x21
    jnc .opened
    mov ax, 0x4c01
    int 0x21
.opened:
    mov [fh], ax
    cmp byte [mode], 'M'
    jne .not_ems
    call ems_report
    jmp finish_rm
.not_ems:
    cmp byte [mode], 'E'
    jne .not_end
    jmp end_parent
.not_end:
    cmp byte [mode], 'R'
    jne .not_answers
    call dos_answers
    jmp finish_rm
.not_answers:
    cmp byte [mode], 'L'
    jne .not_lfn
    call lfn_drive
    jmp finish_rm
.not_lfn:
    cmp byte [mode], 'B'
    je .client
    cmp byte [mode], 'A'
    jne finish_rm
.client:
    jmp api_client

; R: DOS's own answers in real mode, every pointer into the program's segment.
%macro RFILL 2
    mov al, %1
    mov cx, %2
    call fill
%endmacro
dos_answers:
    push ds
    pop es
    ; 6501h: the extended country information, 41 bytes.
    NAME n_r6501
    RFILL 0x23, 48
    mov di, buf
    mov bx, 0xffff
    mov dx, 0xffff
    mov cx, 41
    mov ax, 0x6501
    int 0x21
    call carry_ax
    mov ax, cx
    call hex16c
    mov si, buf
    mov cx, 41
    call dump
    call newline
    ; 6502h-6507h: AX after each (and the five bytes of 6502h).
    NAME n_r65xx
    mov byte [sub_mode], 2
.r65_next:
    RFILL 0x23, 8
    mov di, buf
    mov bx, 0xffff
    mov dx, 0xffff
    mov cx, 5
    mov al, [sub_mode]
    mov ah, 0x65
    int 0x21
    call carry_ax
    inc byte [sub_mode]
    cmp byte [sub_mode], 8
    jb .r65_next
    ; 6501h with the code page and country given.
    RFILL 0x23, 8
    mov di, buf
    mov bx, 437
    mov dx, 1
    mov cx, 41
    mov ax, 0x6501
    int 0x21
    call carry_ax
    ; 6520h: 'a' in capitals; 6523h: 'Y' a yes.
    mov dl, 'a'
    mov ax, 0x6520
    int 0x21
    call carry_ax
    mov al, dl
    call hex8
    mov al, ','
    call putc
    mov dl, 'Y'
    mov ax, 0x6523
    int 0x21
    call carry_ax
    call newline
    NAME n_r6601
    xor bx, bx
    xor dx, dx
    mov ax, 0x6601
    int 0x21
    call carry_ax
    mov ax, bx
    call hex16c
    mov ax, dx
    call hex16
    call newline
    ; 5E00h: the machine name.
    NAME n_r5e00
    RFILL 0x23, 20
    mov dx, buf
    mov cx, 0x2323
    mov ax, 0x5e00
    int 0x21
    call carry_ax
    mov ax, cx
    call hex16c
    mov si, buf
    mov cx, 16
    call dump
    call newline
    ; 4408h, 4409h: removable, remote (C:).
    NAME n_r4408
    mov bl, 3
    mov ax, 0x4408
    int 0x21
    call carry_ax
    mov bl, 3
    mov dx, 0x2323
    mov ax, 0x4409
    int 0x21
    call carry_ax
    mov ax, dx
    call hex16
    call newline
    ; 440Dh 0866h: the media ID of C: and of the default drive.
    NAME n_r440d66
    RFILL 0x23, 32
    mov word [buf], 0
    mov dx, buf
    mov bx, 3
    mov cx, 0x0866
    mov ax, 0x440d
    int 0x21
    call carry_ax
    mov si, buf
    mov cx, 25
    call dump
    mov al, ','
    call putc
    RFILL 0x23, 32
    mov word [buf], 0
    mov dx, buf
    mov bx, 0
    mov cx, 0x0866
    mov ax, 0x440d
    int 0x21
    call carry_ax
    mov si, buf
    mov cx, 25
    call dump
    call newline
    ; 440Dh 0860h: the device parameters of C:, the default and the
    ; current BPB.
    NAME n_r440d60
    RFILL 0x23, 0x60
    mov byte [buf], 0
    mov dx, buf
    mov bx, 3
    mov cx, 0x0860
    mov ax, 0x440d
    int 0x21
    call carry_ax
    mov si, buf
    mov cx, 0x50
    call dump
    mov al, ','
    call putc
    RFILL 0x23, 0x60
    mov byte [buf], 1
    mov dx, buf
    mov bx, 3
    mov cx, 0x0860
    mov ax, 0x440d
    int 0x21
    call carry_ax
    mov si, buf
    mov cx, 0x50
    call dump
    call newline
    ; 440Dh 4860h: the same in the category of FAT32.
    NAME n_r440d4860
    RFILL 0x23, 0x60
    mov byte [buf], 1
    mov dx, buf
    mov bx, 3
    mov cx, 0x4860
    mov ax, 0x440d
    int 0x21
    call carry_ax
    mov si, buf
    mov cx, 0x50
    call dump
    call newline
    ; 7303h: the free space of C:\.
    NAME n_r7303
    RFILL 0x23, 0x30
    mov word [buf], 0x2c
    mov word [buf + 2], 0
    mov dx, root_text
    mov di, buf
    mov cx, 0x2c
    mov ax, 0x7303
    stc
    int 0x21
    call carry_ax
    mov si, buf
    mov cx, 0x2c
    call dump
    call newline
    ; 71A0h of C:\.
    NAME n_r71a0
    RFILL 0x23, 32
    mov dx, root_text
    mov di, buf
    mov cx, 32
    mov ax, 0x71a0
    stc
    int 0x21
    call carry_ax
    push dx
    push cx
    mov ax, bx
    call hex16c
    pop ax
    call hex16c
    pop ax
    call hex16c
    mov si, buf
    call puts_safe
    call newline
    ; 714Eh: three searches, the second closed, a fourth, all closed, a
    ; fifth; the handle of each.
    NAME n_r714e
    call r_find
    mov [rh], ax
    call r_find
    mov [rh + 2], ax
    call r_find
    mov [rh + 4], ax
    mov bx, [rh + 2]
    mov ax, 0x71a1
    int 0x21
    call carry_ax
    call r_find
    mov [rh + 6], ax
    mov bx, [rh]
    mov ax, 0x71a1
    int 0x21
    mov bx, [rh + 4]
    mov ax, 0x71a1
    int 0x21
    mov bx, [rh + 6]
    mov ax, 0x71a1
    int 0x21
    call r_find
    mov bx, ax
    mov ax, 0x71a1
    int 0x21
    call newline
    NAME n_r3000
    mov ax, 0x3000
    int 0x21
    call carry_ax
    mov ax, bx
    call hex16c
    mov ax, cx
    call hex16c
    mov ax, 0x3306
    int 0x21
    call carry_ax
    mov ax, bx
    call hex16c
    mov ax, dx
    call hex16
    call newline
    ; INT 33h: 0014h exchanged twice, the alternate handlers of 0018h and
    ; what 0019h finds of them.
    NAME n_r3314
    xor ax, ax
    int 0x33
    call hex16c
    mov cx, 0x1f
    mov dx, r_handler
    mov ax, 0x14
    int 0x33
    call r_es_dx
    xor cx, cx
    push es
    xor dx, dx
    mov es, dx
    mov ax, 0x14
    int 0x33
    call r_es_dx
    pop es
    call newline
    NAME n_r3318
    push ds
    pop es
    mov cx, 0x22
    mov dx, r_alt1
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0x22
    mov ax, 0x19
    int 0x33
    call r_bx_dx
    mov cx, 0x44
    mov ax, 0x19
    int 0x33
    call r_bx_dx
    mov cx, 0x24
    mov dx, r_alt2
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0x48
    mov dx, r_alt3
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0x81
    mov dx, r_alt4
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0x01
    mov dx, r_alt4
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0x22
    mov dx, r_alt4
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0x22
    mov ax, 0x19
    int 0x33
    call r_bx_dx
    ; More masks: how many the driver takes.
    mov cx, 0x42
    mov dx, r_alt5
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0x84
    mov dx, r_alt6
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0xe1
    mov dx, r_alt7
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0x30
    mov dx, r_alt8
    mov ax, 0x18
    int 0x33
    call hex16c
    mov cx, 0x30
    mov ax, 0x19
    int 0x33
    call r_bx_dx
    mov cx, 0x81
    mov ax, 0x19
    int 0x33
    call r_bx_dx
    mov cx, 0x24
    mov ax, 0x19
    int 0x33
    call r_bx_dx
    xor ax, ax
    int 0x33
    mov cx, 0x22
    mov ax, 0x19
    int 0x33
    call r_bx_dx
    call newline
    ret
; One search of C:\*.* by long name: its handle (or the error) in AX, written.
r_find:
    mov di, find
    mov dx, r_pattern
    mov cx, 0x37
    mov si, 1
    mov ax, 0x714e
    stc
    int 0x21
    call carry_ax
    ret
r_es_dx:
    push dx
    push cx
    mov ax, es
    call hex16
    mov al, ':'
    call putc
    pop ax
    pop dx
    push ax
    mov ax, dx
    call hex16c
    pop ax
    call hex16c
    ret
r_bx_dx:
    push dx
    push bx
    call hex16
    mov al, '/'
    call putc
    mov ax, cx
    call hex16
    mov al, '/'
    call putc
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16c
    ret
r_handler:
    retf
r_alt1:
    retf
r_alt2:
    retf
r_alt3:
    retf
r_alt4:
    retf
r_alt5:
    retf
r_alt6:
    retf
r_alt7:
    retf
r_alt8:
    retf

; L: the long file names on another drive, in real mode.
lfn_drive:
    push ds
    pop es
    mov al, [sub_mode]
    mov [ld_root], al
    mov [ld_dir], al
    mov [ld_file], al
    mov [ld_file2], al
    mov [ld_pattern], al
    NAME n_ld71a0
    RFILL 0x23, 32
    mov dx, ld_root
    mov di, buf
    mov cx, 32
    mov ax, 0x71a0
    stc
    int 0x21
    call carry_ax
    push dx
    push cx
    mov ax, bx
    call hex16c
    pop ax
    call hex16c
    pop ax
    call hex16c
    mov si, buf
    call puts_safe
    call newline
    NAME n_ld7139
    mov dx, ld_dir
    mov ax, 0x7139
    stc
    int 0x21
    call carry_ax
    call newline
    NAME n_ld716c
    mov si, ld_file
    mov bx, 0x0002
    mov dx, 0x0012
    xor cx, cx
    mov ax, 0x716c
    stc
    int 0x21
    call carry_ax
    jc .no_file
    mov [lfn_handle], ax
    mov ax, cx
    call hex16
    mov bx, [lfn_handle]
    mov dx, hello_text
    mov cx, 5
    mov ah, 0x40
    int 0x21
    mov bx, [lfn_handle]
    mov ah, 0x3e
    int 0x21
.no_file:
    call newline
    NAME n_ld714e
    call ld_find
    call newline
    NAME n_ld7160
    mov byte [sub_mode], 1
.full:
    RFILL 0x23, 8
    mov si, ld_file
    mov di, find
    mov cl, [sub_mode]
    xor ch, ch
    mov ax, 0x7160
    stc
    int 0x21
    call carry_ax
    mov si, find
    call puts_safe
    mov al, ','
    call putc
    inc byte [sub_mode]
    cmp byte [sub_mode], 3
    jb .full
    call newline
    NAME n_ld7143
    mov dx, ld_file
    xor bl, bl
    mov ax, 0x7143
    stc
    int 0x21
    call carry_ax
    mov ax, cx
    call hex16
    call newline
    NAME n_ld7156
    mov dx, ld_file
    mov di, ld_file2
    mov ax, 0x7156
    stc
    int 0x21
    call carry_ax
    call ld_find
    mov dx, ld_file2
    xor si, si
    mov ax, 0x7141
    stc
    int 0x21
    call carry_ax
    mov dx, ld_dir
    mov ax, 0x713a
    stc
    int 0x21
    call carry_ax
    call newline
    ret
; 714Eh of the pattern: the handle written as a mark, the names found.
ld_find:
    mov di, find
    mov cx, 160
    mov ax, 0x2323
    rep stosw
    mov dx, ld_pattern
    mov di, find
    mov cx, 0x0037
    mov si, 1
    mov ax, 0x714e
    stc
    int 0x21
    jc .none
    push ax
    mov al, 'h'
    call putc
    mov al, ','
    call putc
    mov eax, [find]
    call hex32c
    mov eax, [find + 0x20]
    call hex32c
    mov si, find + 0x2c
    call puts_safe
    mov al, ','
    call putc
    mov si, find + 0x130
    call puts_safe
    mov al, ','
    call putc
    pop bx
    mov ax, 0x71a1
    int 0x21
    ret
.none:
    call carry_ax
    ret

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
    mov ax, 0x4c00
    int 0x21

; The program's own path, after the environment's strings.
find_self:
    push ds
    mov es, [0x2c]
    xor di, di
    xor al, al
    mov cx, 0x8000
.scan:
    jcxz .none
    repne scasb
    cmp byte [es:di], 0
    jne .scan
    add di, 3
    push es
    pop ds
    mov si, di
    push cs
    pop es
    mov di, self_path
    mov cx, 79
.copy:
    lodsb
    stosb
    or al, al
    jz .done
    loop .copy
    mov byte [es:di], 0
.done:
    pop ds
    push ds
    pop es
    ret
.none:
    pop ds
    push ds
    pop es
    mov byte [self_path], 0
    ret

; Switches to protected mode as a client of 16 bits (AX=0) or 32 (AX=1);
; carry when there is no host.
dpmi_enter:
    mov [bits32], ax
    mov ax, 0x1687
    push es
    int 0x2f
    mov [entry], di
    mov [entry + 2], es
    pop es
    or ax, ax
    jnz .fail
    or si, si
    jz .no_data
    mov bx, si
    mov ah, 0x48
    int 0x21
    jc .fail
    mov es, ax
.no_data:
    call flush
    mov ax, [bits32]
    pop word [return_ip]
    call far [entry]
    jc .failed
    mov [pm], byte 1
    mov [data_sel], ds
    mov ax, [bits32]
    mov [bits32_cs], ax
    mov [sel_cs], cs
    mov [sel_ds], ds
    mov [sel_ss], ss
    mov [sel_es], es
    push ds
    mov ds, [sel_es]
    mov ax, [0x2c]
    pop ds
    mov [sel_env], ax
    push ds
    pop es
    ; A selector for the text of the screen.
    mov bx, 0xb800
    mov ax, 0x0002
    int 0x31
    mov [text_sel], ax
    clc
    jmp [return_ip]
.failed:
    push ds
    pop es
    stc
    jmp [return_ip]
.fail:
    stc
    ret

; ------------------------------------------------------------- the client
api_client:
    xor ax, ax
    cmp byte [mode], 'B'
    jne .bits
    inc ax
.bits:
    call dpmi_enter
    jnc .pm
    NAME n_fail
    call newline
    jmp finish_rm
.pm:
    NAME n_entry
    mov ax, [sel_cs]
    call hex16c
    mov ax, [sel_ds]
    call hex16c
    mov ax, [sel_env]
    call hex16
    call newline
    call make_block
    call flush
    ; "BS": only the EXEC of a 32-bit client with a block of 16-bit pointers.
    cmp byte [sub_mode], 'S'
    jne .not_s
    call exec16_wide
    call finish_pm
    mov ax, 0x4c00
    int 0x21
.not_s:
    ; "AX", "BX": only the mouse's handler and EXEC.
    cmp byte [sub_mode], 'X'
    jne .all
    call mouse_event_test
    call flush
    call exec_tests
    call finish_pm
    mov ax, 0x4c00
    int 0x21
.all:
    call vm_tests
    call flush
    call dpmi10_tests
    call flush
    call ioctl_tests
    call flush
    call other21_tests
    call flush
    call lfn_tests
    call flush
    call int10_tests
    call flush
    call int33_tests
    call flush
    call mouse_event_test
    call flush
    call exec_tests
    call flush
    call finish_pm
    mov ax, 0x4c00
    int 0x21

; The block the pointers of the tests point into: 128 KB of extended
; memory with the data at 9000h for a 16-bit client and at 19000h for a
; 32-bit one, where the program's own segment has none of it; and a code
; selector one paragraph above the program's for the mouse's handler.
make_block:
    CLR
    mov bx, 2
    mov ax, 0x0501
    int 0x31
    mov [x_linear], cx
    mov [x_linear + 2], bx
    CLR
    mov cx, 1
    xor ax, ax
    int 0x31
    mov [xsel], ax
    mov bx, ax
    mov cx, [x_linear + 2]
    mov dx, [x_linear]
    mov ax, 0x0007
    int 0x31
    mov bx, [xsel]
    mov cx, 1
    mov dx, 0xffff
    mov ax, 0x0008
    int 0x31
    mov dword [xo], 0x9000
    cmp word [bits32], 0
    je .narrow
    mov dword [xo], 0x19000
.narrow:
    CLR
    mov cx, 1
    xor ax, ax
    int 0x31
    mov [csel2], ax
    movzx eax, word [psp]
    shl eax, 4
    add eax, 16
    mov dx, ax
    shr eax, 16
    mov cx, ax
    mov bx, [csel2]
    mov ax, 0x0007
    int 0x31
    mov bx, [csel2]
    xor cx, cx
    mov dx, 0xffff
    mov ax, 0x0008
    int 0x31
    mov bx, [csel2]
    mov cx, 0x00fa
    mov ax, 0x0009
    int 0x31
    mov ax, [sel_cs]
    mov [mouse_tramp_sel], ax
    NAME n_block
    mov eax, [x_linear]
    call hex32c
    mov ax, [xsel]
    call hex16c
    mov ax, [csel2]
    call hex16
    call newline
    ret

; The program's copy of the data of the tests to the block, and back.
xsend:
    pushf
    pushad
    push es
    mov es, [xsel]
    mov esi, xdata_start
    mov edi, [xo]
    mov ecx, xdata_end - xdata_start
    cld
    a32 rep movsb
    pop es
    popad
    popf
    ret
xrecv:
    pushf
    pushad
    push ds
    push es
    mov esi, [xo]
    mov edi, xdata_start
    mov ecx, xdata_end - xdata_start
    push ds
    pop es
    mov ds, [xsel]
    cld
    a32 rep movsb
    pop es
    pop ds
    popad
    popf
    ret

; The file closed and renamed through real mode.
finish_pm:
    call flush
    call rm_clear
    mov ax, [fh]
    mov [rm + RM_EBX], ax
    mov word [rm + RM_EAX], 0x3e00
    mov bl, 0x21
    call rm_int
    call rm_clear
    mov word [rm + RM_EAX], 0x4100
    mov word [rm + RM_EDX], out_name
    mov bl, 0x21
    call rm_int
    call rm_clear
    mov word [rm + RM_EAX], 0x5600
    mov word [rm + RM_EDX], out_tmp
    mov word [rm + RM_EDI], out_name
    mov bl, 0x21
    call rm_int
    ret

; 0500h: "!" when it failed, then the twelve doublewords.
info0500:
    push ds
    pop es
    mov di, info
    mov cx, 24
    mov ax, 0xaaaa
    rep stosw
    CLR
    mov di, info
    mov ax, 0x0500
    int 0x31
    jnc .ok
    mov al, '!'
    call putc
.ok:
    mov si, info
    mov cx, 12
.dword:
    lodsd
    push si
    push cx
    call hex32c
    pop cx
    pop si
    loop .dword
    call newline
    ret

; Virtual memory: 0500h before, after a block of 4 MB, after its first
; megabyte was written, after it was locked, and after it was freed.
vm_tests:
    NAME n_vm0
    call info0500
    CLR
    mov bx, 0x0040
    mov ax, 0x0501
    int 0x31
    pushf
    mov [vm_linear], cx
    mov [vm_linear + 2], bx
    mov [vm_handle], di
    mov [vm_handle + 2], si
    mov [saved_ax], ax
    NAME n_vm_alloc
    mov ax, [saved_ax]
    popf
    call carry_ax
    mov eax, [vm_linear]
    call hex32c
    mov eax, [vm_handle]
    call hex32
    call newline
    NAME n_vm1
    call info0500
    ; The first megabyte written, a page at a time, through a selector.
    CLR
    mov cx, 1
    mov ax, 0x0000
    int 0x31
    jc .no_sel
    mov [vm_sel], ax
    mov bx, ax
    mov cx, [vm_linear + 2]
    mov dx, [vm_linear]
    mov ax, 0x0007
    int 0x31
    mov bx, [vm_sel]
    mov cx, 0x003f
    mov dx, 0xffff
    mov ax, 0x0008
    int 0x31
    push es
    mov es, [vm_sel]
    xor edi, edi
    mov cx, 256
.touch:
    mov byte [es:edi], 0x5a
    add edi, 0x1000
    loop .touch
    pop es
.no_sel:
    NAME n_vm2
    call info0500
    NAME n_vm_lock
    CLR
    mov bx, [vm_linear + 2]
    mov cx, [vm_linear]
    mov si, 0x0040
    mov di, 0
    mov ax, 0x0600
    int 0x31
    call carry_ax
    call newline
    NAME n_vm3
    call info0500
    NAME n_vm_unlock
    CLR
    mov bx, [vm_linear + 2]
    mov cx, [vm_linear]
    mov si, 0x0040
    mov ax, 0x0601
    int 0x31
    call carry_ax
    ; Locking conventional memory: the program's own first page.
    mov ax, [psp]
    movzx eax, ax
    shl eax, 4
    CLR
    mov cx, ax
    shr eax, 16
    mov bx, ax
    mov di, 0x1000
    mov ax, 0x0600
    int 0x31
    call carry_ax
    mov ax, 0x0601
    int 0x31
    call carry_ax
    call newline
    NAME n_vm_free
    CLR
    mov si, [vm_handle + 2]
    mov di, [vm_handle]
    mov ax, 0x0502
    int 0x31
    call carry_ax
    call newline
    NAME n_vm4
    call info0500
    ret

; The functions of DPMI 1.0 a client may try: "!" and AX as it came back
; when a call failed.
dpmi10_tests:
    push ds
    pop es
    ; 0401h: the capabilities.
    NAME n_0401
    mov di, buf
    mov cx, 64
    mov ax, 0xaaaa
    rep stosw
    CLR
    mov di, buf
    mov ax, 0x0401
    int 0x31
    call carry_ax
    push dx
    mov ax, cx
    call hex16c
    pop ax
    call hex16c
    mov si, buf
    mov cx, 16
    call dump
    call newline
    ; 0504h: a block at an address of the host's choice, one page, committed.
    NAME n_0504
    CLR
    mov ecx, 0x1000
    mov edx, 1
    mov ax, 0x0504
    int 0x31
    pushf
    mov [h0504], esi
    mov [l0504], ebx
    popf
    call carry_ax
    mov eax, [l0504]
    call hex32c
    mov eax, [h0504]
    call hex32
    call newline
    ; 0505h: resized to two pages.
    NAME n_0505
    CLR
    mov esi, [h0504]
    mov ecx, 0x2000
    mov edx, 1
    mov ax, 0x0505
    int 0x31
    call carry_ax
    mov eax, ebx
    call hex32c
    mov eax, esi
    call hex32
    call newline
    ; 0506h, 0507h: the attributes of its first page.
    NAME n_0506
    mov word [buf], 0xaaaa
    CLR
    mov esi, [h0504]
    mov ecx, 1
    mov dx, buf
    mov ax, 0x0506
    int 0x31
    call carry_ax
    mov ax, [buf]
    call hex16c
    mov word [buf], 0x0001
    CLR
    mov esi, [h0504]
    mov ecx, 1
    mov dx, buf
    mov ax, 0x0507
    int 0x31
    call carry_ax
    call newline
    ; 0508h, 0509h: a device's and conventional memory mapped into it.
    NAME n_0508
    CLR
    mov esi, [h0504]
    mov ecx, 1
    mov edx, 0x000b8000
    mov ax, 0x0508
    int 0x31
    call carry_ax
    CLR
    mov esi, [h0504]
    mov ecx, 1
    mov edx, 0x000b8000
    mov ax, 0x0509
    int 0x31
    call carry_ax
    call newline
    ; 050Ah: the size and base of a block of 0501h; 050Bh: memory information.
    NAME n_050a
    CLR
    mov cx, 0x1000
    mov ax, 0x0501
    int 0x31
    mov [l0501], cx
    mov [l0501 + 2], bx
    mov [h0501], di
    mov [h0501 + 2], si
    CLR
    mov si, [h0501 + 2]
    mov di, [h0501]
    mov ax, 0x050a
    int 0x31
    call carry_ax
    push di
    push si
    mov ax, bx
    call hex16
    mov ax, cx
    call hex16c
    pop ax
    call hex16
    pop ax
    call hex16
    call newline
    NAME n_050b
    mov di, buf
    mov cx, 64
    mov ax, 0xaaaa
    rep stosw
    CLR
    mov di, buf
    mov ax, 0x050b
    int 0x31
    call carry_ax
    mov si, buf
    mov cx, 16
    call dump
    call newline
    ; 0700h-0703h on the block of 0501h.
    NAME n_0700
    mov word [fn], 0x0700
.paging:
    CLR
    mov bx, [l0501 + 2]
    mov cx, [l0501]
    mov si, 0
    mov di, 0x1000
    mov ax, [fn]
    int 0x31
    call carry_ax
    inc word [fn]
    cmp word [fn], 0x0704
    jb .paging
    call newline
    ; 0D00h-0D03h: shared memory, a request of one page.
    NAME n_0d00
    mov di, buf
    mov cx, 32
    xor ax, ax
    rep stosw
    mov dword [buf], 0x1000
    mov dword [buf + 0x10], shared_name
    mov word [buf + 0x14], 0
    mov ax, [data_sel]
    mov [buf + 0x14], ax
    CLR
    mov di, buf
    mov ax, 0x0d00
    int 0x31
    call carry_ax
    CLR
    mov di, buf
    mov ax, 0x0d01
    int 0x31
    call carry_ax
    CLR
    mov ax, 0x0d02
    int 0x31
    call carry_ax
    CLR
    mov ax, 0x0d03
    int 0x31
    call carry_ax
    call newline
    ; 0C00h: a resident service provider (not 0C01h, which would end the program).
    NAME n_0c00
    mov di, buf
    mov cx, 32
    xor ax, ax
    rep stosw
    CLR
    mov di, buf
    mov ax, 0x0c00
    int 0x31
    call carry_ax
    call newline
    ; 0E00h and 0E01h: the coprocessor's state around each setting.
    NAME n_0e00
    CLR
    mov ax, 0x0e00
    int 0x31
    call carry_ax
    mov word [fn], copro_list
.copro:
    mov si, [fn]
    mov bx, [si]
    mov [copro_value], bx
    cmp bx, 0xffff
    je .copro_done
    add word [fn], 2
    CLR
    mov bx, [copro_value]
    mov ax, 0x0e01
    int 0x31
    call carry_ax
    CLR
    mov ax, 0x0e00
    int 0x31
    call carry_ax
    jmp .copro
.copro_done:
    call newline
    ; 000Eh, 000Fh: several descriptors at once.
    NAME n_000e
    mov ax, [sel_ds]
    mov [buf], ax
    mov ax, [sel_cs]
    mov [buf + 10], ax
    CLR
    mov cx, 2
    mov di, buf
    mov ax, 0x000e
    int 0x31
    call carry_ax
    push ax
    mov ax, cx
    call hex16c
    pop ax
    mov si, buf + 2
    mov cx, 8
    call dump
    mov al, ','
    call putc
    CLR
    mov cx, 0
    mov di, buf
    mov ax, 0x000f
    int 0x31
    call carry_ax
    call newline
    ; 0210h, 0211h: the extended exception handlers.
    NAME n_0210
    CLR
    mov bl, 0x0d
    mov ax, 0x0210
    int 0x31
    call carry_ax
    push edx
    mov ax, cx
    call hex16
    mov al, ':'
    call putc
    pop eax
    call hex32c
    CLR
    mov bl, 0x0d
    mov ax, 0x0211
    int 0x31
    call carry_ax
    call newline
    ; 0801h: a physical mapping freed; 0100h with no paragraphs.
    NAME n_0801
    CLR
    mov ax, 0x0801
    int 0x31
    call carry_ax
    call newline
    ; The blocks of this test freed.
    CLR
    mov si, [h0501 + 2]
    mov di, [h0501]
    mov ax, 0x0502
    int 0x31
    CLR
    mov esi, [h0504]
    mov di, si
    shr esi, 16
    mov ax, 0x0502
    int 0x31
    ret

; INT 21h AH=44h with buffers in protected mode.
ioctl_tests:
    push ds
    pop es
    NAME n_4400
    CLR
    mov bx, 1
    mov ax, 0x4400
    int 0x21
    call carry_ax
    mov ax, dx
    call hex16
    call newline
    ; 440Dh 0866h: the media ID of C:.
    NAME n_440d66
    mov al, 0x23
    mov cx, 32
    call fill
    mov word [buf], 0
    call xsend
    CLR
    XP edx, buf
    mov bx, 3
    mov cx, 0x0866
    mov ax, 0x440d
    XINT 0x21
    call carry_ax
    mov si, buf
    mov cx, 25
    call dump
    call newline
    ; 440Dh 0860h: the device parameters of C:.
    NAME n_440d60
    mov al, 0x23
    mov cx, 40
    call fill
    mov byte [buf], 0
    call xsend
    CLR
    XP edx, buf
    mov bx, 3
    mov cx, 0x0860
    mov ax, 0x440d
    XINT 0x21
    call carry_ax
    mov si, buf
    mov cx, 16
    call dump
    call newline
    ; 4402h: the control channel of the EMS driver.
    NAME n_4402
    call xsend
    CLR
    XP edx, emm_name
    mov ax, 0x3d00
    XINT 0x21
    call carry_ax
    jc .no_emm
    mov [emm_handle], ax
    mov al, 0x23
    mov cx, 8
    call fill
    mov byte [buf], 0
    call xsend
    CLR
    XP edx, buf
    mov bx, [emm_handle]
    mov cx, 6
    mov ax, 0x4402
    XINT 0x21
    call carry_ax
    mov si, buf
    mov cx, 6
    call dump
    CLR
    mov bx, [emm_handle]
    mov ah, 0x3e
    int 0x21
.no_emm:
    call newline
    ; 440Ch 036Ah: the code page of the console.
    NAME n_440c
    mov al, 0x23
    mov cx, 8
    call fill
    call xsend
    CLR
    XP edx, buf
    mov bx, 1
    mov cx, 0x036a
    mov ax, 0x440c
    XINT 0x21
    call carry_ax
    mov si, buf
    mov cx, 4
    call dump
    call newline
    ret

; Other functions of INT 21h with pointers.
other21_tests:
    push ds
    pop es
    NAME n_3800
    mov al, 0x23
    mov cx, 40
    call fill
    call xsend
    CLR
    XP edx, buf
    mov ax, 0x3800
    XINT 0x21
    call carry_ax
    mov si, buf
    mov cx, 34
    call dump
    call newline
    NAME n_6501
    mov al, 0x23
    mov cx, 48
    call fill
    call xsend
    CLR
    XP edi, buf
    mov bx, 0xffff
    mov dx, 0xffff
    mov cx, 41
    mov ax, 0x6501
    XINT 0x21
    call carry_ax
    mov ax, cx
    call hex16c
    mov si, buf
    mov cx, 12
    call dump
    call newline
    ; 6502h: a pointer to the table of capitals comes back in the buffer.
    NAME n_6502
    mov al, 0x23
    mov cx, 8
    call fill
    call xsend
    CLR
    XP edi, buf
    mov bx, 0xffff
    mov dx, 0xffff
    mov cx, 5
    mov ax, 0x6502
    XINT 0x21
    call carry_ax
    mov si, buf
    mov cx, 5
    call dump
    call newline
    ; 29h: a name parsed into an FCB, DS:SI to ES:DI.
    NAME n_29
    mov al, 0x23
    mov cx, 40
    call fill
    call xsend
    CLR
    XP esi, parse_text
    XP edi, buf
    mov ax, 0x2901
    XINT 0x21
    xor ah, ah
    call hex16c
    mov eax, esi
    sub eax, [xo]
    sub ax, parse_text - xdata_start
    call hex16c
    mov si, buf
    mov cx, 12
    call dump
    call newline
    ; 34h, 52h: pointers that come back in ES:BX.
    NAME n_34
    push es
    CLR
    mov ah, 0x34
    int 0x21
    mov ax, es
    call hex16
    mov al, ':'
    call putc
    mov ax, bx
    call hex16c
    pop es
    push es
    CLR
    mov ah, 0x52
    int 0x21
    mov ax, es
    call hex16
    mov al, ':'
    call putc
    mov ax, bx
    call hex16
    pop es
    call newline
    ; 32h: the drive parameter block of C: in DS:BX.
    NAME n_32
    push ds
    CLR
    mov dl, 3
    mov ah, 0x32
    int 0x21
    mov cx, ds
    pop ds
    push bx
    push cx
    xor ah, ah
    call hex16c
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16
    call newline
    ; 60h: the true name, DS:SI to ES:DI.
    NAME n_60
    mov al, 0x23
    mov cx, 80
    call fill
    call xsend
    CLR
    XP esi, true_text
    XP edi, buf
    mov ah, 0x60
    XINT 0x21
    call carry_ax
    mov si, buf
    call puts_safe
    call newline
    ; 5E00h: the machine name.
    NAME n_5e00
    mov al, 0x23
    mov cx, 20
    call fill
    call xsend
    CLR
    XP edx, buf
    mov ax, 0x5e00
    XINT 0x21
    call carry_ax
    mov ax, cx
    call hex16c
    mov si, buf
    mov cx, 16
    call dump
    call newline
    ; FCBs: a file made by 3Ch, opened (0Fh), found (11h) and closed by FCB.
    NAME n_fcb
    mov si, fcb_template
    mov di, fcb
    mov cx, 37
    rep movsb
    call xsend
    CLR
    XP edx, fcb_file
    mov ah, 0x3c
    XINT 0x21
    jc .no_file
    mov bx, ax
    mov ah, 0x3e
    int 0x21
.no_file:
    CLR
    XP edx, fcb
    mov ah, 0x0f
    XINT 0x21
    xor ah, ah
    call hex16c
    mov ax, [fcb + 0x10]
    call hex16c
    CLR
    XP edx, fcb
    mov ah, 0x10
    XINT 0x21
    xor ah, ah
    call hex16c
    ; The same open in real mode (0300h), the FCB in the program's segment.
    mov si, fcb_template
    mov di, fcb
    mov cx, 37
    rep movsb
    call rm_clear
    mov word [rm + RM_EAX], 0x0f00
    mov word [rm + RM_EDX], fcb
    mov bl, 0x21
    call rm_int
    mov al, [rm + RM_EAX]
    xor ah, ah
    call hex16c
    call rm_clear
    mov word [rm + RM_EAX], 0x1000
    mov word [rm + RM_EDX], fcb
    mov bl, 0x21
    call rm_int
    ; Find first by FCB, into a DTA of protected mode in the block.
    mov al, 0x23
    mov cx, 48
    call fill
    mov si, fcb_template
    mov di, fcb
    mov cx, 37
    rep movsb
    call xsend
    CLR
    XP edx, buf
    mov ah, 0x1a
    XINT 0x21
    CLR
    XP edx, fcb
    mov ah, 0x11
    XINT 0x21
    xor ah, ah
    call hex16c
    mov si, buf
    mov cx, 12
    call dump
    CLR
    XP edx, fcb_file
    mov ah, 0x41
    XINT 0x21
    ; The DTA back at the PSP.
    push ds
    mov ds, [sel_es]
    CLR
    mov dx, 0x80
    mov ah, 0x1a
    int 0x21
    pop ds
    call newline
    ret

; Long file names (71xxh) in protected mode.
lfn_tests:
    push ds
    pop es
    NAME n_71a0
    mov al, 0x23
    mov cx, 32
    call fill
    call xsend
    CLR
    XP edx, root_text
    XP edi, buf
    mov cx, 32
    mov ax, 0x71a0
    stc
    XINT 0x21
    call carry_ax
    push dx
    push cx
    mov ax, bx
    call hex16c
    pop ax
    call hex16c
    pop ax
    call hex16c
    mov si, buf
    call puts_safe
    call newline
    NAME n_7139
    CLR
    XP edx, lfn_dir
    mov ax, 0x7139
    stc
    XINT 0x21
    call carry_ax
    call newline
    NAME n_716c
    CLR
    XP esi, lfn_file
    mov bx, 0x0002
    mov dx, 0x0012
    mov ax, 0x716c
    stc
    XINT 0x21
    call carry_ax
    pushf
    push ax
    mov ax, cx
    call hex16
    pop ax
    popf
    jc .no_lfn_file
    mov [lfn_handle], ax
    CLR
    XP edx, hello_text
    mov bx, [lfn_handle]
    mov cx, 5
    mov ah, 0x40
    XINT 0x21
    ; 71A6h: the file's information by its handle.
    mov al, ','
    call putc
    mov al, 0x23
    mov cx, 56
    call fill
    call xsend
    CLR
    XP edx, buf
    mov bx, [lfn_handle]
    mov ax, 0x71a6
    stc
    XINT 0x21
    call carry_ax
    mov eax, [buf]
    call hex32c
    mov eax, [buf + 0x24]
    call hex32c
    mov eax, [buf + 0x28]
    call hex32
    CLR
    mov bx, [lfn_handle]
    mov ah, 0x3e
    int 0x21
.no_lfn_file:
    call newline
    ; 714Eh, 714Fh, 71A1h: the long name found.
    NAME n_714e
    mov di, find
    mov cx, 160
    mov ax, 0x2323
    rep stosw
    call xsend
    CLR
    XP edx, lfn_pattern
    XP edi, find
    mov cx, 0x0037
    mov si, 1
    mov ax, 0x714e
    stc
    XINT 0x21
    call carry_ax
    pushf
    mov [lfn_find], ax
    mov ax, cx
    call hex16c
    mov eax, [find]
    call hex32c
    mov eax, [find + 0x20]
    call hex32c
    mov si, find + 0x2c
    call puts_safe
    mov al, ','
    call putc
    mov si, find + 0x130
    call puts_safe
    popf
    jc .no_find
    mov al, ','
    call putc
    CLR
    XP edi, find
    mov bx, [lfn_find]
    mov si, 1
    mov ax, 0x714f
    stc
    XINT 0x21
    call carry_ax
    CLR
    mov bx, [lfn_find]
    mov ax, 0x71a1
    stc
    int 0x21
    call carry_ax
.no_find:
    call newline
    ; 7160h: the short name, the long name, the true name.
    NAME n_7160
    mov word [fn], 1
.names:
    mov al, 0x23
    mov cx, 80
    call fill
    call xsend
    CLR
    XP esi, lfn_file
    XP edi, buf
    mov cl, [fn]
    mov ch, 0x80
    mov ax, 0x7160
    stc
    XINT 0x21
    call carry_ax
    mov si, buf
    call puts_safe
    mov al, ','
    call putc
    inc word [fn]
    cmp word [fn], 3
    jb .names
    mov al, 0x23
    mov cx, 80
    call fill
    call xsend
    CLR
    XP esi, lfn_file
    XP edi, buf
    mov ax, 0x7160
    stc
    XINT 0x21
    call carry_ax
    mov si, buf
    call puts_safe
    call newline
    NAME n_7143
    CLR
    XP edx, lfn_file
    mov bl, 0
    mov ax, 0x7143
    stc
    XINT 0x21
    call carry_ax
    mov ax, cx
    call hex16
    call newline
    ; 713Bh, 7147h: into the folder, its name, back.
    NAME n_7147
    CLR
    XP edx, lfn_dir
    mov ax, 0x713b
    stc
    XINT 0x21
    call carry_ax
    mov al, 0x23
    mov cx, 80
    call fill
    call xsend
    CLR
    XP esi, buf
    mov dl, 0
    mov ax, 0x7147
    stc
    XINT 0x21
    call carry_ax
    mov si, buf
    call puts_safe
    mov al, ','
    call putc
    CLR
    XP edx, root_text
    mov ax, 0x713b
    stc
    XINT 0x21
    call carry_ax
    call newline
    NAME n_71a7
    CLR
    XP esi, file_time
    mov bl, 0
    mov ax, 0x71a7
    stc
    XINT 0x21
    call carry_ax
    push dx
    mov ax, cx
    call hex16c
    pop ax
    call hex16c
    mov al, bh
    xor ah, ah
    call hex16
    call newline
    NAME n_7156
    CLR
    XP edx, lfn_file
    XP edi, lfn_file2
    mov ax, 0x7156
    stc
    XINT 0x21
    call carry_ax
    CLR
    XP edx, lfn_file2
    mov ax, 0x7141
    stc
    XINT 0x21
    call carry_ax
    CLR
    XP edx, lfn_dir
    mov ax, 0x713a
    stc
    XINT 0x21
    call carry_ax
    CLR
    mov ax, 0x71ff
    stc
    int 0x21
    call carry_ax
    call newline
    ret

; EXEC of this program as a child, from protected mode: the name and the
; parameter block in the block, the tail and FCBs too for a 16-bit client.
exec_tests:
    push ds
    pop es
    cmp word [bits32], 0
    jne .wide
    mov ax, [xsel]
    mov [pblock + 4], ax
    mov [pblock + 8], ax
    mov [pblock + 12], ax
    mov ax, [xo]
    add ax, tail_text - xdata_start
    mov [pblock + 2], ax
    mov ax, [xo]
    add ax, fcb_a - xdata_start
    mov [pblock + 6], ax
    mov ax, [xo]
    add ax, fcb_b - xdata_start
    mov [pblock + 10], ax
    ; The block, the name, the tail and FCBs below 1 MB first, in the
    ; program's own segment; then in the block of extended memory.
    NAME n_exec_low
    mov ax, [sel_env]
    mov [pblock_low], ax
    mov ax, [sel_ds]
    mov [pblock_low + 4], ax
    mov [pblock_low + 8], ax
    mov [pblock_low + 12], ax
    call flush
    CLR
    mov dx, self_path
    mov bx, pblock_low
    mov ax, 0x4b00
    int 0x21
    call carry_ax
    CLR
    mov ah, 0x4d
    int 0x21
    call hex16
    call newline
    mov si, n_exec_low_child
    call child_report
    ; The environment's selector, then none (the parent's).
    NAME n_exec_env
    mov ax, [sel_env]
    mov [pblock], ax
    call exec_one
    call newline
    mov si, n_exec_env_child
    call child_report
    NAME n_exec
    mov word [pblock], 0
    call exec_one
    call newline
    mov si, n_exec_child
    call child_report
    ret
.wide:
    ; A 32-bit client: offsets of 32 bits and selectors in the block, below
    ; 1 MB first, then in the block of extended memory.
    NAME n_exec32_low
    mov ax, [sel_env]
    mov [pblock32_low], ax
    mov ax, [sel_ds]
    mov [pblock32_low + 6], ax
    mov [pblock32_low + 12], ax
    mov [pblock32_low + 18], ax
    call flush
    CLR
    mov dx, self_path
    mov bx, pblock32_low
    mov ax, 0x4b00
    int 0x21
    call carry_ax
    CLR
    mov ah, 0x4d
    int 0x21
    call hex16
    call newline
    mov si, n_exec32_low_child
    call child_report
    NAME n_exec32
    mov ax, [sel_env]
    mov [pblock32], ax
    mov ax, [xsel]
    mov [pblock32 + 6], ax
    mov [pblock32 + 12], ax
    mov [pblock32 + 18], ax
    mov eax, [xo]
    add eax, tail_text - xdata_start
    mov [pblock32 + 2], eax
    mov eax, [xo]
    add eax, fcb_a - xdata_start
    mov [pblock32 + 8], eax
    mov eax, [xo]
    add eax, fcb_b - xdata_start
    mov [pblock32 + 14], eax
    call flush
    call xsend
    CLR
    XP edx, self_path
    XP ebx, pblock32
    mov ax, 0x4b00
    XINT 0x21
    call carry_ax
    CLR
    mov ah, 0x4d
    int 0x21
    call hex16
    call newline
    mov si, n_exec32_child
    call child_report
    ret
; A 32-bit client gives the block of a 16-bit one, below 1 MB.
exec16_wide:
    NAME n_exec16w
    mov ax, [sel_env]
    mov [pblock_low], ax
    mov ax, [sel_ds]
    mov [pblock_low + 4], ax
    mov [pblock_low + 8], ax
    mov [pblock_low + 12], ax
    call flush
    CLR
    mov dx, self_path
    mov bx, pblock_low
    mov ax, 0x4b00
    int 0x21
    call carry_ax
    CLR
    mov ah, 0x4d
    int 0x21
    call hex16
    call newline
    mov si, n_exec16w_child
    call child_report
    ret
exec_one:
    call flush
    call xsend
    CLR
    XP edx, self_path
    XP ebx, pblock
    mov ax, 0x4b00
    XINT 0x21
    call carry_ax
    CLR
    mov ah, 0x4d
    int 0x21
    call hex16
    ret
; The lines of C:\XCHILD.OUT, each after the name at SI; the file deleted.
child_report:
    mov [child_prefix], si
    push ds
    pop es
    mov al, 0
    mov cx, 512
    call fill
    CLR
    mov dx, child_file
    mov ax, 0x3d00
    int 0x21
    jc .none
    mov [child_handle], ax
    CLR
    mov bx, [child_handle]
    mov dx, buf
    mov cx, 500
    mov ah, 0x3f
    int 0x21
    CLR
    mov bx, [child_handle]
    mov ah, 0x3e
    int 0x21
    CLR
    mov dx, child_file
    mov ah, 0x41
    int 0x21
    mov di, buf
.line:
    cmp byte [di], 0
    je .done
    mov si, [child_prefix]
    call puts
.char:
    mov al, [di]
    inc di
    or al, al
    jz .end_line
    cmp al, 10
    je .next
    call putc
    jmp .char
.next:
    call putc
    jmp .line
.end_line:
    call newline
.done:
    ret
.none:
    mov si, [child_prefix]
    call puts
    mov al, '-'
    call putc
    call newline
    ret

; INT 10h with pointers in protected mode.
int10_tests:
    push ds
    pop es
    NAME n_1a00
    CLR
    mov ax, 0x1a00
    int 0x10
    call hex16c
    mov ax, bx
    call hex16
    call newline
    ; 1002h: the sixteen palette registers and the border; 1007h reads one.
    NAME n_1002
    call xsend
    CLR
    XP edx, palette
    mov ax, 0x1002
    XINT 0x10
    CLR
    mov bl, 1
    mov ax, 0x1007
    int 0x10
    mov al, bh
    xor ah, ah
    call hex16c
    CLR
    mov bl, 2
    mov ax, 0x1007
    int 0x10
    mov al, bh
    xor ah, ah
    call hex16
    call newline
    NAME n_1009
    mov al, 0x23
    mov cx, 17
    call fill
    call xsend
    CLR
    XP edx, buf
    mov ax, 0x1009
    XINT 0x10
    mov si, buf
    mov cx, 17
    call dump
    call newline
    ; 1012h: two colours of the DAC; 1015h reads one.
    NAME n_1012
    call xsend
    CLR
    XP edx, dac
    mov bx, 0x20
    mov cx, 2
    mov ax, 0x1012
    XINT 0x10
    CLR
    mov bx, 0x21
    mov ax, 0x1015
    int 0x10
    mov al, dh
    call hex8
    mov al, ch
    call hex8
    mov al, cl
    call hex8
    call newline
    NAME n_1017
    mov al, 0x23
    mov cx, 6
    call fill
    call xsend
    CLR
    XP edx, buf
    mov bx, 0x20
    mov cx, 2
    mov ax, 0x1017
    XINT 0x10
    mov si, buf
    mov cx, 6
    call dump
    call newline
    ; 1130h: the pointer to a font comes back in ES:BP.
    NAME n_1130
    push es
    CLR
    mov bh, 6
    mov ax, 0x1130
    int 0x10
    mov ax, es
    pop es
    call hex16
    mov al, ':'
    call putc
    mov ax, bp
    call hex16c
    mov ax, cx
    call hex16
    call newline
    NAME n_1b00
    mov al, 0x23
    mov cx, 64
    call fill
    call xsend
    CLR
    XP edi, buf
    mov ax, 0x1b00
    XINT 0x10
    xor ah, ah
    call hex16c
    mov si, buf
    mov cx, 8
    call dump
    call newline
    ; 1C00h-1C02h: the video state saved and restored through ES:BX.
    NAME n_1c00
    CLR
    mov cx, 7
    mov ax, 0x1c00
    int 0x10
    xor ah, ah
    call hex16c
    mov ax, bx
    call hex16c
    mov al, 0x23
    mov cx, 1024
    call fill
    call xsend
    CLR
    XP ebx, buf
    mov cx, 7
    mov ax, 0x1c01
    XINT 0x10
    xor ah, ah
    call hex16c
    mov si, buf
    mov cx, 8
    call dump
    mov al, ','
    call putc
    CLR
    XP ebx, buf
    mov cx, 7
    mov ax, 0x1c02
    XINT 0x10
    xor ah, ah
    call hex16
    call newline
    ; 1301h: a string at ES:BP written to the last row, read from the screen.
    NAME n_1301
    call xsend
    CLR
    XP ebp, write_text
    mov bx, 0x001f
    mov cx, 3
    mov dx, 0x1840
    mov ax, 0x1301
    XINT 0x10
    push es
    mov es, [text_sel]
    mov bx, (24 * 80 + 0x40) * 2
    mov al, [es:bx]
    mov ah, [es:bx + 2]
    mov cl, [es:bx + 4]
    pop es
    mov [buf], al
    mov [buf + 1], ah
    mov [buf + 2], cl
    mov byte [buf + 3], 0
    mov si, buf
    call puts_safe
    call newline
    ; 4F00h, 4F01h: VESA's information into ES:DI.
    NAME n_4f00
    mov al, 0
    mov cx, 512
    call fill
    mov dword [buf], 'VBE2'
    call xsend
    CLR
    XP edi, buf
    mov ax, 0x4f00
    XINT 0x10
    call hex16c
    mov si, buf
    mov cx, 4
    call dump
    mov al, ','
    call putc
    mov ax, [buf + 4]
    call hex16c
    mov eax, [buf + 6]
    call hex32c
    mov eax, [buf + 0x0e]
    call hex32c
    mov ax, [buf + 0x12]
    call hex16
    call newline
    NAME n_4f01
    mov al, 0x23
    mov cx, 256
    call fill
    call xsend
    CLR
    XP edi, buf
    mov cx, 0x0101
    mov ax, 0x4f01
    XINT 0x10
    call hex16c
    mov si, buf
    mov cx, 4
    call dump
    call newline
    ret

; INT 33h with pointers in protected mode. The handler is given as a
; selector one paragraph above the program's (MOUSE_SEL:MOUSE_OFF), so that
; the same numbers in real mode lead elsewhere.
%define MOUSE_OFF (mouse_tramp - 16)
int33_tests:
    push ds
    pop es
    NAME n_33_0
    CLR
    mov ax, 0
    int 0x33
    call hex16c
    mov ax, bx
    call hex16
    call newline
    NAME n_33_24
    CLR
    mov ax, 0x24
    int 0x33
    call hex16c
    mov ax, bx
    call hex16c
    mov ax, cx
    call hex16
    call newline
    NAME n_33_9
    call xsend
    CLR
    XP edx, cursor_masks
    mov ax, 9
    XINT 0x33
    call hex16
    call newline
    ; 000Ch with a handler of protected mode, then what real mode and
    ; protected mode see of it through 0014h.
    NAME n_33_c
    push es
    mov es, [csel2]
    CLR
    mov cx, 0x1f
    mov dx, MOUSE_OFF
    mov ax, 0x0c
    int 0x33
    pop es
    call hex16
    call newline
    NAME n_33_rm14
    call rm_clear
    mov word [rm + RM_EAX], 0x0014
    push ds
    pop es
    CLR
    mov bl, 0x33
    mov di, rm
    mov ax, 0x0300
    int 0x31
    mov ax, [rm + RM_ECX]
    call hex16c
    mov ax, [rm + RM_ES]
    call hex16
    mov al, ':'
    call putc
    mov ax, [rm + RM_EDX]
    call hex16
    call newline
    NAME n_33_14
    push es
    mov es, [csel2]
    CLR
    mov cx, 0x1f
    mov dx, MOUSE_OFF
    mov ax, 0x14
    int 0x33
    mov ax, es
    pop es
    push dx
    push ax
    mov ax, cx
    call hex16c
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16c
    push es
    xor ax, ax
    mov es, ax
    CLR
    mov ax, 0x14
    int 0x33
    mov ax, es
    pop es
    push dx
    push ax
    mov ax, cx
    call hex16c
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16
    call newline
    ; 0015h-0017h: the driver's state saved into ES:DX and restored.
    NAME n_33_16
    CLR
    mov ax, 0x15
    int 0x33
    mov [mouse_size], bx
    mov ax, bx
    call hex16c
    mov al, 0x23
    mov cx, 1024
    call fill
    call xsend
    CLR
    XP edx, buf
    mov bx, [mouse_size]
    mov ax, 0x16
    XINT 0x33
    mov si, buf
    mov cx, 8
    call dump
    mov al, ','
    call putc
    CLR
    XP edx, buf
    mov bx, [mouse_size]
    mov ax, 0x17
    XINT 0x33
    call hex16
    call newline
    ; 0018h, 0019h: an alternate handler for Shift and a click.
    NAME n_33_18
    push es
    mov es, [csel2]
    CLR
    mov cx, 0x0022
    mov dx, MOUSE_OFF
    mov ax, 0x18
    int 0x33
    pop es
    call hex16c
    CLR
    mov cx, 0x0022
    mov ax, 0x19
    int 0x33
    push dx
    push bx
    call hex16c
    mov ax, cx
    call hex16c
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16
    call newline
    push es
    xor ax, ax
    mov es, ax
    CLR
    mov ax, 0x0c
    int 0x33
    pop es
    ret

; A handler of protected mode for the mouse's events: C:\MOUSEGO.TMP asks
; the launcher to move the mouse, then up to twenty seconds for three calls.
mouse_event_test:
    push ds
    pop es
    NAME n_mouse
    CLR
    mov ax, 0
    int 0x33
    CLR
    mov ax, 1
    int 0x33
    push es
    mov es, [csel2]
    CLR
    mov cx, 0x7f
    mov dx, MOUSE_OFF
    mov ax, 0x0c
    int 0x33
    pop es
    mov word [m_count], 0
    CLR
    mov dx, go_file
    xor cx, cx
    mov ah, 0x3c
    int 0x21
    jc .no_go
    mov bx, ax
    mov ah, 0x3e
    int 0x21
.no_go:
    ; The BIOS tick count through a selector of 0040h.
    CLR
    mov bx, 0x40
    mov ax, 0x0002
    int 0x31
    push es
    mov es, ax
    sti
    mov eax, [es:0x6c]
    add eax, 364
    mov [m_until], eax
.wait:
    cmp word [m_count], 3
    jae .seen
    mov eax, [es:0x6c]
    cmp eax, [m_until]
    jb .wait
.seen:
    pop es
    push es
    xor ax, ax
    mov es, ax
    CLR
    mov ax, 0x0c
    int 0x33
    pop es
    mov ax, [m_count]
    call hex16c
    mov si, m_regs
    mov cx, 13
.regs:
    lodsw
    push si
    push cx
    call hex16c
    pop cx
    pop si
    loop .regs
    call newline
    ret

; Reached through MOUSE_SEL:MOUSE_OFF: on to the handler in the program's
; own code selector (patched in when the client starts).
mouse_tramp:
    db 0xea
    dw mouse_handler
mouse_tramp_sel:
    dw 0

mouse_handler:
    push ds
    push ax
    o32 push ebp
    cmp word [cs:bits32_cs], 0
    je .narrow
    mov ebp, esp
    jmp .frame
.narrow:
    movzx ebp, sp
.frame:
    mov ax, [cs:data_sel]
    mov ds, ax
    inc word [m_count]
    cmp word [m_count], 1
    jne .done
    mov ax, [ss:ebp + 4]
    mov [m_regs], ax
    mov [m_regs + 2], bx
    mov [m_regs + 4], cx
    mov [m_regs + 6], dx
    mov [m_regs + 8], si
    mov [m_regs + 10], di
    mov ax, [ss:ebp + 6]
    mov [m_regs + 12], ax
    mov [m_regs + 14], es
    mov [m_regs + 16], ss
    lea eax, [ebp + 8]
    mov [m_regs + 18], ax
    mov ax, [ss:ebp + 8]
    mov [m_regs + 20], ax
    mov ax, [ss:ebp + 10]
    mov [m_regs + 22], ax
    mov ax, [ss:ebp + 12]
    mov [m_regs + 24], ax
.done:
    o32 pop ebp
    pop ax
    pop ds
    cmp word [cs:bits32_cs], 0
    jne .wide
    retf
.wide:
    o32 retf

; --------------------------------------------------------------------- EMS
ems_report:
    NAME n_ems_dev
    mov dx, emm_name
    mov ax, 0x3d00
    int 0x21
    call carry_ax
    jnc .dev
    ; No driver: INT 67h is not called.
    NAME n_ems_vec
    push es
    mov ax, 0x3567
    int 0x21
    mov ax, es
    pop es
    call hex16
    mov al, ':'
    call putc
    mov ax, bx
    call hex16
    call newline
    ret
.dev:
    mov [emm_handle], ax
    mov bx, ax
    mov ax, 0x4400
    int 0x21
    call carry_ax
    mov ax, dx
    call hex16c
    mov al, 0x23
    mov cx, 8
    call fill
    mov byte [buf], 0
    mov bx, [emm_handle]
    mov cx, 6
    mov dx, buf
    mov ax, 0x4402
    int 0x21
    call carry_ax
    mov si, buf
    mov cx, 6
    call dump
    mov bx, [emm_handle]
    mov ah, 0x3e
    int 0x21
    call newline
    NAME n_ems_vec
    push es
    mov ax, 0x3567
    int 0x21
    mov ax, es
    pop es
    call hex16
    mov al, ':'
    call putc
    mov ax, bx
    call hex16
    call newline
    NAME n_ems_40
    mov ah, 0x40
    int 0x67
    call hex16
    call newline
    NAME n_ems_41
    mov ah, 0x41
    int 0x67
    call hex16c
    mov ax, bx
    call hex16
    call newline
    NAME n_ems_42
    mov ah, 0x42
    int 0x67
    call hex16c
    mov ax, bx
    call hex16c
    mov ax, dx
    call hex16
    call newline
    NAME n_ems_46
    mov ah, 0x46
    int 0x67
    call hex16
    call newline
    NAME n_ems_4b
    mov ah, 0x4b
    int 0x67
    call hex16c
    mov ax, bx
    call hex16
    call newline
    NAME n_ems_43
    mov bx, 4
    mov ah, 0x43
    int 0x67
    mov [ems_h], dx
    call hex16c
    mov ax, dx
    call hex16c
    mov bx, 0
    mov al, 0
    mov dx, [ems_h]
    mov ah, 0x44
    int 0x67
    call hex16c
    mov dx, [ems_h]
    mov ah, 0x4c
    int 0x67
    call hex16c
    mov ax, bx
    call hex16
    call newline
    NAME n_ems_4d
    mov al, 0x23
    mov cx, 64
    call fill
    mov di, buf
    mov ah, 0x4d
    int 0x67
    call hex16c
    mov ax, bx
    call hex16c
    mov si, buf
    mov cx, 8
    call dump
    call newline
    NAME n_ems_4e
    mov ax, 0x4e03
    int 0x67
    call hex16
    call newline
    ; 4Fh: the partial map of the frame's first page.
    NAME n_ems_4f
    mov bx, 1
    mov ax, 0x4f02
    int 0x67
    call hex16c
    mov ah, 0x41
    int 0x67
    mov [ems_frame], bx
    mov [ems_list + 2], bx
    mov word [ems_list], 1
    mov al, 0x23
    mov cx, 32
    call fill
    mov si, ems_list
    mov di, buf
    mov ax, 0x4f00
    int 0x67
    call hex16c
    mov si, buf
    mov cx, 8
    call dump
    mov al, ','
    call putc
    mov si, buf
    mov ax, 0x4f01
    int 0x67
    call hex16
    call newline
    ; 50h: two pages mapped by number and by segment.
    NAME n_ems_50
    mov word [ems_map], 1
    mov word [ems_map + 2], 1
    mov word [ems_map + 4], 2
    mov word [ems_map + 6], 2
    mov dx, [ems_h]
    mov cx, 2
    mov si, ems_map
    mov ax, 0x5000
    int 0x67
    call hex16c
    mov word [ems_map], 3
    mov ax, [ems_frame]
    add ax, 0x0c00
    mov [ems_map + 2], ax
    mov dx, [ems_h]
    mov cx, 1
    mov si, ems_map
    mov ax, 0x5001
    int 0x67
    call hex16
    call newline
    ; 58h: the mappable pages.
    NAME n_ems_58
    mov al, 0x23
    mov cx, 256
    call fill
    mov di, buf
    mov ax, 0x5800
    int 0x67
    call hex16c
    mov ax, cx
    call hex16c
    mov si, buf
    mov cx, 16
    call dump
    mov al, ','
    call putc
    mov ax, 0x5801
    int 0x67
    call hex16c
    mov ax, cx
    call hex16
    call newline
    NAME n_ems_59
    mov al, 0x23
    mov cx, 16
    call fill
    mov di, buf
    mov ax, 0x5900
    int 0x67
    call hex16c
    mov si, buf
    mov cx, 10
    call dump
    mov al, ','
    call putc
    mov ax, 0x5901
    int 0x67
    call hex16c
    mov ax, bx
    call hex16c
    mov ax, dx
    call hex16
    call newline
    ; 5Bh: the alternate map register sets.
    NAME n_ems_5b
    push es
    xor di, di
    mov es, di
    mov bx, 0x1234
    mov ax, 0x5b00
    int 0x67
    push bx
    push di
    push es
    call hex16c
    pop ax
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16c
    pop ax
    xor ah, ah
    call hex16c
    pop es
    mov ax, 0x5b02
    int 0x67
    call hex16c
    mov ax, dx
    call hex16c
    mov ax, 0x5b03
    int 0x67
    push bx
    call hex16c
    pop ax
    xor ah, ah
    call hex16c
    mov bl, 1
    mov ax, 0x5b04
    int 0x67
    call hex16c
    mov ax, 0x5b05
    mov bl, 0
    int 0x67
    call hex16c
    mov ax, 0x5b06
    mov bl, 0
    int 0x67
    call hex16
    call newline
    NAME n_ems_5a
    mov bx, 2
    mov ax, 0x5a00
    int 0x67
    push dx
    call hex16c
    pop dx
    push dx
    mov ah, 0x45
    int 0x67
    pop ax
    call hex16
    call newline
    NAME n_ems_52
    mov dx, [ems_h]
    mov ax, 0x5200
    int 0x67
    call hex16c
    mov ax, 0x5202
    int 0x67
    call hex16
    call newline
    NAME n_ems_54
    mov ax, 0x5402
    int 0x67
    call hex16c
    mov ax, bx
    call hex16
    call newline
    NAME n_ems_57
    mov word [ems_move], 16
    mov word [ems_move + 2], 0
    mov byte [ems_move + 4], 0
    mov word [ems_move + 5], 0
    mov word [ems_move + 7], hello_text
    mov ax, cs
    mov [ems_move + 9], ax
    mov byte [ems_move + 11], 1
    mov ax, [ems_h]
    mov [ems_move + 12], ax
    mov word [ems_move + 14], 0
    mov word [ems_move + 16], 0
    mov si, ems_move
    mov ax, 0x5700
    int 0x67
    call hex16
    call newline
    NAME n_ems_5d
    mov ax, 0x5d00
    int 0x67
    call hex16c
    mov ah, 0x5c
    int 0x67
    call hex16
    call newline
    NAME n_ems_de
    mov ax, 0xde00
    int 0x67
    call hex16c
    mov ax, bx
    call hex16
    call newline
    mov dx, [ems_h]
    mov ah, 0x45
    int 0x67
    NAME n_ems_45
    call hex16
    call newline
    ret

; ------------------------------------------------------- ending a client
; The parent: what is there before and after the child, then a client.
end_parent:
    mov ax, 0x0003
    int 0x10
    NAME n_before
    call rm_state
    call newline
    call flush
    mov al, [sub_mode]
    mov [q_tail + 3], al
    mov word [pblock_rm], 0
    mov word [pblock_rm + 2], q_tail
    mov [pblock_rm + 4], cs
    mov word [pblock_rm + 6], 0x5c
    mov [pblock_rm + 8], cs
    mov word [pblock_rm + 10], 0x6c
    mov [pblock_rm + 12], cs
    mov [saved_sp], sp
    mov dx, self_path
    mov bx, pblock_rm
    mov ax, 0x4b00
    int 0x21
    cli
    mov bx, cs
    mov ss, bx
    mov sp, [cs:saved_sp]
    sti
    mov ds, bx
    mov es, bx
    cld
    pushf
    mov [saved_ax], ax
    NAME n_exec_end
    mov ax, [saved_ax]
    popf
    call carry_ax
    mov ah, 0x4d
    int 0x21
    call hex16
    call newline
    NAME n_after
    call rm_state
    call newline
    ; The rows of the screen with text on them.
    NAME n_screen
    push es
    mov ax, 0xb800
    mov es, ax
    xor bx, bx
    mov dx, 25
.row:
    mov si, bx
    add si, 158
    mov cx, 80
.trim:
    cmp byte [es:si], ' '
    ja .text
    sub si, 2
    loop .trim
    jmp .next_row
.text:
    mov si, bx
.char:
    mov al, [es:si]
    call putc_safe
    add si, 2
    loop .char
    mov al, '|'
    call putc
.next_row:
    add bx, 160
    dec dx
    jnz .row
    pop es
    call newline
    call flush
    ; The parent becomes a client: the selectors it is given and the memory.
    xor ax, ax
    call dpmi_enter
    jnc .pm
    NAME n_fail
    call newline
    jmp finish_rm
.pm:
    NAME n_parent_pm
    mov ax, [sel_cs]
    call hex16c
    mov ax, [sel_ds]
    call hex16c
    mov ax, [text_sel]
    call hex16c
    CLR
    mov cx, 1
    mov ax, 0x0000
    int 0x31
    call carry_ax
    CLR
    mov cx, 1
    mov ax, 0x0000
    int 0x31
    call carry_ax
    CLR
    mov bl, 0x1c
    mov ax, 0x0204
    int 0x31
    push dx
    mov ax, cx
    call hex16
    mov al, ':'
    call putc
    pop ax
    call hex16
    call newline
    ; The access rights of the selectors after the host's own.
    NAME n_parent_lar
    mov bx, 0x00a7
.lar:
    lar eax, bx
    jz .lar_ok
    xor eax, eax
.lar_ok:
    call hex32c
    add bx, 8
    cmp bx, 0x00e7
    jbe .lar
    call newline
    NAME n_parent_0500
    call info0500
    call finish_pm
    mov ax, 0x4c00
    int 0x21

; Real-mode state: vectors 1Ch, 21h, 2Fh, 33h, 60h, the largest DOS block.
rm_state:
    mov si, state_vectors
.vector:
    lodsb
    or al, al
    jz .done
    push si
    push es
    mov ah, 0x35
    int 0x21
    mov ax, es
    pop es
    call hex16
    mov al, ':'
    call putc
    mov ax, bx
    call hex16c
    pop si
    jmp .vector
.done:
    mov bx, 0xffff
    mov ah, 0x48
    int 0x21
    mov ax, bx
    call hex16
    ret

; The child of E: a client with memory, descriptors and vectors that ends
; as the letter says. It writes nothing.
end_child:
    xor ax, ax
    call dpmi_enter
    jnc .pm
    mov ax, 0x4c01
    int 0x21
.pm:
    CLR
    mov bx, 1
    mov ax, 0x0501
    int 0x31
    CLR
    mov bx, 0x100
    mov ax, 0x0100
    int 0x31
    CLR
    mov cx, 4
    mov ax, 0x0000
    int 0x31
    CLR
    mov bl, 0x1c
    mov cx, [sel_cs]
    mov dx, q_tick
    mov ax, 0x0205
    int 0x31
    CLR
    mov bl, 0x60
    mov cx, 0x1234
    mov dx, 0x5678
    mov ax, 0x0201
    int 0x31
    mov al, [sub_mode]
    cmp al, 'R'
    je .rm
    cmp al, 'S'
    je .raw
    cmp al, 'Z'
    je .zero
    cmp al, 'T'
    je .int20
    cmp al, 'F'
    je .fault
    cmp al, 'U'
    je .invalid
    mov ax, 0x4c11
    int 0x21
.rm:
    call rm_clear
    mov word [rm + RM_EAX], 0x4c12
    mov bl, 0x21
    call rm_int
    mov ax, 0x4c21
    int 0x21
.zero:
    mov ah, 0
    int 0x21
    mov ax, 0x4c22
    int 0x21
.fault:
    ; A selector that is not there, without a handler.
    mov ax, 0x0fff
    mov es, ax
    mov ax, 0x4c24
    int 0x21
.invalid:
    ; An invalid instruction, without a handler.
    ud2
    mov ax, 0x4c25
    int 0x21
.int20:
    int 0x20
    mov ax, 0x4c23
    int 0x21
.raw:
    CLR
    mov ax, 0x0306
    int 0x31
    mov [raw_pm], di
    mov [raw_pm + 2], si
    mov ax, [psp]
    mov cx, ax
    mov dx, ax
    mov si, ax
    mov bx, sp
    mov di, .raw_rm
    jmp far [raw_pm]
.raw_rm:
    mov ax, 0x4c13
    int 0x21
q_tick:
    cmp word [cs:bits32_cs], 0
    jne .wide
    iret
.wide:
    o32 iret

; The child of the EXEC of A and B.
exec_child:
    mov word [outp], buffer
    NAME n_c_tail
    mov al, [0x80]
    xor ah, ah
    call hex16c
    mov si, 0x81
    mov cl, [0x80]
    xor ch, ch
    jcxz .tail_done
.tail:
    lodsb
    call putc_safe
    loop .tail
.tail_done:
    call newline
    NAME n_c_fcb
    mov al, [0x5c]
    xor ah, ah
    call hex16c
    mov si, 0x5d
    mov cx, 11
.fcb1:
    lodsb
    call putc_safe
    loop .fcb1
    mov al, ','
    call putc
    mov si, 0x6d
    mov cx, 11
.fcb2:
    lodsb
    call putc_safe
    loop .fcb2
    call newline
    NAME n_c_env
    push ds
    mov ds, [0x2c]
    xor si, si
    mov cx, 24
.env:
    lodsb
    or al, al
    jz .env_done
    pop ds
    push ds
    call putc_safe
    push ax
    mov ax, [cs:0x2c]
    mov ds, ax
    pop ax
    loop .env
.env_done:
    pop ds
    call newline
    mov dx, child_file
    xor cx, cx
    mov ah, 0x3c
    int 0x21
    jc .end
    mov bx, ax
    mov dx, buffer
    mov cx, [outp]
    sub cx, buffer
    mov ah, 0x40
    int 0x21
    mov ah, 0x3e
    int 0x21
.end:
    mov ax, 0x4c5a
    int 0x21

; --------------------------------------------------------------- helpers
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
    xor ecx, ecx
    movzx edi, word [rm_ptr]
    mov ax, 0x0300
    int 0x31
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
    pushad
    push es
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
    call rm_clear
    mov ax, [fh]
    mov [rm + RM_EBX], ax
    mov word [rm + RM_EAX], 0x6800
    mov bl, 0x21
    call rm_int
.done:
    mov word [outp], buffer
    pop es
    popad
    ret

; CX bytes of AL at buf (ES = DS).
fill:
    push di
    push es
    push ds
    pop es
    mov di, buf
    rep stosb
    pop es
    pop di
    ret
; CX bytes at SI in hexadecimal.
dump:
    lodsb
    call hex8
    loop dump
    ret
; The text at SI up to its zero, at most 80 characters.
puts_safe:
    mov cx, 80
.next:
    lodsb
    or al, al
    jz .done
    call putc_safe
    loop .next
.done:
    ret
putc_safe:
    cmp al, ' '
    jb .dot
    cmp al, '~'
    jbe .put
.dot:
    mov al, '.'
.put:
    cmp al, ','
    jne .no_comma
    mov al, ';'
.no_comma:
    jmp putc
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
; "AX," or "!AX," when the carry is set.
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
    push ax
    mov al, ah
    call hex8
    pop ax
hex8:
    push ax
    push cx
    mov cx, 2
    mov ah, al
.digit:
    rol ah, 4
    mov al, ah
    and al, 15
    add al, '0'
    cmp al, '9'
    jbe .put
    add al, 'a' - '0' - 10
.put:
    call putc
    loop .digit
    pop cx
    pop ax
    ret

; ------------------------------------------------------------------- data
n_fail db 'fail', 0
n_block db 'block', 0
n_entry db 'pm_entry', 0
n_vm0 db 'vm0', 0
n_vm_alloc db 'vm_alloc', 0
n_vm1 db 'vm1', 0
n_vm2 db 'vm2', 0
n_vm_lock db 'vm_lock', 0
n_vm3 db 'vm3', 0
n_vm_unlock db 'vm_unlock', 0
n_vm_free db 'vm_free', 0
n_vm4 db 'vm4', 0
n_0401 db 'f0401', 0
n_0504 db 'f0504', 0
n_0505 db 'f0505', 0
n_0506 db 'f0506', 0
n_0508 db 'f0508', 0
n_050a db 'f050a', 0
n_050b db 'f050b', 0
n_0700 db 'f0700', 0
n_0d00 db 'f0d00', 0
n_0c00 db 'f0c00', 0
n_0e00 db 'f0e00', 0
n_000e db 'f000e', 0
n_0210 db 'f0210', 0
n_0801 db 'f0801', 0
n_4400 db 'i4400', 0
n_440d66 db 'i440d66', 0
n_440d60 db 'i440d60', 0
n_4402 db 'i4402', 0
n_440c db 'i440c', 0
n_3800 db 'd3800', 0
n_6501 db 'd6501', 0
n_6502 db 'd6502', 0
n_29 db 'd29', 0
n_34 db 'd34_52', 0
n_32 db 'd32', 0
n_60 db 'd60', 0
n_5e00 db 'd5e00', 0
n_r6501 db 'r6501', 0
n_ld71a0 db 'ld71a0', 0
n_ld7139 db 'ld7139', 0
n_ld716c db 'ld716c', 0
n_ld714e db 'ld714e', 0
n_ld7160 db 'ld7160', 0
n_ld7143 db 'ld7143', 0
n_ld7156 db 'ld7156', 0
ld_root db 'D:\', 0
ld_dir db 'D:\Long Folder Name', 0
ld_file db 'D:\Long Folder Name\A Long File Name.text', 0
ld_file2 db 'D:\Long Folder Name\Another Long Name.text', 0
ld_pattern db 'D:\Long Folder Name\*.text', 0
n_r65xx db 'r65xx', 0
n_r6601 db 'r6601', 0
n_r5e00 db 'r5e00', 0
n_r4408 db 'r4408', 0
n_r440d66 db 'r440d66', 0
n_r440d60 db 'r440d60', 0
n_r440d4860 db 'r440d4860', 0
n_r7303 db 'r7303', 0
n_r71a0 db 'r71a0', 0
n_r714e db 'r714e', 0
n_r3000 db 'r3000', 0
n_r3314 db 'r3314', 0
n_r3318 db 'r3318', 0
r_pattern db 'C:\*.*', 0
rh dw 0, 0, 0, 0
n_fcb db 'dfcb', 0
n_71a0 db 'l71a0', 0
n_7139 db 'l7139', 0
n_716c db 'l716c', 0
n_714e db 'l714e', 0
n_7160 db 'l7160', 0
n_7143 db 'l7143', 0
n_7147 db 'l7147', 0
n_71a7 db 'l71a7', 0
n_7156 db 'l7156', 0
n_exec db 'exec', 0
n_exec_child db 'exec_child.', 0
n_exec_env db 'exec_env', 0
n_exec_env_child db 'exec_env_child.', 0
n_exec32 db 'exec32', 0
n_exec_low db 'exec_low', 0
n_exec16w db 'exec16w', 0
n_exec16w_child db 'exec16w_child.', 0
n_exec_low_child db 'exec_low_child.', 0
n_exec32_low db 'exec32_low', 0
n_exec32_low_child db 'exec32_low_child.', 0
n_exec32_child db 'exec32_child.', 0
n_1a00 db 'v1a00', 0
n_1002 db 'v1002', 0
n_1009 db 'v1009', 0
n_1012 db 'v1012', 0
n_1017 db 'v1017', 0
n_1130 db 'v1130', 0
n_1b00 db 'v1b00', 0
n_1c00 db 'v1c00', 0
n_1301 db 'v1301', 0
n_4f00 db 'v4f00', 0
n_4f01 db 'v4f01', 0
n_33_0 db 'm0000', 0
n_33_24 db 'm0024', 0
n_33_9 db 'm0009', 0
n_33_c db 'm000c', 0
n_33_rm14 db 'm0014_rm', 0
n_33_14 db 'm0014', 0
n_33_16 db 'm0016', 0
n_33_18 db 'm0018', 0
n_mouse db 'mouse_events', 0
n_ems_dev db 'ems_dev', 0
n_ems_vec db 'ems_vector', 0
n_ems_40 db 'ems_40', 0
n_ems_41 db 'ems_41', 0
n_ems_42 db 'ems_42', 0
n_ems_46 db 'ems_46', 0
n_ems_4b db 'ems_4b', 0
n_ems_43 db 'ems_43', 0
n_ems_4d db 'ems_4d', 0
n_ems_4e db 'ems_4e03', 0
n_ems_4f db 'ems_4f', 0
n_ems_50 db 'ems_50', 0
n_ems_58 db 'ems_58', 0
n_ems_59 db 'ems_59', 0
n_ems_5b db 'ems_5b', 0
n_ems_5a db 'ems_5a', 0
n_ems_52 db 'ems_52', 0
n_ems_54 db 'ems_5402', 0
n_ems_57 db 'ems_57', 0
n_ems_5d db 'ems_5d_5c', 0
n_ems_de db 'ems_de00', 0
n_ems_45 db 'ems_45', 0
n_before db 'before', 0
n_exec_end db 'child', 0
n_after db 'after', 0
n_screen db 'screen', 0
n_parent_pm db 'parent_pm', 0
n_parent_0500 db 'parent_0500', 0
n_parent_lar db 'parent_lar', 0
n_c_tail db 'tail', 0
n_c_fcb db 'fcb', 0
n_c_env db 'env', 0
xdata_start:
emm_name db 'EMMXXXX0', 0
child_file db 'C:\XCHILD.OUT', 0
go_file db 'C:\MOUSEGO.TMP', 0
fcb_file db 'C:\FCBTEST.TMP', 0
root_text db 'C:\', 0
lfn_dir db 'C:\Long Folder Name', 0
lfn_file db 'C:\Long Folder Name\A Long File Name.text', 0
lfn_file2 db 'C:\Long Folder Name\Another Long Name.text', 0
lfn_pattern db 'C:\Long Folder Name\*.text', 0
true_text db 'C:\FOO\..\BAR.TXT', 0
parse_text db 'C:FOO.BAR', 0
hello_text db 'hello, EMS world', 0
write_text db 'QRS'
shared_name db 'NEO', 0
state_vectors db 0x1c, 0x21, 0x2f, 0x33, 0x60, 0
out_tmp db 'C:\DPMIAPI.TMP', 0, 0, 0, 0, 0
out_name db 'C:\DPMIAPI.OUT', 0, 0, 0, 0, 0
; 64-bit file time 1 January 2000 0:00 (01BF53EB256D4000h).
file_time dd 0x256d4000, 0x01bf53eb
palette db 0x00, 0x3a, 0x3b, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x00
dac db 0x11, 0x22, 0x33, 0x05, 0x06, 0x07
cursor_masks times 16 dw 0x3fff
             times 16 dw 0x4000
; The command tail and FCBs of the child: " C", a name in each FCB.
tail_text db 8, ' C X.Y Z', 13
fcb_a db 0, 'FIRST   ONE', 0, 0, 0, 0
fcb_b db 0, 'SECOND  TWO', 0, 0, 0, 0
fcb_template db 3, 'FCBTEST TMP'
             times 25 db 0
q_tail db 3, ' Q?', 13
align 2
; The EXEC parameter block: environment, tail, FCB 1, FCB 2.
pblock dw 0, tail_text, 0, fcb_a, 0, fcb_b, 0
pblock32 dw 0
         dd tail_text
         dw 0
         dd fcb_a
         dw 0
         dd fcb_b
         dw 0
self_path times 80 db 0
fcb times 40 db 0
find times 320 db 0
buf times 1040 db 0
xdata_end:
pblock_rm dw 0, 0, 0, 0, 0, 0, 0
pblock_low dw 0, tail_text, 0, fcb_a, 0, fcb_b, 0
pblock32_low dw 0
             dd tail_text
             dw 0
             dd fcb_a
             dw 0
             dd fcb_b
             dw 0
rm_ptr dw rm
data_sel dw 0
bits32_cs dw 0
text_sel dw 0
psp dw 0
mode db 0
sub_mode db 0
pm db 0
align 2
fh dw 0
outp dw 0
entry dd 0
raw_pm dd 0
return_ip dw 0
bits32 dw 0
sel_cs dw 0
sel_ds dw 0
sel_ss dw 0
sel_es dw 0
sel_env dw 0
saved_sp dw 0
saved_ax dw 0
xsel dw 0
csel2 dw 0
xo dd 0
x_linear dd 0
fn dw 0
copro_value dw 0
copro_list dw 3, 0, 1, 0xffff
l0501 dd 0
vm_linear dd 0
vm_handle dd 0
vm_sel dw 0
h0504 dd 0
l0504 dd 0
h0501 dd 0
emm_handle dw 0
lfn_handle dw 0
lfn_find dw 0
child_prefix dw 0
child_handle dw 0
mouse_size dw 0
m_count dw 0
m_until dd 0
m_regs times 13 dw 0
ems_h dw 0
ems_frame dw 0
ems_list dw 0, 0
ems_map dw 0, 0, 0, 0
ems_move times 18 db 0
info times 48 db 0
rm times 0x32 db 0
buffer times 4096 db 0
buffer_end:
