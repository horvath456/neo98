; SPDX-License-Identifier: GPL-2.0-or-later
; The fourth set of 16-bit entries: what MSINFO32 reads of the modules and
; hooks, KERNEL's entries of the system components, TOOLHELP's local heap
; walks, stack traces, classes and memory, USER's and KEYBOARD's entries of
; the Windows 95 and 98 kind, and a 32-bit program started by WinExec
; (tools/test_windows_entries4_host.py; started by
; tools/windows_entries4_fixture.c).
;
; codeinfo GetCodeInfo of segment 1 and GetExpWinVer of the modules of the
;          system (MSISYS.OCX of MSINFO32 lists a module only when the
;          SEGINFO has a handle)
; hooks    UserSeeUserDo(16): USER's table of hook chains
; kernel   GlobalMasterHandle, GetTaskQueue, SetPriority, PostEvent,
;          AllocResource, SetResourceHandler, DirectResAlloc,
;          SelectorAccessRights, ReplaceInst, GetSetKernelDOSProc,
;          GetHeapSpaces, GlobalFreeAll
; toolhelp LocalInfo, LocalFirst, LocalNext, StackTraceFirst,
;          StackTraceCSIPFirst, StackTraceNext, ClassFirst, ClassNext,
;          MemoryRead, MemoryWrite, TimerCount, TaskGetCSIP, TaskSetCSIP,
;          TaskSwitch, Local32Info, TerminateApp
; user     QuerySendMessage, LockInput, SetSystemMenu, keybd_event,
;          mouse_event, EnumDisplayMonitors, CopyCursor, Get/SetMenuInfo,
;          TrackMouseEvent, CreateCursorIconIndirect, GetIconID,
;          LoadIconHandler, Get/SetInternalWindowPos, CalcChildScroll,
;          ScrollChildren, DestroyIcon32, ChangeDisplaySettingsEx,
;          BlockInput, SendInput, SetWinEventHook, UnhookWinEvent,
;          GetWindowModuleFileName, GetCursorInfo, GetGUIThreadInfo
; keyboard the entries of the driver
; winexec  WinExec of Notepad: what the instance is
;
; With "d" in its command line the program opens a window, sets two hooks of
; its task, answers a message of the 32-bit side (QuerySendMessage) and then
; drops files on the window whose handle the next message brings. With "w"
; it only opens a window and waits (TerminateApp).
;
; Each line goes to C:\ENT16.TXT (C:\DROP16.TXT); at the end the program
; makes C:\ENT16.END (C:\DROP16.END).
        bits 16
section header start=0
        dw code_end - code_start, data_end - data_start, (fix_end - fix_start) / 6
section code vstart=0 follows=header align=1
section data vstart=0 follows=code align=1
section fix vstart=0 follows=data align=1
fix_start:

; KERNEL 1, USER 2, GDI 3, TOOLHELP 4, KEYBOARD 5
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro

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

; Two words pushed: the first is AX, the second 1 when DX:AX is not zero.
%macro PUSHNZ 0
        push ax
        or ax, dx
        jz %%z
        mov ax, 1
%%z:    pop cx
        push ax
%endmacro

section code
code_start:
        API 1, 91                       ; InitTask
        mov [tail_seg], es
        mov [tail_off], bx
        mov [instance], di
        push di
        API 2, 5                        ; InitApp
        ARGS word 0, word [instance]
        API 1, 47                       ; GetModuleHandle(instance): the module
        mov [module], ax
        mov byte [mode], 0
        mov ax, [tail_seg]
        or ax, ax
        jz .known
        mov es, ax
        mov bx, [tail_off]
        mov cx, 127
.scan:  mov al, [es:bx]
        or al, al
        jz .known
        cmp al, 13
        je .known
        cmp al, 'd'
        je .drop
        cmp al, 'w'
        je .wait
        inc bx
        loop .scan
        jmp .known
.drop:  mov byte [mode], 1
        mov word [fout_at], fout_drop
        mov word [fend_at], fend_drop
        jmp .known
.wait:  mov byte [mode], 2
.known: cmp byte [mode], 2
        jne .open
        jmp wait_mode
.open:  ARGS ds, word [fout_at], word 0
        API 1, 83                       ; _lcreat
        mov [file], ax
        cmp byte [mode], 1
        jne main_window
        jmp drop_mode

; The window most USER entries need.
main_window:
        mov word [wc + 2], main_procedure
        mov word [wc + 22], main_class
        call register
        ARGS word 0, word 0, ds, word main_class, ds, word main_class, word 0x10cf, word 0, word 20, word 20, word 300, word 200, word 0, word 0, word [instance], word 0, word 0
        API 2, 452                      ; CreateWindowEx
        mov [window], ax
        call pump

; ------------------------------------------------------------ codeinfo
codeinfo:
        mov si, system_names
.next:  mov ax, [si]
        or ax, ax
        jz .done
        push si
        cmp ax, -1
        jne .named
        mov ax, [module]
        mov word [n5], own_name
        jmp .have
.named: mov [n5], ax
        ARGS ds, ax
        API 1, 47                       ; GetModuleHandle
.have:  mov [n1], ax
        mov di, seginfo
        mov cx, 12
        mov al, 0x55
        push ds
        pop es
        rep stosb
        ARGS word [n1], word 1, ds, word seginfo
        API 1, 104                      ; GetCodeInfo(hModule:1)
        mov [n2], ax
        ARGS word [n1]
        API 1, 167                      ; GetExpWinVer
        push ax
        mov ax, [seginfo + 10]
        push ax
        mov ax, [seginfo + 8]
        call nonzero_ax
        push ax
        push word [seginfo + 6]
        push word [seginfo + 4]
        push word [seginfo + 2]
        push word [seginfo]
        push word [n2]
        push ds
        push word [n5]
        PRINT f_codeinfo, 10
        pop si
        add si, 2
        jmp .next
.done:

; --------------------------------------------------------------- hooks
hooks:  ARGS word 16, word 0, word 0, word 0
        API 2, 216                      ; UserSeeUserDo(16)
        mov [n1], ax
        mov [n2], dx
        ARGS ds, word user_name
        API 1, 95                       ; LoadLibrary("USER")
        mov [n3], ax
        mov [user_ds], ax
        ARGS word [n3]
        API 1, 96                       ; FreeLibrary
        ARGS word [n3]
        API 1, 188                      ; GetSelectorLimit
        mov [n4], ax
        or [n4], dx
        PUSHNZ
        mov ax, [n1]
        call nonzero_ax
        push ax
        push word [n2]
        PRINT f_seeuser, 3
        ; the chains of hooks -1 to 12 when the table is there
        cmp word [n2], 1
        jne .none
        cmp word [n4], 0                ; no data segment to read
        je .none
        mov byte [trace], 0
        mov word [n4], -1
.chain: mov ax, [n4]
        cmp ax, 12
        jg .chained
        mov es, [n3]
        mov bx, [n1]
        add bx, 2
        add bx, ax
        add bx, ax
        mov bx, [es:bx]
        xor cx, cx
.hook:  or bx, bx
        jz .counted
        cmp word [es:bx], 0x4b48        ; 'HK'
        jne .counted
        inc cx
        mov bx, [es:bx + 2]
        cmp cx, 50
        jb .hook
.counted:
        jcxz .skip
        push cx
        push word [n4]
        push ds
        push word piece_chain
        push ds
        push word piece
        API 2, 420
        add sp, 12
        ARGS ds, word trace, ds, word piece
        API 1, 89
.skip:  inc word [n4]
        jmp .chain
.chained:
        push ds
        push word trace
        PRINT f_chains, 2
.none:

; -------------------------------------------------------------- kernel
kernel: API 1, 28                       ; GlobalMasterHandle: DX:AX
        mov [n1], ax
        mov [n2], dx
        mov byte [hex], 0
        or dx, dx
        jz .nomaster
        ARGS dx
        API 1, 188
        or ax, dx
        jz .nomaster
        push ds
        mov es, [n2]
        xor si, si
        mov cx, 16
        mov di, hex
        call hexdump_es
        pop ds
.nomaster:
        push ds
        push word hex
        mov ax, [n2]
        call nonzero_ax
        push ax
        mov ax, [n1]
        call nonzero_ax
        push ax
        PRINT f_master, 4
        ; GetTaskQueue of the task and of none
        ARGS word 0
        API 1, 35
        mov [n1], ax
        API 1, 36                       ; GetCurrentTask
        mov [task], ax
        ARGS ax
        API 1, 35
        push ax
        push word [n1]
        PRINT f_queue, 2
        ; SetPriority: the steps and what each answers
        mov si, priorities
        mov byte [trace], 0
.prio:  mov ax, [si]
        cmp ax, 0x7fff
        je .prioed
        push si
        ARGS word 0, ax
        API 1, 32                       ; SetPriority(0, delta)
        pop si
        push si
        push ax
        push word [si]
        push ds
        push word piece_prio
        push ds
        push word piece
        API 2, 420
        add sp, 12
        ARGS ds, word trace, ds, word piece
        API 1, 89
        pop si
        add si, 2
        jmp .prio
.prioed:
        push ds
        push word trace
        PRINT f_priority, 2
        ; PostEvent, then WaitEvent returns at once
        ARGS word 0
        API 1, 31                       ; PostEvent(0)
        cmp ax, [task]
        mov ax, 0
        jne .pe
        inc ax
.pe:    mov [n1], ax
        ARGS word 0
        API 1, 30                       ; WaitEvent(0)
        push ax
        push word [n1]
        PRINT f_event, 2
        ; resources: the RT_RCDATA 1 of this program
        ARGS word [instance], word 0, word 1, word 0, word 10
        API 1, 60                       ; FindResource(instance, 1, RT_RCDATA)
        mov [hres], ax
        ARGS word [instance], word [hres], word 0, word 0
        API 1, 66                       ; AllocResource(size 0)
        mov [n1], ax
        ARGS ax
        API 1, 20
        mov [n2], ax
        ARGS word [instance], word [hres], word 0, word 100
        API 1, 66                       ; AllocResource(size 100)
        mov [n3], ax
        ARGS ax
        API 1, 20
        mov [n4], ax
        ARGS word [n3]
        API 1, 22                       ; GlobalFlags
        push ax
        push word [n4]
        mov ax, [n3]
        call nonzero_ax
        push ax
        push word [n2]
        mov ax, [n1]
        call nonzero_ax
        push ax
        PRINT f_allocres, 5
        ARGS word [n1]
        API 1, 17                       ; GlobalFree
        ARGS word [n3]
        API 1, 17
        ; SetResourceHandler for RT_RCDATA, LoadResource through it
        ARGS word [instance], word 0, word 10, cs, word res_handler
        API 1, 67                       ; SetResourceHandler
        mov [old_handler], ax
        mov [old_handler + 2], dx
        mov word [calls], 0
        ARGS word [instance], word [hres]
        API 1, 61                       ; LoadResource
        mov [n1], ax
        ARGS ax
        API 1, 20                       ; GlobalSize
        mov [n2], ax
        ARGS word [n1]
        API 1, 63                       ; FreeResource
        ARGS word [instance], word 0, word 10, word [old_handler + 2], word [old_handler]
        API 1, 67                       ; SetResourceHandler back
        cmp ax, res_handler
        mov ax, 0
        jne .sr
        inc ax
.sr:    push ax
        push word [n2]
        mov ax, [n1]
        call nonzero_ax
        push ax
        push word [calls]
        mov ax, [old_handler]
        mov dx, [old_handler + 2]
        PUSHNZ
        PRINT f_reshandler, 5
        ; DirectResAlloc
        ARGS word [instance], word 0x0040, word 100
        API 1, 168
        mov [n1], ax
        ARGS ax
        API 1, 20
        mov [n2], ax
        ARGS word [n1]
        API 1, 22
        mov [n3], ax
        ARGS word [n1]
        API 1, 17
        push word [n3]
        push word [n2]
        mov ax, [n1]
        call nonzero_ax
        push ax
        PRINT f_directres, 3
        ; SelectorAccessRights
        ARGS ds, word 0, word 0
        API 1, 196
        mov [n1], ax
        ARGS cs, word 0, word 0
        API 1, 196
        mov [n2], ax
        ARGS ds
        API 1, 175                      ; AllocSelector(ds)
        mov [n3], ax
        ARGS word [n3], word 1, word 0x0010
        API 1, 196                      ; set: 32-bit default size off, not writable
        mov [n4], ax
        ARGS word [n3], word 0, word 0
        API 1, 196
        mov [n5], ax
        ARGS word [n3]
        API 1, 176                      ; FreeSelector
        push word [n5]
        push word [n4]
        push word [n2]
        push word [n1]
        PRINT f_access, 4
        ; ReplaceInst: three words, AX as it was
        mov ax, 0x5a5a
        ARGS word 1, word 2, word 3
        mov ax, 0x5a5a
        API 1, 201
        push ax
        PRINT f_replace, 1
        ; GetSetKernelDOSProc: KERNEL's DOS calls through this program
        ARGS cs, word dos_proc
        API 1, 311
        mov [old_dos], ax
        mov [old_dos + 2], dx
        mov word [dos_calls], 0
        ARGS ds, word fprobe, word 0
        API 1, 85                       ; _lopen
        mov [n1], ax
        ARGS ax
        API 1, 81                       ; _lclose
        ARGS word [old_dos + 2], word [old_dos]
        API 1, 311                      ; back
        cmp ax, dos_proc
        mov ax, 0
        jne .dp
        inc ax
.dp:    push ax
        mov ax, [dos_calls]
        call nonzero_ax
        push ax
        mov ax, [n1]
        inc ax
        call nonzero_ax
        push ax
        mov ax, [old_dos]
        mov dx, [old_dos + 2]
        PUSHNZ
        PRINT f_dosproc, 4
        ; GetHeapSpaces of this program
        ARGS word [module]
        API 1, 138
        push dx
        push ax
        PRINT f_heapspaces, 2

; ------------------------------------------------------------ toolhelp
toolhelp:
        ; three blocks of the local heap: fixed, moveable and locked, freed
        ARGS word 0x0000, word 10
        API 1, 5                        ; LocalAlloc(LMEM_FIXED, 10)
        mov [l1], ax
        ARGS word 0x0002, word 20
        API 1, 5                        ; LocalAlloc(LMEM_MOVEABLE, 20)
        mov [l2], ax
        ARGS ax
        API 1, 8                        ; LocalLock
        ARGS word 0x0002, word 30
        API 1, 5
        mov [l3], ax
        ARGS ax
        API 1, 7                        ; LocalFree
        mov word [li], 6
        mov word [li + 2], 0
        ARGS ds, word li, ds
        API 4, 56                       ; LocalInfo
        push word [li + 4]
        push ax
        PRINT f_localinfo, 2
        mov word [le], 0x16
        mov word [le + 2], 0
        mov word [count], 0
        ARGS ds, word le, ds
        API 4, 57                       ; LocalFirst
.lent:  or ax, ax
        jz .lents
        inc word [count]
        cmp word [count], 40
        ja .lents
        push word [le + 0x14]           ; wNext
        push word [le + 0x12]           ; wHeapType
        push word [le + 0x0e]           ; wType
        push word [le + 0x0c]           ; wcLock
        push word [le + 0x0a]           ; wFlags
        push word [le + 0x08]           ; wSize
        push word [le + 0x06]           ; wAddress
        push word [le + 0x04]           ; hHandle
        PRINT f_local, 8
        ARGS ds, word le
        API 4, 58                       ; LocalNext
        jmp .lent
.lents: push word [count]
        PRINT f_locals, 1
        ARGS word [l2]
        API 1, 9                        ; LocalUnlock
        ARGS word [l2]
        API 1, 7
        ARGS word [l1]
        API 1, 7
        ; a local heap of another module: USER's
        mov word [li], 6
        ARGS ds, word li, word [user_ds]
        API 4, 56
        push ax
        PRINT f_localuser, 1

        ; stack traces
        mov word [ste], 0x14
        mov word [ste + 2], 0
        ARGS ds, word ste, word [task]
        API 4, 66                       ; StackTraceFirst(current task)
        push ax
        PRINT f_stfirst, 1
        push bp
        xor bp, bp
        push cs
        call st_outer
        pop bp

        ; ClassFirst and ClassNext
        mov word [ce], 0x108
        mov word [ce + 2], 0
        mov word [count], 0
        mov word [n1], 0
        mov byte [names], 0
        ARGS ds, word ce
        API 4, 69                       ; ClassFirst
.cls:   or ax, ax
        jz .clsd
        inc word [count]
        cmp word [count], 400
        ja .clsd
        ARGS ds, word ce + 6, ds, word main_class
        API 2, 430                      ; lstrcmp
        or ax, ax
        jnz .cother
        mov ax, [ce + 4]
        cmp ax, [instance]
        je .cinst
        cmp ax, [module]
        mov word [n1], 2
        je .cnames
        mov word [n1], 3
        jmp .cnames
.cinst: mov word [n1], 1
.cother:
.cnames:
        ARGS ds, word names
        API 1, 90                       ; lstrlen
        cmp ax, 360
        ja .cnext
        ARGS ds, word names, ds, word space
        API 1, 89
        ARGS ds, word names, ds, word ce + 6
        API 1, 89
.cnext: ARGS ds, word ce
        API 4, 70                       ; ClassNext
        jmp .cls
.clsd:  push ds
        push word names
        push word [n1]
        push word [count]
        PRINT f_classes, 4

        ; MemoryRead and MemoryWrite
        mov word [buffer], 0x5555
        mov word [buffer + 2], 0x5555
        ARGS ds, word 0, word probe_text, ds, word buffer, word 0, word 4
        API 4, 78                       ; MemoryRead(ds, probe_text, 4)
        mov [n1], ax
        mov byte [hex], 0
        mov si, buffer
        mov cx, 4
        mov di, hex
        call hexdump
        ARGS ds
        API 1, 188                      ; GetSelectorLimit(ds)
        sub ax, 3
        mov [n4], ax
        ARGS ds, word 0, word [n4], ds, word buffer, word 0, word 16
        API 4, 78                       ; across the limit
        mov [n2], ax
        ARGS word 0, word 0, word 0, ds, word buffer, word 0, word 4
        API 4, 78                       ; selector 0
        mov [n3], ax
        mov word [buffer], 0xa55a
        ARGS cs, word 0, word code_scratch, ds, word buffer, word 0, word 2
        API 4, 79                       ; MemoryWrite into the code
        mov [n4], ax
        mov ax, [cs:code_scratch]
        push ax
        push word [n4]
        push word [n3]
        push word [n2]
        push ds
        push word hex
        push word [n1]
        PRINT f_memory, 7

        ; TimerCount
        mov word [ti], 12
        mov word [ti + 2], 0
        ARGS ds, word ti
        API 4, 80
        mov [n1], ax
        API 2, 13                       ; GetTickCount
        sub ax, [ti + 4]
        sbb dx, [ti + 6]
        ; |tick - since| below 2 seconds
        or dx, dx
        jz .tpos
        cmp dx, -1
        jne .tfar
        neg ax
.tpos:  cmp ax, 2000
        ja .tfar
        mov word [n2], 1
        jmp .tvm
.tfar:  mov word [n2], 0
.tvm:   mov ax, [ti + 8]
        mov dx, [ti + 10]
        cmp dx, [ti + 6]
        mov word [n3], 1
        jb .tdone
        ja .tbig
        cmp ax, [ti + 4]
        jbe .tdone
.tbig:  mov word [n3], 0
.tdone: mov ax, [ti + 8]
        or ax, [ti + 10]
        call nonzero_ax
        push ax
        push word [n3]
        push word [n2]
        push word [n1]
        PRINT f_timer, 4

        ; TaskGetCSIP, TaskSetCSIP and TaskSwitch of the current task
        ARGS word [task]
        API 4, 82                       ; TaskGetCSIP
        mov [n1], ax
        mov [n2], dx
        ARGS word [task], word 0x1234, word 0x5678
        API 4, 81                       ; TaskSetCSIP
        mov [n3], ax
        mov [n4], dx
        ARGS word [task], word 0, word 0
        API 4, 83                       ; TaskSwitch
        push ax
        push word [n4]
        push word [n3]
        push word [n2]
        push word [n1]
        PRINT f_tasks, 5

        ; Local32Info of a segment that is no 32-bit heap
        mov word [buffer], 0x18
        mov word [buffer + 2], 0
        ARGS ds, word buffer, ds
        API 4, 84
        push ax
        PRINT f_local32, 1

; ---------------------------------------------------------------- user
user:   ; QuerySendMessage outside of a sent message
        mov word [qmsg], 0x5555
        ARGS word 0, word 0, word 0, ds, word qmsg
        API 2, 184
        push word [qmsg]
        push ax
        PRINT f_qsm_out, 2
        ; LockInput
        ARGS word 0, word [window], word 1
        API 2, 226
        mov [n1], ax
        ARGS word 0, word 0, word 0
        API 2, 226
        push ax
        push word [n1]
        PRINT f_lockinput, 2
        ; SetSystemMenu
        API 2, 415                      ; CreatePopupMenu
        mov [n1], ax
        mov [menu_popup], ax
        ARGS ax, word 0, word 0x1230, ds, word item_text
        API 2, 411                      ; AppendMenu
        ARGS word [window], word [n1]
        API 2, 280                      ; SetSystemMenu
        mov [n2], ax
        ARGS word [window], word 0
        API 2, 156                      ; GetSystemMenu(FALSE)
        cmp ax, [n1]
        mov ax, 0
        jne .ssm
        inc ax
.ssm:   push ax
        push word [n2]
        PRINT f_sysmenu, 2

        ; keybd_event: A down and up to the focused window
        ARGS word [window]
        API 2, 59                       ; SetActiveWindow
        ARGS word [window]
        API 2, 22                       ; SetFocus
        call pump
        mov word [keys], 0
        mov word [chars], 0
        xor si, si
        xor di, di
        mov ax, 0x0041
        mov bx, 0x001e
        API 2, 289                      ; keybd_event: A down
        xor si, si
        xor di, di
        mov ax, 0x8041
        mov bx, 0x001e
        API 2, 289                      ; A up
        call pump
        push word [chars]
        push word [keys]
        PRINT f_keybd, 2

        ; mouse_event: an absolute move to the middle of the screen
        xor si, si
        xor di, di
        mov ax, 0x8001
        mov bx, 0x8000
        mov cx, 0x8000
        xor dx, dx
        API 2, 299
        call pump
        ARGS ds, word point
        API 2, 17                       ; GetCursorPos
        ARGS word 0
        API 2, 179                      ; GetSystemMetrics(SM_CXSCREEN)
        shr ax, 1
        sub ax, [point]
        call small_ax
        mov [n1], ax
        ARGS word 1
        API 2, 179
        shr ax, 1
        sub ax, [point + 2]
        call small_ax
        push ax
        push word [n1]
        PRINT f_mouse, 2

        ; EnumDisplayMonitors
        mov word [calls], 0
        ARGS word 0, word 0, word 0, cs, word monitor_callback, word 0x1234, word 0x5678
        API 2, 317
        mov [n1], ax
        push word [mon_rect + 6]
        push word [mon_rect + 4]
        push word [mon_rect + 2]
        push word [mon_rect]
        mov ax, [mon_handle]
        call nonzero_ax
        push ax
        push word [mon_data]
        push word [calls]
        push word [n1]
        PRINT f_monitors, 8

        ; CopyCursor
        ARGS word 0, word 0, word 32512
        API 2, 173                      ; LoadCursor(IDC_ARROW)
        mov [n1], ax
        ARGS word [instance], ax
        API 2, 369                      ; CopyCursor
        mov [n2], ax
        cmp ax, [n1]
        mov ax, 0
        je .cc
        inc ax
.cc:    push ax
        mov ax, [n2]
        call nonzero_ax
        push ax
        PRINT f_copycursor, 2
        ARGS word [n2]
        API 2, 458                      ; DestroyCursor

        ; SetMenuInfo and GetMenuInfo of the popup menu
        mov word [mi], 0x1c
        mov word [mi + 2], 0
        mov word [mi + 4], 0x0008       ; MIM_MENUDATA
        mov word [mi + 6], 0
        mov word [mi + 0x18], 0x4321
        mov word [mi + 0x1a], 0x8765
        ARGS word [menu_popup], ds, word mi
        API 2, 392                      ; SetMenuInfo
        mov [n1], ax
        mov di, mi2
        mov cx, 0x1c
        mov al, 0
        push ds
        pop es
        rep stosb
        mov word [mi2], 0x1c
        mov word [mi2 + 4], 0x0008
        ARGS word [menu_popup], ds, word mi2
        API 2, 393                      ; GetMenuInfo
        mov [n2], ax
        mov si, mi2
        mov cx, 0x1c
        mov di, hex
        call hexdump
        push ds
        push word hex
        push word [n2]
        push word [n1]
        PRINT f_menuinfo, 4

        ; TrackMouseEvent with TME_QUERY
        mov word [tme], 0x0e
        mov word [tme + 2], 0
        mov word [tme + 4], 0
        mov word [tme + 6], 0x4000      ; TME_QUERY
        mov word [tme + 8], 0
        ARGS ds, word tme
        API 2, 396
        push word [tme + 0x0e]
        push word [tme + 0x0c]
        push word [tme + 8]
        push word [tme + 6]
        push word [tme + 4]
        push word [tme]
        push ax
        PRINT f_tme, 7

        ; CreateCursorIconIndirect: an 16 x 16 cursor
        mov word [cii], 3               ; ptHotSpot
        mov word [cii + 2], 4
        mov word [cii + 4], 16          ; nWidth
        mov word [cii + 6], 16          ; nHeight
        mov word [cii + 8], 2           ; nWidthBytes
        mov byte [cii + 10], 1          ; bPlanes
        mov byte [cii + 11], 1          ; bBitsPerPixel
        ARGS word [instance], ds, word cii, ds, word and_bits, ds, word xor_bits
        API 2, 408
        mov [n1], ax
        call nonzero_ax
        push ax
        PRINT f_cursorind, 1
        ARGS word [n1]
        API 2, 458

        ; GetIconID and LoadIconHandler with the icon of this program
        ARGS word [instance], word 0, word 1, word 0, word 14
        API 1, 60                       ; FindResource(1, RT_GROUP_ICON)
        ARGS word [instance], ax
        API 1, 61                       ; LoadResource
        mov [n1], ax
        ARGS ax, word 0, word 3
        API 2, 455                      ; GetIconID(hRes, RT_ICON)
        mov [n2], ax
        ARGS word [n1]
        API 1, 63
        ARGS word [instance], word 0, word [n2], word 0, word 3
        API 1, 60                       ; FindResource(id, RT_ICON)
        ARGS word [instance], ax
        API 1, 61
        mov [n3], ax
        ARGS ax, word 1
        API 2, 456                      ; LoadIconHandler(hRes, TRUE)
        mov [n4], ax
        ARGS word [n3]
        API 1, 63
        ARGS word [n4], word 0
        API 2, 610                      ; DestroyIcon32(hIcon, 0)
        push ax
        mov ax, [n4]
        call nonzero_ax
        push ax
        push word [n2]
        PRINT f_iconid, 3

        ; GetInternalWindowPos and SetInternalWindowPos
        mov word [rect], 0x5555
        ARGS word [window], ds, word rect, ds, word point
        API 2, 460
        push word [rect + 6]
        push word [rect + 4]
        push word [rect + 2]
        push word [rect]
        push ax
        PRINT f_internalpos, 5
        mov word [rect], 30
        mov word [rect + 2], 40
        mov word [rect + 4], 330
        mov word [rect + 6], 240
        mov word [point], 5
        mov word [point + 2], 6
        ARGS word [window], word 1, ds, word rect, ds, word point
        API 2, 461
        mov [n1], ax
        ARGS word [window], ds, word rect
        API 2, 32                       ; GetWindowRect
        push word [rect + 6]
        push word [rect + 4]
        push word [rect + 2]
        push word [rect]
        push word [n1]
        PRINT f_setinternal, 5

        ; CalcChildScroll and ScrollChildren leave AX
        mov ax, 0x6b6b
        ARGS word [window], word 3
        mov ax, 0x6b6b
        API 2, 462
        mov [n1], ax
        ARGS word [window], word 0x114, word 1, word 0, word 0
        mov ax, 0x6c6c
        API 2, 463
        push ax
        push word [n1]
        PRINT f_childscroll, 2

        ; ChangeDisplaySettingsEx(NULL, NULL, NULL, 0, NULL): the registry mode
        ARGS word 0, word 0, word 0, word 0, word 0, word 0, word 0, word 0, word 0
        API 2, 622
        push dx
        push ax
        PRINT f_cdsex, 2

        ; BlockInput, SendInput
        ARGS word 0
        API 2, 670                      ; BlockInput(FALSE)
        push ax
        mov word [input], 1             ; INPUT_KEYBOARD
        mov word [input + 2], 0
        mov word [input + 4], 0x10      ; VK_SHIFT
        mov word [input + 6], 0
        mov word [input + 8], 2         ; KEYEVENTF_KEYUP
        mov word [input + 10], 0
        ARGS word 1, ds, word input, word 0x1c
        API 2, 671                      ; SendInput(1, input, 28)
        push ax
        ARGS word 1, ds, word input, word 0x10
        API 2, 671                      ; the wrong size
        push ax
        PRINT f_input, 3

        ; SetWinEventHook and UnhookWinEvent
        ARGS word 0, word 1, word 0, word 0x7fff, word 0, word 0, cs, word event_callback, word 0, word 0, word 0, word 0, word 0, word 0
        API 2, 672
        mov [n1], ax
        mov [n2], dx
        ARGS dx, ax
        API 2, 673
        push ax
        mov ax, [n1]
        mov dx, [n2]
        PUSHNZ
        PRINT f_winevent, 2

        ; GetWindowModuleFileName
        mov byte [name], 0
        ARGS word [window], ds, word name, word 128
        API 2, 674
        push ds
        push word name
        push ax
        PRINT f_wmfn, 3

        ; GetCursorInfo
        mov word [ci], 0x0e
        mov word [ci + 2], 0
        mov word [ci + 4], 0x5555
        ARGS ds, word ci
        API 2, 675
        mov [n1], ax
        API 2, 247                      ; GetCursor
        cmp ax, [ci + 8]
        mov ax, 0
        jne .gc
        inc ax
.gc:    push ax
        push word [ci + 6]
        push word [ci + 4]
        push word [n1]
        PRINT f_cursorinfo, 4

        ; GetGUIThreadInfo of this thread
        mov word [gti], 0x1c
        mov word [gti + 2], 0
        API 1, 462                      ; GetCurrentThreadId
        ARGS dx, ax, ds, word gti
        API 2, 676
        mov [n1], ax
        mov ax, [gti + 8]               ; hwndActive
        cmp ax, [window]
        mov ax, 0
        jne .gt1
        inc ax
.gt1:   mov [n2], ax
        mov ax, [gti + 10]              ; hwndFocus
        cmp ax, [window]
        mov ax, 0
        jne .gt2
        inc ax
.gt2:   push ax
        push word [n2]
        push word [gti + 4]
        push word [n1]
        PRINT f_gti, 4

; ------------------------------------------------------------ keyboard
keyboard:
        mov di, kbinfo
        mov cx, 16
        mov al, 0x55
        push ds
        pop es
        rep stosb
        ARGS ds, word kbinfo
        API 5, 1                        ; Inquire
        mov [n1], ax
        mov si, kbinfo
        mov cx, 16
        mov di, hex
        call hexdump
        push ds
        push word hex
        push word [n1]
        PRINT f_inquire, 3
        ; ToAscii of A with and without shift
        mov di, keystate
        mov cx, 256
        xor al, al
        push ds
        pop es
        rep stosb
        mov word [buffer], 0
        ARGS word 0x41, word 0x1e, ds, word keystate, ds, word buffer, word 0
        API 5, 4
        mov [n1], ax
        mov ax, [buffer]
        mov [n2], ax
        mov byte [keystate + 0x10], 0x80
        mov word [buffer], 0
        ARGS word 0x41, word 0x1e, ds, word keystate, ds, word buffer, word 0
        API 5, 4
        push word [buffer]
        push ax
        push word [n2]
        push word [n1]
        PRINT f_toascii, 4
        ; ToAsciiEx, VkKeyScanEx, MapVirtualKeyEx with the layout of the thread
        mov byte [keystate + 0x10], 0
        mov word [buffer], 0
        ARGS word 0x42, word 0x30, ds, word keystate, ds, word buffer, word 0, word 0x0409, word 0x0409
        API 5, 10                       ; ToAsciiEx(B) with the US layout
        mov [n1], ax
        mov ax, [buffer]
        mov [n2], ax
        ARGS word 0x61, word 0x0409, word 0x0409
        API 5, 11                       ; VkKeyScanEx('a')
        mov [n3], ax
        ARGS word 0x41, word 0, word 0x0409, word 0x0409
        API 5, 12                       ; MapVirtualKeyEx(VK_A, 0)
        mov [n4], ax
        ARGS word 0x61, word 0, word 0
        API 5, 11                       ; VkKeyScanEx('a', no layout)
        push ax
        push word [n4]
        push word [n3]
        push word [n2]
        push word [n1]
        PRINT f_kbex, 5
        ; OemKeyScan, GetKeyboardType, GetTableSeg, InquireEx
        ARGS word 0x0101
        API 5, 128                      ; OemKeyScan of a character no key types
        push dx
        push ax
        ARGS word 0x31
        API 5, 128                      ; '1'
        push dx
        push ax
        ARGS word 0x41
        API 5, 128                      ; 'A'
        push dx
        push ax
        PRINT f_oemkeyscan, 6
        ARGS word 0
        API 5, 130
        mov [n1], ax
        ARGS word 1
        API 5, 130
        mov [n2], ax
        ARGS word 2
        API 5, 130
        push ax
        push word [n2]
        push word [n1]
        API 5, 126                      ; GetTableSeg
        call nonzero_ax
        push ax
        PRINT f_kbtype, 4
        mov di, kbinfo
        mov cx, 16
        mov al, 0x55
        push ds
        pop es
        rep stosb
        ARGS word 1, ds, word kbinfo, word 0
        API 5, 9                        ; InquireEx(1, lpInfo, 0)
        mov [n1], ax
        mov si, kbinfo
        mov cx, 16
        mov di, hex
        call hexdump
        push ds
        push word hex
        push word [n1]
        PRINT f_inquireex, 3
        ; ScreenSwitchEnable, EnableKBSysReq, GetBiosKeyProc
        mov ax, 0x7777
        ARGS word 1
        mov ax, 0x7777
        API 5, 100
        mov [n1], ax
        ARGS word 0
        API 5, 136                      ; EnableKBSysReq(0)
        mov [n2], ax
        API 5, 137                      ; GetBiosKeyProc
        PUSHNZ
        push word [n2]
        push word [n1]
        PRINT f_kbmisc, 3

; -------------------------------------------------------------- win95
win95:  API 1, 475                      ; GetTEBSelectorFS
        mov [n1], ax
        ARGS ds, word kernel32_name
        API 1, 488                      ; GetModuleHandle32("KERNEL32.DLL")
        push dx
        push ax
        mov ax, [n1]
        call nonzero_ax
        push ax
        PRINT f_win95, 3

; ------------------------------------------------------------- winexec
winexec:
        ARGS ds, word notepad_path, word 7
        API 1, 166                      ; WinExec(SW_SHOWMINNOACTIVE)
        mov [child], ax
        mov word [n5], 300
.find:  ARGS ds, word notepad_class, word 0, word 0
        API 2, 50                       ; FindWindow("Notepad")
        or ax, ax
        jnz .found
        call pump
        dec word [n5]
        jnz .find
.found: mov [child_window], ax
        call pump
        ARGS word [child]
        API 1, 48                       ; GetModuleUsage
        mov [n1], ax
        ARGS word [child]
        API 1, 133                      ; GetExePtr
        mov [child_module], ax
        mov byte [name], 0
        ARGS word [child], ds, word name, word 128
        API 1, 49                       ; GetModuleFileName
        mov ax, [child_module]
        cmp ax, [child]
        mov ax, 0
        jne .em
        inc ax
.em:    push ds
        push word name
        push ax
        mov ax, [child_module]
        call nonzero_ax
        push ax
        push word [n1]
        mov ax, [child]
        cmp ax, 32
        mov ax, 0
        jbe .ch
        inc ax
.ch:    push ax
        PRINT f_winexec, 6
        ; the module's entry of TOOLHELP and its name
        mov word [me], 0x114
        mov word [me + 2], 0
        mov byte [me + 4], 0
        mov byte [me + 0x12], 0
        ARGS ds, word me, word [child_module]
        API 4, 62                       ; ModuleFindHandle
        push ds
        push word me + 0x12
        push word [me + 0x10]
        push ds
        push word me + 4
        push ax
        PRINT f_modfind, 6
        ARGS ds, word notepad_name
        API 1, 47                       ; GetModuleHandle("NOTEPAD")
        cmp ax, [child_module]
        mov ax, 0
        jne .mh
        inc ax
.mh:    mov [n1], ax
        ARGS word [child_window], word -6
        API 2, 133                      ; GetWindowWord(GWW_HINSTANCE)
        cmp ax, [child]
        mov ax, 0
        jne .ww
        inc ax
.ww:    mov [n2], ax
        ARGS word [child_module]
        API 1, 167                      ; GetExpWinVer
        mov [n3], ax
        ARGS word [child_window]
        API 2, 224                      ; GetWindowTask
        mov [n4], ax
        mov word [te], 0x28
        mov word [te + 2], 0
        ARGS ds, word te, word [n4]
        API 4, 65                       ; TaskFindHandle
        mov [n5], ax
        mov ax, [te + 8]                ; hInst
        cmp ax, [child]
        mov ax, 0
        jne .ti
        inc ax
.ti:    mov [n6], ax
        mov ax, [te + 10]               ; hModule
        cmp ax, [child_module]
        mov ax, 0
        jne .tm
        inc ax
.tm:    push ds
        push word te + 26
        push ax
        push word [n6]
        push word [n5]
        push word [n3]
        push word [n2]
        push word [n1]
        PRINT f_winexec2, 8
        ; the module database
        mov byte [hex], 0
        ARGS word [child_module]
        API 1, 188                      ; GetSelectorLimit
        mov [n1], ax
        or ax, dx
        jz .nodb
        mov word [buffer], 0
        ARGS word [child_module], word 0, word 0, ds, word buffer, word 0, word 64
        API 4, 78                       ; MemoryRead of 64 bytes
        mov si, buffer
        mov cx, 64
        mov di, hex
        call hexdump
.nodb:  push ds
        push word hex
        mov ax, [n1]
        call nonzero_ax
        push ax
        PRINT f_moduledb, 3
        ; Notepad closes; the module goes
        ARGS word [child_window], word 0x10, word 0, word 0, word 0
        API 2, 110                      ; PostMessage(WM_CLOSE)
        mov word [n5], 300
.gone:  ARGS word [child_window]
        API 2, 47                       ; IsWindow
        or ax, ax
        jz .closed
        call pump
        dec word [n5]
        jnz .gone
.closed:
        call pump
        ARGS word [child]
        API 1, 48                       ; GetModuleUsage
        push ax
        PRINT f_winexec_end, 1

        ; TerminateApp of a 16-bit program of its own
        ARGS ds, word self_wait, word 1
        API 1, 166                      ; WinExec("C:\ENT16.EXE w")
        mov [child], ax
        mov word [n5], 300
.wfind: ARGS ds, word wait_class, word 0, word 0
        API 2, 50
        or ax, ax
        jnz .wfound
        call pump
        dec word [n5]
        jnz .wfind
.wfound:
        mov [child_window], ax
        call pump
        ARGS word [child_window]
        API 2, 224                      ; GetWindowTask
        mov [n4], ax
        ARGS word [n4], word 1
        API 4, 77                       ; TerminateApp(task, NO_UAE_BOX)
        mov [n1], ax
        mov word [n5], 300
.tgone: ARGS word [child_window]
        API 2, 47
        or ax, ax
        jz .tclosed
        call pump
        dec word [n5]
        jnz .tgone
.tclosed:
        call pump
        ARGS word [child_window]
        API 2, 47
        mov [n2], ax
        ARGS word [child]
        API 1, 48
        push ax
        push word [n2]
        mov ax, [child_window]
        call nonzero_ax
        push ax
        PRINT f_terminate, 3

; ---------------------------------------------------- GlobalFreeAll last
freeall:
        ARGS word 2, word 0, word 64
        API 1, 15                       ; GlobalAlloc
        mov [n1], ax
        ARGS word 2, word 0, word 128
        API 1, 15
        mov [n2], ax
        ARGS word 0
        API 1, 26                       ; GlobalFreeAll(0)
        mov [n3], ax
        ARGS word [n1]
        API 1, 20
        push ax
        ARGS word [n2]
        API 1, 22
        push ax
        push word [n3]
        PRINT f_freeall, 3

finish: mov si, done
        call put_text
        ARGS word [file]
        API 1, 81                       ; _lclose
        ARGS ds, word [fend_at], word 0
        API 1, 83
        push ax
        API 1, 81
        mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; ------------------------------------------------------- stack frames
; Two far frames of the Windows kind (an odd BP): the inner one asks for
; the trace from its own CS:IP and BP and walks it.
st_outer:
        inc bp
        push bp
        mov bp, sp
        push ds
        push cs
        call st_inner
st_back_outer:
        pop ds
        pop bp
        dec bp
        retf
st_inner:
        inc bp
        push bp
        mov bp, sp
        push ds
        mov [first_bp], bp
        mov word [ste], 0x14
        mov word [ste + 2], 0
        ARGS ds, word ste, ss, cs, word st_here, bp
        API 4, 67                       ; StackTraceCSIPFirst
st_here:
        mov word [count], 0
.frame: or ax, ax
        jz .end
        inc word [count]
        cmp word [count], 8
        ja .end
        mov ax, [ste + 4]               ; hTask
        cmp ax, [task]
        mov ax, 0
        jne .t
        inc ax
.t:     push ax
        mov ax, [ste + 0x0e]            ; hModule
        cmp ax, [module]
        mov ax, 0
        jne .m
        inc ax
.m:     push ax
        push word [ste + 0x12]          ; wFlags
        push word [ste + 0x10]          ; wSegment
        push word [ste + 0x0c]          ; wIP
        mov ax, [ste + 0x0a]            ; wCS
        mov cx, cs
        cmp ax, cx
        mov ax, 0
        jne .c
        inc ax
.c:     push ax
        mov ax, [first_bp]
        sub ax, [ste + 8]               ; wBP below the first
        neg ax
        push ax
        mov ax, [ste + 6]
        mov cx, ss
        cmp ax, cx
        mov ax, 0
        jne .s
        inc ax
.s:     push ax
        PRINT f_frame, 8
        ARGS ds, word ste
        API 4, 68                       ; StackTraceNext
        jmp .frame
.end:   push word [count]
        PRINT f_frames, 1
        pop ds
        pop bp
        dec bp
        retf

; ------------------------------------------------------------ callbacks

; HGLOBAL FAR PASCAL res_handler(HGLOBAL hMem, HINSTANCE hModule, HRSRC hRes):
; counts and hands on to the handler that was there.
res_handler:
        push bp
        mov bp, sp
        push ds
        push ss
        pop ds
        inc word [calls]
        push word [bp + 10]
        push word [bp + 8]
        push word [bp + 6]
        call far [old_handler]
        pop ds
        pop bp
        retf 6

; KERNEL's DOS entry: counts and goes on to the old one.
dos_proc:
        inc word [ss:dos_calls]
        jmp far [ss:old_dos]

; BOOL FAR PASCAL monitor_callback(HMONITOR, HDC, LPRECT, LPARAM)
monitor_callback:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        push ss
        pop ds
        inc word [calls]
        mov ax, [bp + 16]
        mov [mon_handle], ax
        mov ax, [bp + 6]
        mov [mon_data], ax
        les bx, [bp + 10]
        mov ax, [es:bx]
        mov [mon_rect], ax
        mov ax, [es:bx + 2]
        mov [mon_rect + 2], ax
        mov ax, [es:bx + 4]
        mov [mon_rect + 4], ax
        mov ax, [es:bx + 6]
        mov [mon_rect + 6], ax
        mov ax, 1
        pop di
        pop si
        pop ds
        pop bp
        retf 12

; void FAR PASCAL event_callback(HWINEVENTHOOK, DWORD, HWND, LONG, LONG,
; DWORD, DWORD)
event_callback:
        retf 26

; LRESULT FAR PASCAL main_procedure(HWND, UINT, WPARAM, LPARAM)
main_procedure:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        push ss
        pop ds
        mov ax, [bp + 12]
        cmp ax, 0x100                   ; WM_KEYDOWN
        jne .c
        cmp word [bp + 10], 0x41
        jne .default
        inc word [keys]
        jmp .default
.c:     cmp ax, 0x102                   ; WM_CHAR
        jne .default
        cmp word [bp + 10], 'a'
        jne .default
        inc word [chars]
.default:
        ARGS word [bp + 14], word [bp + 12], word [bp + 10], word [bp + 8], word [bp + 6]
        API 2, 107                      ; DefWindowProc
        pop di
        pop si
        pop ds
        pop bp
        retf 10

; ---------------------------------------------------------------- drop
drop_mode:
        mov word [wc + 2], drop_procedure
        mov word [wc + 22], drop_class
        call register
        ARGS word 0, word 0, ds, word drop_class, ds, word drop_class, word 0x10cf, word 0, word 30, word 260, word 300, word 150, word 0, word 0, word [instance], word 0, word 0
        API 2, 452
        mov [window], ax
        API 1, 36
        mov [task], ax
        ; two hooks of the task, for MSINFO32's list
        ARGS word 3, cs, word hook_getmessage, word [instance], word [task]
        API 2, 291                      ; SetWindowsHookEx(WH_GETMESSAGE)
        mov [hook1], ax
        mov [hook1 + 2], dx
        ARGS word 4, cs, word hook_callwnd, word [instance], word [task]
        API 2, 291                      ; SetWindowsHookEx(WH_CALLWNDPROC)
        mov [hook2], ax
        mov [hook2 + 2], dx
        mov ax, [hook1]
        or ax, [hook1 + 2]
        call nonzero_ax
        mov [n1], ax
        mov ax, [hook2]
        or ax, [hook2 + 2]
        call nonzero_ax
        push ax
        push word [n1]
        PRINT f_drophooks, 2
.loop:  ARGS ds, word msg, word 0, word 0, word 0
        API 2, 108                      ; GetMessage
        or ax, ax
        jz .quit
        ARGS ds, word msg
        API 2, 113
        ARGS ds, word msg
        API 2, 114
        jmp .loop
.quit:  ARGS word [hook1 + 2], word [hook1]
        API 2, 292                      ; UnhookWindowsHookEx
        ARGS word [hook2 + 2], word [hook2]
        API 2, 292
        jmp finish

; DWORD FAR PASCAL hook_*(int code, WPARAM, LPARAM): the next hook
hook_getmessage:
        push bp
        mov bp, sp
        push ds
        push ss
        pop ds
        ARGS word [hook1 + 2], word [hook1], word [bp + 12], word [bp + 10], word [bp + 8], word [bp + 6]
        API 2, 293                      ; CallNextHookEx
        pop ds
        pop bp
        retf 8
hook_callwnd:
        push bp
        mov bp, sp
        push ds
        push ss
        pop ds
        ARGS word [hook2 + 2], word [hook2], word [bp + 12], word [bp + 10], word [bp + 8], word [bp + 6]
        API 2, 293
        pop ds
        pop bp
        retf 8

drop_procedure:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        push ss
        pop ds
        mov ax, [bp + 12]
        cmp ax, 0x405                   ; WM_USER + 5: QuerySendMessage
        jne .n6
        mov word [qmsg], 0
        ARGS word 0, word 0, word 0, ds, word qmsg
        API 2, 184
        mov [n1], ax
        mov ax, [qmsg]
        cmp ax, [bp + 14]
        mov ax, 0
        jne .q
        inc ax
.q:     push word [qmsg + 6]
        push word [qmsg + 4]
        push word [qmsg + 2]
        push ax
        push word [n1]
        PRINT f_qsm, 5
        mov ax, 0x77
        xor dx, dx
        jmp .back
.n6:    cmp ax, 0x406                   ; WM_USER + 6: drop on the window in wParam
        jne .n2
        mov ax, [bp + 10]
        mov [target], ax
        call drops
        xor ax, ax
        xor dx, dx
        jmp .back
.n2:    cmp ax, 2                       ; WM_DESTROY
        jne .default
        ARGS word 0
        API 2, 6
        xor ax, ax
        xor dx, dx
        jmp .back
.default:
        ARGS word [bp + 14], word [bp + 12], word [bp + 10], word [bp + 8], word [bp + 6]
        API 2, 107
.back:  pop di
        pop si
        pop ds
        pop bp
        retf 10

; the four drops: kind 0 a DROPFILESTRUCT posted, 1 sent, 2 outside the
; client area, 3 a DROPFILES of the 32-bit shape
drops:  mov word [kind], 0
.next:  cmp word [kind], 4
        jb .one
        ARGS word [target], word 0x407, word 0, word 0, word 0
        API 2, 110                      ; PostMessage(WM_USER + 7)
        ret
.one:   ARGS word 0x2042, word 0, word 128
        API 1, 15                       ; GlobalAlloc(GHND | GMEM_DDESHARE)
        mov [hdrop], ax
        ARGS ax
        API 1, 18                       ; GlobalLock
        mov es, dx
        mov di, ax
        cmp word [kind], 3
        je .wide
        mov word [es:di], 8             ; wSize
        mov word [es:di + 2], 5         ; pt
        mov word [es:di + 4], 6
        mov word [es:di + 6], 0         ; fInNonClientArea
        cmp word [kind], 2
        jne .names8
        mov word [es:di + 2], -3
        mov word [es:di + 4], 4
        mov word [es:di + 6], 1
.names8:
        add di, 8
        jmp .names
.wide:  mov word [es:di], 0x14          ; pFiles
        mov word [es:di + 2], 0
        mov word [es:di + 4], 7         ; pt.x
        mov word [es:di + 6], 0
        mov word [es:di + 8], 8         ; pt.y
        mov word [es:di + 10], 0
        mov word [es:di + 12], 0        ; fNC
        mov word [es:di + 14], 0
        mov word [es:di + 16], 0        ; fWide
        mov word [es:di + 18], 0
        add di, 0x14
.names: mov si, drop_names
        mov cx, drop_names_end - drop_names
        rep movsb
        ARGS word [hdrop]
        API 1, 19                       ; GlobalUnlock
        cmp word [kind], 1
        jne .post
        ARGS word [target], word 0x233, word [hdrop], word 0, word 0
        API 2, 111                      ; SendMessage
        jmp .sent
.post:  ARGS word [target], word 0x233, word [hdrop], word 0, word 0
        API 2, 110                      ; PostMessage
.sent:  mov [n1], ax
        mov word [n5], 30
.wait:  call pump
        dec word [n5]
        jnz .wait
        ARGS word [hdrop]
        API 1, 20                       ; GlobalSize
        mov [n2], ax
        ARGS word [hdrop]
        API 1, 22                       ; GlobalFlags
        push ax
        push word [n2]
        push word [n1]
        push word [kind]
        PRINT f_drop16, 4
        inc word [kind]
        jmp .next

; ---------------------------------------------------------------- wait
wait_mode:
        mov word [wc + 2], wait_procedure
        mov word [wc + 22], wait_class
        call register
        ARGS word 0, word 0, ds, word wait_class, ds, word wait_class, word 0x10cf, word 0, word 360, word 260, word 200, word 100, word 0, word 0, word [instance], word 0, word 0
        API 2, 452
.loop:  ARGS ds, word msg, word 0, word 0, word 0
        API 2, 108
        or ax, ax
        jz .quit
        ARGS ds, word msg
        API 2, 114
        jmp .loop
.quit:  mov ax, 4c00h
        API 1, 102
        jmp $

wait_procedure:
        push bp
        mov bp, sp
        push ds
        push ss
        pop ds
        cmp word [bp + 12], 2
        jne .default
        ARGS word 0
        API 2, 6
        xor ax, ax
        xor dx, dx
        jmp .back
.default:
        ARGS word [bp + 14], word [bp + 12], word [bp + 10], word [bp + 8], word [bp + 6]
        API 2, 107
.back:  pop ds
        pop bp
        retf 10

; ------------------------------------------------------------- helpers

; register: RegisterClass of wc with the procedure and name already set
register:
        mov word [wc], 0
        mov [wc + 4], cs
        mov word [wc + 6], 0
        mov word [wc + 8], 0
        mov ax, [instance]
        mov [wc + 10], ax
        mov word [wc + 12], 0
        mov word [wc + 14], 0
        mov word [wc + 16], 6
        mov word [wc + 18], 0
        mov word [wc + 20], 0
        mov [wc + 24], ds
        ARGS ds, word wc
        API 2, 57
        ret

; pump: the messages of the queue, then a tenth of a second
pump:   push si
        API 2, 13                       ; GetTickCount
        add ax, 100
        mov [pump_end], ax
.peek:  ARGS ds, word msg, word 0, word 0, word 0, word 1
        API 2, 109                      ; PeekMessage(PM_REMOVE)
        or ax, ax
        jz .idle
        ARGS ds, word msg
        API 2, 113
        ARGS ds, word msg
        API 2, 114
        jmp .peek
.idle:  API 1, 29                       ; Yield
        API 2, 13
        sub ax, [pump_end]
        js .peek
        pop si
        ret

nonzero_ax:
        or ax, ax
        jz .zero
        mov ax, 1
.zero:  ret

; small_ax: 1 when AX is within 2 of zero
small_ax:
        add ax, 2
        cmp ax, 4
        mov ax, 0
        ja .no
        inc ax
.no:    ret

hexdump:
        push ds
        pop es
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

code_scratch dw 0
code_end:

section data
data_start:
        times 16 db 0
instance dw 0
module   dw 0
task     dw 0
tail_seg dw 0
tail_off dw 0
mode     db 0, 0
file     dw 0
fout_at  dw fout
fend_at  dw fend
window   dw 0
target   dw 0
kind     dw 0
hdrop    dw 0
hres     dw 0
child    dw 0
child_window dw 0
child_module dw 0
count    dw 0
calls    dw 0
keys     dw 0
chars    dw 0
dos_calls dw 0
pump_end dw 0
first_bp dw 0
n1       dw 0
n2       dw 0
n3       dw 0
n4       dw 0
n5       dw 0
n6       dw 0
user_ds  dw 0
menu_popup dw 0
l1       dw 0
l2       dw 0
l3       dw 0
mon_handle dw 0
mon_data dw 0
mon_rect dw 0, 0, 0, 0
old_handler dw 0, 0
old_dos  dw 0, 0
hook1    dw 0, 0
hook2    dw 0, 0
point    dw 0, 0
rect     dw 0, 0, 0, 0
seginfo  times 12 db 0
li       times 6 db 0
le       times 0x16 db 0
ste      times 0x14 db 0
ce       times 0x108 db 0
ti       times 12 db 0
me       times 0x114 db 0
te       times 0x28 db 0
wc       times 26 db 0
msg      times 18 db 0
qmsg     times 18 db 0
mi       times 0x1c db 0
mi2      times 0x1c db 0
tme      times 0x10 db 0
cii      times 12 db 0
input    times 0x1c db 0
ci       times 0x0e db 0
gti      times 0x1c db 0
kbinfo   times 16 db 0
keystate times 256 db 0
and_bits times 32 db 0xff
xor_bits times 32 db 0
priorities dw 1, -2, -100, 0, 100, -15, 0x7fff
system_names dw kernel_name, user_name, gdi_name, keyboard_name, system_name, shell_name, -1, 0
fout     db 'C:\ENT16.TXT', 0
fend     db 'C:\ENT16.END', 0
fout_drop db 'C:\DROP16.TXT', 0
fend_drop db 'C:\DROP16.END', 0
fprobe   db 'C:\ENT16.EXE', 0
space    db ' ', 0
kernel_name db 'KERNEL', 0
user_name db 'USER', 0
gdi_name db 'GDI', 0
keyboard_name db 'KEYBOARD', 0
system_name db 'SYSTEM', 0
shell_name db 'SHELL', 0
own_name db 'ENT16', 0
kernel32_name db 'KERNEL32.DLL', 0
notepad_path db 'C:\WINDOWS\NOTEPAD.EXE', 0
notepad_class db 'Notepad', 0
notepad_name db 'NOTEPAD', 0
self_wait db 'C:\ENT16.EXE w', 0
main_class db 'Ent16Main', 0
drop_class db 'Ent16Drop', 0
wait_class db 'Ent16Wait', 0
item_text db 'Item', 0
probe_text db 'PROBE', 0
drop_names db 'C:\WINDOWS\NOTEPAD.EXE', 0, 'C:\NO SUCH FILE.TXT', 0, 0
drop_names_end:
done     db 'DONE16', 13, 10, 0
f_codeinfo db 'codeinfo %s=%u:%x,%x,%x,%x,h%u,%u,ver=%x', 13, 10, 0
f_seeuser db 'seeuser16=%x,offset=%u,userds=%u', 13, 10, 0
f_chains db 'chains=%s', 13, 10, 0
piece_chain db ' %d:%u', 0
f_master db 'master=%u,%u:%s', 13, 10, 0
f_queue  db 'taskqueue=%x,%x', 13, 10, 0
piece_prio db ' %d:%x', 0
f_priority db 'priority=%s', 13, 10, 0
f_event  db 'postevent=%u,wait=%u', 13, 10, 0
f_allocres db 'allocres=%u:%u,%u:%u,%x', 13, 10, 0
f_reshandler db 'reshandler=%u,calls=%u,load=%u:%u,back=%u', 13, 10, 0
f_directres db 'directres=%u:%u,%x', 13, 10, 0
f_access db 'access=%x,%x,set=%x,%x', 13, 10, 0
f_replace db 'replaceinst=%x', 13, 10, 0
f_dosproc db 'dosproc=%u,open=%u,calls=%u,back=%u', 13, 10, 0
f_heapspaces db 'heapspaces.own=%x/%x', 13, 10, 0
f_localinfo db 'localinfo=%u,items=%u', 13, 10, 0
f_local  db 'local %x,%x,%x,%x,%u,%x,%u,%x', 13, 10, 0
f_locals db 'locals=%u', 13, 10, 0
f_localuser db 'localinfo.user=%u', 13, 10, 0
f_stfirst db 'stfirst=%u', 13, 10, 0
f_frame  db 'frame ss%u,bp+%u,cs%u,ip=%x,seg=%u,flags=%u,module%u,task%u', 13, 10, 0
f_frames db 'frames=%u', 13, 10, 0
f_classes db 'classes=%u,own=%u:%s', 13, 10, 0
f_memory db 'memory=%u:%s,limit=%u,zero=%u,write=%u:%x', 13, 10, 0
f_timer  db 'timer=%u,tick=%u,vm=%u,vmset=%u', 13, 10, 0
f_tasks  db 'taskcsip=%lx,set=%lx,switch=%u', 13, 10, 0
f_local32 db 'local32info=%u', 13, 10, 0
f_qsm_out db 'qsm.outside=%u,%x', 13, 10, 0
f_lockinput db 'lockinput=%x,%x', 13, 10, 0
f_sysmenu db 'setsystemmenu=%u,same=%u', 13, 10, 0
f_keybd  db 'keybd_event=keydown %u,char %u', 13, 10, 0
f_mouse  db 'mouse_event=x%u,y%u', 13, 10, 0
f_monitors db 'monitors=%u,calls=%u,data=%x,handle=%u,rect=%d,%d,%d,%d', 13, 10, 0
f_copycursor db 'copycursor=%u,differs=%u', 13, 10, 0
f_menuinfo db 'menuinfo=%x,%x:%s', 13, 10, 0
f_tme    db 'trackmouseevent=%u:%x,%x,%x,%x,%x,%x', 13, 10, 0
f_cursorind db 'cursoricon=%u', 13, 10, 0
f_iconid db 'iconid=%u,handler=%u,destroy=%u', 13, 10, 0
f_internalpos db 'internalpos=%u:%d,%d,%d,%d', 13, 10, 0
f_setinternal db 'setinternalpos=%x:%d,%d,%d,%d', 13, 10, 0
f_childscroll db 'childscroll=%x,%x', 13, 10, 0
f_cdsex  db 'cdsex=%lx', 13, 10, 0
f_input  db 'input=%x,%x,%x', 13, 10, 0
f_winevent db 'winevent=%u,%u', 13, 10, 0
f_wmfn   db 'windowmodule=%u:%s', 13, 10, 0
f_cursorinfo db 'cursorinfo=%u,flags=%x,%x,same=%u', 13, 10, 0
f_gti    db 'guithreadinfo=%u,flags=%x,active=%u,focus=%u', 13, 10, 0
f_inquire db 'inquire=%u:%s', 13, 10, 0
f_toascii db 'toascii=%u:%x,%u:%x', 13, 10, 0
f_kbex   db 'kbex=%u:%x,vk=%x,map=%x,none=%x', 13, 10, 0
f_oemkeyscan db 'oemkeyscan=%lx,%lx,%lx', 13, 10, 0
f_kbtype db 'kbtype=seg%u,%u,%u,%u', 13, 10, 0
f_inquireex db 'inquireex=%u:%s', 13, 10, 0
f_kbmisc db 'kbmisc=%x,%x,%u', 13, 10, 0
f_win95  db 'win95=%u,%lx', 13, 10, 0
f_winexec db 'winexec=%u,usage=%u,module=%u,same=%u,file=%s', 13, 10, 0
f_modfind db 'winexec.entry=%u:%s,%u,%s', 13, 10, 0
f_winexec2 db 'winexec.names=%u,word=%u,ver=%x,task=%u,inst=%u,mod=%u,%s', 13, 10, 0
f_moduledb db 'winexec.db=%u:%s', 13, 10, 0
f_winexec_end db 'winexec.end=%u', 13, 10, 0
f_terminate db 'terminate=%u,window=%u,usage=%u', 13, 10, 0
f_freeall db 'freeall=%x,size=%u,flags=%x', 13, 10, 0
f_drophooks db 'drop.hooks=%u,%u', 13, 10, 0
f_qsm    db 'qsm=%u,hwnd=%u,msg=%x,wp=%x,lp=%x', 13, 10, 0
f_drop16 db 'drop16.%u=%x,size=%u,flags=%x', 13, 10, 0
piece    times 200 db 0
trace    times 400 db 0
names    times 720 db 0
name     times 132 db 0
hex      times 140 db 0
buffer   times 80 db 0
line     times 1100 db 0
data_end:

section fix
fix_end:
