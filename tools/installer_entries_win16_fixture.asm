; SPDX-License-Identifier: GPL-2.0-or-later
; Three entries the 16-bit Wise installers and uninstallers stand on, as a
; program asks them (tools/test_win16_installer_entries_host.py):
;
; dlgproc  DWL_DLGPROC (index 4) of a dialog through GetWindowLong and
;          SetWindowLong of 16-bit USER: the far pointer of the dialog's
;          procedure, read, replaced, read again and called with
;          CallWindowProc, the way CTL3D's subclass of a dialog calls the
;          program's procedure for WM_CTLCOLOR;
; vdm      GetVDMPointer32W (KERNEL.516) for a pointer into DS and CS, past
;          the limit of DS, in real mode, with a GDT, a null and a freed
;          selector, and whether it takes six bytes off the stack;
; name     GetProcAddress of KERNEL by the names of KRNL386.EXE, against
;          the same entry by its ordinal;
; library  GetProcAddress of a library (CTL3DV2.DLL) by its module handle,
;          by its instance handle and by a code selector of it;
; size     GlobalSize of the program's automatic data segment and of the
;          library's.
;
; Every line goes to C:\INSTENT.TXT and, when it opens, to COM1; the last
; is MEASURE_DONE (the same program measures the real Windows). The New
; Executable is made as for tools/layer_win16_fixture.asm.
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

; GetVDMPointer32W(selector, offset, mode) into DX:AX; the stack pointer is
; put back afterwards and its difference kept in [vdm_sp].
%macro VDM 3
        mov [sp_before], sp
        push word %1
        push word %2
        push word %3
        API 1, 516                      ; GetVDMPointer32W
        mov cx, sp
        sub cx, [sp_before]
        or [vdm_sp], cx
        mov sp, [sp_before]
%endmacro

; KERNEL 1, USER 2
section code
code_start:
        API 1, 91                       ; InitTask
        mov [instance], di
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

; ------------------------------------------------------------ DWL_DLGPROC
        push word [instance]
        push ds
        push word template
        push word 0                     ; no owner
        push cs
        push word proc1
        API 2, 219                      ; CreateDialogIndirect
        mov [dialog], ax
        push ax
        push word 4                     ; DWL_DLGPROC
        API 2, 135                      ; GetWindowLong
        mov bx, proc1
        call same
        mov [read1], ax
        push word [dialog]
        push word 4
        push cs
        push word proc2
        API 2, 136                      ; SetWindowLong
        mov bx, proc1
        call same
        mov [set1], ax
        push word [dialog]
        push word 4
        API 2, 135                      ; GetWindowLong
        mov bx, proc2
        call same
        mov [read2], ax
        push word [dialog]
        push word 0x0401
        push word 0
        push word 0
        push word 0
        API 2, 111                      ; SendMessage
        push word [dialog]
        push word 4
        API 2, 135                      ; GetWindowLong
        push dx
        push ax
        push word [dialog]
        push word 0x0402
        push word 0
        push word 0
        push word 0
        API 2, 122                      ; CallWindowProc
        mov [answer], ax
        push word [dialog]
        push word 4
        push cs
        push word proc1
        API 2, 136                      ; SetWindowLong
        mov bx, proc2
        call same
        mov [set2], ax
        push word [dialog]
        push word 0x0401
        push word 0
        push word 0
        push word 0
        API 2, 111                      ; SendMessage
        push word [dialog]
        API 2, 53                       ; DestroyWindow
        push word [answer]
        push word [count2b]
        push word [count2]
        push word [count1]
        push word [set2]
        push word [read2]
        push word [set1]
        push word [read1]
        push ds
        push word f_dlgproc
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 24
        mov si, line
        call put

; ------------------------------------------------------- GetVDMPointer32W
        push ds
        API 1, 186                      ; GetSelectorBase
        mov [base_ds], ax
        mov [base_ds + 2], dx
        push cs
        API 1, 186
        mov [base_cs], ax
        mov [base_cs + 2], dx
        VDM ds, 0x0010, 1
        sub ax, [base_ds]
        sbb dx, [base_ds + 2]
        mov [v_ds], ax
        mov [v_ds + 2], dx
        VDM ds, 0xfff0, 1
        sub ax, [base_ds]
        sbb dx, [base_ds + 2]
        mov [v_beyond], ax
        mov [v_beyond + 2], dx
        VDM cs, 0x0020, 1
        sub ax, [base_cs]
        sbb dx, [base_cs + 2]
        mov [v_cs], ax
        mov [v_cs + 2], dx
        VDM 0x1234, 0x0010, 0
        mov [v_real], ax
        mov [v_real + 2], dx
        VDM 0xffff, 0x0010, 0
        mov [v_wrap], ax
        mov [v_wrap + 2], dx
        VDM 0x0028, 0x0010, 1
        mov [v_gdt], ax
        mov [v_gdt + 2], dx
        VDM 0x0000, 0x0010, 1
        mov [v_null], ax
        mov [v_null + 2], dx
        push ds
        API 1, 175                      ; AllocSelector
        mov [freed], ax
        push ax
        API 1, 176                      ; FreeSelector
        VDM [freed], 0x0010, 1
        mov [v_freed], ax
        mov [v_freed + 2], dx
        push word [v_freed + 2]
        push word [v_freed]
        push word [v_null + 2]
        push word [v_null]
        push word [v_gdt + 2]
        push word [v_gdt]
        push word [v_wrap + 2]
        push word [v_wrap]
        push word [v_real + 2]
        push word [v_real]
        push word [v_cs + 2]
        push word [v_cs]
        push word [v_beyond + 2]
        push word [v_beyond]
        push word [v_ds + 2]
        push word [v_ds]
        push word [vdm_sp]
        push ds
        push word f_vdm
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 42
        mov si, line
        call put

; ------------------------------------------------- KERNEL's names
        push ds
        push word s_kernel
        API 1, 47                       ; GetModuleHandle
        mov [kernel], ax
        mov si, names
.name:  mov bx, [si]
        or bx, bx
        jz .names_done
        push si
        push word [kernel]
        push ds
        push bx
        API 1, 50                       ; GetProcAddress by name
        pop si
        mov [by_name], ax
        mov [by_name + 2], dx
        push si
        push word [kernel]
        push word 0
        push word [si + 2]
        API 1, 50                       ; GetProcAddress by ordinal
        pop si
        ; 0 none by name, 1 the entry of the ordinal, 2 another one
        xor cx, cx
        mov bx, [by_name]
        or bx, [by_name + 2]
        jz .print
        inc cx
        cmp ax, [by_name]
        jne .other
        cmp dx, [by_name + 2]
        je .print
.other: inc cx
.print: push si
        push cx
        push ds
        push word [si]
        push ds
        push word f_name
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 14
        mov si, line
        call put
        pop si
        add si, 4
        jmp .name
.names_done:

; ------------------------------------------------- a library by its handles
        push ds
        push word s_library
        API 1, 95                       ; LoadLibrary
        mov [lib_instance], ax
        push ds
        push word s_module
        API 1, 47                       ; GetModuleHandle
        mov [lib_module], ax
        push ax
        push ds
        push word s_entry
        API 1, 50                       ; GetProcAddress
        mov [p_module], ax
        mov [p_module + 2], dx
        push word [lib_instance]
        push ds
        push word s_entry
        API 1, 50
        mov [p_instance], ax
        mov [p_instance + 2], dx
        push word [p_module + 2]        ; the code selector of the entry
        push ds
        push word s_entry
        API 1, 50
        mov [p_segment], ax
        mov [p_segment + 2], dx
        xor ax, ax
        cmp word [lib_instance], 32
        jbe .loaded
        inc ax
.loaded:
        mov [l_loaded], ax
        xor ax, ax
        mov bx, [lib_instance]
        cmp bx, [lib_module]
        je .differ
        inc ax
.differ:
        mov [l_differ], ax
        xor ax, ax
        mov bx, [p_module]
        or bx, [p_module + 2]
        jz .found
        inc ax
.found: mov [l_found], ax
        mov si, p_instance
        call equal_entry
        mov [l_instance], ax
        mov si, p_segment
        call equal_entry
        mov [l_segment], ax
        push word [lib_instance]
        API 1, 20                       ; GlobalSize of the library's data
        mov [size_library], ax
        mov [size_library + 2], dx
        push ds
        API 1, 20                       ; GlobalSize of the program's data
        mov [size_program], ax
        mov [size_program + 2], dx
        push word [lib_instance]
        API 1, 96                       ; FreeLibrary
        push word [l_segment]
        push word [l_instance]
        push word [l_found]
        push word [l_differ]
        push word [l_loaded]
        push ds
        push word f_library
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 18
        mov si, line
        call put
        push word [size_library + 2]
        push word [size_library]
        push word [size_program + 2]
        push word [size_program]
        push ds
        push word f_size
        push ds
        push word line
        API 2, 420                      ; wsprintf
        add sp, 16
        mov si, line
        call put

        mov si, s_done
        call put
        mov si, s_measured
        call put
        push word [outfile]
        API 1, 81                       ; _lclose
        cmp word [com], -1
        je quit
        push word [com]
        API 1, 81
quit:   mov ax, 4c00h
        API 1, 102                      ; DOS3Call
        jmp $

; same: AX 1 when DX:AX is CS:BX, else 0.
same:   cmp ax, bx
        jne .no
        mov ax, cs
        cmp ax, dx
        jne .no
        mov ax, 1
        ret
.no:    xor ax, ax
        ret

; equal_entry: AX 1 when the dword at ds:si is the one at p_module.
equal_entry:
        mov ax, [si]
        cmp ax, [p_module]
        jne .no
        mov ax, [si + 2]
        cmp ax, [p_module + 2]
        jne .no
        mov ax, 1
        ret
.no:    xor ax, ax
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

; BOOL FAR PASCAL proc1(HWND, UINT, WPARAM, LPARAM) and proc2: they count
; message 401h (proc2 402h as well) and answer TRUE, proc2 1234h for 402h.
; Called without MakeProcInstance, so DS is taken from SS, the task's.
proc1:  push bp
        mov bp, sp
        push ds
        mov ax, ss
        mov ds, ax
        xor ax, ax
        cmp word [bp + 12], 0x0401
        jne .out
        inc word [count1]
        mov ax, 1
.out:   pop ds
        pop bp
        retf 10
proc2:  push bp
        mov bp, sp
        push ds
        mov ax, ss
        mov ds, ax
        xor ax, ax
        cmp word [bp + 12], 0x0401
        jne .call
        inc word [count2]
        mov ax, 1
.call:  cmp word [bp + 12], 0x0402
        jne .out
        inc word [count2b]
        mov ax, 0x1234
.out:   pop ds
        pop bp
        retf 10
code_end:

section data
data_start:
        times 16 db 0                   ; the words of the local heap and the stack
instance dw 0
outfile  dw -1
com      dw -1
dialog   dw 0
read1    dw 0
set1     dw 0
read2    dw 0
set2     dw 0
answer   dw 0
count1   dw 0
count2   dw 0
count2b  dw 0
sp_before dw 0
vdm_sp   dw 0
base_ds  dd 0
base_cs  dd 0
freed    dw 0
v_ds     dd 0
v_beyond dd 0
v_cs     dd 0
v_real   dd 0
v_wrap   dd 0
v_gdt    dd 0
v_null   dd 0
v_freed  dd 0
kernel   dw 0
by_name  dd 0
lib_instance dw 0
lib_module dw 0
p_module dd 0
p_instance dd 0
p_segment dd 0
l_loaded dw 0
l_differ dw 0
l_found  dw 0
l_instance dw 0
l_segment dw 0
size_program dd 0
size_library dd 0
; A modeless dialog: WS_POPUP DS_MODALFRAME, not visible, no controls.
template:
        dd 0x80000080
        db 0                            ; no controls
        dw 10, 10, 100, 40
        db 0                            ; no menu
        db 0                            ; the dialog class
        db 'Entries16', 0
outname  db 'C:\INSTENT.TXT', 0
comname  db 'COM1', 0
s_kernel db 'KERNEL', 0
s_library db 'CTL3DV2.DLL', 0
s_module db 'CTL3DV2', 0
s_entry  db 'Ctl3dRegister', 0
n_vdm    db 'GetVDMPointer32W', 0
n_callex db '_CallProcEx32W', 0
n_load32 db 'LoadLibraryEx32W', 0
n_badread db 'IsBadReadPtr', 0
n_tempname db 'GetTempFileName', 0
n_dosalloc db 'GlobalDosAlloc', 0
n_findfirst db 'FindFirstFile', 0
n_version db 'GetVersionEx', 0
n_upper  db 'GETTEMPDRIVE', 0
n_none   db 'NoSuchEntry', 0
names    dw n_vdm, 516, n_callex, 518, n_load32, 513, n_badread, 334, n_tempname, 97
         dw n_dosalloc, 184, n_findfirst, 413, n_version, 149, n_upper, 92, n_none, 1
         dw 0, 0
f_dlgproc db 'dlgproc read=%d set=%d reread=%d restore=%d calls1=%d calls2=%d called=%d answer=%x', 13, 10, 0
f_vdm    db 'vdm sp=%d ds=%lx beyond=%lx cs=%lx real=%lx wrap=%lx gdt=%lx null=%lx freed=%lx', 13, 10, 0
f_name   db 'name %s=%d', 13, 10, 0
f_library db 'library loaded=%d differ=%d module=%d instance=%d segment=%d', 13, 10, 0
f_size   db 'size program=%lx library=%lx', 13, 10, 0
s_done   db 'done', 13, 10, 0
s_measured db 'MEASURE_DONE', 13, 10, 0
line     times 200 db 0
         times 64 db 0
data_end:

section fix
fix_end:
