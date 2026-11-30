; SPDX-License-Identifier: GPL-2.0-or-later
; The entries and messages of the 16-bit COMMCTRL that its own programs did
; not reach (tools/test_commctrl_win16_host.py):
;
; toolbar  COMMCTRL.7 CreateToolbar
; status   COMMCTRL.5 DrawStatusText into a memory context, three kinds of
;          border; the census of its pixels
; menu     COMMCTRL.3 ShowHideMenuCtl over a menu item and the toolbar
; drag     COMMCTRL.13 MakeDragList, 14 LBItemFromPt, 15 DrawInsert
; list     the messages of the 16-bit list view the earlier programs did not
;          send: the callback mask, string width, item positions, the view
;          rectangle, the origin, LVM_SORTITEMS with a compare procedure of
;          this program, the spacing, arrange, update, redraw, scroll, the
;          item count, the search string and the drag image
; tree     TVM_SORTCHILDRENCB with a compare procedure, TVM_CREATEDRAGIMAGE,
;          TVM_GETISEARCHSTRING
;
; Each line goes to C:\CCTL16.TXT and, when it opens, to COM1 (Windows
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

; KERNEL 1, USER 2, GDI 3, COMMCTRL 4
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
%macro C 1-*
        CALLM 4, %{1:-1}
%endmacro
; SendMessage(hwnd, message, wParam, lParam)
%macro SEND 4
        U 111, word %1, word %2, word %3, %4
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
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        mov [pbuf + 2], ds
        mov [pbuf2 + 2], ds
        K 83, ds, word outname, word 0  ; _lcreat
        mov [outfile], ax
        C 17                            ; InitCommonControls

        ; the parent: a top-level static with a menu
        U 41, ds, word c_static, ds, word t_parent, dword 0x10cf0000, word 20, word 20, word 400, word 300, word 0, word 0, word [instance], dword 0
        mov [parent], ax
        U 151                           ; CreateMenu
        mov [menu], ax
        U 411, ax, word 0, word 201, ds, word t_item     ; AppendMenu(MF_STRING)
        U 158, word [parent], word [menu]                 ; SetMenu
        U 124, word [parent]                              ; UpdateWindow

        call toolbar
        call status
        call menuctl
        call drag
        call list
        call tree

        U 53, word [parent]             ; DestroyWindow
        SAY "DONE16"
        K 81, word [outfile]            ; _lclose
        mov ax, 4c00h
        int 21h

; ----------------------------------------------------------------- toolbar
toolbar:
        G 48, word 48, word 16, word 1, word 1, dword 0     ; CreateBitmap 48x16, 1 bit
        mov [bitmap], ax
        C 7, word [parent], dword 0x50000000, word 301, word 3, word 0, word [bitmap], ds, word buttons, word 3
        mov [tool], ax
        BOOL
        SAY "toolbar=%u", ax
        cmp word [tool], 0
        je .done
        mov byte [buf], 0
        U 58, word [tool], ds, word buf, word 64           ; GetClassName
        SAY "toolbar class=%s", dword [pbuf]
        SEND [tool], 0x418, 0, dword 0                     ; TB_BUTTONCOUNT
        SAY "toolbar count=%u", ax
        U 33, word [tool], ds, word rect                   ; GetClientRect
        SAY "toolbar client=%d,%d", word [rect + 4], word [rect + 6]
        U 91, word [parent], word 301                      ; GetDlgItem
        cmp ax, [tool]
        mov ax, 0
        jne .notid
        inc ax
.notid: SAY "toolbar id=%u", ax
        SEND [tool], 0x40a, 101, dword 0                   ; TB_ISBUTTONCHECKED
        SAY "toolbar checked=%u", ax
        SEND [tool], 0x409, 102, dword 0                   ; TB_ISBUTTONENABLED
        SAY "toolbar enabled=%u", ax
.done:  ret

; ----------------------------------------------------------------- status
status: G 52, word 0                     ; CreateCompatibleDC(NULL)
        mov [mdc], ax
        U 66, word 0                     ; GetDC(NULL)
        mov [r1], ax
        G 51, ax, word 100, word 24      ; CreateCompatibleBitmap
        mov [mbits], ax
        U 68, word 0, word [r1]          ; ReleaseDC
        G 45, word [mdc], word [mbits]   ; SelectObject
        mov [oldbits], ax
        mov word [flags], 0
        call status_one
        mov word [flags], 0x100          ; SBT_NOBORDERS
        call status_one
        mov word [flags], 0x200          ; SBT_POPOUT
        call status_one
        G 45, word [mdc], word [oldbits]
        G 69, word [mbits]
        G 68, word [mdc]
        ret

status_one:
        mov word [rect], 0
        mov word [rect + 2], 0
        mov word [rect + 4], 100
        mov word [rect + 6], 24
        G 87, word 0                     ; WHITE_BRUSH
        U 81, word [mdc], ds, word rect, ax   ; FillRect
        mov word [rect + 4], 90
        mov word [rect + 6], 20
        C 5, word [mdc], ds, word rect, ds, word t_status, word [flags]
        mov word [cx_], 100
        mov word [cy_], 24
        mov ax, [mdc]
        call census
        SAY "status %x black=%u white=%u grey=%u light=%u other=%u", word [flags], word [n_black], word [n_white], word [n_grey], word [n_light], word [n_other]
        ret

; census: the pixels of the context AX over cx_ by cy_: black, white, grey,
; light grey and the rest.
census: mov [chdc], ax
        xor ax, ax
        mov [n_black], ax
        mov [n_white], ax
        mov [n_grey], ax
        mov [n_light], ax
        mov [n_other], ax
        mov word [py], 0
.row:   mov word [px], 0
.col:   G 83, word [chdc], word [px], word [py]          ; GetPixel
        or dx, dx
        jnz .high
        or ax, ax
        jnz .other
        inc word [n_black]
        jmp .next
.high:  cmp dx, 0xff
        jne .notwhite
        cmp ax, 0xffff
        jne .other
        inc word [n_white]
        jmp .next
.notwhite:
        cmp dx, 0x80
        jne .notgrey
        cmp ax, 0x8080
        jne .other
        inc word [n_grey]
        jmp .next
.notgrey:
        cmp dx, 0xc0
        jne .other
        cmp ax, 0xc0c0
        jne .other
        inc word [n_light]
        jmp .next
.other: inc word [n_other]
.next:  inc word [px]
        mov ax, [px]
        cmp ax, [cx_]
        jb .col
        inc word [py]
        mov ax, [py]
        cmp ax, [cy_]
        jb .row
        ret

; ----------------------------------------------------------------- menu
menuctl:
        mov ax, [menu]
        mov [info + 2], ax
        U 49, word [tool]                ; IsWindowVisible
        SAY "menuctl before visible=%u", ax
%macro TOGGLE 1
        C 3, word [parent], word %1, ds, word info
        mov [r1], ax
        U 250, word [menu], word 201, word 0               ; GetMenuState(MF_BYCOMMAND)
        and ax, 8
        mov [r2], ax
        U 49, word [tool]
        SAY "menuctl %u=%u,checked=%u,visible=%u", word %1, word [r1], word [r2], ax
%endmacro
        TOGGLE 201
        TOGGLE 201
        TOGGLE 999
        TOGGLE 0
        ret

; ----------------------------------------------------------------- drag
drag:   U 41, ds, word c_listbox, dword 0, dword 0x50800001, word 60, word 120, word 120, word 100, word [parent], word 302, word [instance], dword 0
        mov [lb], ax
        mov si, words
.add:   cmp byte [si], 0
        je .added
        push si
        U 111, word [lb], word 0x401, word 0, ds, si          ; LB_ADDSTRING, lParam ds:si
        pop si
.skip:  lodsb
        or al, al
        jnz .skip
        jmp .add
.added: SEND [lb], 0x40c, 0, dword 0     ; LB_GETCOUNT
        SAY "drag count=%u", ax
        U 118, ds, word t_dragmsg        ; RegisterWindowMessage
        BOOL
        SAY "drag message=%u", ax
        C 13, word [lb]                  ; MakeDragList
        SAY "drag make=%u", ax
        SEND [lb], 0x422, 0, dword 0     ; LB_GETITEMHEIGHT
        mov [itemh], ax
        SAY "drag itemheight=%u", ax
%macro ITEMAT 3
        mov word [pt], %1
        mov ax, %2
        mov [pt + 2], ax
        U 28, word [lb], ds, word pt     ; ClientToScreen
        C 14, word [lb], word [pt + 2], word [pt], word %3
        SAY "drag item %d,%d=%d", word %1, word [pt + 2], ax
%endmacro
        ITEMAT 5, 2, 0
        mov ax, [itemh]
        shl ax, 1
        add ax, 2
        mov [r3], ax
        ITEMAT 5, [r3], 0
        ITEMAT 5, -6, 0
        ITEMAT 200, 2, 0
        mov ax, [itemh]
        mov cx, 4
        mul cx
        add ax, 3
        mov [r3], ax
        ITEMAT 5, [r3], 0
        ; DrawInsert beside the list
        U 124, word [parent]
        mov cx, 300
        call pause
        U 66, word [parent]
        mov [r4], ax
        call strip
        SAY "drag before=%u", ax
        C 15, word [parent], word [lb], word 1
        call strip
        SAY "drag insert 1=%u", ax
        C 15, word [parent], word [lb], word 3
        call strip
        SAY "drag insert 3=%u", ax
        C 15, word [parent], word [lb], word -1
        call strip
        SAY "drag insert none=%u", ax
        U 68, word [parent], word [r4]
        U 53, word [lb]
        ret

; strip: in the parent's context r4, how many pixels of the strip left of
; the list (x 0 to 59, y 100 to 239) differ from the one at 0,100.
strip:  G 83, word [r4], word 0, word 100
        mov [c0], ax
        mov [c0 + 2], dx
        mov word [n_other], 0
        mov word [py], 100
.row:   mov word [px], 0
.col:   G 83, word [r4], word [px], word [py]
        cmp ax, [c0]
        jne .diff
        cmp dx, [c0 + 2]
        je .same
.diff:  inc word [n_other]
.same:  inc word [px]
        cmp word [px], 60
        jb .col
        inc word [py]
        cmp word [py], 240
        jb .row
        mov ax, [n_other]
        ret

; pause: CX milliseconds of PeekMessage, DispatchMessage and Yield.
pause:  mov [wlen], cx
        U 13
        mov [wstart], ax
.loop:  U 109, ds, word msg, word 0, word 0, word 0, word 1
        or ax, ax
        jz .yield
        U 114, ds, word msg              ; DispatchMessage
.yield: K 29
        U 13
        sub ax, [wstart]
        cmp ax, [wlen]
        jb .loop
        ret

; ----------------------------------------------------------------- list
list:   U 41, ds, word c_list, dword 0, dword 0x50000000, word 10, word 10, word 300, word 200, word [parent], word 303, word [instance], dword 0
        mov [lv], ax
        BOOL
        SAY "list=%u", ax
        cmp word [lv], 0
        jne .made
        ret
.made:  mov si, items
        xor di, di
.insert:
        cmp byte [si], 0
        je .inserted
        mov word [lvi], 5                ; LVIF_TEXT | LVIF_PARAM
        mov [lvi + 2], di
        mov word [lvi + 4], 0
        mov [lvi + 0x0a], si
        mov [lvi + 0x0c], ds
        mov al, [si]
        sub al, 'a' - 1
        xor ah, ah
        mov [lvi + 0x12], ax
        mov word [lvi + 0x14], 0
        push si
        push di
        U 111, word [lv], word 0x1007, word 0, ds, word lvi         ; LVM_INSERTITEM, lParam ds:lvi
        pop di
        pop si
.skip:  lodsb
        or al, al
        jnz .skip
        inc di
        jmp .insert
.inserted:
        SEND [lv], 0x1004, 0, dword 0    ; LVM_GETITEMCOUNT
        SAY "list count=%u", ax
        SEND [lv], 0x100a, 0, dword 0    ; LVM_GETCALLBACKMASK
        mov [r1], ax
        SEND [lv], 0x100b, 2, dword 0    ; LVM_SETCALLBACKMASK
        mov [r2], ax
        SEND [lv], 0x100a, 0, dword 0
        mov [r3], ax
        SEND [lv], 0x100b, 0, dword 0
        SAY "list callbackmask=%u,set=%u,%u", word [r1], word [r2], word [r3]
        U 111, word [lv], word 0x1011, word 0, ds, word t_abc         ; LVM_GETSTRINGWIDTH
        SAY "list stringwidth=%u", ax
        SEND [lv], 0x1011, 0, dword 0
        SAY "list stringwidth null=%u", ax
        call positions
        SEND [lv], 0x100f, 1, dword 0x00500028          ; LVM_SETITEMPOSITION(1, 40, 80)
        SAY "list setposition=%u", ax
        call positions
        SEND [lv], 0x1016, 0, dword 0    ; LVM_ARRANGE(LVA_DEFAULT)
        SAY "list arrange=%u", ax
        call positions
        mov dword [rect], 0x55555555
        mov dword [rect + 4], 0x55555555
        U 111, word [lv], word 0x1022, word 0, ds, word rect         ; LVM_GETVIEWRECT
        SAY "list viewrect=%u,%d,%d,%d,%d", ax, word [rect], word [rect + 2], word [rect + 4], word [rect + 6]
        mov dword [pt], 0x55555555
        U 111, word [lv], word 0x1029, word 0, ds, word pt         ; LVM_GETORIGIN
        SAY "list origin=%u,%d,%d", ax, word [pt], word [pt + 2]
        SEND [lv], 0x1028, 0, dword 0    ; LVM_GETCOUNTPERPAGE
        SAY "list countperpage=%u", ax
        SEND [lv], 0x1033, 0, dword 0    ; LVM_GETITEMSPACING
        SAY "list spacing=%u,%u", ax, dx
        SEND [lv], 0x1033, 1, dword 0
        SAY "list spacing small=%u,%u", ax, dx
        mov word [calls], 0
        U 111, word [lv], word 0x1030, word 0x1234, cs, word compare   ; LVM_SORTITEMS
        mov [r1], ax
        call order
        cmp word [calls], 2
        sbb ax, ax
        inc ax
        SAY "list sort=%u,called=%u,sort=%x,order=%s", word [r1], ax, word [csort], dword [pbuf]
        SEND [lv], 0x102a, 0, dword 0    ; LVM_UPDATE
        SAY "list update=%u", ax
        SEND [lv], 0x1015, 0, dword 2    ; LVM_REDRAWITEMS
        SAY "list redraw=%u", ax
        SEND [lv], 0x1014, 0, dword 0    ; LVM_SCROLL
        SAY "list scroll=%u", ax
        mov byte [buf], 'q'
        mov byte [buf + 1], 0
        U 111, word [lv], word 0x1034, word 0, ds, word buf         ; LVM_GETISEARCHSTRING
        SAY "list isearch=%u,%x", ax, word [buf]
        mov dword [pt], 0x55555555
        U 111, word [lv], word 0x1021, word 0, ds, word pt         ; LVM_CREATEDRAGIMAGE
        mov [r1], ax
        BOOL
        mov [r2], ax
        C 42, word [r1]                  ; ImageList_GetImageCount
        SAY "list dragimage=%u,count=%u,%d,%d", word [r2], ax, word [pt], word [pt + 2]
        C 41, word [r1]                  ; ImageList_Destroy
        SEND [lv], 0x102f, 100, dword 0  ; LVM_SETITEMCOUNT
        SAY "list setcount=%u", ax
        SEND [lv], 0x1004, 0, dword 0
        SAY "list count=%u", ax
        U 53, word [lv]
        ret

; positions: LVM_GETITEMPOSITION of the three items.
positions:
        xor si, si
.one:   mov dword [pt], 0x55555555
        push si
        U 111, word [lv], word 0x1010, word si, ds, word pt        ; LVM_GETITEMPOSITION
        pop si
        push si
        SAY "list position %u=%u,%d,%d", si, ax, word [pt], word [pt + 2]
        pop si
        inc si
        cmp si, 3
        jb .one
        ret

; order: the texts of the items in their order into buf.
order:  mov byte [buf], 0
        xor si, si
.one:   mov word [lvi], 1
        mov [lvi + 2], si
        mov word [lvi + 4], 0
        mov word [lvi + 0x0a], buf2
        mov [lvi + 0x0c], ds
        mov word [lvi + 0x0e], 32
        mov byte [buf2], 0
        push si
        U 111, word [lv], word 0x1005, word 0, ds, word lvi         ; LVM_GETITEM
        K 89, ds, word buf, ds, word buf2   ; lstrcat
        K 89, ds, word buf, ds, word t_comma
        pop si
        inc si
        cmp si, 3
        jb .one
        ret

; compare(lParam1, lParam2, lParamSort), Pascal, on the program's stack.
compare:
        push bp
        mov bp, sp
        push ds
        mov ax, ss
        mov ds, ax
        inc word [calls]
        mov ax, [bp + 6]
        mov [csort], ax
        mov ax, [bp + 14]
        sub ax, [bp + 10]
        cwd
        pop ds
        pop bp
        retf 12

; ----------------------------------------------------------------- tree
tree:   U 41, ds, word c_tree, dword 0, dword 0x50000000, word 10, word 10, word 200, word 200, word [parent], word 304, word [instance], dword 0
        mov [tv], ax
        BOOL
        SAY "tree=%u", ax
        cmp word [tv], 0
        jne .made
        ret
.made:  mov dword [tvi], 0xffff0000      ; TVI_ROOT
        mov dword [tvi + 4], 0xffff0002  ; TVI_LAST
        mov word [tvi + 8], 5            ; TVIF_TEXT | TVIF_PARAM
        mov word [tvi + 8 + 0x0a], t_root
        mov [tvi + 8 + 0x0c], ds
        mov dword [tvi + 8 + 0x16], 0
        U 111, word [tv], word 0x1100, word 0, ds, word tvi         ; TVM_INSERTITEM
        mov [root], ax
        mov [root + 2], dx
        mov si, items
.insert:
        cmp byte [si], 0
        je .inserted
        mov eax, [root]
        mov [tvi], eax
        mov [tvi + 8 + 0x0a], si
        mov al, [si]
        sub al, 'a' - 1
        xor ah, ah
        mov [tvi + 8 + 0x16], ax
        push si
        U 111, word [tv], word 0x1100, word 0, ds, word tvi
        pop si
.skip:  lodsb
        or al, al
        jnz .skip
        jmp .insert
.inserted:
        SEND [tv], 0x1105, 0, dword 0    ; TVM_GETCOUNT
        SAY "tree count=%u", ax
        mov eax, [root]
        mov [sortcb], eax
        mov word [sortcb + 4], compare
        mov [sortcb + 6], cs
        mov dword [sortcb + 8], 0x5678
        mov word [calls], 0
        U 111, word [tv], word 0x1115, word 0, ds, word sortcb         ; TVM_SORTCHILDRENCB
        mov [r1], ax
        call children
        cmp word [calls], 2
        sbb ax, ax
        inc ax
        SAY "tree sort=%u,called=%u,sort=%x,order=%s", word [r1], ax, word [csort], dword [pbuf]
        SEND [tv], 0x110a, 4, dword [root]   ; TVM_GETNEXTITEM(TVGN_CHILD)
        mov [item], ax
        mov [item + 2], dx
        SEND [tv], 0x1112, 0, dword [item]   ; TVM_CREATEDRAGIMAGE
        mov [r1], ax
        BOOL
        mov [r2], ax
        C 42, word [r1]
        SAY "tree dragimage=%u,count=%u", word [r2], ax
        C 41, word [r1]
        mov byte [buf], 'q'
        mov byte [buf + 1], 0
        U 111, word [tv], word 0x1117, word 0, ds, word buf         ; TVM_GETISEARCHSTRING
        SAY "tree isearch=%u,%x", ax, word [buf]
        U 53, word [tv]
        ret

; children: the texts of the root's children in their order into buf.
children:
        mov byte [buf], 0
        SEND [tv], 0x110a, 4, dword [root]
.one:   mov [item], ax
        mov [item + 2], dx
        or ax, dx
        jz .done
        mov word [tvi + 8], 1
        mov eax, [item]
        mov [tvi + 8 + 2], eax
        mov word [tvi + 8 + 0x0a], buf2
        mov [tvi + 8 + 0x0c], ds
        mov word [tvi + 8 + 0x0e], 32
        mov byte [buf2], 0
        U 111, word [tv], word 0x110c, word 0, ds, word tvi + 8         ; TVM_GETITEM
        K 89, ds, word buf, ds, word buf2
        K 89, ds, word buf, ds, word t_comma
        SEND [tv], 0x110a, 1, dword [item]   ; TVGN_NEXT
        jmp .one
.done:  ret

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
instance dw 0
spsave   dw 0
pbuf     dw buf, 0
pbuf2    dw buf2, 0
parent   dw 0
menu     dw 0
tool     dw 0
bitmap   dw 0
lb       dw 0
lv       dw 0
tv       dw 0
mdc      dw 0
mbits    dw 0
oldbits  dw 0
flags    dw 0
chdc     dw 0
cx_      dw 0
cy_      dw 0
px       dw 0
py       dw 0
n_black  dw 0
n_white  dw 0
n_grey   dw 0
n_light  dw 0
n_other  dw 0
c0       dd 0
r1       dw 0
r2       dw 0
r3       dw 0
r4       dw 0
itemh    dw 0
wlen     dw 0
wstart   dw 0
calls    dw 0
csort    dw 0
root     dd 0
item     dd 0
pt       dd 0
rect     times 8 db 0
msg      times 18 db 0
info     dw 0, 0, 201, 301, 0, 0
; three buttons: two of the bitmap and a separator
buttons  dw 0, 101
         db 4, 0
         dd 0
         dw 0
         dw 0, 0
         db 0, 1
         dd 0
         dw 0
         dw 1, 102
         db 4, 0
         dd 0
         dw 0
lvi      times 24 db 0
tvi      times 40 db 0
sortcb   times 12 db 0
outname  db 'C:\CCTL16.TXT', 0
comname  db 'COM1', 0
c_static db 'STATIC', 0
c_listbox db 'LISTBOX', 0
c_list   db 'SysListView', 0
c_tree   db 'SysTreeView', 0
t_parent db 'Controls', 0
t_item   db 'Tools', 0
t_status db 'Ab', 0
t_dragmsg db 'commctrl_DragListMsg', 0
t_abc    db 'abc', 0
t_root   db 'root', 0
t_comma  db ',', 0
words    db 'one', 0, 'two', 0, 'three', 0, 'four', 0, 'five', 0, 0
items    db 'zeta', 0, 'alpha', 0, 'mid', 0, 0
buf      times 200 db 0
buf2     times 40 db 0
line     times 400 db 0
data_end:

section fix
fix_end:
