; SPDX-License-Identifier: GPL-2.0-or-later
; What DOS, the BIOS clock, MSCDEX and the DPMI host answer a 16-bit Windows
; program in protected mode (tools/test_dos_interrupts_win16_host.py): every
; documented INT 21h function a Windows 98 program can call there, INT 1Ah,
; INT 2Fh (MSCDEX and the installation checks), INT 31h, and the vectors of
; protected mode a program sets with INT 21h 25h and DPMI 0205h.
;
; Each case loads the registers, raises the interrupt and writes one line:
; its name, the registers its mask names and, for some, bytes of a buffer or
; of the far pointer it answered (hex, or text after ':t'). A few lines are
; worked out here ("same=", "near="), where the answer depends on the clock
; or the session. The order goes from the harmless to the cases that change
; something of the machine (dates, labels, a program started), each put
; back where it can be.
;
; Every line goes to C:\INTS16.TXT and, when C:\INTS16.COM exists (Windows 98
; SE under QEMU), to COM1; the last is MEASURE_DONE there. The work folder is
; C:\I16, which the program makes.
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:
section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack

; KERNEL 1, USER 2
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro

; The masks of the registers a line shows.
%define M_AX 1
%define M_BX 2
%define M_CX 4
%define M_DX 8
%define M_SI 10h
%define M_DI 20h
%define M_ES 40h
%define M_DS 80h
%define M_CF 100h
%define M_ZF 200h
%define M_ACF (M_AX | M_CF)
; The dump: 1 the data segment at the offset, 2 ES:BX, 3 DS:BX, 4 ES:DI,
; 5 DS:SI, 6 DS:DX as the call left them (plus the offset); 80h as text.
%define K_DATA 1
%define K_ESBX 2
%define K_DSBX 3
%define K_ESDI 4
%define K_DSSI 5
%define K_DSDX 6
%define K_TEXT 80h

; T name, vector, ax, bx, cx, dx, si, di, mask [, dump kind, length, offset]
; ES and DS are the data segment unless [c_es] or [c_ds] says otherwise.
%macro T 9-12 0, 0, 0
[section data]
%%n:    db %1, 0
__SECT__
        mov word [c_name], %%n
        call skipped
        jc %%skip
        mov word [c_mask], %9
        mov word [c_dk], %10
        mov word [c_dn], %11
        mov word [c_do], %12
        mov ax, %3
        mov bx, %4
        mov cx, %5
        mov dx, %6
        mov si, %7
        mov di, %8
        mov es, [c_es]
        mov ds, [c_ds]
        int %2
        call report
%%skip:
%endmacro

; D name, offset, length [, kind]: bytes of the data segment without a call.
%macro D 3-4 K_DATA
[section data]
%%n:    db %1, 0
__SECT__
        mov word [c_name], %%n
        call skipped
        jc %%skip
        mov word [c_mask], 0
        mov word [c_dk], %4
        mov word [c_dn], %3
        mov word [c_do], %2
        call report
%%skip:
%endmacro

; SECTION name / END_SECTION: the code between is left out when the
; section's name is skipped (C:\INTS16.SKP), raw calls and lines alike.
%macro SECTION 1
[section data]
%%n:    db 'S_', %str(%1), 0
__SECT__
        mov word [c_name], %%n
        call skipped
        jnc %%run
        jmp section_%1_end
%%run:
%endmacro
%macro END_SECTION 1
section_%1_end:
%endmacro

; V name, value: a line "name=XXXX".
%macro V 2
[section data]
%%n:    db %1, 0
__SECT__
        mov ax, %2
        mov [v_value], ax
        mov word [c_name], %%n
        call report_value
%endmacro

; FILL offset, length, byte
%macro FILL 3
        push di
        push cx
        mov di, %1
        mov cx, %2
        mov al, %3
        push ds
        pop es
        rep stosb
        pop cx
        pop di
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        mov [c_es], ds
        mov [c_ds], ds
        cld
        push ds
        push word s_out
        push word 0
        API 1, 83                       ; _lcreat
        mov [file], ax
        mov word [com], -1
        push ds
        push word s_comflag
        push word 0
        API 1, 85                       ; _lopen(C:\INTS16.COM) when measuring
        cmp ax, -1
        je .nocom
        push ax
        API 1, 81                       ; _lclose
        push ds
        push word comname
        push word 1                     ; OF_WRITE
        API 1, 85                       ; _lopen
        mov [com], ax
        mov byte [serial], 1
        cmp ax, -1
        jne .nocom
        mov byte [serial], 0
        push ds                         ; no serial port: NUL in its place,
        push word s_nul                 ; so that the files have the
        push word 1                     ; handles they have under QEMU
        API 1, 85
        mov [com], ax
.nocom: push ds
        push word s_skipfile
        push word 0
        API 1, 85                       ; _lopen(C:\INTS16.SKP): cases left out
        cmp ax, -1
        je .noskip
        mov si, ax
        push si
        push ds
        push word skip_list
        push word 510
        API 1, 82                       ; _lread
        push si
        API 1, 81                       ; _lclose
.noskip:
        mov si, s_start
        call put_text

; ---------------------------------------------------------- DOS's answers
        T 'v3000', 21h, 3000h, 0, 0, 0, 0, 0, M_AX | M_BX | M_CX
        T 'v3001', 21h, 3001h, 0, 0, 0, 0, 0, M_AX | M_BX | M_CX
        T 'v3306', 21h, 3306h, 0, 0, 0, 0, 0, M_AX | M_BX | M_DX | M_CF
        T 'v3300', 21h, 3300h, 0, 0, 0ffffh, 0, 0, M_AX | M_DX
        T 'v3302', 21h, 3302h, 0, 0, 0, 0, 0, M_AX | M_DX
        T 'v3305', 21h, 3305h, 0, 0, 0, 0, 0, M_AX | M_DX
        T 'v33ff', 21h, 33ffh, 0, 0, 0, 0, 0, M_AX | M_DX | M_CF
        T 'v3700', 21h, 3700h, 0, 0, 0, 0, 0, M_AX | M_DX
        T 'v3701', 21h, 3701h, 0, 0, '/', 0, 0, M_AX | M_DX
        T 'v3702', 21h, 3702h, 0, 0, 0, 0, 0, M_AX | M_DX
        T 'v5400', 21h, 5400h, 0, 0, 0, 0, 0, M_AX
        T 'v2e01', 21h, 2e01h, 0, 0, 0, 0, 0, M_AX
        T 'v5400b', 21h, 5400h, 0, 0, 0, 0, 0, M_AX
        T 'v2e00', 21h, 2e00h, 0, 0, 0, 0, 0, M_AX
        T 'v18', 21h, 1800h, 0, 0, 0, 0, 0, M_ACF
        T 'v1d', 21h, 1d00h, 0, 0, 0, 0, 0, M_ACF
        T 'v1e', 21h, 1e00h, 0, 0, 0, 0, 0, M_ACF
        T 'v20', 21h, 2000h, 0, 0, 0, 0, 0, M_ACF
        T 'v61', 21h, 6100h, 0, 0, 0, 0, 0, M_ACF
        T 'v6b', 21h, 6b00h, 0, 0, 0, 0, 0, M_ACF
        T 'v6d', 21h, 6d00h, 0, 0, 0, 0, 0, M_ACF
        T 'v6e', 21h, 6e00h, 0, 0, 0, 0, 0, M_ACF
        T 'v6f', 21h, 6f00h, 0, 0, 0, 0, 0, M_ACF
        T 'v7000', 21h, 7000h, 0, 0, 0, 0, 0, M_ACF
        T 'v72', 21h, 7200h, 0, 0, 0, 0, 0, M_ACF
        T 'v74', 21h, 7400h, 0, 0, 0, 0, 0, M_ACF
        T 'v7f', 21h, 7f00h, 0, 0, 0, 0, 0, M_ACF
        T 'v80', 21h, 8000h, 0, 0, 0, 0, 0, M_ACF
        T 'vea00', 21h, 0ea00h, 0, 0, 0, 0, 0, M_ACF | M_BX
        T 'vff', 21h, 0ff00h, 0, 0, 0, 0, 0, M_ACF
        T 'v19', 21h, 1900h, 0, 0, 0, 0, 0, M_AX
        T 'v0e', 21h, 0e00h, 0, 0, 2, 0, 0, M_AX
        T 'v0ez', 21h, 0e00h, 0, 0, 25, 0, 0, M_AX
        T 'v19b', 21h, 1900h, 0, 0, 0, 0, 0, M_AX
        T 'v34', 21h, 3400h, 0ffffh, 0, 0, 0, 0, M_BX | M_CF, K_ESBX, 1
        T 'v52', 21h, 5200h, 0ffffh, 0, 0, 0, 0, M_BX | M_CF, K_ESBX, 1, 21h
        T 'v6300', 21h, 6300h, 0, 0, 0, 0ffffh, 0, M_AX | M_SI | M_CF, K_DSSI, 4
        T 'v6301', 21h, 6301h, 0, 0, 0, 0, 0, M_ACF
        T 'v6302', 21h, 6302h, 0, 0, 0, 0, 0, M_ACF | M_DX
        T 'v6601', 21h, 6601h, 0, 0, 0, 0, 0, M_ACF | M_BX | M_DX
        T 'v6602', 21h, 6602h, 437, 0, 437, 0, 0, M_ACF
        T 'v6602x', 21h, 6602h, 850, 0, 437, 0, 0, M_ACF
        FILL buf, 64, 0cch
        T 'v3800', 21h, 3800h, 0, 0, buf, 0, 0, M_ACF | M_BX, K_DATA, 34, buf
        T 'v3801', 21h, 3801h, 0, 0, 0ffffh, 0, 0, M_ACF | M_BX
        FILL buf, 64, 0cch
        T 'v6501', 21h, 6501h, 0ffffh, 41, 0ffffh, 0, buf, M_ACF | M_CX, K_DATA, 12, buf
        FILL buf, 64, 0cch
        T 'v6501s', 21h, 6501h, 0ffffh, 8, 0ffffh, 0, buf, M_ACF | M_CX, K_DATA, 10, buf
        FILL buf, 64, 0cch
        T 'v6502', 21h, 6502h, 0ffffh, 5, 0ffffh, 0, buf, M_ACF | M_CX, K_DATA, 1, buf
        FILL buf, 64, 0cch
        T 'v6503', 21h, 6503h, 0ffffh, 5, 0ffffh, 0, buf, M_ACF | M_CX, K_DATA, 1, buf
        FILL buf, 64, 0cch
        T 'v6504', 21h, 6504h, 0ffffh, 5, 0ffffh, 0, buf, M_ACF | M_CX, K_DATA, 1, buf
        FILL buf, 64, 0cch
        T 'v6505', 21h, 6505h, 0ffffh, 5, 0ffffh, 0, buf, M_ACF | M_CX, K_DATA, 1, buf
        FILL buf, 64, 0cch
        T 'v6506', 21h, 6506h, 0ffffh, 5, 0ffffh, 0, buf, M_ACF | M_CX, K_DATA, 1, buf
        FILL buf, 64, 0cch
        T 'v6507', 21h, 6507h, 0ffffh, 5, 0ffffh, 0, buf, M_ACF | M_CX, K_DATA, 1, buf
        FILL buf, 64, 0cch
        T 'v6502s', 21h, 6502h, 0ffffh, 4, 0ffffh, 0, buf, M_ACF | M_CX, K_DATA, 1, buf
        T 'v6501c', 21h, 6501h, 0ffffh, 41, 49, 0, buf, M_ACF | M_CX
        T 'v6520', 21h, 6520h, 0, 0, 'a', 0, 0, M_ACF | M_DX
        T 'v6520u', 21h, 6520h, 0, 0, 84h, 0, 0, M_ACF | M_DX
        T 'v6521', 21h, 6521h, 0, 4, s_upper, 0, 0, M_ACF | M_CX, K_DATA, 5, s_upper
        T 'v6522', 21h, 6522h, 0, 0, s_upper2, 0, 0, M_ACF, K_DATA, 6, s_upper2
        T 'v6523y', 21h, 6523h, 0, 0, 'Y', 0, 0, M_ACF
        T 'v6523n', 21h, 6523h, 0, 0, 'n', 0, 0, M_ACF
        T 'v6523x', 21h, 6523h, 0, 0, 'x', 0, 0, M_ACF
        T 'v65a0', 21h, 65a0h, 0, 0, 'a', 0, 0, M_ACF | M_DX
        T 'v65a1', 21h, 65a1h, 0, 4, s_upper3, 0, 0, M_ACF, K_DATA, 5, s_upper3
        T 'v65a2', 21h, 65a2h, 0, 0, s_upper4, 0, 0, M_ACF, K_DATA, 6, s_upper4
        T 'v65ff', 21h, 65ffh, 0, 0, 0, 0, buf, M_ACF
        T 'v5800', 21h, 5800h, 0, 0, 0, 0, 0, M_ACF
        T 'v5801', 21h, 5801h, 0, 0, 0, 0, 0, M_ACF
        T 'v5801x', 21h, 5801h, 7, 0, 0, 0, 0, M_ACF
        T 'v5802', 21h, 5802h, 0, 0, 0, 0, 0, M_ACF
        T 'v5803a', 21h, 5803h, 0, 0, 0, 0, 0, M_ACF
        T 'v5803b', 21h, 5803h, 1, 0, 0, 0, 0, M_ACF
        T 'v5803c', 21h, 5803h, 0, 0, 0, 0, 0, M_ACF
        T 'v5804', 21h, 5804h, 0, 0, 0, 0, 0, M_ACF
        FILL buf, 64, 0cch
        T 'v5e00', 21h, 5e00h, 0, 0, buf, 0, 0, M_ACF | M_CX, K_DATA | K_TEXT, 16, buf
        T 'v5f00', 21h, 5f00h, 3, 0, 0, 0, 0, M_ACF | M_BX
        T 'v5f00d', 21h, 5f00h, 4, 0, 0, 0, 0, M_ACF | M_BX
        T 'v5f02', 21h, 5f02h, 0, 0, 0, buf, buf + 32, M_ACF
        T 'v5f05', 21h, 5f05h, 0, 0, 0, buf, buf + 32, M_ACF
        T 'v5f07', 21h, 5f07h, 0, 0, 2, 0, 0, M_ACF
        T 'v5f30', 21h, 5f30h, 0, 0, 0, 0, 0, M_ACF
        T 'v4400', 21h, 4400h, 1, 0, 0, 0, 0, M_ACF | M_DX
        T 'v4400p', 21h, 4400h, 4, 0, 0, 0, 0, M_ACF | M_DX
        T 'v4400x', 21h, 4400h, 99, 0, 0, 0, 0, M_ACF
        T 'v0b', 21h, 0b00h, 0, 0, 0, 0, 0, M_AX
        T 'v06', 21h, 0600h, 0, 0, 0ffh, 0, 0, M_AX | M_ZF
        T 'v40c', 21h, 4000h, 1, 0, buf, 0, 0, M_ACF
        ; Set the extended error and read it back.
        mov word [dpl], 0005h
        mov word [dpl + 2], 1111h
        mov word [dpl + 4], 2222h
        mov word [dpl + 6], 3333h
        T 'v5d0a', 21h, 5d0ah, 0, 0, dpl, 0, 0, M_ACF
        T 'v59', 21h, 5900h, 0, 0, 0, 0, 0, M_AX | M_BX | M_CX

; ----------------------------------------------------------------- disks
        T 'v1b', 21h, 1b00h, 0, 0, 0, 0, 0, M_AX | M_CX, K_DSBX, 1
        T 'v1c3', 21h, 1c00h, 0, 0, 3, 0, 0, M_AX | M_CX, K_DSBX, 1
        T 'v1cz', 21h, 1c00h, 0, 0, 26, 0, 0, M_AX
        T 'v1f', 21h, 1f00h, 0, 0, 0, 0, 0, M_AX, K_DSBX, 2
        T 'v32c', 21h, 3200h, 0, 0, 3, 0, 0, M_AX, K_DSBX, 2
        T 'v32z', 21h, 3200h, 0, 0, 26, 0, 0, M_AX
        T 'v36c', 21h, 3600h, 0, 0, 3, 0, 0, M_AX | M_CX
        T 'v36z', 21h, 3600h, 0, 0, 26, 0, 0, M_AX
        FILL buf, 64, 0cch
        T 'v7302', 21h, 7302h, 0, 3fh, 3, 0, buf, M_ACF, K_DATA, 4, buf
        FILL buf, 64, 0cch
        T 'v7302s', 21h, 7302h, 0, 10h, 3, 0, buf, M_ACF, K_DATA, 4, buf
        T 'v7302z', 21h, 7302h, 0, 3fh, 26, 0, buf, M_ACF
        T 'v7300', 21h, 7300h, 0, 0, 3, 0, 0, M_ACF | M_CX
        T 'v7303z', 21h, 7303h, 0, 44, s_rootz, 0, buf, M_ACF
        FILL buf, 64, 0cch
        T 'v7303c', 21h, 7303h, 0, 44, s_rootc, 0, buf, M_ACF, K_DATA, 4, buf
        ; 7305h, absolute sectors: sector 0 of Z: and of C:.
        mov word [packet], 0
        mov word [packet + 2], 0
        mov word [packet + 4], 1
        mov word [packet + 6], buf
        mov [packet + 8], ds
        T 'v7305z', 21h, 7305h, packet, 0ffffh, 26, 0, 0, M_ACF
        FILL buf, 64, 0cch
        T 'v7305c', 21h, 7305h, packet, 0ffffh, 3, 0, 0, M_ACF, K_DATA | K_TEXT, 8, buf + 3
        FILL buf, 64, 0cch
        mov byte [buf], 0
        T 'v440d66', 21h, 440dh, 3, 0866h, buf, 0, 0, M_ACF, K_DATA | K_TEXT, 8, buf + 11h
        D 'v440d66l', buf + 6, 11, K_DATA | K_TEXT
        FILL buf, 64, 0cch
        mov byte [buf], 0
        T 'v440d60', 21h, 440dh, 3, 0860h, buf, 0, 0, M_ACF, K_DATA, 8, buf
        FILL buf, 64, 0cch
        mov byte [buf], 0
        T 'v440d6f', 21h, 440dh, 3, 086fh, buf, 0, 0, M_ACF, K_DATA, 4, buf
        T 'v440d71', 21h, 440dh, 3, 0871h, s_wini, 0, 0, M_ACF | M_DX
        T 'v440d40z', 21h, 440dh, 26, 0866h, buf, 0, 0, M_ACF
        T 'v4404', 21h, 4404h, 3, 4, buf, 0, 0, M_ACF
        T 'v4408', 21h, 4408h, 3, 0, 0, 0, 0, M_ACF
        T 'v4408z', 21h, 4408h, 26, 0, 0, 0, 0, M_ACF
        T 'v4409', 21h, 4409h, 3, 0, 0, 0, 0, M_ACF | M_DX
        T 'v440e', 21h, 440eh, 3, 0, 0, 0, 0, M_ACF
        T 'v440f', 21h, 440fh, 3, 0, 0, 0, 0, M_ACF
        T 'v440fz', 21h, 440fh, 26, 0, 0, 0, 0, M_ACF
        T 'v4411', 21h, 4411h, 3, 0866h, 0, 0, 0, M_ACF
        T 'v4412', 21h, 4412h, 3, 0, 0, 0, 0, M_ACF
        FILL buf, 64, 0cch
        T 'v6900', 21h, 6900h, 3, 0, buf, 0, 0, M_ACF, K_DATA | K_TEXT, 8, buf + 11h
        D 'v6900l', buf + 6, 11, K_DATA | K_TEXT
        D 'v6900w', buf, 2
        T 'v6900z', 21h, 6900h, 26, 0, buf, 0, 0, M_ACF
        FILL buf, 64, 0cch
        T 'v71a0', 21h, 71a0h, 0, 32, s_rootc, 0, buf, M_ACF | M_BX | M_CX | M_DX, K_DATA | K_TEXT, 8, buf
        T 'v71a0z', 21h, 71a0h, 0, 32, s_rootz, 0, buf, M_ACF
        T 'v710d', 21h, 710dh, 0, 0, 3, 0, 0, M_ACF
        FILL buf, 64, 0cch
        T 'v71aa', 21h, 71aah, 0203h, 0, buf, 0, 0, M_ACF, K_DATA | K_TEXT, 8, buf

; ------------------------------------------------------ folders and names
        T 'v39', 21h, 3900h, 0, 0, s_dir, 0, 0, M_ACF
        T 'v39b', 21h, 3900h, 0, 0, s_dir, 0, 0, M_ACF
        T 'v3b', 21h, 3b00h, 0, 0, s_dir, 0, 0, M_ACF
        FILL buf, 64, 0cch
        T 'v47', 21h, 4700h, 0, 0, 0, buf, 0, M_ACF, K_DATA | K_TEXT, 16, buf
        FILL buf, 128, 0
        T 'v60a', 21h, 6000h, 0, 0, 0, s_rel, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v60b', 21h, 6000h, 0, 0, 0, s_dots, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v60c', 21h, 6000h, 0, 0, 0, s_slash, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v60d', 21h, 6000h, 0, 0, 0, s_zx, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v60e', 21h, 6000h, 0, 0, 0, s_con, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v60f', 21h, 6000h, 0, 0, 0, s_wild, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v60g', 21h, 6000h, 0, 0, 0, s_trunc, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v60h', 21h, 6000h, 0, 0, 0, s_empty, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v60i', 21h, 6000h, 0, 0, 0, s_nodir, buf, M_ACF, K_DATA | K_TEXT, 64, buf
; ----------------------------------------------------------------- files
        T 'v3c', 21h, 3c00h, 0, 0, s_a, 0, 0, M_ACF
        mov ax, [r_ax]
        mov [h1], ax
        T 'v4400f', 21h, 4400h, word [h1], 0, 0, 0, 0, M_ACF | M_DX
        T 'v40', 21h, 4000h, word [h1], 10, s_ten, 0, 0, M_ACF
        T 'v4400g', 21h, 4400h, word [h1], 0, 0, 0, 0, M_ACF | M_DX
        T 'v4406', 21h, 4406h, word [h1], 0, 0, 0, 0, M_ACF
        T 'v4407', 21h, 4407h, word [h1], 0, 0, 0, 0, M_ACF
        T 'v440a', 21h, 440ah, word [h1], 0, 0, 0, 0, M_ACF | M_DX
        T 'v440b', 21h, 440bh, 0, 1, 3, 0, 0, M_ACF
        T 'v440c', 21h, 440ch, word [h1], 0345h, buf, 0, 0, M_ACF
        T 'v4410', 21h, 4410h, word [h1], 0345h, 0, 0, 0, M_ACF
        T 'v4401a', 21h, 4401h, word [h1], 0, 0, 0, 0, M_ACF | M_DX
        T 'v4401b', 21h, 4401h, word [h1], 0, 0100h, 0, 0, M_ACF | M_DX
        T 'v4401c', 21h, 4401h, word [h1], 0, 0020h, 0, 0, M_ACF | M_DX
        T 'v4400h', 21h, 4400h, word [h1], 0, 0, 0, 0, M_ACF | M_DX
        T 'v45', 21h, 4500h, word [h1], 0, 0, 0, 0, M_ACF
        mov ax, [r_ax]
        mov [h2], ax
        T 'v4201', 21h, 4201h, word [h2], 0, 0, 0, 0, M_ACF | M_DX
        T 'v46', 21h, 4600h, word [h1], 20, 0, 0, 0, M_ACF
        T 'v4201b', 21h, 4201h, 20, 0, 0, 0, 0, M_ACF | M_DX
        T 'v4202', 21h, 4202h, word [h1], 0, 0, 0, 0, M_ACF | M_DX
        T 'v4200n', 21h, 4201h, word [h1], 0ffffh, 0fff0h, 0, 0, M_ACF | M_DX
        T 'v4203', 21h, 4203h, word [h1], 0, 0, 0, 0, M_ACF | M_DX
        T 'v3e2', 21h, 3e00h, 20, 0, 0, 0, 0, M_ACF
        T 'v3e3', 21h, 3e00h, word [h2], 0, 0, 0, 0, M_ACF
        T 'v3e4', 21h, 3e00h, word [h2], 0, 0, 0, 0, M_ACF
        T 'v46x', 21h, 4600h, 99, 21, 0, 0, 0, M_ACF
        T 'v45x', 21h, 4500h, 99, 0, 0, 0, 0, M_ACF
        T 'v5705', 21h, 5705h, word [h1], 0, 2822h, 0, 0, M_ACF
        T 'v5704', 21h, 5704h, word [h1], 0, 0, 0, 0, M_ACF | M_CX | M_DX
        T 'v5707', 21h, 5707h, word [h1], 645ch, 279fh, 50, 0, M_ACF
        T 'v5706', 21h, 5706h, word [h1], 0, 0, 0, 0, M_ACF | M_CX | M_DX | M_SI
        T 'v5701', 21h, 5701h, word [h1], 5000h, 2821h, 0, 0, M_ACF
        T 'v5700', 21h, 5700h, word [h1], 0, 0, 0, 0, M_ACF | M_CX | M_DX
        T 'v5702', 21h, 5702h, word [h1], 0, 0, 0, buf, M_ACF
        T 'v5703', 21h, 5703h, word [h1], 0, 0, 0, buf, M_ACF
        T 'v5708', 21h, 5708h, word [h1], 0, 0, 0, 0, M_ACF
        T 'v5704x', 21h, 5704h, 99, 0, 0, 0, 0, M_ACF
        T 'v67', 21h, 6700h, 40, 0, 0, 0, 0, M_ACF
        T 'v68', 21h, 6800h, word [h1], 0, 0, 0, 0, M_ACF
        T 'v3e1', 21h, 3e00h, word [h1], 0, 0, 0, 0, M_ACF
        T 'v6c1', 21h, 6c00h, 0002h, 0, 0001h, s_a, 0, M_ACF | M_CX
        call close_ax
        T 'v6c2', 21h, 6c00h, 0002h, 0, 0010h, s_b, 0, M_ACF | M_CX
        call close_ax
        T 'v6c3', 21h, 6c00h, 0002h, 0, 0012h, s_a, 0, M_ACF | M_CX
        call close_ax
        T 'v6c4', 21h, 6c00h, 0002h, 0, 0001h, s_nope, 0, M_ACF | M_CX
        T 'v6c5', 21h, 6c00h, 0002h, 0, 0010h, s_a, 0, M_ACF | M_CX
        T 'v6c6', 21h, 6c00h, 0042h, 0, 0001h, s_a, 0, M_ACF | M_CX
        call close_ax
        T 'v6c7', 21h, 6c00h, 0002h, 0, 0000h, s_a, 0, M_ACF | M_CX
        T 'v6c8', 21h, 6c00h, 0002h, 0, 0011h, s_b, 0, M_ACF | M_CX
        call close_ax
        T 'v6c9', 21h, 6c00h, 0007h, 0, 0001h, s_a, 0, M_ACF | M_CX
        T 'v716c', 21h, 716ch, 0002h, 0, 0012h, s_long, 0, M_ACF | M_CX
        mov ax, [r_ax]
        mov [h1], ax
        T 'v40l', 21h, 4000h, word [h1], 5, s_ten, 0, 0, M_ACF
        FILL buf, 64, 0cch
        T 'v71a6', 21h, 71a6h, word [h1], 0, buf, 0, 0, M_ACF, K_DATA, 4, buf
        D 'v71a6s', buf + 24h, 8
        D 'v71a6n', buf + 2ch, 4
        T 'v71a6x', 21h, 71a6h, 99, 0, buf, 0, 0, M_ACF
        T 'v3e5', 21h, 3e00h, word [h1], 0, 0, 0, 0, M_ACF
        T 'v7143_0', 21h, 7143h, 0, 0, s_long, 0, 0, M_ACF | M_CX
        T 'v7143_2', 21h, 7143h, 2, 0, s_long, 0, 0, M_ACF | M_DX
        T 'v7143_3', 21h, 7143h, 3, 5000h, s_long, 0, 2821h, M_ACF
        T 'v7143_4', 21h, 7143h, 4, 0, s_long, 0, 0, M_ACF | M_CX | M_DI
        T 'v7143_5', 21h, 7143h, 5, 0, s_long, 0, 2822h, M_ACF
        T 'v7143_6', 21h, 7143h, 6, 0, s_long, 0, 0, M_ACF | M_CX | M_DI
        T 'v7143_7', 21h, 7143h, 7, 645ch, s_long, 50, 279fh, M_ACF
        T 'v7143_8', 21h, 7143h, 8, 0, s_long, 0, 0, M_ACF | M_CX | M_DI | M_SI
        T 'v7143_9', 21h, 7143h, 9, 0, s_long, 0, 0, M_ACF
        T 'v7143_1', 21h, 7143h, 1, 20h, s_long, 0, 0, M_ACF
        T 'v7143_n', 21h, 7143h, 0, 0, s_nope, 0, 0, M_ACF
        FILL buf, 400, 0cch
        T 'v714e', 21h, 714eh, 0, 0037h, s_longpat, 1, buf, M_ACF | M_CX, K_DATA | K_TEXT, 24, buf + 2ch
        mov ax, [r_ax]
        mov [find], ax
        D 'v714e_s', buf + 130h, 14, K_DATA | K_TEXT
        D 'v714e_a', buf, 4
        D 'v714e_z', buf + 1ch, 8
        T 'v714f', 21h, 714fh, word [find], 0, 0, 1, buf, M_ACF
        T 'v71a1', 21h, 71a1h, word [find], 0, 0, 0, 0, M_ACF
        T 'v71a1b', 21h, 71a1h, word [find], 0, 0, 0, 0, M_ACF
        T 'v714ez', 21h, 714eh, 0, 0037h, s_nonepat, 1, buf, M_ACF
        FILL buf, 400, 0cch
        T 'v714e0', 21h, 714eh, 0, 0037h, s_longpat, 0, buf, M_ACF, K_DATA, 4, buf
        D 'v714e0t', buf + 14h, 8
        mov ax, [r_ax]                  ; the line of the dump's, no handle:
        mov [find], ax                  ; 71A1h answers 6 (as measured)
        T 'v71a1c', 21h, 71a1h, word [find], 0, 0, 0, 0, M_ACF
        T 'v1a', 21h, 1a00h, 0, 0, dta, 0, 0, M_AX
        FILL dta, 64, 0cch
        T 'v4e', 21h, 4e00h, 0, 0, s_apat, 0, 0, M_ACF, K_DATA | K_TEXT, 13, dta + 1eh
        D 'v4e_a', dta + 15h, 1
        D 'v4e_s', dta + 1ah, 4
        T 'v4f', 21h, 4f00h, 0, 0, 0, 0, 0, M_ACF
        FILL buf, 128, 0
        T 'v60l', 21h, 6000h, 0, 0, 0, s_long, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v7160_0', 21h, 7160h, 0, 0, 0, s_long, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v7160_1', 21h, 7160h, 0, 1, 0, s_long, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v7160_2', 21h, 7160h, 0, 2, 0, s_shortl, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v7160_1n', 21h, 7160h, 0, 1, 0, s_nope, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v7160_2n', 21h, 7160h, 0, 2, 0, s_nope, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v7160_0r', 21h, 7160h, 0, 0, 0, s_rell, buf, M_ACF, K_DATA | K_TEXT, 64, buf
        FILL buf, 128, 0
        T 'v7160_3', 21h, 7160h, 0, 3, 0, s_long, buf, M_ACF
        FILL buf, 64, 0cch
        T 'v71a8a', 21h, 71a8h, 0, 0, 0000h, s_leaf, buf, M_ACF, K_DATA | K_TEXT, 11, buf
        FILL buf, 64, 0cch
        T 'v71a8b', 21h, 71a8h, 0, 0, 0100h, s_leaf, buf, M_ACF, K_DATA | K_TEXT, 13, buf
        FILL buf, 64, 0cch
        T 'v71a8c', 21h, 71a8h, 0, 0, 0100h, s_leaf2, buf, M_ACF, K_DATA | K_TEXT, 13, buf
        mov word [ftime], 4000h
        mov word [ftime + 2], 0d1bah
        mov word [ftime + 4], 0ff53h
        mov word [ftime + 6], 01bfh       ; 1 January 2000 0:00 UTC
        T 'v71a7_0', 21h, 71a7h, 0, 0, 0, ftime, 0, M_ACF | M_BX | M_CX | M_DX
        FILL buf, 16, 0cch
        T 'v71a7_1', 21h, 71a7h, 1, 0, 2821h, 0, buf, M_ACF, K_DATA, 8, buf
        T 'v71a7_2', 21h, 71a7h, 2, 0, 2821h, 0, buf, M_ACF
        T 'v71a9', 21h, 71a9h, 0002h, 0, 0001h, s_a, 0, M_ACF | M_CX
        call close_ax
        T 'v7156', 21h, 7156h, 0, 0, s_long, 0, s_long2, M_ACF
        T 'v7156b', 21h, 7156h, 0, 0, s_long, 0, s_long2, M_ACF
        T 'v7141', 21h, 7141h, 0, 0, s_long2, 0, 0, M_ACF
        T 'v7141b', 21h, 7141h, 0, 0, s_long2, 0, 0, M_ACF
        T 'v7141w', 21h, 7141h, 0, 0, s_zzz, 1, 0, M_ACF
        T 'v7139', 21h, 7139h, 0, 0, s_ldir, 0, 0, M_ACF
        T 'v713b', 21h, 713bh, 0, 0, s_ldir, 0, 0, M_ACF
        FILL buf, 128, 0cch
        T 'v7147', 21h, 7147h, 0, 0, 0, buf, 0, M_ACF, K_DATA | K_TEXT, 32, buf
        FILL buf, 128, 0cch
        T 'v4747', 21h, 4700h, 0, 0, 0, buf, 0, M_ACF, K_DATA | K_TEXT, 32, buf
        T 'v713b2', 21h, 713bh, 0, 0, s_dir, 0, 0, M_ACF
        T 'v713a', 21h, 713ah, 0, 0, s_ldir, 0, 0, M_ACF
        T 'v713ab', 21h, 713ah, 0, 0, s_ldir, 0, 0, M_ACF
        T 'v71ff', 21h, 71ffh, 0, 0, 0, 0, 0, M_ACF

; ------------------------------------------------------------------ 29h
        ; 29h: parse a name into an FCB.
%macro PARSE 3
        FILL fcb, 44, 0cch
        T %1, 21h, 2900h | %2, 0, 0, 0, %3, fcb, M_AX, K_DATA, 12, fcb
        PARSED %1, %3
%endmacro
; PARSED name, text: "name.si=" with how far 29h moved SI into the text.
%macro PARSED 2
[section data]
%%n:    db %1, '.si', 0
__SECT__
        mov word [c_name], %%n
        call skipped
        jc %%skip
        mov ax, [r_si]
        sub ax, %2
        mov [v_value], ax
        call report_value
%%skip:
%endmacro
        PARSE 'v29a', 1, s_p1
        PARSE 'v29b', 0, s_p2
        PARSE 'v29c', 1, s_p3
        PARSE 'v29d', 1, s_p4
        PARSE 'v29e', 1, s_p5
        PARSE 'v29f', 1, s_p6
        PARSE 'v29g', 0, s_p7
        PARSE 'v29h', 1, s_p8
        mov byte [fcb], 4
        mov word [fcb + 1], 'AB'
        mov word [fcb + 9], 'XY'
        T 'v29i', 21h, 290eh, 0, 0, 0, s_p9, fcb, M_AX, K_DATA, 12, fcb
        PARSED 'v29i', s_p9


; ------------------------------------------------------------------ FCBs
        T 'f39', 21h, 3900h, 0, 0, s_dir, 0, 0, M_ACF
        T 'f3b', 21h, 3b00h, 0, 0, s_dir, 0, 0, M_ACF
        T 'f3c', 21h, 3c00h, 0, 0, s_a, 0, 0, M_ACF
        call close_ax
        T 'f1a', 21h, 1a00h, 0, 0, dta, 0, 0, M_AX
        FILL fcb, 44, 0
        mov byte [fcb], 3
        mov si, n_fcb
        mov di, fcb + 1
        mov cx, 11
        rep movsb
        T 'f16', 21h, 1600h, 0, 0, fcb, 0, 0, M_AX, K_DATA, 8, fcb + 0ch
        FILL dta, 128, 'X'
        T 'f15', 21h, 1500h, 0, 0, fcb, 0, 0, M_AX, K_DATA, 8, fcb + 0ch
        D 'f15r', fcb + 20h, 1
        FILL dta, 128, 'Y'
        T 'f15b', 21h, 1500h, 0, 0, fcb, 0, 0, M_AX, K_DATA, 8, fcb + 0ch
        T 'f10', 21h, 1000h, 0, 0, fcb, 0, 0, M_AX
        mov word [fcb + 0ch], 0
        mov byte [fcb + 20h], 0
        T 'f0f', 21h, 0f00h, 0, 0, fcb, 0, 0, M_AX, K_DATA, 8, fcb + 0ch
        FILL dta, 128, 0
        T 'f14', 21h, 1400h, 0, 0, fcb, 0, 0, M_AX, K_DATA | K_TEXT, 4, dta
        D 'f14r', fcb + 20h, 1
        mov word [fcb + 21h], 1
        mov word [fcb + 23h], 0
        FILL dta, 128, 0
        T 'f21', 21h, 2100h, 0, 0, fcb, 0, 0, M_AX, K_DATA | K_TEXT, 4, dta
        D 'f21r', fcb + 0ch, 3
        FILL dta, 128, 'Z'
        mov word [fcb + 21h], 3
        T 'f22', 21h, 2200h, 0, 0, fcb, 0, 0, M_AX, K_DATA, 8, fcb + 0ch
        mov word [fcb + 21h], 0ffffh
        T 'f23', 21h, 2300h, 0, 0, fcb, 0, 0, M_AX, K_DATA, 4, fcb + 21h
        mov byte [fcb + 20h], 5
        mov word [fcb + 0ch], 1
        T 'f24', 21h, 2400h, 0, 0, fcb, 0, 0, M_AX, K_DATA, 4, fcb + 21h
        mov word [fcb + 21h], 0
        mov word [fcb + 23h], 0
        FILL dta, 128, 0
        T 'f27', 21h, 2700h, 0, 2, fcb, 0, 0, M_AX | M_CX, K_DATA, 4, fcb + 21h
        D 'f27d', dta + 126, 4
        mov word [fcb + 21h], 4
        FILL dta, 128, 'W'
        T 'f28', 21h, 2800h, 0, 1, fcb, 0, 0, M_AX | M_CX, K_DATA, 8, fcb + 10h
        mov word [fcb + 21h], 2
        T 'f28z', 21h, 2800h, 0, 0, fcb, 0, 0, M_AX | M_CX, K_DATA, 8, fcb + 10h
        mov word [fcb + 21h], 10
        T 'f27e', 21h, 2700h, 0, 2, fcb, 0, 0, M_AX | M_CX, K_DATA, 4, fcb + 21h
        T 'f10b', 21h, 1000h, 0, 0, fcb, 0, 0, M_AX
        FILL fcb, 44, 0
        mov byte [fcb], 3
        mov si, n_fcbwild
        mov di, fcb + 1
        mov cx, 11
        rep movsb
        FILL dta, 64, 0cch
        T 'f11', 21h, 1100h, 0, 0, fcb, 0, 0, M_AX, K_DATA | K_TEXT, 12, dta
        D 'f11s', dta + 1dh, 4
        T 'f12', 21h, 1200h, 0, 0, fcb, 0, 0, M_AX
; ---------------------------------------------------------------- memory
        SECTION memory
        T 'v48', 21h, 4800h, 10h, 0, 0, 0, 0, M_CF
        mov ax, [r_ax]
        mov [block], ax
        call describe_block
        mov ax, [block]
        mov [c_es], ax
        T 'v4a', 21h, 4a00h, 20h, 0, 0, 0, 0, M_ACF
        call describe_block
        mov ax, [block]
        mov [c_es], ax
        T 'v4ax', 21h, 4a00h, 0ffffh, 0, 0, 0, 0, M_ACF
        mov ax, [block]
        mov [c_es], ax
        T 'v49', 21h, 4900h, 0, 0, 0, 0, 0, M_ACF
        T 'v48big', 21h, 4800h, 0ffffh, 0, 0, 0, 0, M_ACF
        mov ax, [r_bx]
        or ax, ax
        jz .nobig
        mov ax, 1
.nobig: V 'v48big.bx', ax
        T 'v62', 21h, 6200h, 0, 0, 0, 0, 0, M_AX
        mov ax, [r_bx]
        mov [psp], ax
        T 'v51', 21h, 5100h, 0, 0, 0, 0, 0, M_AX
        mov ax, [r_bx]
        sub ax, [psp]
        V 'v51.same', ax
        T 'v50', 21h, 5000h, word [psp], 0, 0, 0, 0, M_ACF
        T 'v4d', 21h, 4d00h, 0, 0, 0, 0, 0, M_ACF

        END_SECTION memory
; ------------------------------------------------- vectors of protected mode
        SECTION vectors
%macro VEC 1
        T %str(v35_%1), 21h, 3500h | %1, 0, 0, 0, 0, 0, M_CF
        mov ax, [r_es]
        or ax, [r_bx]
        jz %%z
        mov ax, 1
%%z:    V %str(v35_%1.set), ax
%endmacro
        VEC 00h
        VEC 21h
        VEC 1ah
        VEC 2fh
        VEC 31h
        VEC 23h
        VEC 24h
        VEC 60h
        mov ax, [r_es]
        mov [old60], ax
        mov ax, [r_bx]
        mov [old60 + 2], ax
        mov [c_ds], cs
        T 'v2560', 21h, 2560h, 0, 0, isr60, 0, 0, M_ACF
        T 'v3560b', 21h, 3560h, 0, 0, 0, 0, 0, M_CF
        mov ax, [r_es]
        mov bx, cs
        sub ax, bx
        mov bx, [r_bx]
        sub bx, isr60
        or ax, bx
        V 'v3560.ours', ax
        mov word [called], 0
        mov ax, 1234h
        int 60h
        mov [v_ax], ax
        V 'int60.called', word [called]
        V 'int60.ax', word [v_ax]
        mov ax, [old60]
        mov [c_ds], ax
        T 'v2560r', 21h, 2560h, 0, 0, word [old60 + 2], 0, 0, M_ACF
        ; DPMI 0204h and 0205h, vector 61h.
        T 'd0204', 31h, 0204h, 61h, 0, 0, 0, 0, M_CF
        mov ax, [r_cx]
        mov [old61], ax
        mov ax, [r_dx]
        mov [old61 + 2], ax
        T 'd0205', 31h, 0205h, 61h, cs, isr60, 0, 0, M_ACF
        T 'd0204b', 31h, 0204h, 61h, 0, 0, 0, 0, M_CF
        mov ax, [r_cx]
        mov bx, cs
        sub ax, bx
        mov bx, [r_dx]
        sub bx, isr60
        or ax, bx
        V 'd0204.ours', ax
        mov word [called], 0
        int 61h
        V 'int61.called', word [called]
        T 'd0205x', 31h, 0205h, 61h, 0, 0, 0, 0, M_ACF
        T 'd0205r', 31h, 0205h, 61h, word [old61], word [old61 + 2], 0, 0, M_ACF

        END_SECTION vectors
; ------------------------------------------------------------ the clock
        SECTION clock
        T 'c2c', 21h, 2c00h, 0, 0, 0, 0, 0, 0
        mov ax, [r_cx]
        mov [time_cx], ax
        mov ax, [r_dx]
        mov [time_dx], ax
        T 'c1a00', 1ah, 0000h, 0, 0, 0, 0, 0, M_AX
        mov ax, [r_cx]
        mov [ticks], ax
        mov ax, [r_dx]
        mov [ticks + 2], ax
        call ticks_near_time
        V 'c1a00.near', ax
        T 'c1a01', 1ah, 0100h, 0, word [ticks], word [ticks + 2], 0, 0, M_ACF
        T 'c1a00b', 1ah, 0000h, 0, 0, 0, 0, 0, 0
        mov ax, [r_dx]
        sub ax, [ticks + 2]
        cmp ax, 40
        mov ax, 0
        jae .far1
        inc ax
.far1:  V 'c1a01.near', ax
        T 'c1a02', 1ah, 0200h, 0, 0, 0, 0, 0, M_CF
        mov ax, [r_cx]
        mov [rtc_cx], ax
        mov ax, [r_dx]
        mov [rtc_dx], ax
        V 'c1a02.dl', word [rtc_dx]
        call rtc_near_time
        V 'c1a02.near', ax
        T 'c1a03', 1ah, 0300h, 0, word [rtc_cx], word [rtc_dx], 0, 0, M_ACF
        T 'c2a', 21h, 2a00h, 0, 0, 0, 0, 0, 0
        mov ax, [r_cx]
        mov [date_cx], ax
        mov ax, [r_dx]
        mov [date_dx], ax
        mov ax, [r_ax]
        mov [date_al], ax
        T 'c1a04', 1ah, 0400h, 0, 0, 0, 0, 0, M_CF
        mov ax, [r_cx]
        mov [rtc_cx], ax
        mov ax, [r_dx]
        mov [rtc_dx], ax
        call rtc_same_date
        V 'c1a04.same', ax
        T 'c1a05', 1ah, 0500h, 0, word [rtc_cx], word [rtc_dx], 0, 0, M_ACF
        T 'c1a06', 1ah, 0600h, 0, 2359h, 5900h, 0, 0, M_ACF
        T 'c1a06b', 1ah, 0600h, 0, 2359h, 5900h, 0, 0, M_ACF
        T 'c1a07', 1ah, 0700h, 0, 0, 0, 0, 0, M_ACF
        T 'c1a07b', 1ah, 0700h, 0, 0, 0, 0, 0, M_ACF
        T 'c1a0a', 1ah, 0a00h, 0, 0, 0, 0, 0, M_ACF | M_CX
        T 'c1a0b', 1ah, 0b00h, 0, 0, 0, 0, 0, M_ACF
        T 'c1a0e', 1ah, 0e00h, 0, 0, 0, 0, 0, M_ACF
        T 'c1a80', 1ah, 8000h, 0, 0, 0, 0, 0, M_ACF
        T 'c1a55', 1ah, 5500h, 0, 0, 0, 0, 0, M_ACF
        xor edx, edx
        xor edi, edi
        T 'c1ab101', 1ah, 0b101h, 0, 0, 0, 0, 0, M_ACF | M_BX | M_CX | M_DX
        T 'c2b', 21h, 2b00h, 0, word [date_cx], word [date_dx], 0, 0, M_AX
        T 'c2bx', 21h, 2b00h, 0, word [date_cx], 0d01h, 0, 0, M_AX
        T 'c2by', 21h, 2b00h, 0, 1979, 0101h, 0, 0, M_AX
        T 'c2b2100', 21h, 2b00h, 0, 2108, 0101h, 0, 0, M_AX
        T 'c2bfeb', 21h, 2b00h, 0, 2001, 021dh, 0, 0, M_AX
        T 'c2bb', 21h, 2b00h, 0, word [date_cx], word [date_dx], 0, 0, M_AX
        T 'c2a2', 21h, 2a00h, 0, 0, 0, 0, 0, 0
        mov ax, [r_cx]
        sub ax, [date_cx]
        mov bx, [r_dx]
        sub bx, [date_dx]
        or ax, bx
        V 'c2a2.same', ax
        T 'c2c2', 21h, 2c00h, 0, 0, 0, 0, 0, 0
        mov ax, [r_cx]
        mov [time2], ax
        mov ax, [r_dx]
        mov [time2 + 2], ax
        T 'c2d', 21h, 2d00h, 0, word [r_cx], word [r_dx], 0, 0, M_AX
        T 'c2dx', 21h, 2d00h, 0, 1900h, 0, 0, 0, M_AX
        T 'c2dy', 21h, 2d00h, 0, 0c3ch, 0, 0, 0, M_AX
        T 'c2dz', 21h, 2d00h, 0, 0c00h, 3c00h, 0, 0, M_AX
        T 'c2dw', 21h, 2d00h, 0, 0c00h, 0064h, 0, 0, M_AX
        T 'c2dr', 21h, 2d00h, 0, word [time2], word [time2 + 2], 0, 0, M_AX

        END_SECTION clock
; -------------------------------------------------------- INT 2Fh, MSCDEX
        SECTION mscdex
        T 'x1500', 2fh, 1500h, 0, 0, 0, 0, 0, M_AX | M_BX | M_CX
        mov ax, [r_cx]
        mov [cd], ax
        mov ax, [r_bx]
        or ax, ax
        jnz .cd
        mov word [cd], 25
.cd:    T 'x150b2', 2fh, 150bh, 0, 2, 0, 0, 0, M_AX | M_BX
        T 'x150bc', 2fh, 150bh, 0, word [cd], 0, 0, 0, M_AX | M_BX
        T 'x150c', 2fh, 150ch, 0, 0, 0, 0, 0, M_AX | M_BX
        FILL buf, 16, 0cch
        T 'x150d', 2fh, 150dh, buf, 0, 0, 0, 0, M_ACF, K_DATA, 4, buf
        FILL buf, 16, 0cch
        T 'x1501', 2fh, 1501h, buf, 0, 0, 0, 0, M_ACF, K_DATA, 5, buf
        FILL buf, 64, 0cch
        T 'x1502', 2fh, 1502h, buf, word [cd], 0, 0, 0, M_ACF, K_DATA, 4, buf
        T 'x1502c', 2fh, 1502h, buf, 2, 0, 0, 0, M_ACF
        T 'x1505', 2fh, 1505h, buf, word [cd], 0, 0, 0, M_ACF
        T 'x150e', 2fh, 150eh, 0, 0, 0, 0, 0, M_ACF | M_BX | M_DX
        T 'x150f', 2fh, 150fh, 0, 0, 0, 0, 0, M_ACF | M_BX
        T 'x15ff', 2fh, 15ffh, 0, 0, 0, 0, 0, M_ACF | M_BX
        T 'x1600', 2fh, 1600h, 0, 0, 0, 0, 0, M_AX
        T 'x1680', 2fh, 1680h, 0, 0, 0, 0, 0, M_AX
        T 'x1683', 2fh, 1683h, 0, 0, 0, 0, 0, M_AX | M_BX
        T 'x1686', 2fh, 1686h, 0, 0, 0, 0, 0, M_AX
        T 'x1687', 2fh, 1687h, 0, 0, 0, 0, 0, M_AX | M_BX | M_CX | M_DX | M_SI
        T 'x1688', 2fh, 1688h, 0badh, 0, 0, 0, 0, M_AX | M_CF
        T 'x168a', 2fh, 168ah, 0, 0, 0, s_msdos, 0, M_AX
        T 'x1605', 2fh, 1605h, 0, 0, 0, 0, 0, M_AX | M_CX
        T 'x1611', 2fh, 1611h, 0, 0, 0, 0, 0, M_AX
        T 'x4a10', 2fh, 4a10h, 0, 0ebabh, 0, 0, 0, M_AX | M_BX
        T 'x4a11', 2fh, 4a11h, 0, 0, 0, 0, 0, M_AX | M_BX
        T 'x4a12', 2fh, 4a12h, 0, 0, 0, 0, 0, M_AX | M_BX
        T 'x4300', 2fh, 4300h, 0, 0, 0, 0, 0, M_AX
        T 'x1100', 2fh, 1100h, 0, 0, 0, 0, 0, M_AX
        T 'x0600', 2fh, 0600h, 0, 0, 0, 0, 0, M_AX
        T 'xb700', 2fh, 0b700h, 0, 0, 0, 0, 0, M_AX
        T 'x1a00', 2fh, 1a00h, 0, 0, 0, 0, 0, M_AX
        T 'xad80', 2fh, 0ad80h, 0, 0, 0, 0, 0, M_AX | M_BX
        T 'x4b02', 2fh, 4b02h, 0, 0, 0, 0, 0, M_AX | M_BX

        END_SECTION mscdex
; ------------------------------------------------------------------ DPMI
        SECTION dpmi
        T 'd0000', 31h, 0000h, 0, 1, 0, 0, 0, M_CF
        mov ax, [r_ax]
        mov [sel], ax
        T 'd0003', 31h, 0003h, 0, 0, 0, 0, 0, M_ACF
        T 'd0001', 31h, 0001h, word [sel], 0, 0, 0, 0, M_ACF
        T 'd0001b', 31h, 0001h, word [sel], 0, 0, 0, 0, M_ACF
        T 'd0000c', 31h, 0000h, 0, 3, 0, 0, 0, M_CF
        mov ax, [r_ax]
        mov [sel], ax
        T 'd0006c', 31h, 0006h, word [sel], 0, 0, 0, 0, M_ACF | M_CX | M_DX
        mov bx, [sel]
        add bx, 16
        T 'd0006d', 31h, 0006h, bx, 0, 0, 0, 0, M_CF | M_CX | M_DX
        mov bx, [sel]
        add bx, 16
        T 'd0001c', 31h, 0001h, bx, 0, 0, 0, 0, M_CF
        mov bx, [sel]
        add bx, 8
        T 'd0001d', 31h, 0001h, bx, 0, 0, 0, 0, M_CF
        T 'd0001e', 31h, 0001h, word [sel], 0, 0, 0, 0, M_CF
        T 'd0001x', 31h, 0001h, 0, 0, 0, 0, 0, M_ACF
        T 'd0002', 31h, 0002h, 40h, 0, 0, 0, 0, M_CF
        mov ax, [r_ax]
        mov [sel], ax
        T 'd0006', 31h, 0006h, word [sel], 0, 0, 0, 0, M_ACF | M_CX | M_DX
        mov bx, [sel]
        lsl ax, bx
        V 'd0002.limit', ax
        T 'd0002b', 31h, 0002h, 40h, 0, 0, 0, 0, M_CF
        mov ax, [r_ax]
        sub ax, [sel]
        V 'd0002.same', ax
        T 'd0004', 31h, 0004h, ds, 0, 0, 0, 0, M_ACF
        T 'd0005', 31h, 0005h, ds, 0, 0, 0, 0, M_ACF
        T 'd000d', 31h, 000dh, 0034h, 0, 0, 0, 0, M_ACF
        test byte [r_fl], 1
        jnz .nod1
        T 'd000df', 31h, 0001h, 0034h, 0, 0, 0, 0, M_ACF
.nod1:
        T 'd000d2', 31h, 000dh, 0004h, 0, 0, 0, 0, M_ACF
        test byte [r_fl], 1
        jnz .nod2
        T 'd000d2f', 31h, 0001h, 0004h, 0, 0, 0, 0, M_ACF
.nod2:
        T 'd000e', 31h, 000eh, 0, 1, 0, 0, buf, M_ACF
        T 'd000f', 31h, 000fh, 0, 1, 0, 0, buf, M_ACF
        T 'd0100', 31h, 0100h, 10h, 0, 0, 0, 0, M_CF
        mov ax, [r_dx]
        mov [sel], ax
        mov ax, [r_ax]
        cmp ax, 0a000h
        mov ax, 0
        jae .high
        inc ax
.high:  V 'd0100.low', ax
        mov bx, [sel]
        lsl ax, bx
        V 'd0100.limit', ax
        T 'd0102', 31h, 0102h, 20h, 0, word [sel], 0, 0, M_ACF
        mov bx, [sel]
        lsl ax, bx
        V 'd0102.limit', ax
        T 'd0102x', 31h, 0102h, 0fff0h, 0, word [sel], 0, 0, M_ACF
        T 'd0101', 31h, 0101h, 0, 0, word [sel], 0, 0, M_ACF
        T 'd0101b', 31h, 0101h, 0, 0, word [sel], 0, 0, M_ACF
        T 'd0100big', 31h, 0100h, 0ffffh, 0, 0, 0, 0, M_ACF
        T 'd0200', 31h, 0200h, 66h, 0, 0, 0, 0, M_CF
        mov ax, [r_cx]
        mov [old66], ax
        mov ax, [r_dx]
        mov [old66 + 2], ax
        T 'd0201', 31h, 0201h, 66h, 1234h, 5678h, 0, 0, M_ACF
        T 'd0200b', 31h, 0200h, 66h, 0, 0, 0, 0, M_CF | M_CX | M_DX
        T 'd0201r', 31h, 0201h, 66h, word [old66], word [old66 + 2], 0, 0, M_ACF
        T 'd0200c', 31h, 0200h, 21h, 0, 0, 0, 0, M_CF
        mov ax, [r_cx]
        or ax, [r_dx]
        jz .rmz
        mov ax, 1
.rmz:   V 'd0200c.set', ax
        T 'd0202', 31h, 0202h, 0, 0, 0, 0, 0, M_CF
        mov ax, [r_cx]
        mov [old_exc], ax
        mov ax, [r_dx]
        mov [old_exc + 2], ax
        T 'd0203', 31h, 0203h, 0, cs, exc0, 0, 0, M_ACF
        T 'd0202b', 31h, 0202h, 0, 0, 0, 0, 0, M_CF
        mov ax, [r_cx]
        mov bx, cs
        sub ax, bx
        mov bx, [r_dx]
        sub bx, exc0
        or ax, bx
        V 'd0202.ours', ax
        T 'd0203r', 31h, 0203h, 0, word [old_exc], word [old_exc + 2], 0, 0, M_ACF
        T 'd0203x', 31h, 0203h, 20h, cs, exc0, 0, 0, M_ACF
        ; 0300h with the real mode call structure at rmcs.
%macro RM 4
        FILL rmcs, 32h, 0
        mov word [rmcs + 1ch], %3
        mov word [rmcs + 10h], %4
        T %1, 31h, 0300h, %2, 0, 0, 0, rmcs, M_ACF, K_DATA, 32, rmcs + 10h
%endmacro
        RM 'd0300v', 21h, 3000h, 0
        RM 'd0300d', 21h, 1900h, 0
        RM 'd0300k', 1ah, 0200h, 0
        RM 'd0300w', 2fh, 1600h, 0
        RM 'd0300e', 21h, 4400h, 1
        RM 'd0300s', 21h, 3600h, 0
        mov word [rmcs + 14h], 3
        mov word [rmcs + 1ch], 3600h
        T 'd0300s3', 31h, 0300h, 21h, 0, 0, 0, rmcs, M_ACF, K_DATA, 32, rmcs + 10h
        RM 'd0300c', 2fh, 1500h, 0
        RM 'd0300x', 21h, 0ea00h, 0
        T 'd0305', 31h, 0305h, 0, 0, 0, 0, 0, M_ACF
        T 'd0306', 31h, 0306h, 0, 0, 0, 0, 0, M_CF
        T 'd0400', 31h, 0400h, 0, 0, 0, 0, 0, M_ACF | M_BX | M_CX | M_DX
        T 'd0401', 31h, 0401h, 0, 0, 0, 0, buf, M_ACF
        FILL buf, 48, 0cch
        T 'd0500', 31h, 0500h, 0, 0, 0, 0, buf, M_ACF, K_DATA, 4, buf + 2ch
        T 'd0501', 31h, 0501h, 1, 0, 0, 0, 0, M_CF
        mov ax, [r_bx]
        mov [linear], ax
        mov ax, [r_cx]
        mov [linear + 2], ax
        mov ax, [r_si]
        mov [handle32], ax
        mov ax, [r_di]
        mov [handle32 + 2], ax
        call try_linear
        V 'd0501.rw', ax
        T 'd0600', 31h, 0600h, word [linear], word [linear + 2], 0, 0, 1000h, M_ACF
        T 'd0601', 31h, 0601h, word [linear], word [linear + 2], 0, 0, 1000h, M_ACF
        T 'd0702', 31h, 0702h, word [linear], word [linear + 2], 0, 0, 1000h, M_ACF
        T 'd0703', 31h, 0703h, word [linear], word [linear + 2], 0, 0, 1000h, M_ACF
        T 'd0503', 31h, 0503h, 2, 0, 0, word [handle32], word [handle32 + 2], M_CF
        mov ax, [r_bx]
        mov [linear], ax
        mov ax, [r_cx]
        mov [linear + 2], ax
        mov ax, [r_si]
        mov [handle32], ax
        mov ax, [r_di]
        mov [handle32 + 2], ax
        call try_linear
        V 'd0503.rw', ax
        T 'd0502', 31h, 0502h, 0, 0, 0, word [handle32], word [handle32 + 2], M_ACF
        T 'd0502b', 31h, 0502h, 0, 0, 0, word [handle32], word [handle32 + 2], M_ACF
        T 'd0501z', 31h, 0501h, 0, 0, 0, 0, 0, M_ACF
        T 'd0602', 31h, 0602h, 0, 0, 0, 0, 1000h, M_ACF
        T 'd0603', 31h, 0603h, 0, 0, 0, 0, 1000h, M_ACF
        T 'd0604', 31h, 0604h, 0, 0, 0, 0, 0, M_ACF | M_BX | M_CX
        T 'd0800', 31h, 0800h, 0fh, 0, 0, 1, 0, M_CF
        mov ax, [r_bx]
        mov [linear], ax
        mov ax, [r_cx]
        mov [linear + 2], ax
        call try_rom
        V 'd0800.rom', ax
        T 'd0801', 31h, 0801h, word [linear], word [linear + 2], 0, 0, 0, M_ACF
        T 'd0800h', 31h, 0800h, 0fd00h, 0, 0, 1, 0, M_CF
        ; The virtual interrupt flag, off and on again without a line between.
        mov ax, 0900h
        int 31h
        mov [vif], ax
        mov ax, 0902h
        int 31h
        mov [vif + 2], ax
        mov ax, 0901h
        int 31h
        mov [vif + 4], ax
        mov ax, 0902h
        int 31h
        mov [vif + 6], ax
        V 'd0900', word [vif]
        V 'd0902', word [vif + 2]
        V 'd0901', word [vif + 4]
        V 'd0902b', word [vif + 6]
        T 'd0a00', 31h, 0a00h, 0, 0, 0, s_msdos, 0, M_ACF
        mov ax, ds
        mov bx, ax
        T 'd0006w', 31h, 0006h, bx, 0, 0, 0, 0, M_CF
        mov ax, [r_dx]
        add ax, watch
        mov [linear + 2], ax
        mov ax, [r_cx]
        adc ax, 0
        mov [linear], ax
        T 'd0b00', 31h, 0b00h, word [linear], word [linear + 2], 0102h, 0, 0, M_CF
        mov ax, [r_bx]
        mov [watch_handle], ax
        T 'd0b02', 31h, 0b02h, word [watch_handle], 0, 0, 0, 0, M_ACF
        T 'd0b03', 31h, 0b03h, word [watch_handle], 0, 0, 0, 0, M_ACF
        T 'd0b01', 31h, 0b01h, word [watch_handle], 0, 0, 0, 0, M_ACF
        T 'd0b01b', 31h, 0b01h, word [watch_handle], 0, 0, 0, 0, M_ACF
        T 'd0e00', 31h, 0e00h, 0, 0, 0, 0, 0, M_ACF
        mov ax, [r_ax]
        mov [fpu], ax
        T 'd0e01', 31h, 0e01h, 3, 0, 0, 0, 0, M_ACF
        T 'd0e00b', 31h, 0e00h, 0, 0, 0, 0, 0, M_ACF
        mov ax, [fpu]
        and ax, 3
        mov [fpu], ax
        T 'd0e01r', 31h, 0e01h, word [fpu], 0, 0, 0, 0, M_ACF
        T 'd0c00', 31h, 0c00h, 0, 0, 0, 0, 0, M_ACF
        T 'd0d00', 31h, 0d00h, 0, 0, 0, 0, 0, M_ACF
        T 'd0700', 31h, 0700h, 0, 0, 0, 0, 0, M_ACF
        T 'd0504', 31h, 0504h, 0, 0, 0, 0, 0, M_ACF
        T 'd0210', 31h, 0210h, 0, 0, 0, 0, 0, M_ACF
        T 'dffff', 31h, 0ffffh, 0, 0, 0, 0, 0, M_ACF

        END_SECTION dpmi
; --------------------------------------------- what changes the machine
        ; The label of C: through an extended FCB (File Manager's Label Disk).
        T 'l1a', 21h, 1a00h, 0, 0, dta, 0, 0, M_AX
        call label_fcb
        FILL dta, 64, 0cch
        T 'l11', 21h, 1100h, 0, 0, fcb, 0, 0, M_AX, K_DATA | K_TEXT, 11, dta + 8
        call label_fcb
        mov si, n_label
        mov di, fcb + 8
        mov cx, 11
        rep movsb
        T 'l16', 21h, 1600h, 0, 0, fcb, 0, 0, M_AX
        T 'l10', 21h, 1000h, 0, 0, fcb, 0, 0, M_AX
        call label_fcb
        FILL dta, 64, 0cch
        T 'l11b', 21h, 1100h, 0, 0, fcb, 0, 0, M_AX, K_DATA | K_TEXT, 11, dta + 8
        call label_fcb
        mov si, n_label2
        mov di, fcb + 18h
        mov cx, 11
        rep movsb
        T 'l17', 21h, 1700h, 0, 0, fcb, 0, 0, M_AX
        call label_fcb
        FILL dta, 64, 0cch
        T 'l11c', 21h, 1100h, 0, 0, fcb, 0, 0, M_AX, K_DATA | K_TEXT, 11, dta + 8
        call label_fcb
        T 'l13', 21h, 1300h, 0, 0, fcb, 0, 0, M_AX
        call label_fcb
        T 'l11d', 21h, 1100h, 0, 0, fcb, 0, 0, M_AX

        ; EXEC: a program that is not there, then Notepad, which is closed.
        SECTION exec
        mov [exec_block + 4], ds
        mov [exec_block + 8], ds
        T 'v4b00z', 21h, 4b00h, exec_block, 0, s_noexe, 0, 0, M_ACF
        T 'v4b01z', 21h, 4b01h, exec_block, 0, s_noexe, 0, 0, M_ACF
        T 'v4b03z', 21h, 4b03h, exec_block, 0, s_noexe, 0, 0, M_ACF
        T 'v4b00', 21h, 4b00h, exec_block, 0, s_notepad, 0, 0, M_CF
        mov ax, [r_ax]
        cmp ax, 32
        mov ax, 0
        jb .low
        inc ax
.low:   V 'v4b00.instance', ax
        T 'v4d2', 21h, 4d00h, 0, 0, 0, 0, 0, M_ACF
        call close_notepad
        V 'v4b00.closed', ax

        END_SECTION exec
        ; The console of the system VM: a bell and an empty string.
        T 'v02', 21h, 0200h, 0, 0, 7, 0, 0, M_AX
        T 'v09', 21h, 0900h, 0, 0, s_dollar, 0, 0, M_AX

        ; FCB rename and delete (File Manager's label goes this way too).
        FILL fcb, 44, 0
        mov byte [fcb], 3
        mov si, n_fcba
        mov di, fcb + 1
        mov cx, 11
        rep movsb
        mov si, n_fcbnew
        mov di, fcb + 11h
        mov cx, 11
        rep movsb
        T 'f17', 21h, 1700h, 0, 0, fcb, 0, 0, M_AX
        T 'f17b', 21h, 1700h, 0, 0, fcb, 0, 0, M_AX
        mov si, n_fcbnew
        mov di, fcb + 1
        mov cx, 11
        rep movsb
        T 'f13', 21h, 1300h, 0, 0, fcb, 0, 0, M_AX
        T 'f13b', 21h, 1300h, 0, 0, fcb, 0, 0, M_AX
        T 'f0fz', 21h, 0f00h, 0, 0, fcb, 0, 0, M_AX
        mov byte [fcb], 26
        T 'f0fd', 21h, 0f00h, 0, 0, fcb, 0, 0, M_AX


        ; The work folder goes.
        T 'z41a', 21h, 4100h, 0, 0, s_a, 0, 0, M_ACF
        T 'z41b', 21h, 4100h, 0, 0, s_b, 0, 0, M_ACF
        T 'z41f', 21h, 4100h, 0, 0, s_fcbfile, 0, 0, M_ACF
        T 'z41n', 21h, 4100h, 0, 0, s_fcbnewfile, 0, 0, M_ACF
        T 'z3b', 21h, 3b00h, 0, 0, s_rootc, 0, 0, M_ACF
        T 'z3a', 21h, 3a00h, 0, 0, s_dir, 0, 0, M_ACF

        mov si, s_end
        call put_text
        cmp byte [serial], 0
        je .quit
        mov si, s_done
        call put_text
.quit:  push word [file]
        API 1, 81                       ; _lclose
        mov ax, 4c00h
        int 21h
        jmp $

; ------------------------------------------------------------- the lines
; report: the registers the interrupt left, as [c_mask] and [c_dk] say.
report: pushf
        push es
        push ds
        pusha
        push ss
        pop ds
        push ss
        pop es
        cld
        mov bp, sp
        mov ax, [bp + 14]
        mov [r_ax], ax
        mov ax, [bp + 8]
        mov [r_bx], ax
        mov ax, [bp + 12]
        mov [r_cx], ax
        mov ax, [bp + 10]
        mov [r_dx], ax
        mov ax, [bp + 2]
        mov [r_si], ax
        mov ax, [bp]
        mov [r_di], ax
        mov ax, [bp + 16]
        mov [r_ds], ax
        mov ax, [bp + 18]
        mov [r_es], ax
        mov ax, [bp + 20]
        mov [r_fl], ax
        mov [c_es], ds
        mov [c_ds], ds
        mov di, line
        mov si, [c_name]
        call app_str
        mov bx, regnames
        mov si, r_ax
        mov cx, 8
        mov dx, 1
.reg:   test [c_mask], dx
        jz .next
        push si
        mov si, bx
        call app_str
        pop si
        mov ax, [si]
        call app_hex4
.next:  add bx, 5
        add si, 2
        shl dx, 1
        loop .reg
        test word [c_mask], M_CF
        jz .nocf
        mov si, s_cf
        call app_str
        mov al, [r_fl]
        and al, 1
        add al, '0'
        stosb
.nocf:  test word [c_mask], M_ZF
        jz .nozf
        mov si, s_zf
        call app_str
        mov al, [r_fl]
        shr al, 6
        and al, 1
        add al, '0'
        stosb
.nozf:  mov ax, [c_dk]
        and ax, 7fh
        jz .line
        cmp ax, K_DATA
        je .data
        test byte [r_fl], 1
        jnz .line
        mov bx, [r_es]
        mov si, [r_bx]
        cmp ax, K_ESBX
        je .far
        mov bx, [r_ds]
        cmp ax, K_DSBX
        je .far
        mov bx, [r_es]
        mov si, [r_di]
        cmp ax, K_ESDI
        je .far
        mov bx, [r_ds]
        mov si, [r_si]
        cmp ax, K_DSSI
        je .far
        mov si, [r_dx]
.far:   add si, [c_do]
        verr bx
        jnz .bad
        lsl ax, bx
        jnz .bad
        mov dx, si
        add dx, [c_dn]
        dec dx
        cmp dx, ax
        ja .bad
        jmp .dump
.data:  mov bx, ds
        mov si, [c_do]
.dump:  mov al, ' '
        stosb
        mov al, ':'
        stosb
        mov cx, [c_dn]
        test word [c_dk], K_TEXT
        jz .hex
        mov al, 't'
        stosb
        push ds
        mov ds, bx
.text:  lodsb
        or al, al
        jz .tend
        cmp al, 20h
        jb .dot
        cmp al, 7eh
        jbe .chr
.dot:   mov al, '.'
.chr:   stosb
        loop .text
.tend:  pop ds
        jmp .line
.hex:   push ds
        mov ds, bx
.hbyte: lodsb
        call app_hex2
        loop .hbyte
        pop ds
        jmp .line
.bad:   mov si, s_bad
        call app_str
.line:  mov ax, 0a0dh
        stosw
        mov byte [di], 0
        mov si, line
        call put_text
        add sp, 22
        ret

; skipped: carry when the name of [c_name] is a word of C:\INTS16.SKP.
skipped:
        push si
        push di
        cmp byte [skip_list], '>'
        jne .list
        mov si, [c_name]
        mov di, skip_list + 1
.from:  mov al, [si]
        mov ah, [di]
        or al, al
        jz .fend
        cmp al, ah
        jne .before
        inc si
        inc di
        jmp .from
.fend:  cmp ah, ' ' + 1
        jae .before
        mov di, skip_list               ; reached: from here on the list alone
.blank: cmp byte [di], ' ' + 1
        jb .list
        mov byte [di], ' '
        inc di
        jmp .blank
.before:
        stc
        pop di
        pop si
        ret
.list:  mov di, skip_list
.word:  mov al, [di]
        or al, al
        jz .no
        cmp al, ' ' + 1
        jae .cmp
        inc di
        jmp .word
.cmp:   mov si, [c_name]
.c:     mov al, [si]
        mov ah, [di]
        or al, al
        jz .end
        cmp al, ah
        jne .next
        inc si
        inc di
        jmp .c
.end:   cmp ah, ' ' + 1
        jb .yes
.next:  mov al, [di]
        cmp al, ' ' + 1
        jb .word
        inc di
        jmp .next
.yes:   stc
        jmp .out
.no:    clc
.out:   pop di
        pop si
        ret

; report_value: "name=XXXX" of [v_value].
report_value:
        push ds
        pop es
        mov di, line
        mov si, [c_name]
        call app_str
        mov al, '='
        stosb
        mov ax, [v_value]
        call app_hex4
        mov ax, 0a0dh
        stosw
        mov byte [di], 0
        mov si, line
        jmp put_text

app_str:
.c:     lodsb
        or al, al
        jz .e
        stosb
        jmp .c
.e:     ret

app_hex4:
        push ax
        mov al, ah
        call app_hex2
        pop ax
app_hex2:
        push ax
        shr al, 4
        call .digit
        pop ax
        and al, 0fh
.digit: add al, '0'
        cmp al, '9'
        jbe .put
        add al, 'A' - '9' - 1
.put:   stosb
        ret

; put_text: the zero-ended text at ds:si into the file and COM1.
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

; ------------------------------------------------------------- helpers
; close_ax: close the handle in [r_ax] when the call before succeeded.
close_ax:
        test byte [r_fl], 1
        jnz .done
        mov bx, [r_ax]
        mov ah, 3eh
        int 21h
.done:  ret

; describe_block: the selector of [block] (INT 21h 48h): below the first
; megabyte, and its limit.
describe_block:
        mov bx, [block]
        mov ax, 0006h
        int 31h
        mov ax, 0
        jc .v
        cmp cx, 10h
        jae .v
        inc ax
.v:     V 'block.low', ax
        mov bx, [block]
        lsl ax, bx
        jz .l
        mov ax, 0ffffh
.l:     V 'block.limit', ax
        ret

; ticks_near_time: 1 when the ticks of INT 1Ah [ticks] are within two
; seconds of the time of INT 21h 2Ch [time_cx], [time_dx].
ticks_near_time:
        mov al, [time_cx + 1]
        xor ah, ah
        mov cx, 60
        mul cx
        mov bl, [time_cx]
        xor bh, bh
        add ax, bx                      ; minutes of the day
        mov cx, 60
        mul cx                          ; DX:AX seconds
        mov bl, [time_dx + 1]
        xor bh, bh
        add ax, bx
        adc dx, 0
        ; ticks = seconds * 1193182 / 65536 = seconds * 18.2065
        mov si, ax
        mov di, dx
        ; DX:AX * 182065 / 10000 in 32-bit arithmetic
        movzx eax, si
        movzx edx, di
        shl edx, 16
        or eax, edx
        mov ecx, 182065
        mul ecx
        mov ecx, 10000
        div ecx
        mov edx, [ticks]
        rol edx, 16
        sub eax, edx
        jns .pos
        neg eax
.pos:   cmp eax, 40
        mov ax, 0
        jae .far
        inc ax
.far:   ret

; rtc_near_time: 1 when the BCD hour and minute of INT 1Ah 02h are those of
; INT 21h 2Ch (or one minute apart).
rtc_near_time:
        mov al, [rtc_cx + 1]
        call bcd
        mov bl, al
        mov al, [rtc_cx]
        call bcd
        mov bh, al
        mov ax, 0
        cmp bl, [time_cx + 1]
        jne .no
        mov dl, [time_cx]
        sub dl, bh
        cmp dl, 1
        ja .no
        inc ax
.no:    ret
bcd:    mov ah, al
        shr ah, 4
        and al, 0fh
        aad
        ret

; rtc_same_date: 1 when INT 1Ah 04h names the date of INT 21h 2Ah.
rtc_same_date:
        mov al, [rtc_cx + 1]
        call bcd
        mov cl, 100
        mul cl
        mov bx, ax
        mov al, [rtc_cx]
        call bcd
        xor ah, ah
        add bx, ax
        mov al, [rtc_dx + 1]
        call bcd
        mov ch, al
        mov al, [rtc_dx]
        call bcd
        mov cl, al
        mov ax, 0
        cmp bx, [date_cx]
        jne .no
        cmp cx, [date_dx]
        jne .no
        inc ax
.no:    ret

; try_linear: a selector over the linear block [linear], written and read.
try_linear:
        mov ax, 0000h
        mov cx, 1
        int 31h
        jc .fail
        mov [sel], ax
        mov bx, ax
        mov cx, [linear]
        mov dx, [linear + 2]
        mov ax, 0007h
        int 31h
        jc .free
        mov bx, [sel]
        xor cx, cx
        mov dx, 0ffffh
        mov ax, 0008h
        int 31h
        jc .free
        push es
        mov es, [sel]
        mov word [es:1230h], 5a5ah
        mov ax, [es:1230h]
        pop es
        cmp ax, 5a5ah
        jne .free
        mov bx, [sel]
        mov ax, 0001h
        int 31h
        mov ax, 1
        ret
.free:  mov bx, [sel]
        mov ax, 0001h
        int 31h
.fail:  xor ax, ax
        ret

; try_rom: the BIOS's mark at F000h:FFF5h (its date, "/" at 2) through the
; mapping of 0800h.
try_rom:
        mov ax, 0000h
        mov cx, 1
        int 31h
        jc .fail
        mov [sel], ax
        mov bx, ax
        mov cx, [linear]
        mov dx, [linear + 2]
        mov ax, 0007h
        int 31h
        jc .free
        mov bx, [sel]
        xor cx, cx
        mov dx, 0ffffh
        mov ax, 0008h
        int 31h
        jc .free
        push es
        mov es, [sel]
        mov al, [es:0fff7h]
        pop es
        cmp al, '/'
        jne .free
        mov bx, [sel]
        mov ax, 0001h
        int 31h
        mov ax, 1
        ret
.free:  mov bx, [sel]
        mov ax, 0001h
        int 31h
.fail:  xor ax, ax
        ret

; label_fcb: the extended FCB for the label of C: with "???????????".
label_fcb:
        push ds
        pop es
        FILL fcb, 44, 0
        mov byte [fcb], 0ffh
        mov byte [fcb + 6], 08h
        mov byte [fcb + 7], 3
        FILL fcb + 8, 11, '?'
        ret

; close_notepad: wait up to ten seconds for Notepad's window and close it;
; AX 1 when one was found.
close_notepad:
        API 2, 13                       ; GetTickCount
        mov [t0], ax
.look:  API 1, 29                       ; Yield
        push ds
        push word s_npclass
        push word 0
        push word 0
        API 2, 50                       ; FindWindow
        or ax, ax
        jnz .found
        API 2, 13
        sub ax, [t0]
        cmp ax, 10000
        jb .look
        xor ax, ax
        ret
.found: push ax
        push word 0010h                 ; WM_CLOSE
        push word 0
        push word 0
        push word 0
        API 2, 110                      ; PostMessage
        mov cx, 50
.wait:  push cx
        API 1, 29                       ; Yield
        pop cx
        loop .wait
        mov ax, 1
        ret

; The handler of INT 60h and 61h: counts, AX + 1.
isr60:  push ds
        push ss
        pop ds
        inc word [called]
        pop ds
        inc ax
        iret

; An exception handler that is never called.
exc0:   retf

code_end:

section data
regnames db ' ax=', 0, ' bx=', 0, ' cx=', 0, ' dx=', 0, ' si=', 0, ' di=', 0, ' es=', 0, ' ds=', 0
s_cf     db ' cf=', 0
s_zf     db ' zf=', 0
s_bad    db ' :bad', 0
s_start  db 'START', 13, 10, 0
s_end    db 'END', 13, 10, 0
s_done   db 'MEASURE_DONE', 13, 10, 0
s_out     db 'C:\INTS16.TXT', 0
s_comflag     db 'C:\INTS16.COM', 0
s_skipfile db 'C:\INTS16.SKP', 0
comname  db 'COM1', 0
s_nul    db 'NUL', 0
s_dir    db 'C:\I16', 0
s_a      db 'C:\I16\A.TXT', 0
s_b      db 'C:\I16\B.TXT', 0
s_nope   db 'C:\I16\NOPE.TXT', 0
s_long   db 'C:\I16\Long Name File.text', 0
s_long2  db 'C:\I16\Renamed Long File.text', 0
s_shortl db 'C:\I16\LONGNA~1.TEX', 0
s_rell   db 'long name file.text', 0
s_longpat db 'C:\I16\Long*', 0
s_nonepat db 'C:\I16\None*', 0
s_apat   db 'C:\I16\A*.TXT', 0
s_zzz    db 'C:\I16\*.ZZZ', 0
s_ldir   db 'C:\I16\Long Folder', 0
s_leaf   db 'Long Name File.text', 0
s_leaf2  db 'a+b=c.txt', 0
s_fcbfile db 'C:\I16\FCBTEST.TXT', 0
s_fcbnewfile db 'C:\I16\FCBNEW.TXT', 0
s_rootc  db 'C:\', 0
s_rootz  db 'Z:\', 0
s_wini   db 'C:\WINDOWS\WIN.INI', 0
s_rel    db 'a.txt', 0
s_dots   db 'C:\I16\..\WINDOWS\win.ini', 0
s_slash  db 'c:/windows', 0
s_zx     db 'Z:\X', 0
s_con    db 'CON', 0
s_wild   db 'C:\I16\*.*', 0
s_trunc  db 'C:\I16\abcdefghij.extension', 0
s_empty  db 0
s_nodir  db 'C:\NODIR\X.TXT', 0
s_p1     db ' c:file.txt', 0
s_p2     db '*.d?c', 0
s_p3     db 'x:a', 0
s_p4     db 'abcdefghij.extension x', 0
s_p5     db ';;name.ext', 0
s_p6     db 'c:', 0
s_p7     db 'a.b', 0
s_p8     db '"quoted', 0
s_p9     db '.txt', 0
s_upper  db 'ab', 84h, 'z', 0
s_upper2 db 'mixed', 0
s_upper3 db 'q', 81h, 'rs', 0
s_upper4 db 'name.', 0
s_ten    db '0123456789', 0
s_msdos  db 'MS-DOS', 0
s_dollar db '$'
s_noexe  db 'C:\I16\NONE.EXE', 0
s_notepad db 'C:\WINDOWS\NOTEPAD.EXE', 0
s_npclass db 'Notepad', 0
n_fcb    db 'FCBTEST TXT'
n_fcbnew db 'FCBNEW  TXT'
n_fcbwild db 'A       ???'
n_fcba   db 'A       TXT'
n_label  db 'NEO98LABEL '
n_label2 db 'RENAMED    '
exec_tail db 0, 13
exec_show dw 2, 1
exec_block dw 0, exec_tail, 0, exec_show, 0, 0, 0
instance dw 0
file     dw 0
com      dw 0
serial   db 0
c_name   dw 0
c_mask   dw 0
c_dk     dw 0
c_dn     dw 0
c_do     dw 0
c_es     dw 0
c_ds     dw 0
r_ax     dw 0
r_bx     dw 0
r_cx     dw 0
r_dx     dw 0
r_si     dw 0
r_di     dw 0
r_es     dw 0
r_ds     dw 0
r_fl     dw 0
v_value  dw 0
v_ax     dw 0
fpu      dw 0
vif      dw 0, 0, 0, 0
time2    dw 0, 0
h1       dw 0
h2       dw 0
find     dw 0
block    dw 0
psp      dw 0
sel      dw 0
cd       dw 0
called   dw 0
t0       dw 0
old60    dw 0, 0
old61    dw 0, 0
old66    dw 0, 0
old_exc  dw 0, 0
time_cx  dw 0
time_dx  dw 0
date_cx  dw 0
date_dx  dw 0
date_al  dw 0
rtc_cx   dw 0
rtc_dx   dw 0
ticks    dw 0, 0
linear   dw 0, 0
handle32 dw 0, 0
watch_handle dw 0
watch    dw 0
ftime    dw 0, 0, 0, 0
packet   dw 0, 0, 0, 0, 0
dpl      times 22 db 0
rmcs     times 34h db 0
fcb      times 48 db 0
dta      times 300 db 0
buf      times 512 db 0
line     times 512 db 0
skip_list times 512 db 0
data_end:

section fix
fix_end:
