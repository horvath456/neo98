; SPDX-License-Identifier: GPL-2.0-or-later
; The third set of entries of the 16-bit KERNEL, USER, GDI, SHELL and TOOLHELP
; that Windows 98's own 16-bit programs and libraries reach
; (tools/test_windows_entries_win16_host.py runs it, started by
; tools/windows_entries3_fixture.c, which closes the boxes it opens).
;
; tasks    TOOLHELP TaskFirst and TaskNext: the module names of every task
; modules  TOOLHELP ModuleFirst, ModuleNext, ModuleFindName and
;          ModuleFindHandle: every module, its use count and its file
;          (MSINFO32's "16-bit Modules Loaded")
; global   TOOLHELP GlobalFirst, GlobalNext, GlobalEntryHandle,
;          GlobalEntryModule, GlobalInfo, SystemHeapInfo and MemManInfo
; charset  USER.831 TranslateCharsetInfo from a locale (TCI_SRCLOCALE,
;          MAINCP16)
; meta     GDI.175 EnumMetaFile and GDI.176 PlayMetaFileRecord of a metafile
;          of six records (OLECLI, RICHED), GDI.100 LineDDA (PKPD),
;          GDI.308 GetOutlineTextMetrics (RICHED), GDI.412
;          IsDCCurrentPalette (MSVIDEO), GDI.493 DeleteEnhMetaFile (DDEML)
; shgfi    SHELL.300 SHGetFileInfo (SYSDM)
; ioctl    SHELL.263 SH16To32DriveIoctl and SHELL.264 SH16To32Int2526
;          (DSKMAINT): a generic IOCTL and a read of sector 0
; format   SHELL.400 SHFormatDrive (File Manager) of C:, of a drive that is
;          not there and of A:
; k700     KERNEL.700 (COMPOBJ), three calls
;
; With a "d" in its command line the program instead opens a window that
; takes files (WS_EX_ACCEPTFILES) and writes what each WM_DROPFILES brings:
; the handle's size, its first bytes, the names and the point.
;
; Each line goes to C:\GAPS16.TXT (C:\DROP16.TXT for the drops); at the
; end the program makes C:\GAPS16.END (C:\DROP16.END).
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

; KERNEL 1, USER 2, GDI 3, SHELL 4, TOOLHELP 5
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro

; The arguments of a PASCAL call, in their order.
%macro ARGS 1-*
%rep %0
        push %1
%rotate 1
%endrep
%endmacro

; wsprintf (cdecl) of %1 with %2 words of arguments pushed before, then put.
%macro PRINT 2
        push ds
        push word %1
        push ds
        push word line
        API 2, 420
        add sp, 8 + 2 * %2
        call put
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask: ES:BX the command line
        mov [tail_seg], es
        mov [tail_off], bx
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        mov byte [mode], 0
        mov ax, [tail_seg]
        or ax, ax
        jz .mode_known
        mov es, ax
        mov bx, [tail_off]
        mov cx, 127
.scan:  mov al, [es:bx]
        or al, al
        jz .mode_known
        cmp al, 13
        je .mode_known
        cmp al, 'd'
        je .drop_mode
        inc bx
        loop .scan
        jmp .mode_known
.drop_mode:
        mov byte [mode], 1
        mov word [fout_at], fout_drop
        mov word [fend_at], fend_drop
.mode_known:
        ARGS ds, word [fout_at], word 0
        API 1, 83                       ; _lcreat
        mov [file], ax
        cmp byte [mode], 1
        jne tasks
        jmp drop

; --------------------------------------------------------------- tasks
tasks:  mov word [te], 0x28
        mov word [te + 2], 0
        mov byte [names], 0
        ARGS ds, word te
        API 5, 63                       ; TaskFirst
.next:  or ax, ax
        jz .done
        ARGS ds, word names, ds, word space
        API 1, 89                       ; lstrcat
        ARGS ds, word names, ds, word te + 26
        API 1, 89
        ARGS ds, word te
        API 5, 64                       ; TaskNext
        jmp .next
.done:  push ds
        push word names
        PRINT f_tasks, 2

; ------------------------------------------------------------- modules
        mov word [me], 0x114
        mov word [me + 2], 0
        mov word [count], 0
        ARGS ds, word me
        API 5, 59                       ; ModuleFirst
.mod:   or ax, ax
        jz .mods
        inc word [count]
        push ds
        push word me + 0x12
        push word [me + 0x10]
        push ds
        push word me + 4
        PRINT f_module, 5
        ARGS ds, word me
        API 5, 60                       ; ModuleNext
        jmp .mod
.mods:  push word [count]
        PRINT f_modules, 1
        ; ModuleFindName of KERNEL and of a name that is no module
        mov word [me], 0x114
        ARGS ds, word me, ds, word kernel_name
        API 5, 61                       ; ModuleFindName
        mov [n1], ax
        mov ax, [me + 0x0e]
        mov [n2], ax
        ARGS word 0, word [instance]
        API 1, 47                       ; GetModuleHandle(MAKEINTRESOURCE(instance)): the module
        mov [module], ax
        mov word [me], 0x114
        ARGS ds, word me, word [module]
        API 5, 62                       ; ModuleFindHandle
        mov [n3], ax
        mov word [me], 0x114
        ARGS ds, word me, ds, word nosuch_name
        API 5, 61
        push ax
        push ds
        push word me + 4
        push word [n3]
        mov ax, [n2]
        call nonzero_ax
        push ax
        push word [n1]
        PRINT f_modfind, 6

; -------------------------------------------------------------- global
        mov word [ge], 0x24
        mov word [ge + 2], 0
        mov word [count], 0
        mov word [count + 2], 0
        mov word [types], 0
        mov word [types + 2], 0
        ARGS ds, word ge, word 0        ; GLOBAL_ALL
        API 5, 51                       ; GlobalFirst
        mov [n1], ax
        ; the first entry's type and owner kind
        mov ax, [ge + 24]
        mov [first_type], ax
        mov ax, [n1]
.glob:  or ax, ax
        jz .globbed
        inc word [count]
        mov bx, [ge + 24]               ; wType
        cmp bx, 15
        ja .gnext
        mov cl, bl
        mov ax, 1
        shl ax, cl
        or [types], ax
.gnext: ARGS ds, word ge, word 0
        API 5, 52                       ; GlobalNext
        cmp word [count], 30000
        jb .glob
.globbed:
        push word [types]
        push word [count]
        push word [first_type]
        push word [n1]
        PRINT f_global, 4
        ; GlobalEntryHandle of the data segment
        push ds
        API 1, 21                       ; GlobalHandle(ds): AX the handle
        mov [n2], ax
        mov word [ge], 0x24
        ARGS ds, word ge, word [n2]
        API 5, 54                       ; GlobalEntryHandle
        mov [n1], ax
        mov ax, [ge + 22]               ; hOwner
        call owner_kind
        xor ah, ah
        push ax
        push word [ge + 24]             ; wType
        mov ax, [ge + 12]               ; hBlock
        cmp ax, [n2]
        mov ax, 0
        jne .gh
        inc ax
.gh:    push ax
        push word [n1]
        PRINT f_gentry, 4
        ; GlobalEntryHandle of a handle that is none
        mov word [ge], 0x24
        ARGS ds, word ge, word 0x0002
        API 5, 54
        push ax
        PRINT f_gnone, 1
        ; GlobalInfo
        mov word [gi], 10
        mov word [gi + 2], 0
        ARGS ds, word gi
        API 5, 53                       ; GlobalInfo
        mov [n1], ax
        mov ax, [gi + 4]
        call nonzero_ax
        push ax
        push word [n1]
        PRINT f_ginfo, 2
        ; SystemHeapInfo
        mov word [shi], 12
        mov word [shi + 2], 0
        ARGS ds, word shi
        API 5, 71
        mov [n1], ax
        mov ax, [shi + 10]
        call nonzero_ax
        push ax
        mov ax, [shi + 8]
        call nonzero_ax
        push ax
        mov ax, [shi + 6]
        call percent
        push ax
        mov ax, [shi + 4]
        call percent
        push ax
        push word [n1]
        PRINT f_heap, 5
        ; MemManInfo
        mov word [mmi], 42
        mov word [mmi + 2], 0
        ARGS ds, word mmi
        API 5, 72
        push word [mmi + 40]            ; wPageSize
        push ax
        PRINT f_memman, 2

; ------------------------------------------------------------- charset
        mov si, locales
.cs:    mov ax, [si]
        or ax, ax
        jz .csdone
        push si
        mov di, csi
        mov cx, 28
        mov al, 0x55
        push ds
        pop es
        rep stosb
        ARGS word 0, word [si], ds, word csi, word 0, word 0x1000
        API 2, 831                      ; TranslateCharsetInfo(lpSrc = the locale, lpCs, TCI_SRCLOCALE)
        mov [n1], ax
        mov si, csi
        mov cx, 28
        mov di, hex
        call hexdump
        pop si
        push si
        push ds
        push word hex
        push word [n1]
        push word [si]
        PRINT f_charset, 4
        pop si
        add si, 2
        jmp .cs
.csdone:

; ---------------------------------------------------------------- meta
        ARGS word 0, word 0
        API 3, 125                      ; CreateMetaFile(NULL)
        mov [mdc], ax
        ARGS word 0, word 1, word 0, word 0x00ff
        API 3, 61                       ; CreatePen(PS_SOLID, 1, red)
        mov [pen], ax
        ARGS word [mdc], word [pen]
        API 3, 45                       ; SelectObject
        ARGS word [mdc], word 1, word 2, word 30, word 40
        API 3, 27                       ; Rectangle
        ARGS word [mdc], word 10, word 10
        API 3, 20                       ; MoveTo
        ARGS word [mdc], word 20, word 30
        API 3, 19                       ; LineTo
        ARGS word [mdc], word 0x00ff, word 0
        API 3, 9                        ; SetTextColor(blue)
        ARGS word [mdc]
        API 3, 126                      ; CloseMetaFile
        mov [hmf], ax
        ARGS word [pen]
        API 3, 69                       ; DeleteObject
        ARGS word 0
        API 2, 66                       ; GetDC(NULL)
        mov [sdc], ax
        ARGS word [sdc]
        API 3, 52                       ; CreateCompatibleDC
        mov [cdc], ax
        ARGS word [sdc], word 40, word 50
        API 3, 51                       ; CreateCompatibleBitmap
        mov [bitmap], ax
        ARGS word [cdc], word [bitmap]
        API 3, 45
        mov [oldbmp], ax
        ARGS word [cdc], word 0, word 0, word 40, word 50, word 0x00ff, word 0x0062
        API 3, 29                       ; PatBlt WHITENESS
        mov byte [trace], 0
        mov word [calls], 0
        mov word [stop_at], 0
        mov word [played], 0
        ARGS word [cdc], word [hmf], cs, word meta_callback, word 0x1234, word 0x5678
        API 3, 175                      ; EnumMetaFile
        push ds
        push word trace
        push word [played]
        push ax
        PRINT f_meta, 4
        push ds
        push word record_hex
        PRINT f_meta_record, 2
        ; what the records drew: the line, the red frame, the inside
        mov si, points
        mov byte [trace], 0
.px:    mov ax, [si]
        cmp ax, -1
        je .pxdone
        push si
        ARGS word [cdc], word [si], word [si + 2]
        API 3, 83                       ; GetPixel
        push dx
        push ax
        push ds
        push word piece_px
        push ds
        push word piece
        API 2, 420
        add sp, 12
        ARGS ds, word trace, ds, word piece
        API 1, 89
        pop si
        add si, 4
        jmp .px
.pxdone:
        push ds
        push word trace
        PRINT f_pixels, 2
        ; a callback that answers 0 at the second record
        mov byte [trace], 0
        mov word [calls], 0
        mov word [stop_at], 2
        ARGS word [cdc], word [hmf], cs, word meta_callback, word 0, word 0
        API 3, 175
        push ds
        push word trace
        push ax
        PRINT f_meta_stop, 3
        ARGS word [hmf]
        API 3, 127                      ; DeleteMetaFile
        ; LineDDA
        mov si, ddas
.dda:   cmp word [si], -1
        je .ddadone
        push si
        mov byte [trace], 0
        ARGS word [si], word [si + 2], word [si + 4], word [si + 6], cs, word dda_callback, word 0x0102, word 0x0304
        API 3, 100                      ; LineDDA
        pop si
        push si
        push ds
        push word trace
        push word [si + 6]
        push word [si + 4]
        push word [si + 2]
        push word [si]
        PRINT f_dda, 6
        pop si
        add si, 8
        jmp .dda
.ddadone:
        ; GetOutlineTextMetrics of Arial at 20 pixels and of the System font
        ARGS word -20, word 0, word 0, word 0, word 400, word 0, word 0, word 0, word 0, word 0, word 0, word 0, word 0, ds, word arial
        API 3, 56                       ; CreateFont
        mov [font], ax
        ARGS word [cdc], word [font]
        API 3, 45
        mov [oldfont], ax
        ARGS word [cdc], word 0, word 0, word 0
        API 3, 308                      ; GetOutlineTextMetrics(hdc, 0, NULL)
        mov [n1], ax
        mov di, otm
        mov cx, 512
        mov al, 0xcc
        push ds
        pop es
        rep stosb
        ARGS word [cdc], word [n1], ds, word otm
        API 3, 308
        mov [n2], ax
        push word [n2]
        push word [n1]
        PRINT f_otm, 2
        ; the structure in pieces of 64 bytes
        xor si, si
.otm:   cmp si, [n1]
        jae .otmdone
        cmp si, 512
        jae .otmdone
        push si
        mov cx, [n1]
        sub cx, si
        cmp cx, 64
        jbe .otmlen
        mov cx, 64
.otmlen:
        lea ax, [otm + si]
        mov si, ax
        mov di, hex
        call hexdump
        pop si
        push si
        push ds
        push word hex
        push si
        PRINT f_otm_bytes, 3
        pop si
        add si, 64
        jmp .otm
.otmdone:
        ARGS word [cdc], word [oldfont]
        API 3, 45
        ARGS word [font]
        API 3, 69
        ARGS word [cdc], word 0, word 0, word 0
        API 3, 308                      ; with the System font
        push ax
        PRINT f_otm_system, 1
        ; IsDCCurrentPalette
        ARGS word [sdc]
        API 3, 412
        mov [n1], ax
        ARGS word [cdc]
        API 3, 412
        push ax
        push word [n1]
        PRINT f_palette, 2
        ; DeleteEnhMetaFile of no handle
        ARGS word 0
        API 3, 493
        push ax
        PRINT f_emf, 1
        ARGS word [cdc], word [oldbmp]
        API 3, 45
        ARGS word [bitmap]
        API 3, 69
        ARGS word [cdc]
        API 3, 68                       ; DeleteDC
        ARGS word 0, word [sdc]
        API 2, 68                       ; ReleaseDC

; --------------------------------------------------------------- shgfi
        mov si, shgfi_cases
.gfi:   cmp word [si], 0
        je .gfidone
        push si
        mov di, sfi
        mov cx, 348
        xor al, al
        push ds
        pop es
        rep stosb
        ; SHGetFileInfo(path, attributes, psfi, cb, flags)
        mov bx, sfi
        cmp word [si + 6], 0
        jne .gfibuf
        xor bx, bx
.gfibuf:
        mov dx, ds
        or bx, bx
        jnz .gfiptr
        xor dx, dx
.gfiptr:
        ARGS ds, word [si], word 0, word [si + 2], dx, bx, word [si + 6], word [si + 4]
        API 4, 300
        pop si
        mov [n1], ax
        mov [n2], dx
        mov ax, [sfi]                   ; hIcon
        mov [n3], ax
        call nonzero_ax
        push si
        push ds
        push word sfi + 268             ; szTypeName
        push ds
        push word sfi + 8               ; szDisplayName
        push word [sfi + 6]
        push word [sfi + 4]             ; dwAttributes
        push word [sfi + 2]             ; iIcon
        push ax
        push word [n2]
        push word [n1]
        push ds
        push word [si + 8]              ; the name of the case
        PRINT f_shgfi, 12
        pop si
        cmp word [n3], 0
        je .gfinext
        push si
        ARGS word [n3]
        API 2, 457                      ; DestroyIcon
        pop si
.gfinext:
        add si, 10
        jmp .gfi
.gfidone:

; --------------------------------------------------------------- ioctl
        mov si, ioctl_cases
.io:    cmp word [si], -1
        je .iodone
        push si
        mov di, buffer
        mov cx, 64
        xor al, al
        push ds
        pop es
        rep stosb
        mov al, [si + 4]
        mov [buffer], al
        ARGS word [si], word [si + 2], ds, word buffer
        API 4, 263                      ; SH16To32DriveIoctl(drive, function, buffer)
        mov [n1], ax
        mov si, buffer
        mov cx, 16
        mov di, hex
        call hexdump
        pop si
        push si
        push ds
        push word hex
        push word [n1]
        push word [si + 2]
        push word [si]
        PRINT f_ioctl, 5
        pop si
        add si, 6
        jmp .io
.iodone:
        mov si, sector_cases
.sec:   cmp word [si], -1
        je .secdone
        push si
        mov di, buffer
        mov cx, 512
        mov al, 0xee
        push ds
        pop es
        rep stosb
        ARGS word [si], word 25, ds, word buffer, word 1, word [si + 4], word [si + 2]
        API 4, 264                      ; SH16To32Int2526(drive, 25, buffer, count, sector)
        mov [n1], ax
        mov [n2], dx
        mov si, buffer
        mov cx, 16
        mov di, hex
        call hexdump
        pop si
        push si
        push ds
        push word hex
        push word [n2]
        push word [n1]
        push word [si + 4]
        push word [si + 2]
        push word [si]
        PRINT f_sector, 7
        pop si
        add si, 6
        jmp .sec
.secdone:

; -------------------------------------------------------------- format
        mov si, format_drives
.fmt:   cmp word [si], -1
        je .fmtdone
        push si
        ARGS word 0, word [si], word 0xffff, word 0
        API 4, 400                      ; SHFormatDrive(hwnd, drive, SHFMT_ID_DEFAULT, 0)
        pop si
        push si
        push dx
        push ax
        push word [si]
        PRINT f_format, 3
        pop si
        add si, 2
        jmp .fmt
.fmtdone:

; ------------------------------------------------------------- kernel2
        ARGS ds, word user_name
        API 1, 47                       ; GetModuleHandle("USER")
        mov [n4], ax
        ARGS word [n4]
        API 1, 138                      ; GetHeapSpaces(USER)
        mov [n1], ax
        mov [n2], dx
        ARGS ds, word gdi_name
        API 1, 47
        ARGS ax
        API 1, 138                      ; GetHeapSpaces(GDI)
        push dx
        push ax
        push word [n2]
        push word [n1]
        PRINT f_heapspaces, 4
        ARGS word 0
        API 1, 35                       ; GetTaskQueue(0)
        call nonzero_ax
        mov [n1], ax
        ARGS word 0, word 0
        API 1, 32                       ; SetPriority(0, 0)
        mov [n2], ax
        API 1, 28                       ; GlobalMasterHandle
        or ax, dx
        call nonzero_ax
        push ax
        push word [n2]
        push word [n1]
        PRINT f_kernel2, 3
        ARGS word [n4], word 0, word 420
        API 1, 50                       ; GetProcAddress(USER, 420)
        mov di, buffer
        mov cx, 16
        push ax
        xor al, al
        push ds
        pop es
        rep stosb
        pop ax
        ARGS dx, ax, ds, word buffer
        API 1, 104                      ; GetCodeInfo(wsprintf, buffer)
        mov [n1], ax
        mov si, buffer
        mov cx, 12
        mov di, hex
        call hexdump
        push ds
        push word hex
        push word [n1]
        PRINT f_codeinfo, 3

; ---------------------------------------------------------------- k700
        mov ax, 0x1234
        API 1, 700
        mov [n1], ax
        mov ax, 0x1234
        API 1, 700
        mov [n2], ax
        mov ax, 0x2222
        API 1, 700
        mov [n3], ax
        push word [n3]
        push word [n2]
        push word [n1]
        PRINT f_k700, 3

finish: mov si, done
        call put_text
        ARGS word [file]
        API 1, 81                       ; _lclose
        ARGS ds, word [fend_at], word 0
        API 1, 83                       ; _lcreat: the end mark
        push ax
        API 1, 81
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; ---------------------------------------------------------------- drop
drop:   mov word [wc], 0                ; style
        mov word [wc + 2], drop_procedure
        mov word [wc + 4], cs
        mov word [wc + 6], 0
        mov word [wc + 8], 0
        mov ax, [instance]
        mov [wc + 10], ax
        mov word [wc + 12], 0
        mov word [wc + 14], 0
        mov word [wc + 16], 6           ; COLOR_WINDOW + 1
        mov word [wc + 18], 0
        mov word [wc + 20], 0
        mov word [wc + 22], drop_class
        mov [wc + 24], ds
        ARGS ds, word wc
        API 2, 57                       ; RegisterClass
        ARGS word 0, word 0x0010, ds, word drop_class, ds, word drop_class, word 0x10cf, word 0, word 30, word 30, word 300, word 200, word 0, word 0, word [instance], word 0, word 0
        API 2, 452                      ; CreateWindowEx(WS_EX_ACCEPTFILES)
        mov [window], ax
.loop:  ARGS ds, word msg, word 0, word 0, word 0
        API 2, 108                      ; GetMessage
        or ax, ax
        jz .quit
        ARGS ds, word msg
        API 2, 113                      ; TranslateMessage
        ARGS ds, word msg
        API 2, 114                      ; DispatchMessage
        jmp .loop
.quit:  jmp finish

; LRESULT FAR PASCAL drop_procedure(HWND, UINT, WPARAM, LPARAM)
drop_procedure:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        push ss
        pop ds
        mov ax, [bp + 12]               ; the message
        cmp ax, 0x233
        je .drop
        cmp ax, 2                       ; WM_DESTROY
        jne .default
        ARGS word 0
        API 2, 6                        ; PostQuitMessage
        xor ax, ax
        xor dx, dx
        jmp .back
.default:
        ARGS word [bp + 14], word [bp + 12], word [bp + 10], word [bp + 8], word [bp + 6]
        API 2, 107                      ; DefWindowProc
        jmp .back
.drop:  mov ax, [bp + 10]
        mov [hdrop], ax
        ARGS word [hdrop]
        API 1, 20                       ; GlobalSize
        mov [n1], ax
        mov [n2], dx
        ARGS word [hdrop]
        API 1, 22                       ; GlobalFlags
        mov [n3], ax
        ; the first 24 bytes of the block
        mov byte [hex], 0
        ARGS word [hdrop]
        API 1, 18                       ; GlobalLock: DX:AX
        mov [n4], dx
        or dx, dx
        jz .nolock
        push ds
        mov es, dx
        mov si, ax
        mov cx, 24
        mov di, hex
        call hexdump_es
        pop ds
        ARGS word [hdrop]
        API 1, 19                       ; GlobalUnlock
.nolock:
        mov ax, [n4]
        call nonzero_ax
        push ds
        push word hex
        push ax
        push word [n3]
        push word [n2]
        push word [n1]
        mov ax, [hdrop]
        call nonzero_ax
        push ax
        PRINT f_drop, 7
        ; the names
        ARGS word [hdrop], word 0xffff, word 0, word 0, word 0
        API 4, 11                       ; DragQueryFile(h, -1)
        mov [count], ax
        mov byte [trace], 0
        xor si, si
.name:  cmp si, [count]
        jae .names
        cmp si, 4
        jae .names
        push si
        mov byte [name], 0
        ARGS word [hdrop], si, ds, word name, word 128
        API 4, 11
        push ds
        push word name
        push ax
        push ds
        push word piece_name
        push ds
        push word piece
        API 2, 420
        add sp, 14
        ARGS ds, word trace, ds, word piece
        API 1, 89
        pop si
        inc si
        jmp .name
.names: mov word [point], 0x5555
        mov word [point + 2], 0x5555
        ARGS word [hdrop], ds, word point
        API 4, 13                       ; DragQueryPoint
        push ax
        push word [point + 2]
        push word [point]
        push ds
        push word trace
        push word [count]
        PRINT f_drop_names, 6
        ARGS word [hdrop]
        API 4, 12                       ; DragFinish
        xor ax, ax
        xor dx, dx
.back:  pop di
        pop si
        pop ds
        pop bp
        retf 10

; ------------------------------------------------------------ callbacks

; int FAR PASCAL meta_callback(HDC, HANDLETABLE FAR *, METARECORD FAR *, int,
; LPARAM): the function and size of each record, played into the DC.
meta_callback:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        push ss
        pop ds
        inc word [calls]
        les bx, [bp + 12]               ; the record
        mov ax, [es:bx]
        mov dx, [es:bx + 2]
        mov cx, [es:bx + 4]
        cmp word [calls], 1
        jne .plain
        ; the bytes of the first record, beside its function and size
        push ds
        push es
        push bx
        push cx
        push ax
        push dx
        push si
        push di
        mov si, bx
        mov cx, 18
        mov di, record_hex
        call hexdump_es
        pop di
        pop si
        pop dx
        pop ax
        pop cx
        pop bx
        pop es
        pop ds
        push word [bp + 8]              ; lParam, the first time
        push word [bp + 6]
        push word [bp + 10]             ; nObj
        push dx
        push ax
        push cx
        push ds
        push word piece_meta_first
        push ds
        push word piece
        API 2, 420
        add sp, 20
        jmp .formatted
.plain: push word [bp + 10]
        push dx
        push ax
        push cx
        push ds
        push word piece_meta
        push ds
        push word piece
        API 2, 420
        add sp, 16
.formatted:
        ARGS ds, word trace, ds, word piece
        API 1, 89
        ; play it
        ARGS word [bp + 20], word [bp + 18], word [bp + 16], word [bp + 14], word [bp + 12], word [bp + 10]
        API 3, 176                      ; PlayMetaFileRecord
        add [played], ax
        mov ax, 1
        mov cx, [stop_at]
        cmp cx, [calls]
        jne .on
        xor ax, ax
.on:    pop di
        pop si
        pop ds
        pop bp
        retf 16

; void FAR PASCAL dda_callback(int x, int y, LPARAM)
dda_callback:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        push ss
        pop ds
        push word [bp + 10]
        push word [bp + 12]
        push ds
        push word piece_dda
        push ds
        push word piece
        API 2, 420
        add sp, 12
        ARGS ds, word trace, ds, word piece
        API 1, 89
        pop di
        pop si
        pop ds
        pop bp
        retf 8

; ------------------------------------------------------------- helpers

; nonzero_ax: AX becomes 1 when it is not zero.
nonzero_ax:
        or ax, ax
        jz .zero
        mov ax, 1
.zero:  ret

; percent: AX becomes 1 for a percentage from 1 to 100, else the value.
percent:
        or ax, ax
        jz .out
        cmp ax, 100
        ja .out
        mov ax, 1
.out:   ret

; owner_kind: AX is an owner; AL becomes m (the program's module), p (its
; PDB), 0 (none) or x.
owner_kind:
        mov bx, ax
        mov al, 'm'
        cmp bx, [module]
        je .done
        push bx
        API 1, 37                       ; GetCurrentPDB
        pop bx
        cmp ax, bx
        mov al, 'p'
        je .done
        mov al, '0'
        or bx, bx
        jz .done
        mov al, 'x'
.done:  ret

; hexdump: CX bytes at DS:SI as hex into DS:DI, with a zero after.
hexdump:
        push ds
        pop es
; hexdump_es: CX bytes at ES:SI into SS:DI (DS = SS in the callbacks).
hexdump_es:
.byte:  jcxz .end
        mov al, [es:si]
        mov ah, al
        shr al, 4
        call .digit
        mov al, ah
        and al, 15
        call .digit
        inc si
        dec cx
        jmp .byte
.end:   mov byte [ss:di], 0
        ret
.digit: add al, '0'
        cmp al, '9'
        jbe .put
        add al, 'a' - '9' - 1
.put:   mov [ss:di], al
        inc di
        ret

put:    mov si, line
put_text:
        push ds
        push si
        API 1, 90                       ; lstrlen
        mov cx, ax
        push word [file]
        push ds
        push si
        push cx
        API 1, 86                       ; _lwrite
        ret
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
instance dw 0
tail_seg dw 0
tail_off dw 0
mode     db 0, 0
file     dw 0
fout_at  dw fout
fend_at  dw fend
module   dw 0
window   dw 0
count    dd 0
types    dd 0
first_type dw 0
calls    dw 0
stop_at  dw 0
played   dw 0
n1       dw 0
n2       dw 0
n3       dw 0
n4       dw 0
mdc      dw 0
sdc      dw 0
cdc      dw 0
pen      dw 0
hmf      dw 0
bitmap   dw 0
oldbmp   dw 0
font     dw 0
oldfont  dw 0
hdrop    dw 0
point    dw 0, 0
te       times 0x28 db 0
me       times 0x114 db 0
ge       times 0x24 db 0
gi       times 10 db 0
shi      times 12 db 0
mmi      times 42 db 0
csi      times 28 db 0
wc       times 26 db 0
msg      times 18 db 0
; the locales of the charset lines
locales  dw 0x409, 0x419, 0x407, 0x411, 0x804, 0x404, 0x412, 0x408, 0x41f, 0x40d, 0x401, 0x41e, 0x415, 0x405, 0x425, 0
; the points of the metafile's picture: the line, the red frame, the inside
points   dw 10, 10, 15, 20, 1, 20, 29, 39, 5, 30, 0, 0, -1
; the lines of LineDDA: x1, y1, x2, y2
ddas     dw 1, 1, 6, 3, 5, 5, 2, 2, 3, 3, 3, 3, 0, 0, 0, 4, -1
; SHGetFileInfo: path, attributes, flags, cb, the name of the case
shgfi_cases dw path_windows, 0, 0x0e00, 348, c_dir
         dw path_notepad, 0, 0x4101, 348, c_icon
         dw path_notepad, 0, 0x2000, 0, c_exe
         dw path_nofile, 0x80, 0x0410, 348, c_usefile
         dw path_nofile, 0, 0x0400, 348, c_nofile
         dw path_windows, 0, 0x0200, 10, c_short
         dw 0
; SH16To32DriveIoctl: drive, function
ioctl_cases dw 2, 0x086f, 0x10, 2, 0x0860, 0, 2, 0x0866, 0, 19, 0x086f, 0x10, -1
; SH16To32Int2526: drive, sector (low, high)
sector_cases dw 2, 0, 0, 19, 0, 0, -1
format_drives dw 2, 20, 0, -1
fout     db 'C:\GAPS16.TXT', 0
fend     db 'C:\GAPS16.END', 0
fout_drop db 'C:\DROP16.TXT', 0
fend_drop db 'C:\DROP16.END', 0
space    db ' ', 0
kernel_name db 'KERNEL', 0
nosuch_name db 'NOSUCHMD', 0
arial    db 'Arial', 0
user_name db 'USER', 0
gdi_name db 'GDI', 0
drop_class db 'Gaps16Drop', 0
path_windows db 'C:\WINDOWS', 0
path_notepad db 'C:\WINDOWS\NOTEPAD.EXE', 0
path_nofile db 'C:\NOFILE.XYZ', 0
c_dir    db 'dir', 0
c_icon   db 'icon', 0
c_exe    db 'exe', 0
c_usefile db 'usefile', 0
c_nofile db 'nofile', 0
c_short  db 'short', 0
done     db 'DONE16C', 13, 10, 0
f_tasks  db 'tasks=%s', 13, 10, 0
f_module db 'module %s,%u,%s', 13, 10, 0
f_modules db 'modules=%u', 13, 10, 0
f_modfind db 'modfind=%u,%u,own=%u:%s,none=%u', 13, 10, 0
f_global db 'global=%u,first=%u,count=%u,types=%x', 13, 10, 0
f_gentry db 'gentry=%u,block=%u,type=%u,owner=%c', 13, 10, 0
f_gnone  db 'gentry.none=%u', 13, 10, 0
f_ginfo  db 'ginfo=%u,items=%u', 13, 10, 0
f_heap   db 'sysheap=%u,user=%u,gdi=%u,segments=%u,%u', 13, 10, 0
f_memman db 'memman=%u,page=%u', 13, 10, 0
f_charset db 'charset %x=%u:%s', 13, 10, 0
f_meta   db 'meta=%d,played=%u:%s', 13, 10, 0
f_meta_stop db 'meta.stop=%d:%s', 13, 10, 0
f_meta_record db 'meta.record=%s', 13, 10, 0
f_pixels db 'meta.pixels=%s', 13, 10, 0
f_dda    db 'dda %d,%d,%d,%d=%s', 13, 10, 0
f_otm    db 'otm=%u,%u', 13, 10, 0
f_otm_bytes db 'otm.%u=%s', 13, 10, 0
f_otm_system db 'otm.system=%u', 13, 10, 0
f_palette db 'palette=%u,%u', 13, 10, 0
f_emf    db 'emf=%u', 13, 10, 0
f_shgfi  db 'shgfi.%s=%lx,icon=%u,index=%d,attr=%lx,name=%s,type=%s', 13, 10, 0
f_ioctl  db 'ioctl %u,%x=%u:%s', 13, 10, 0
f_sector db 'sector %u,%lx=%lx:%s', 13, 10, 0
f_format db 'format %u=%lx', 13, 10, 0
f_k700   db 'k700=%x,%x,%x', 13, 10, 0
f_heapspaces db 'heapspaces=%x/%x,%x/%x', 13, 10, 0
f_kernel2 db 'taskqueue=%u,priority=%d,master=%u', 13, 10, 0
f_codeinfo db 'codeinfo=%u:%s', 13, 10, 0
f_drop   db 'drop=%u,size=%lu,flags=%x,lock=%u:%s', 13, 10, 0
f_drop_names db 'drop.names=%u:%s,point=%d,%d,client=%u', 13, 10, 0
piece_px db ' %lx', 0
piece_meta db ' %x:%lu:%u', 0
piece_meta_first db ' %x:%lu:%u@%lx', 0
record_hex times 40 db 0
piece_dda db ' %d,%d', 0
piece_name db ' %u:%s', 0
piece    times 300 db 0
trace    times 600 db 0
names    times 400 db 0
name     times 132 db 0
hex      times 140 db 0
sfi      times 352 db 0
buffer   times 520 db 0
otm      times 520 db 0
line     times 1100 db 0
data_end:

section fix
fix_end:
