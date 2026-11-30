; SPDX-License-Identifier: GPL-2.0-or-later
; The entries of the 16-bit GDI that Windows 95 added or that USER and
; NetMeeting call and no program of Windows 98 that runs reached
; (tools/test_gdi_entries_win16_host.py):
;
; enum     GDI.71 EnumObjects of the pens and brushes of a memory context,
;          with a procedure of this program
; clip     GDI.173 GetClipRgn, GDI.506 SetMetaRgn
; extent   GDI.188 GetTextExtentEx, GDI.615 GetCharacterPlacement
; palette  GDI.365 RealizeDefaultPalette
; pattern  GDI.445 CreateDIBPatternBrush
; emf      GDI.490 to 505: an enhanced metafile made, read, copied, saved,
;          loaded, rebuilt from its bits and one record played
; path     GDI.517 GetPath
; region   GDI.607 GetRegionData, GDI.608 ExtCreateRegion
; vis      GDI.73, 98, 102, 105, 129 to 131 (the visible region of a
;          context), 179 and 180 (its state), 190 to 192 (its hook)
;
; Each line goes to C:\GDIENT16.TXT and, when it opens, to COM1 (Windows
; 98 SE under QEMU runs it from tools/win16_fixture_chain.asm).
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

; KERNEL 1, USER 2, GDI 3
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro
%macro CALLM 2-*
%rotate 2
%rep %0 - 2
        push %1
%rotate 1
%endrep
        API %1, %2
%endmacro
%macro K 1-*
        CALLM 1, %{1:-1}
%endmacro
%macro U 1-*
        CALLM 2, %{1:-1}
%endmacro
%macro G 1-*
        CALLM 3, %{1:-1}
%endmacro

%macro SAY 1-*
[section data]
%%fmt:  db %1, 13, 10, 0
__SECT__
        mov [spsave], sp
%rep %0 - 1
%rotate -1
        push %1
%endrep
        push ds
        push word %%fmt
        push ds
        push word line
        API 2, 420                      ; wsprintf
        mov sp, [spsave]
        call put
%endmacro

%macro BOOL 0
        neg ax
        sbb ax, ax
        neg ax
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        push di
        API 2, 5                        ; InitApp
        mov [pbuf + 2], ds
        mov [pbuf2 + 2], ds
        mov [phex + 2], ds
        mov [poutstr + 2], ds
        K 83, ds, word outname, word 0  ; _lcreat
        mov [outfile], ax

        ; a memory context with a bitmap of the screen's format, 64 by 32
        G 52, word 0                    ; CreateCompatibleDC
        mov [mdc], ax
        U 66, word 0                    ; GetDC(NULL)
        mov [sdc], ax
        G 51, ax, word 64, word 32      ; CreateCompatibleBitmap
        mov [mbits], ax
        G 45, word [mdc], ax
        mov [oldbits], ax

        call enum
        call clip
        call extent
        call pattern
        call path
        call region
        ; The visible region and the hook of a context only where the
        ; program runs from C:\MEAS, the measuring boot of Windows: Neo98
        ; has no entries for them yet (docs/KNOWN-GAPS.md).
        mov byte [ofs], 136
        K 74, ds, word nextexe_self, ds, word ofs, word 0x4000   ; OpenFile(OF_EXIST)
        cmp ax, -1
        je .novis
        call vis
.novis:
        ; The metafiles last: in Windows 98 SE the program has twice ended
        ; with a fault on the way back from this part, after its last line.
        call emf

        G 45, word [mdc], word [oldbits]
        G 69, word [mbits]
        G 68, word [mdc]
        U 68, word 0, word [sdc]
        SAY "DONE16"
        K 81, word [outfile]            ; _lclose
        mov ax, 4c00h
        int 21h

; ----------------------------------------------------------------- enum
enum:   G 52, word 0                    ; a monochrome memory context
        mov [edc], ax
%macro ENUM 3
        mov word [ecount], 0
        mov word [elog], 0
        mov byte [hexline], 0
        mov word [etype], 10
%if %1 == 2
        mov word [etype], 8
%endif
        G 71, word [edc], word %1, cs, word enumproc, word 0, word %2
        SAY %3, ax, word [ecount], dword [phex]
%endmacro
        ENUM 1, 100, "enum pens=%d,calls=%u,%s"
        ENUM 2, 100, "enum brushes=%d,calls=%u,%s"
        ENUM 1, 1, "enum stop=%d,calls=%u,%s"
        ENUM 7, 100, "enum other=%d,calls=%u,%s"
        mov word [ecount], 0
        G 71, word [sdc], word 1, cs, word enumproc, word 0, word 1000
        SAY "enum screen pens=%u", word [ecount]
        G 68, word [edc]
        ret

; EnumObjectsProc(lpLogObject, lpData), Pascal, on the program's stack:
; the first three objects' first ten bytes in hex; 0 after lpData calls.
enumproc:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        push es
        mov ax, ss
        mov ds, ax
        inc word [ecount]
        cmp word [ecount], 3
        ja .counted
        mov di, [elog]
        add di, hexline
        push ds
        pop es
        push ds
        mov cx, [ss:etype]              ; ten bytes of a LOGPEN, eight of a LOGBRUSH
        lds si, [bp + 10]
.byte:  lodsb
        mov ah, al
        shr al, 4
        call nibble
        mov al, ah
        and al, 0fh
        call nibble
        loop .byte
        pop ds
        mov byte [di], ' '
        inc di
        mov byte [di], 0
        sub di, hexline
        mov [elog], di
.counted:
        mov ax, [ecount]
        cmp ax, [bp + 6]
        mov ax, 1
        jb .more
        xor ax, ax
.more:  pop es
        pop di
        pop si
        pop ds
        pop bp
        retf 8

; nibble: the hex digit of AL at es:di.
nibble: add al, '0'
        cmp al, '9'
        jbe .digit
        add al, 'a' - '0' - 10
.digit: stosb
        ret

; ----------------------------------------------------------------- clip
clip:   G 173, word [mdc]               ; GetClipRgn
        SAY "cliprgn none=%u", ax
        G 64, word 1, word 2, word 30, word 20   ; CreateRectRgn
        mov [rgn], ax
        G 44, word [mdc], ax            ; SelectClipRgn
        SAY "selectclip=%u", ax
        G 173, word [mdc]
        mov [r1], ax
        BOOL
        mov [r2], ax
        mov ax, [r1]
        cmp ax, [rgn]
        mov ax, 0
        jne .copy
        inc ax
.copy:  mov [r3], ax
        mov dword [rect], 0x55555555
        mov dword [rect + 4], 0x55555555
        G 134, word [r1], ds, word rect ; GetRgnBox
        SAY "cliprgn=%u,same=%u,box=%u,%d,%d,%d,%d", word [r2], word [r3], ax, word [rect], word [rect + 2], word [rect + 4], word [rect + 6]
        G 506, word [mdc]               ; SetMetaRgn
        SAY "metargn=%u", ax
        G 173, word [mdc]
        BOOL
        mov [r1], ax
        G 77, word [mdc], ds, word rect ; GetClipBox
        SAY "after metargn clip=%u,box=%u,%d,%d,%d,%d", word [r1], ax, word [rect], word [rect + 2], word [rect + 4], word [rect + 6]
        G 44, word [mdc], word 0
        G 173, word [mdc]
        BOOL
        mov [r1], ax
        G 77, word [mdc], ds, word rect
        SAY "cleared clip=%u,box=%u,%d,%d,%d,%d", word [r1], ax, word [rect], word [rect + 2], word [rect + 4], word [rect + 6]
        G 69, word [rgn]
        ret

; ----------------------------------------------------------------- extent
extent: G 87, word 13                   ; SYSTEM_FONT
        G 45, word [mdc], ax
        mov [oldfont], ax
        mov cx, 16
        mov di, dxs
        push ds
        pop es
        mov ax, 0x5555
        rep stosw
        mov word [fit], 0x5555
        G 188, word [mdc], ds, word t_hello, word 11, word 30, ds, word fit, ds, word dxs, word 0
        SAY "extentex=%u,%u,fit=%d,dx=%d,%d,%d,%d,%d", ax, dx, word [fit], word [dxs], word [dxs + 2], word [dxs + 4], word [dxs + 6], word [dxs + 20]
        mov word [fit], 0x5555
        G 188, word [mdc], ds, word t_hello, word 11, word -1, ds, word fit, word 0, word 0, word 0
        SAY "extentex nomax=%u,%u,fit=%d", ax, dx, word [fit]
        G 188, word [mdc], ds, word t_hello, word 11, word 30, ds, word fit, ds, word dxs, word 0x20
        SAY "extentex flag20=%u,%u", ax, dx
        ; GetCharacterPlacement with the order, the widths and the caret
        mov cx, 0x30
        mov di, gcp
        push ds
        pop es
        xor ax, ax
        rep stosb
        mov word [gcp], 32
        mov word [gcp + 4], outstr
        mov [gcp + 6], ds
        mov word [gcp + 8], order
        mov [gcp + 10], ds
        mov word [gcp + 12], dxs
        mov [gcp + 14], ds
        mov word [gcp + 16], carets
        mov [gcp + 18], ds
        mov word [gcp + 28], 11
        mov byte [outstr], 0
        G 615, word [mdc], ds, word t_hello, word 11, word 0, ds, word gcp, dword 0
        SAY "placement=%u,%u,glyphs=%u,fit=%u,out=%s", ax, dx, word [gcp + 28], word [gcp + 30], dword [poutstr]
        SAY "placement order=%u,%u,%u,dx=%d,%d,%d,caret=%d,%d,%d", word [order], word [order + 2], word [order + 20], word [dxs], word [dxs + 2], word [dxs + 20], word [carets], word [carets + 2], word [carets + 20]
        mov word [gcp + 28], 11
        G 615, word [mdc], ds, word t_hello, word 11, word 30, ds, word gcp, dword 0x80000   ; GCP_MAXEXTENT
        SAY "placement max=%u,%u,glyphs=%u,fit=%u", ax, dx, word [gcp + 28], word [gcp + 30]
        G 45, word [mdc], word [oldfont]
        G 365, word [mdc]                       ; RealizeDefaultPalette
        SAY "realizedefault memory=%u", ax
        G 365, word [sdc]
        SAY "realizedefault screen=%u", ax
        ret

; ----------------------------------------------------------------- pattern
; An 8 by 8 DIB of one bit: red where the bit is set, blue elsewhere, the
; rows alternating 55h and AAh.
pattern:
        K 15, word 0x42, dword 40 + 8 + 32     ; GlobalAlloc(GHND)
        mov [hdib], ax
        K 18, ax                        ; GlobalLock
        mov es, dx
        mov di, ax
        mov si, dib
        mov cx, 40 + 8 + 32
        rep movsb
        K 19, word [hdib]               ; GlobalUnlock
        G 445, word [hdib], word 0      ; CreateDIBPatternBrush(DIB_RGB_COLORS)
        mov [brush], ax
        BOOL
        mov [r1], ax
        mov dword [lb], 0x55555555
        mov dword [lb + 4], 0x55555555
        G 82, word [brush], word 8, ds, word lb    ; GetObject
        mov bx, [lb + 6]
        cmp bx, [hdib]
        mov bx, 0
        jne .other
        inc bx
.other: SAY "dibbrush=%u,object=%u,style=%u,color=%lx,dib=%u", word [r1], ax, word [lb], dword [lb + 2], bx
        mov word [rect], 0
        mov word [rect + 2], 0
        mov word [rect + 4], 16
        mov word [rect + 6], 8
        U 81, word [mdc], ds, word rect, word [brush]   ; FillRect
        G 83, word [mdc], word 0, word 0
        mov [c0], ax
        mov [c0 + 2], dx
        G 83, word [mdc], word 1, word 0
        mov [c1], ax
        mov [c1 + 2], dx
        G 83, word [mdc], word 0, word 1
        mov [c2], ax
        mov [c2 + 2], dx
        G 83, word [mdc], word 9, word 0
        SAY "dibbrush pixels=%lx,%lx,%lx,%lx", dword [c0], dword [c1], dword [c2], ax, dx
        G 69, word [brush]
        G 445, word 0, word 0
        SAY "dibbrush null=%u", ax
        K 21, word [hdib]               ; GlobalFree
        ret

; ----------------------------------------------------------------- emf
emf:    G 492, word 0, dword 0, dword 0, ds, word t_desc   ; CreateEnhMetaFile
        mov [edc], ax
        BOOL
        SAY "emf create=%u", ax
        cmp word [edc], 0
        jne .made
        ret
.made:  G 27, word [edc], word 2, word 3, word 20, word 15      ; Rectangle
        G 20, word [edc], word 5, word 30                        ; MoveTo
        G 502, word [edc], ds, word bez, word 4                  ; PolyBezier
        SAY "emf polybezier=%u", ax
        G 503, word [edc], ds, word bez + 4, word 3              ; PolyBezierTo
        SAY "emf polybezierto=%u", ax
        G 495, word [edc], dword 6, ds, word t_comment           ; GdiComment
        SAY "emf comment=%u", ax
        G 490, word [edc]               ; CloseEnhMetaFile
        mov [hemf], ax
        BOOL
        SAY "emf close=%u", ax
        mov ax, [hemf]
        call header
        mov cx, 40
        mov di, buf
        push ds
        pop es
        mov al, 'x'
        rep stosb
        G 498, word [hemf], dword 40, ds, word buf     ; GetEnhMetaFileDescription
        mov [r1], ax
        mov [r2], dx
        mov si, buf
        mov cx, 20
.desc:  cmp byte [si], 0
        jne .ch
        mov byte [si], '|'
.ch:    inc si
        loop .desc
        mov byte [buf + 20], 0
        SAY "emf description=%ld,%s", word [r1], word [r2], dword [pbuf]
        G 498, word [hemf], dword 0, dword 0
        SAY "emf description size=%ld", ax, dx
        G 497, word [hemf], dword 0, dword 0         ; GetEnhMetaFileBits
        mov [r1], ax
        SAY "emf bits size=%ld", ax, dx
        G 497, word [hemf], dword 2000, ds, word big
        SAY "emf bits=%ld", ax, dx
        ; the record types
        mov byte [hexline], 0
        xor si, si
        mov di, hexline
        push ds
        pop es
.rec:   cmp si, [r1]
        jae .recs
        mov ax, [big + si]
        call decimal
        mov al, ','
        stosb
        mov ax, [big + si + 4]
        or ax, ax
        jz .recs
        add si, ax
        jmp .rec
.recs:  mov byte [di], 0
        SAY "emf records=%s", dword [phex]
        G 501, word [hemf], word 16, ds, word buf      ; GetEnhMetaFilePaletteEntries
        SAY "emf palette=%ld", ax, dx
        G 501, word [hemf], word 0, dword 0
        SAY "emf palette count=%ld", ax, dx
        G 505, dword [r1z], ds, word big               ; SetEnhMetaFileBits
        mov [hemf2], ax
        call header
        G 491, word [hemf], dword 0                    ; CopyEnhMetaFile
        mov [hemf3], ax
        call header
        G 491, word [hemf], ds, word emfname
        mov [hemf4], ax
        BOOL
        SAY "emf copy file=%u", ax
        G 493, word [hemf4]                            ; DeleteEnhMetaFile
        G 496, ds, word emfname                        ; GetEnhMetaFile
        mov [hemf4], ax
        call header
        G 496, ds, word nosuch
        SAY "emf get none=%u", ax
        ; the Rectangle record played into the memory context
        G 87, word 0                    ; WHITE_BRUSH
        mov word [rect], 0
        mov word [rect + 2], 0
        mov word [rect + 4], 64
        mov word [rect + 6], 32
        U 81, word [mdc], ds, word rect, ax
        mov si, [big + 4]               ; the header's size: the first record after it
.find:  cmp si, [r1]
        jae .played
        cmp word [big + si], 43         ; EMR_RECTANGLE
        je .rect
        add si, [big + si + 4]
        jmp .find
.rect:  lea ax, [big + si]
        G 504, word [mdc], ds, word htable, ds, ax, dword 1
        SAY "emf play=%u", ax
.played:
        G 83, word [mdc], word 2, word 3
        mov [c0], ax
        mov [c0 + 2], dx
        G 83, word [mdc], word 10, word 10
        mov [c1], ax
        mov [c1 + 2], dx
        G 83, word [mdc], word 25, word 10
        SAY "emf pixels=%lx,%lx,%lx", dword [c0], dword [c1], ax, dx
        G 493, word [hemf]
        SAY "emf delete=%u", ax
        G 493, word [hemf2]
        G 493, word [hemf3]
        G 493, word [hemf4]
        G 493, word [hemf]
        SAY "emf delete again=%u", ax
        mov byte [ofs], 136
        K 74, ds, word emfname, ds, word ofs, word 0x200   ; OpenFile(OF_DELETE)
        SAY "emf end"
        ret

; header: GetEnhMetaFileHeader of the metafile AX.
header: mov [r3], ax
        mov cx, 100
        mov di, hdr
        push ds
        pop es
        mov al, 0x55
        rep stosb
        G 499, word [r3], dword 100, ds, word hdr
        SAY "emf header=%ld,type=%lu,size=%lu,bounds=%ld,%ld,%ld,%ld,bytes=%lu,records=%lu,handles=%u,desc=%lu,%lu,palette=%lu", ax, dx, dword [hdr], dword [hdr + 4], dword [hdr + 8], dword [hdr + 12], dword [hdr + 16], dword [hdr + 20], dword [hdr + 48], dword [hdr + 52], word [hdr + 56], dword [hdr + 60], dword [hdr + 64], dword [hdr + 68]
        ret

; decimal: AX as decimal at es:di.
decimal:
        push bx
        push cx
        push dx
        mov bx, 10
        xor cx, cx
.div:   xor dx, dx
        div bx
        push dx
        inc cx
        or ax, ax
        jnz .div
.put:   pop ax
        add al, '0'
        stosb
        loop .put
        pop dx
        pop cx
        pop bx
        ret

; ----------------------------------------------------------------- path
path:   SAY "path begin"
        G 512, word [mdc]               ; BeginPath
        G 20, word [mdc], word 2, word 3
        G 19, word [mdc], word 20, word 3   ; LineTo
        G 19, word [mdc], word 20, word 12
        G 513, word [mdc]               ; CloseFigure
        G 514, word [mdc]               ; EndPath
        SAY "path end=%u", ax
        G 517, word [mdc], dword 0, dword 0, dword 0   ; GetPath
        SAY "path count=%ld", ax, dx
        mov cx, 100
        mov di, buf
        push ds
        pop es
        mov al, 0x55
        rep stosb
        G 517, word [mdc], ds, word buf, ds, word buf + 80, dword 8
        SAY "path=%ld,%lx,%lx,%lx,%lx,%lx,%lx,types=%lx", ax, dx, dword [buf], dword [buf + 4], dword [buf + 8], dword [buf + 12], dword [buf + 16], dword [buf + 20], dword [buf + 80]
        G 517, word [mdc], ds, word buf, ds, word buf + 80, dword 2
        SAY "path small=%ld", ax, dx
        ret

; ----------------------------------------------------------------- region
region: G 64, word 1, word 2, word 30, word 20
        mov [rgn], ax
        G 64, word 10, word 15, word 40, word 25
        mov [rgn2], ax
        G 47, word [rgn], word [rgn], word [rgn2], word 2  ; CombineRgn(RGN_OR)
        SAY "region combine=%u", ax
        G 607, word [rgn], dword 0, dword 0             ; GetRegionData
        mov [r1], ax
        SAY "regiondata size=%ld", ax, dx
        mov cx, 120
        mov di, big
        push ds
        pop es
        mov al, 0x55
        rep stosb
        G 607, word [rgn], dword 200, ds, word big
        SAY "regiondata=%ld,%lu,%lu,%lu,%lu,%ld,%ld,%ld,%ld", ax, dx, dword [big], dword [big + 4], dword [big + 8], dword [big + 12], dword [big + 16], dword [big + 20], dword [big + 24], dword [big + 28]
        SAY "regiondata rects=%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld", dword [big + 32], dword [big + 36], dword [big + 40], dword [big + 44], dword [big + 48], dword [big + 52], dword [big + 56], dword [big + 60]
        G 607, word [rgn], dword 8, ds, word big
        SAY "regiondata small=%ld", ax, dx
        G 608, dword 0, dword [r1z], ds, word big       ; ExtCreateRegion
        mov [rgn3], ax
        BOOL
        mov [r2], ax
        G 72, word [rgn], word [rgn3]   ; EqualRgn
        mov [r3], ax
        G 134, word [rgn3], ds, word rect
        SAY "extcreate=%u,equal=%u,box=%u,%d,%d,%d,%d", word [r2], word [r3], ax, word [rect], word [rect + 2], word [rect + 4], word [rect + 6]
        mov dword [big + 8], 99
        G 608, dword 0, dword [r1z], ds, word big
        BOOL
        SAY "extcreate bad=%u", ax
        G 69, word [rgn]
        G 69, word [rgn2]
        G 69, word [rgn3]
        ret

; ----------------------------------------------------------------- vis
vis:    G 87, word 4                    ; BLACK_BRUSH
        mov [brush], ax
        G 29, word [mdc], word 0, word 0, word 64, word 32, dword 0x00ff0062 ; PatBlt(WHITENESS)
        G 131, word [mdc]               ; InquireVisRgn
        mov [r1], ax
        BOOL
        mov [r2], ax
        G 134, word [r1], ds, word rect
        SAY "vis inquire=%u,box=%u,%d,%d,%d,%d", word [r2], ax, word [rect], word [rect + 2], word [rect + 4], word [rect + 6]
        G 129, word [mdc]               ; SaveVisRgn
        BOOL
        SAY "vis save=%u", ax
        G 98, word [mdc], word 2, word 3, word 20, word 12  ; IntersectVisRect
        SAY "vis intersect=%u", ax
        G 73, word [mdc], word 4, word 5, word 8, word 9    ; ExcludeVisRect
        SAY "vis exclude=%u", ax
        G 102, word [mdc], word 1, word 1                   ; OffsetVisRgn
        SAY "vis offset=%u", ax
        G 131, word [mdc]
        G 134, ax, ds, word rect
        SAY "vis box=%u,%d,%d,%d,%d", ax, word [rect], word [rect + 2], word [rect + 4], word [rect + 6]
        call visfill
        G 130, word [mdc]               ; RestoreVisRgn
        SAY "vis restore=%u", ax
        G 131, word [mdc]
        G 134, ax, ds, word rect
        SAY "vis box=%u,%d,%d,%d,%d", ax, word [rect], word [rect + 2], word [rect + 4], word [rect + 6]
        G 64, word 30, word 4, word 50, word 14
        mov [rgn], ax
        G 105, word [mdc], ax           ; SelectVisRgn
        SAY "vis select=%u", ax
        G 131, word [mdc]
        G 134, ax, ds, word rect
        SAY "vis box=%u,%d,%d,%d,%d", ax, word [rect], word [rect + 2], word [rect + 4], word [rect + 6]
        G 69, word [rgn]
        ; the state of a context
        G 179, word [mdc]               ; GetDCState
        mov [sdc2], ax
        BOOL
        SAY "dcstate get=%u", ax
        G 180, word [mdc], word [sdc2]  ; SetDCState
        SAY "dcstate set=%u", ax
        G 68, word [sdc2]
        ; the hook
        mov dword [val], 0x55555555
        G 191, word [mdc], ds, word val ; GetDCHook
        SAY "dchook get=%lx,%lx", ax, dx, dword [val]
        G 190, word [mdc], cs, word dchook, dword 0x1234
        SAY "dchook set=%u", ax
        G 191, word [mdc], ds, word val
        mov cx, cs
        sub dx, cx
        sub ax, dchook
        SAY "dchook get=%x,%x,%lx", dx, ax, dword [val]
        G 192, word [mdc], word 1       ; SetHookFlags(DCHF_INVALIDATEVISRGN)
        SAY "hookflags 1=%x", ax
        G 192, word [mdc], word 2       ; DCHF_VALIDATEVISRGN
        SAY "hookflags 2=%x", ax
        G 190, word [mdc], dword 0, dword 0
        SAY "dchook clear=%u", ax
        ret

; visfill: black over the whole bitmap through the visible region; the black
; pixels of the rows 3 and 6.
visfill:
        mov word [rect], 0
        mov word [rect + 2], 0
        mov word [rect + 4], 64
        mov word [rect + 6], 32
        U 81, word [mdc], ds, word rect, word [brush]
        mov word [n1], 0
        mov word [n2], 0
        mov word [px], 0
.col:   G 83, word [mdc], word [px], word 3
        or ax, dx
        jnz .w1
        inc word [n1]
.w1:    G 83, word [mdc], word [px], word 6
        or ax, dx
        jnz .w2
        inc word [n2]
.w2:    inc word [px]
        cmp word [px], 64
        jb .col
        SAY "vis fill row3=%u,row6=%u", word [n1], word [n2]
        ret

; DCHookProc(hDC, wCode, dwData, lParam), Pascal: nothing but TRUE.
dchook: mov ax, 1
        xor dx, dx
        retf 12

put:    mov si, line
put_text:
        K 90, ds, si                    ; lstrlen
        mov [plen], ax
        cmp word [outfile], -1
        je .nofile
        K 86, word [outfile], ds, si, word [plen] ; _lwrite
.nofile:
        ; COM1 is opened for each line, so a program that faults leaves the
        ; port to the next one of the measuring boot
        ; (tools/win16_fixture_chain.asm).
        K 85, ds, word comname, word 1  ; _lopen(COM1, OF_WRITE)
        cmp ax, -1
        je .done
        mov [com], ax
        K 86, ax, ds, si, word [plen]
        K 81, word [com]
.done:  ret
code_end:

section data
outfile  dw 0
com      dw -1
plen     dw 0
spsave   dw 0
pbuf     dw buf, 0
pbuf2    dw buf2, 0
phex     dw hexline, 0
poutstr  dw outstr, 0
mdc      dw 0
sdc      dw 0
sdc2     dw 0
edc      dw 0
mbits    dw 0
oldbits  dw 0
oldfont  dw 0
rgn      dw 0
rgn2     dw 0
rgn3     dw 0
brush    dw 0
hdib     dw 0
hemf     dw 0
hemf2    dw 0
hemf3    dw 0
hemf4    dw 0
ecount   dw 0
etype    dw 10
elog     dw 0
fit      dw 0
px       dw 0
n1       dw 0
n2       dw 0
r1z:
r1       dw 0
         dw 0
r2       dw 0
r3       dw 0
val      dd 0
c0       dd 0
c1       dd 0
c2       dd 0
rect     times 8 db 0
lb       times 8 db 0
htable   times 8 db 0
gcp      times 0x30 db 0
dxs      times 40 db 0
order    times 40 db 0
carets   times 40 db 0
outstr   times 40 db 0
ofs      times 136 db 0
hdr      times 100 db 0
; BITMAPINFOHEADER, two colours, eight rows
dib      dd 40, 8, 8
         dw 1, 1
         dd 0, 32, 0, 0, 0, 0
         db 0xff, 0, 0, 0               ; blue
         db 0, 0, 0xff, 0               ; red
         dd 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa
bez      dw 5, 30, 10, 20, 20, 40, 25, 30, 30, 20, 35, 35
outname  db 'C:\GDIENT16.TXT', 0
comname  db 'COM1', 0
nextexe_self db 'C:\MEAS\GDIENT16.EXE', 0
t_hello  db 'Hello world', 0
t_desc   db 'Neo', 0, 'Pic', 0, 0
t_comment db 'hello', 0
emfname  db 'C:\EMF16.EMF', 0
nosuch   db 'C:\NOSUCH16.EMF', 0
hexline  times 200 db 0
buf      times 200 db 0
buf2     times 40 db 0
line     times 600 db 0
big      times 2048 db 0
data_end:

section fix
fix_end:
