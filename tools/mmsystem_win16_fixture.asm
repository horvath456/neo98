; SPDX-License-Identifier: GPL-2.0-or-later
; The entries of the 16-bit MMSYSTEM that a program of Windows 3.1 or a game
; calls beside the wave output: the timer, the auxiliary devices, the rest of
; the wave output, the buffered file I/O, MCI and the drivers, MIDI output and
; input, the joystick and the mixer (tools/test_mmsystem_win16_host.py).
;
; timer    601 timeGetSystemTime, 602 timeSetEvent with a callback of this
;          program, 603 timeKillEvent, 604 timeGetDevCaps, 605
;          timeBeginPeriod, 606 timeEndPeriod
; aux      351 to 354
; wave     403 waveOutGetErrorText, 413/414 the pitch, 416 waveOutSetVolume,
;          417/418 the playback rate, 419 waveOutBreakLoop, 420 waveOutGetID
; mmio     1215 to 1222, 1225, 1226 over a RIFF file of its own, and an IO
;          procedure of this program
; mci      703, 712, 714 to 717; 1100 to 1103 (the driver calls); 30, 32, 33
; midi     202 to 216, 250 to 257 (output), 302 to 313 (input)
; joy      102 to 111
; mixer    800 to 809
;
; A machine without a sound card (Windows 98 SE under QEMU) has no wave,
; MIDI or mixer device; the lines of an open device come only where one is
; (they start with "dev.").
;
; Each line goes to C:\MMSYS16.TXT and, when it opens, to COM1 (Windows
; 98 SE under QEMU runs it from tools/win16_fixture_chain.asm).
; The timer comes last: its callback runs at interrupt time in Windows.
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

; KERNEL 1, USER 2, MMSYSTEM 3
%macro API 2
%%at:   db 0x9a, 0xff, 0xff, 0x00, 0x00
[section fix]
        dw %%at + 1 - code_start, %1, %2
__SECT__
%endmacro

; A Pascal call: the ordinal, then the arguments in their order.
%macro K 1-*
%rotate 1
%rep %0 - 1
        push %1
%rotate 1
%endrep
        API 1, %1
%endmacro
%macro U 1-*
%rotate 1
%rep %0 - 1
        push %1
%rotate 1
%endrep
        API 2, %1
%endmacro
%macro M 1-*
%rotate 1
%rep %0 - 1
        push %1
%rotate 1
%endrep
        API 3, %1
%endmacro

; One line: wsprintf of the text with the arguments that follow it (words,
; or dword [x] for %lx and %s), then put.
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

; A zero-ended text in the data segment, its offset in the name.
%macro TEXT 2
[section data]
%1:     db %2, 0
__SECT__
%endmacro

; AX to 1 when it is not zero.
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
        mov [pcaps + 2], ds
        mov [pmlname + 2], ds
        mov [pmltarget + 2], ds
        mov [pmcname + 2], ds
        mov [plogp + 2], ds
        K 83, ds, word outname, word 0  ; _lcreat
        mov [outfile], ax
        K 36                            ; GetCurrentTask
        mov [task], ax

        call aux
        call wave
        call mmio
        call midi
        call joy
        call mixer
        call timer
        ; MCI and the IO procedure last: in Windows 98 SE under QEMU the
        ; program ended with a fault in mciExecute once, and Windows stopped
        ; in the mmioOpen of the IO procedure once.
        call mci
        call ioproc

        SAY "DONE16"
        K 81, word [outfile]            ; _lclose
        mov ax, 4c00h
        int 21h

; ----------------------------------------------------------------- timer
timer:
%macro TCAPS 3
        mov word [caps], 0xaaaa
        mov word [caps + 2], 0xaaaa
        M 604, %1, %2, word %3
        SAY "tcaps %u=%u,%u,%x", word %3, ax, word [caps], word [caps + 2]
%endmacro
        TCAPS ds, word caps, 4
        TCAPS ds, word caps, 8
        TCAPS ds, word caps, 3
        TCAPS ds, word caps, 0
        TCAPS word 0, word 0, 4
%macro TSYS 1
        mov cx, 8
        mov di, mmt
        push ds
        pop es
        mov al, 0xaa
        rep stosb
        M 601, ds, word mmt, word %1
        mov [r1], ax
        M 607                           ; timeGetTime
        sub ax, [mmt + 2]
        cmp ax, 100
        sbb ax, ax
        neg ax
        SAY "tsys %u=%u,type=%x,near=%u,last=%x", word %1, word [r1], word [mmt], ax, word [mmt + 6]
%endmacro
        TSYS 8
        TSYS 6
        TSYS 5
        TSYS 0
%macro BEGIN 1
        M 605, word %1
        SAY "tbegin %u=%u", word %1, ax
%endmacro
%macro END 1
        M 606, word %1
        SAY "tend %u=%u", word %1, ax
%endmacro
        BEGIN 0
        BEGIN 1
        BEGIN 10
        END 10
        END 1
        END 1
        END 5
        BEGIN 1000
        END 1000
        BEGIN 1001
        END 1001
        BEGIN 0xffff
        END 0

        ; a one-shot of 30 ms
        mov word [tcount], 0
        M 602, word 30, word 5, cs, word timecb, word 0x1111, ds, word 0
        mov [id1], ax
        BOOL
        SAY "oneshot set=%u", ax
        mov cx, 400
        call pause
        mov ax, [tid]
        cmp ax, [id1]
        mov ax, 0
        jne .other
        inc ax
.other: SAY "oneshot count=%u,same=%u,msg=%u,user=%x,dw=%x", word [tcount], ax, word [tmsg], word [tuser], word [tdw]
        M 603, word [id1]
        SAY "oneshot kill=%u", ax

        ; a periodic one of 20 ms
        mov word [tcount], 0
        M 602, word 20, word 1, cs, word timecb, word 0x2222, ds, word 1
        mov [id2], ax
        BOOL
        SAY "periodic set=%u", ax
        mov cx, 600
        call pause
        M 603, word [id2]
        mov [r1], ax
        mov ax, [tcount]
        mov [r2], ax
        mov cx, 200
        call pause
        mov ax, [tcount]
        cmp ax, [r2]
        mov ax, 0
        jne .ran
        inc ax
.ran:   mov bx, [r2]
        cmp bx, 8
        mov bx, 0
        jb .few
        inc bx
.few:   mov cx, [tid]
        cmp cx, [id2]
        mov cx, 0
        jne .notsame
        inc cx
.notsame:
        SAY "periodic kill=%u,many=%u,stopped=%u,same=%u,user=%x", word [r1], bx, ax, cx, word [tuser]

%macro TSET 6
        M 602, word %1, word %2, %3, %4, word 0x3333, ds, word %5
        mov [r1], ax
        or ax, ax
        jz %%none
        M 603, ax
%%none: mov ax, [r1]
        BOOL
        SAY %6, ax
%endmacro
        TSET 1000, 10, cs, word timecb, 2, "flags2 set=%u"
        TSET 1000, 10, cs, word timecb, 0x10, "flags10 set=%u"
        TSET 1000, 10, cs, word timecb, 0x100, "flags100 set=%u"
        TSET 1000, 10, word 0, word 0, 0, "null set=%u"
        TSET 1000, 10, cs, word 0xfff0, 0, "beyond set=%u"
        TSET 1000, 0, cs, word timecb, 0, "res0 set=%u"
        TSET 0xffff, 10, cs, word timecb, 0, "delayffff set=%u"
        mov cx, 100
        call pause

        ; two at once, and the kills of what is not there
        M 602, word 5000, word 10, cs, word timecb, word 0x4444, ds, word 0
        mov [id3], ax
        M 602, word 5000, word 10, cs, word timecb, word 0x4444, ds, word 1
        mov [id4], ax
        mov ax, [id4]
        sub ax, [id3]
        SAY "two first=%u,step=%d", word [id3], ax
        M 603, word [id4]
        mov [r1], ax
        M 603, word [id3]
        mov [r2], ax
        M 603, word [id3]
        mov [r3], ax
        M 603, word 0
        mov [r4], ax
        M 603, word 0x7777
        SAY "kills=%u,%u,again=%u,zero=%u,none=%u", word [r1], word [r2], word [r3], word [r4], ax
        ret

; The timer's callback: timeFunc(wID, wMsg, dwUser, dw1, dw2), Pascal, at
; interrupt time. The low word of dwUser is the data segment. The stack may
; be a 32-bit one, so the frame is read through EBP.
timecb: push ebp
        push eax
        push ds
        mov ax, ss
        movzx eax, ax
        lar eax, eax
        test eax, 0x400000
        jnz .big
        movzx ebp, sp
        jmp .frame
.big:   mov ebp, esp
.frame: mov ax, [ss:ebp + 22]
        mov ds, ax
        inc word [tcount]
        mov ax, [ss:ebp + 28]
        mov [tid], ax
        mov ax, [ss:ebp + 26]
        mov [tmsg], ax
        mov ax, [ss:ebp + 24]
        mov [tuser], ax
        mov ax, [ss:ebp + 14]
        or ax, [ss:ebp + 16]
        or ax, [ss:ebp + 18]
        or ax, [ss:ebp + 20]
        mov [tdw], ax
        pop ds
        pop eax
        pop ebp
        retf 16

; pause: CX milliseconds of PeekMessage and Yield.
pause:  mov [wlen], cx
        U 13                            ; GetTickCount
        mov [wstart], ax
.loop:  U 109, ds, word msg, word 0, word 0, word 0, word 1   ; PeekMessage
        K 29                            ; Yield
        U 13
        sub ax, [wstart]
        cmp ax, [wlen]
        jb .loop
        ret

; ----------------------------------------------------------------- aux
aux:    M 350
        SAY "aux devs=%u", ax
        M 351, word 0, ds, word buf, word 44
        SAY "auxcaps 0=%u", ax
        M 351, word 0xffff, ds, word buf, word 44
        SAY "auxcaps ffff=%u", ax
        M 351, word 0, ds, word buf, word 0
        SAY "auxcaps size0=%u", ax
        M 351, word 0, word 0, word 0, word 44
        SAY "auxcaps null=%u", ax
        M 352, word 0, ds, word val
        SAY "auxvol get=%u", ax
        M 352, word 0, word 0, word 0
        SAY "auxvol getnull=%u", ax
        M 353, word 0, dword 0x80008000
        SAY "auxvol set=%u", ax
        M 354, word 0, word 0x800, dword 0, dword 0
        SAY "auxmsg 800=%u", ax
        M 354, word 0xffff, word 0x800, dword 0, dword 0
        SAY "auxmsg ffff=%u", ax
        ret

; ----------------------------------------------------------------- wave
wave:   mov si, werrors
.text:  lodsw
        cmp ax, 0xffff
        je .texts_done
        mov [r1], ax
        mov byte [buf], 0
        push si
        M 403, word [r1], ds, word buf, word 128
        SAY "wtext %u=%u:%s", word [r1], ax, dword [pbuf]
        pop si
        jmp .text
.texts_done:
        mov dword [buf], 'xxxx'
        mov dword [buf + 4], 'xxxx'
        mov dword [buf + 8], 'xxxx'
        mov byte [buf + 12], 0
        M 403, word 32, ds, word buf, word 10
        SAY "wtext cut=%u:%s", ax, dword [pbuf]
        mov dword [buf], 'xxxx'
        M 403, word 32, ds, word buf, word 1
        SAY "wtext one=%u,%x", ax, word [buf]
        mov dword [buf], 'xxxx'
        M 403, word 32, ds, word buf, word 0
        SAY "wtext zero=%u,%x", ax, word [buf]
        M 403, word 32, word 0, word 0, word 10
        SAY "wtext null=%u", ax
        M 401
        mov [wavedevs], ax
        SAY "wave devs=%u", ax
        M 416, word 0x1234, dword 0x40004000
        SAY "wvol bad=%u", ax
        M 416, word 0, dword 0x40004000
        SAY "wvol 0=%u", ax
        mov word [hwave], 0
        call wave_handle
        mov word [hwave], 0x1234
        call wave_handle
        cmp word [wavedevs], 0
        je .done
        ; an open device: 11025 Hz, mono, 8 bits
        M 404, ds, word hwave, word 0, ds, word pcm, dword 0, dword 0, dword 0
        SAY "dev.wave open=%u", ax
        call wave_handle
        M 415, word [hwave], ds, word val
        SAY "dev.wave getvol=%u,%lx", ax, dword [val]
        M 405, word [hwave]
        SAY "dev.wave close=%u", ax
.done:  ret

; The handle entries of the wave output with [hwave].
wave_handle:
        mov dword [val], 0x55555555
        M 413, word [hwave], ds, word val
        SAY "wpitch get %x=%u,%lx", word [hwave], ax, dword [val]
        M 414, word [hwave], dword 0x10000
        SAY "wpitch set %x=%u", word [hwave], ax
        mov dword [val], 0x55555555
        M 417, word [hwave], ds, word val
        SAY "wrate get %x=%u,%lx", word [hwave], ax, dword [val]
        M 418, word [hwave], dword 0x10000
        SAY "wrate set %x=%u", word [hwave], ax
        M 419, word [hwave]
        SAY "wbreak %x=%u", word [hwave], ax
        mov word [val], 0x5555
        M 420, word [hwave], ds, word val
        SAY "wid %x=%u,%x", word [hwave], ax, word [val]
        M 420, word [hwave], word 0, word 0
        SAY "wid %x null=%u", word [hwave], ax
        ret

; ----------------------------------------------------------------- mmio
mmio:   M 1220, ds, word s_wave, word 0
        SAY "fourcc wave=%lx", ax, dx
        M 1220, ds, word s_wave, word 0x10
        SAY "fourcc upper=%lx", ax, dx
        M 1220, ds, word s_ab, word 0
        SAY "fourcc ab=%lx", ax, dx
        M 1220, ds, word s_long, word 0
        SAY "fourcc long=%lx", ax, dx
        M 1220, ds, word s_empty, word 0x10
        SAY "fourcc empty=%lx", ax, dx
        M 1220, ds, word s_high, word 0x10
        SAY "fourcc high=%lx", ax, dx

        ; MMIO_CREATE | MMIO_READWRITE | MMIO_ALLOCBUF
        M 1210, ds, word riffname, word 0, word 0, dword 0x00011002
        mov [hmmio], ax
        BOOL
        SAY "open=%u", ax
        cmp word [hmmio], 0
        jne .opened
        ret
.opened:
        call getinfo
        mov dword [ck1 + 8], 'TEST'
        M 1225, word [hmmio], ds, word ck1, word 0x20     ; MMIO_CREATERIFF
        mov si, ck1
        call showck
        mov dword [ck2], 'data'
        mov dword [ck2 + 4], 0
        M 1225, word [hmmio], ds, word ck2, word 0
        mov si, ck2
        call showck
        M 1213, word [hmmio], ds, word digits, dword 10
        SAY "write=%u", ax
        call getinfo
        ; six bytes straight into the buffer
        mov ax, [info + 0x18]
        add ax, 6
        cmp ax, [info + 0x20]
        ja .nospace
        les di, [info + 0x18]
        mov si, letters
        mov cx, 6
        rep movsb
        add word [info + 0x18], 6
        or dword [info], 0x10000000     ; MMIO_DIRTY
.nospace:
        M 1216, word [hmmio], ds, word info, word 0
        SAY "setinfo=%u", ax
        M 1224, word [hmmio], ds, word ck2, word 0
        mov si, ck2
        call showck
        M 1224, word [hmmio], ds, word ck1, word 0
        mov si, ck1
        call showck
        M 1218, word [hmmio], word 0
        SAY "flush=%u", ax
        M 1214, word [hmmio], dword 0, word 1
        SAY "seekcur=%ld", ax, dx
        M 1214, word [hmmio], dword 20, word 0
        SAY "seek20=%ld", ax, dx
        call getinfo
        mov ax, [info + 0x18]
        cmp ax, [info + 0x1c]
        jb .readable
        M 1219, word [hmmio], ds, word info, word 0      ; MMIO_READ
        SAY "advance=%u", ax
        call showinfo
.readable:
        ; the readable bytes, at most 16
        mov cx, [info + 0x1c]
        sub cx, [info + 0x18]
        cmp cx, 16
        jbe .few
        mov cx, 16
.few:   push ds
        pop es
        mov di, buf
        push ds
        lds si, [info + 0x18]
        rep movsb
        pop ds
        mov byte [di], 0
        SAY "buffer=%s", dword [pbuf]
        add word [info + 0x18], 4
        M 1216, word [hmmio], ds, word info, word 0
        SAY "setinfo4=%u", ax
        M 1214, word [hmmio], dword 0, word 1
        SAY "seekcur=%ld", ax, dx
        M 1212, word [hmmio], ds, word buf, dword 4
        mov byte [buf + 4], 0
        SAY "read=%u:%s", ax, dword [pbuf]

        ; at the end of the file, a write by the buffer
        M 1214, word [hmmio], dword 0, word 2
        SAY "seekend=%ld", ax, dx
        call getinfo
        M 1219, word [hmmio], ds, word info, word 1      ; MMIO_WRITE
        SAY "advancew=%u", ax
        call showinfo

        M 1217, word [hmmio], dword 0, dword 0, word 0
        SAY "setbuffer none=%u", ax
        call getinfo
        M 1219, word [hmmio], ds, word info, word 0
        SAY "advance none=%u", ax
        M 1217, word [hmmio], dword 0, dword 1024, word 0
        SAY "setbuffer 1024=%u", ax
        call getinfo
        M 1217, word [hmmio], ds, word ubuf, dword 512, word 0
        SAY "setbuffer own=%u", ax
        call getinfo
        mov ax, [info + 0x14]
        cmp ax, ubuf
        mov ax, 0
        jne .notown
        mov ax, [info + 0x16]
        mov bx, ds
        cmp ax, bx
        mov ax, 0
        jne .notown
        inc ax
.notown:
        SAY "own buffer=%u", ax
        M 1217, word [hmmio], dword 0, dword 0x10000, word 0
        SAY "setbuffer 64k=%u", ax
        M 1218, word [hmmio], word 0x10                  ; MMIO_EMPTYBUF
        SAY "flush empty=%u", ax
        M 1222, word [hmmio], word 0x4000, dword 5, dword 6
        SAY "send user=%lx", ax, dx
        M 1222, word [hmmio], word 2, dword 0, dword 1   ; MMIOM_SEEK
        SAY "send seek=%lx", ax, dx
        M 1211, word [hmmio], word 0
        SAY "close=%u", ax
        M 1216, word [hmmio], ds, word info, word 0
        SAY "setinfo closed=%u", ax
        M 1218, word [hmmio], word 0
        SAY "flush closed=%u", ax

        ; the file as it is on the disk
        K 85, ds, word riffname, word 0                  ; _lopen
        mov [r1], ax
        K 82, ax, ds, word buf, word 64                  ; _lread
        mov [r2], ax
        K 81, word [r1]
        mov si, buf
        mov di, hexline
        mov cx, [r2]
        cmp cx, 48
        jbe .hex
        mov cx, 48
.hex:   jcxz .hexed
.byte:  lodsb
        mov ah, al
        shr al, 4
        call nibble
        mov al, ah
        and al, 0fh
        call nibble
        loop .byte
.hexed: mov byte [di], 0
        mov word [pbuf2], hexline
        SAY "file=%u:%s", word [r2], dword [pbuf2]

        M 1226, ds, word riffname, ds, word riffname2, dword 0, dword 0
        SAY "rename=%u", ax
        M 1210, ds, word riffname2, dword 0, dword 0x4000              ; MMIO_EXIST
        SAY "exist new=%u", ax
        M 1210, ds, word riffname, dword 0, dword 0x4000
        SAY "exist old=%u", ax
        M 1226, ds, word nosuch, ds, word riffname, dword 0, dword 0
        SAY "rename none=%u", ax
        mov cx, 0x42
        mov di, info
        push ds
        pop es
        xor al, al
        rep stosb
        M 1210, ds, word nosuch, ds, word info, dword 0
        SAY "open none=%u,err=%u", ax, word [info + 0x0c]
        mov byte [ofs], 136
        K 74, ds, word riffname2, ds, word ofs, word 0x200 ; OpenFile(OF_DELETE)
        ret

; getinfo: mmioGetInfo of [hmmio] into info, then the line.
getinfo:
        mov cx, 0x42
        mov di, info
        push ds
        pop es
        mov al, 0x55
        rep stosb
        M 1215, word [hmmio], ds, word info, word 0
        SAY "getinfo=%u", ax
showinfo:
        ; the pointers as offsets from pchBuffer
        mov ax, [info + 0x18]
        sub ax, [info + 0x14]
        mov [r1], ax
        mov ax, [info + 0x1c]
        sub ax, [info + 0x14]
        mov [r2], ax
        mov ax, [info + 0x20]
        sub ax, [info + 0x14]
        mov [r3], ax
        mov ax, [info + 0x16]
        cmp ax, [info + 0x1a]
        mov ax, 0
        jne .apart
        cmp word [info + 0x16], 0
        je .apart
        inc ax
.apart: mov bx, [info + 0x0e]
        cmp bx, [task]
        mov bx, 0
        jne .othertask
        inc bx
.othertask:
        mov cx, [info + 0x40]
        cmp cx, [hmmio]
        mov cx, 0
        jne .otherh
        inc cx
.otherh:
        mov dx, [info + 0x08]
        or dx, [info + 0x0a]
        neg dx
        sbb dx, dx
        neg dx
        SAY "info flags=%lx,size=%ld,next=%d,read=%d,write=%d,sel=%u,buf=%ld,disk=%ld,fcc=%lx,proc=%u,err=%u,task=%u,h=%u,info=%lx,%lx,%lx", dword [info], dword [info + 0x10], word [r1], word [r2], word [r3], ax, dword [info + 0x24], dword [info + 0x28], dword [info + 4], dx, word [info + 0x0c], bx, cx, dword [info + 0x2c], dword [info + 0x30], dword [info + 0x34]
        ret

; showck: the MMCKINFO at si after the call that answered AX.
showck: SAY "ck=%u,id=%lx,size=%ld,type=%lx,offset=%ld,flags=%lx", ax, dword [si], dword [si + 4], dword [si + 8], dword [si + 12], dword [si + 16]
        ret

nibble: add al, '0'
        cmp al, '9'
        jbe .digit
        add al, 'a' - '0' - 10
.digit: mov [di], al
        inc di
        ret

; ----------------------------------------------------------------- mci
mci:    M 703, ds, word s_waveaudio
        SAY "mciid waveaudio=%u", ax
        M 703, ds, word s_all
        SAY "mciid all=%u", ax
        M 703, ds, word s_empty
        SAY "mciid empty=%u", ax
        M 703, ds, word s_nosuchdev
        SAY "mciid nosuch=%u", ax
        M 715, dword 0, ds, word s_waveaudio
        SAY "mciid element=%u", ax
        M 717, word 0
        SAY "creator 0=%u", ax
        M 717, word 1
        SAY "creator 1=%u", ax
        M 717, word 0xffff
        SAY "creator ffff=%u", ax
        mov dword [val], 0x55555555
        M 716, word 1, ds, word val
        SAY "getyield 1=%lx,%lx", ax, dx, dword [val]
        M 716, word 1, word 0, word 0
        SAY "getyield null=%lx", ax, dx
        M 714, word 1, cs, word yieldproc, dword 0x66
        SAY "setyield 1=%u", ax
        M 712, ds, word s_sysinfo
        SAY "execute=%u", ax
        mov byte [buf], 0
        M 702, ds, word s_sysinfo, ds, word buf, word 64, word 0
        SAY "sysinfo=%u:%s", ax, dword [pbuf]
        M 702, ds, word s_opennew, word 0, word 0, word 0, word 0
        mov [r1], ax
        SAY "open new=%u", ax
        cmp word [r1], 0
        jne .drivers
        M 703, ds, word s_alias
        mov [r2], ax
        BOOL
        SAY "dev.mciid alias=%u", ax
        M 717, word [r2]
        cmp ax, [task]
        mov ax, 0
        jne .notme
        inc ax
.notme: SAY "dev.creator=%u", ax
        mov dword [val], 0x55555555
        M 716, word [r2], ds, word val
        SAY "dev.getyield=%lx,%lx", ax, dx, dword [val]
        M 714, word [r2], cs, word yieldproc, dword 0x66
        SAY "dev.setyield=%u", ax
        M 716, word [r2], ds, word val
        mov cx, cs
        sub dx, cx
        sub ax, yieldproc
        SAY "dev.getyield=%x,%x,%lx", dx, ax, dword [val]
        M 714, word [r2], dword 0, dword 0
        SAY "dev.setyield none=%u", ax
        M 712, ds, word s_close
        SAY "dev.execute close=%u", ax
.drivers:
        M 1100, ds, word s_nosuchdrv, dword 0, dword 0
        SAY "drvopen nosuch=%u", ax
        M 1101, word 0, dword 0, dword 0
        SAY "drvclose 0=%lx", ax, dx
        M 1102, word 0, word 3, dword 0, dword 0
        SAY "drvsend 0=%lx", ax, dx
        M 1103, word 0
        SAY "drvmodule 0=%u", ax
        M 1104, dword 0, word 0, word 1, dword 0, dword 0
        SAY "drvdef load=%lx", ax, dx
        M 1104, dword 0, word 0, word 0x4000, dword 0, dword 0
        SAY "drvdef user=%lx", ax, dx
        mov ax, 0x1234
        M 30, ds, word s_debug
        SAY "debugstr=%x", ax
        mov ax, 0x1234
        clc
        M 32
        sbb bx, bx
        SAY "stackenter=%x,carry=%x", ax, bx
        mov ax, 0x1234
        clc
        M 33
        sbb bx, bx
        SAY "stackleave=%x,carry=%x", ax, bx
        ret

yieldproc:
        xor ax, ax
        xor dx, dx
        retf 6

; ----------------------------------------------------------------- midi
midi:   M 201
        mov [mididevs], ax
        SAY "midiout devs=%u", ax
        M 202, word 99, ds, word buf, word 50
        SAY "midicaps 99=%u", ax
        M 202, word 0, ds, word buf, word 0
        SAY "midicaps size0=%u", ax
        M 202, word 0, word 0, word 0, word 50
        SAY "midicaps null=%u", ax
        mov si, merrors
.text:  lodsw
        cmp ax, 0xffff
        je .texts_done
        mov [r1], ax
        mov byte [buf], 0
        push si
        M 203, word [r1], ds, word buf, word 128
        SAY "mtext %u=%u:%s", word [r1], ax, dword [pbuf]
        mov byte [buf], 0
        M 303, word [r1], ds, word buf, word 128
        SAY "mintext %u=%u:%s", word [r1], ax, dword [pbuf]
        pop si
        jmp .text
.texts_done:
        mov word [hmidi], 0x5555
        M 204, ds, word hmidi, word 99, dword 0, dword 0, dword 0
        SAY "midiopen 99=%u,%x", ax, word [hmidi]
        M 204, ds, word hmidi, word 99, dword 0, dword 0, dword 0x70000
        SAY "midiopen kind7=%u", ax
        M 204, word 0, word 0, word 0, dword 0, dword 0, dword 0
        SAY "midiopen null=%u", ax
        mov word [hmidi], 0
        call midi_handle
        mov word [hmidi], 0x1234
        call midi_handle
        mov word [val], 99
        mov word [hmidi], 0x5555
        M 251, ds, word hmidi, ds, word val, dword 1, dword 0, dword 0, dword 0
        SAY "streamopen 99=%u,%x", ax, word [hmidi]
        mov word [hmidi], 0
        M 252, word 0
        SAY "streamclose 0=%u", ax
        M 253, word 0, ds, word mmt, word 8
        SAY "streampos 0=%u", ax
        M 254, word 0, ds, word mhdr, word 64
        SAY "streamout 0=%u", ax
        M 255, word 0
        SAY "streampause 0=%u", ax
        M 256, word 0
        SAY "streamrestart 0=%u", ax
        M 257, word 0
        SAY "streamstop 0=%u", ax
        M 250, word 0, ds, word val, dword 0x80000001
        SAY "streamprop 0=%u", ax

        M 301
        SAY "midiin devs=%u", ax
        M 302, word 0, ds, word buf, word 44
        SAY "midiincaps 0=%u", ax
        M 302, word 0, ds, word buf, word 0
        SAY "midiincaps size0=%u", ax
        M 304, ds, word hmidi, word 0, dword 0, dword 0, dword 0
        SAY "midiinopen 0=%u", ax
        M 305, word 0
        SAY "midiinclose=%u", ax
        M 306, word 0, ds, word mhdr, word 28
        SAY "midiinprepare=%u", ax
        M 307, word 0, ds, word mhdr, word 28
        SAY "midiinunprepare=%u", ax
        M 308, word 0, ds, word mhdr, word 28
        SAY "midiinadd=%u", ax
        M 309, word 0
        SAY "midiinstart=%u", ax
        M 310, word 0
        SAY "midiinstop=%u", ax
        M 311, word 0
        SAY "midiinreset=%u", ax
        M 312, word 0, ds, word val
        SAY "midiinid=%u", ax
        M 313, word 0, word 0x800, dword 0, dword 0
        SAY "midiinmsg=%lx", ax, dx

        cmp word [mididevs], 0
        jne .device
        ret
.device:
        ; an open device with a callback of this program
        mov word [mcount], 0
        M 204, ds, word hmidi, word 0, cs, word midicb, word 0x7777, ds, dword 0x30000
        SAY "dev.midi open=%u,count=%u,msg=%x", ax, word [mcount], word [mmsg]
        mov ax, [mhandle]
        cmp ax, [hmidi]
        mov ax, 0
        jne .notsame
        inc ax
.notsame:
        SAY "dev.midi handle=%u,user=%x", ax, word [muser]
        M 208, word [hmidi], dword 0x7f3c90
        SAY "dev.midi short=%u", ax
        mov word [val], 0x5555
        M 215, word [hmidi], ds, word val
        SAY "dev.midi id=%u,%u", ax, word [val]
        mov word [mhdr], sysex
        mov [mhdr + 2], ds
        mov dword [mhdr + 4], 6
        mov dword [mhdr + 16], 0
        M 206, word [hmidi], ds, word mhdr, word 28
        SAY "dev.midi prepare=%u,flags=%lx", ax, dword [mhdr + 16]
        mov word [mcount], 0
        M 209, word [hmidi], ds, word mhdr, word 28
        mov [r1], ax
        mov cx, 300
        call pause
        mov ax, [mparam]
        sub ax, mhdr
        mov bx, [mparam + 2]
        mov cx, ds
        sub bx, cx
        or ax, bx
        BOOL
        SAY "dev.midi long=%u,flags=%lx,count=%u,msg=%x,header=%u", word [r1], dword [mhdr + 16], word [mcount], word [mmsg], ax
        M 207, word [hmidi], ds, word mhdr, word 28
        SAY "dev.midi unprepare=%u,flags=%lx", ax, dword [mhdr + 16]
        M 211, word [hmidi], ds, word val
        SAY "dev.midi getvol=%u", ax
        M 210, word [hmidi]
        SAY "dev.midi reset=%u", ax
        M 216, word [hmidi], word 0x800, dword 0, dword 0
        SAY "dev.midi msg800=%lx", ax, dx
        mov word [mcount], 0
        M 205, word [hmidi]
        SAY "dev.midi close=%u,count=%u,msg=%x", ax, word [mcount], word [mmsg]
        ret

; The handle entries of the MIDI output with [hmidi].
midi_handle:
        M 205, word [hmidi]
        SAY "midiclose %x=%u", word [hmidi], ax
        M 208, word [hmidi], dword 0x7f3c90
        SAY "midishort %x=%u", word [hmidi], ax
        M 210, word [hmidi]
        SAY "midireset %x=%u", word [hmidi], ax
        mov dword [mhdr + 16], 0
        M 206, word [hmidi], ds, word mhdr, word 28
        SAY "midiprepare %x=%u", word [hmidi], ax
        M 207, word [hmidi], ds, word mhdr, word 28
        SAY "midiunprepare %x=%u", word [hmidi], ax
        M 209, word [hmidi], ds, word mhdr, word 28
        SAY "midilong %x=%u", word [hmidi], ax
        M 211, word [hmidi], ds, word val
        SAY "midigetvol %x=%u", word [hmidi], ax
        M 212, word [hmidi], dword 0x80008000
        SAY "midisetvol %x=%u", word [hmidi], ax
        M 213, word [hmidi], word 0, ds, word buf, word 0
        SAY "midicache %x=%u", word [hmidi], ax
        M 214, word [hmidi], word 0, ds, word buf, word 0
        SAY "midicachedrum %x=%u", word [hmidi], ax
        M 215, word [hmidi], ds, word val
        SAY "midiid %x=%u", word [hmidi], ax
        M 216, word [hmidi], word 0x800, dword 0, dword 0
        SAY "midimsg %x=%lx", word [hmidi], ax, dx
        ret

; midiOutProc(hMidiOut, wMsg, dwInstance, dwParam1, dwParam2), Pascal; the
; low word of dwInstance is the data segment.
midicb: push bp
        mov bp, sp
        push ds
        push ax
        mov ax, [bp + 14]
        mov ds, ax
        inc word [mcount]
        mov ax, [bp + 20]
        mov [mhandle], ax
        mov ax, [bp + 18]
        mov [mmsg], ax
        mov ax, [bp + 16]
        mov [muser], ax
        mov ax, [bp + 10]
        mov [mparam], ax
        mov ax, [bp + 12]
        mov [mparam + 2], ax
        pop ax
        pop ds
        pop bp
        retf 16

; ----------------------------------------------------------------- joy
joy:    M 101
        SAY "joy devs=%u", ax
        mov cx, 400
        mov di, buf
        push ds
        pop es
        mov al, 0x55
        rep stosb
        M 102, word 0, ds, word buf, word 366
        SAY "joycaps 0=%u,%x", ax, word [buf]
        M 102, word 99, ds, word buf, word 366
        SAY "joycaps 99=%u", ax
        M 102, word 0, ds, word buf, word 0
        SAY "joycaps size0=%u", ax
        M 102, word 0xffff, ds, word buf, word 366
        SAY "joycaps ffff=%u", ax
        M 103, word 0, ds, word buf
        SAY "joypos 0=%u", ax
        M 103, word 99, ds, word buf
        SAY "joypos 99=%u", ax
        M 104, word 0, ds, word val
        SAY "joythreshold 0=%u", ax
        M 107, word 0, word 100
        SAY "joysetthreshold 0=%u", ax
        M 106, word 0, word 0, word 10, word 0
        SAY "joycapture 0=%u", ax
        M 105, word 0
        SAY "joyrelease 0=%u", ax
        mov dword [buf], 52
        mov dword [buf + 4], 0xff
        M 110, word 0, ds, word buf
        SAY "joyposex 0=%u", ax
        mov dword [buf], 10
        M 110, word 0, ds, word buf
        SAY "joyposex small=%u", ax
        M 111, dword 0
        SAY "joyconfig=%u", ax
        ret

; ----------------------------------------------------------------- mixer
mixer:  M 800
        mov [mixdevs], ax
        SAY "mixer devs=%u", ax
        M 801, word 99, ds, word buf, word 46
        SAY "mixcaps 99=%u", ax
        M 801, word 0, ds, word buf, word 0
        SAY "mixcaps size0=%u", ax
        mov word [hmix], 0x5555
        M 802, ds, word hmix, word 99, dword 0, dword 0, dword 0
        SAY "mixopen 99=%u,%x", ax, word [hmix]
        M 803, word 0
        SAY "mixclose 0=%u", ax
        M 804, word 0, word 0x800, dword 0, dword 0
        SAY "mixmsg 0=%lx", ax, dx
        mov dword [mline], 166
        M 805, word 99, ds, word mline, dword 0
        SAY "mixline 99=%u", ax
        mov dword [mline], 10
        M 805, word 99, ds, word mline, dword 0
        SAY "mixline small=%u", ax
        M 806, word 99, ds, word val, dword 0
        SAY "mixid 99=%u", ax
        mov dword [mlc], 24
        M 807, word 99, ds, word mlc, dword 0
        SAY "mixcontrols 99=%u", ax
        mov dword [mcd], 24
        M 808, word 99, ds, word mcd, dword 0
        SAY "mixgetdetails 99=%u", ax
        M 809, word 99, ds, word mcd, dword 0
        SAY "mixsetdetails 99=%u", ax
        cmp word [mixdevs], 0
        jne .device
        ret
.device:
        mov byte [buf + 6], 0
        M 801, word 0, ds, word buf, word 46
        SAY "dev.mixcaps=%u,%s,dest=%lu", ax, dword [pcaps], dword [buf + 42]
        M 802, ds, word hmix, word 0, dword 0, dword 0, dword 0
        SAY "dev.mixopen=%u", ax
        mov word [val], 0x5555
        M 806, word [hmix], ds, word val, dword 0x80000000          ; MIXER_OBJECTF_HMIXER
        SAY "dev.mixid=%u,%u", ax, word [val]
        mov dword [mline], 166
        mov dword [mline + 4], 0
        M 805, word [hmix], ds, word mline, dword 0x80000000        ; GETLINEINFOF_DESTINATION
        SAY "dev.mixline=%u,id=%lx,type=%lx,channels=%lu,connections=%lu,controls=%lu,%s", ax, dword [mline + 12], dword [mline + 24], dword [mline + 28], dword [mline + 32], dword [mline + 36], dword [pmlname]
        SAY "dev.mixline target=%lu,%lu,%x,%x,%x,%s", dword [mline + 120], dword [mline + 124], word [mline + 128], word [mline + 130], word [mline + 132], dword [pmltarget]
        mov dword [mlc], 24
        mov eax, [mline + 12]
        mov [mlc + 4], eax
        mov dword [mlc + 8], 0x50030001                              ; MIXERCONTROL_CONTROLTYPE_VOLUME
        mov dword [mlc + 12], 1
        mov dword [mlc + 16], 148
        mov word [mlc + 20], mctrl
        mov [mlc + 22], ds
        M 807, word [hmix], ds, word mlc, dword 0x80000002          ; GETLINECONTROLSF_ONEBYTYPE
        SAY "dev.mixcontrols=%u,id=%lx,type=%lx,min=%lu,max=%lu,%s", ax, dword [mctrl + 4], dword [mctrl + 8], dword [mctrl + 100], dword [mctrl + 104], dword [pmcname]
        mov dword [mcd], 24
        mov eax, [mctrl + 4]
        mov [mcd + 4], eax
        mov dword [mcd + 8], 1
        mov dword [mcd + 12], 0
        mov dword [mcd + 16], 4
        mov word [mcd + 20], val
        mov [mcd + 22], ds
        mov dword [val], 0x55555555
        M 808, word [hmix], ds, word mcd, dword 0x80000000
        SAY "dev.mixgetdetails=%u,%lu", ax, dword [val]
        M 809, word [hmix], ds, word mcd, dword 0x80000000
        SAY "dev.mixsetdetails=%u", ax
        M 803, word [hmix]
        SAY "dev.mixclose=%u", ax
        ret

; ----------------------------------------------------------------- IO procedure
; Last, because it is where a fault would end the program: an IO procedure
; of this program for the extension XYZ, a file opened through it, its
; messages and the procedure list.
ioproc: M 1221, dword 'XYZ ', cs, word myproc, dword 0x10000         ; MMIO_INSTALLPROC
        mov cx, cs
        sub dx, cx
        sub ax, myproc
        SAY "install=%x,%x", dx, ax
        M 1221, dword 'XYZ ', dword 0, dword 0x40000                  ; MMIO_FINDPROC
        mov cx, cs
        sub dx, cx
        sub ax, myproc
        SAY "find=%x,%x", dx, ax
        M 1221, dword 'DOS ', dword 0, dword 0x40000
        or ax, dx
        BOOL
        SAY "find dos=%u", ax
        M 1221, dword 'ABC ', dword 0, dword 0x40000
        SAY "find none=%lx", ax, dx
        M 1221, dword 'XYZ ', cs, word myproc, dword 0x40000
        SAY "find with=%lx", ax, dx
        mov word [pcount], 0
        mov word [plog], 0
        M 1210, ds, word xyzname, dword 0, dword 0
        mov [hmmio], ax
        BOOL
        SAY "xyz open=%u,messages=%u,%s", ax, word [pcount], dword [plogp]
        cmp word [hmmio], 0
        je .removed
        mov word [plog], 0
        mov word [pcount], 0
        M 1212, word [hmmio], ds, word buf, dword 4
        mov byte [buf + 4], 0
        SAY "xyz read=%ld:%s,messages=%u,%s", ax, dx, dword [pbuf], word [pcount], dword [plogp]
        mov word [plog], 0
        mov word [pcount], 0
        M 1222, word [hmmio], word 0x4000, dword 5, dword 6
        SAY "xyz send=%lx,messages=%u,%s", ax, dx, word [pcount], dword [plogp]
        mov word [plog], 0
        mov word [pcount], 0
        M 1214, word [hmmio], dword 2, word 0
        SAY "xyz seek=%ld,messages=%u,%s", ax, dx, word [pcount], dword [plogp]
        call getinfo
        mov word [plog], 0
        mov word [pcount], 0
        M 1211, word [hmmio], word 0
        SAY "xyz close=%u,messages=%u,%s", ax, word [pcount], dword [plogp]
.removed:
        M 1221, dword 'XYZ ', cs, word myproc, dword 0x20000         ; MMIO_REMOVEPROC
        mov cx, cs
        sub dx, cx
        sub ax, myproc
        SAY "remove=%x,%x", dx, ax
        M 1221, dword 'XYZ ', dword 0, dword 0x20000
        SAY "remove again=%lx", ax, dx
        M 1221, dword 'XYZ ', dword 0, dword 0x40000
        SAY "find gone=%lx", ax, dx
        ret

; IOProc(lpmmioinfo, wMsg, lParam1, lParam2), Pascal, on the program's own
; stack: SS is the data segment. It logs each message as "m<msg>,", answers
; MMIOM_OPEN with 0 and an offset of 0, MMIOM_READ with "WXYZ", a seek with
; the new offset, MMIOM_CLOSE with 0 and anything else with
; msg + lParam1 + lParam2.
myproc: push bp
        mov bp, sp
        push ds
        push es
        push si
        push di
        push bx
        push cx
        mov ax, ss
        mov ds, ax
        inc word [pcount]
        mov ax, [bp + 14]
        mov di, [plog]
        cmp di, 200
        jae .logged
        add di, plogbuf
        mov byte [di], 'm'
        inc di
        mov bx, ax
        mov cx, 4
.digit: rol bx, 4
        mov al, bl
        and al, 0fh
        add al, '0'
        cmp al, '9'
        jbe .d
        add al, 'a' - '0' - 10
.d:     mov [di], al
        inc di
        loop .digit
        mov byte [di], ','
        inc di
        mov byte [di], 0
        sub di, plogbuf
        mov [plog], di
.logged:
        les bx, [bp + 16]               ; the MMIOINFO
        mov ax, [bp + 14]
        cmp ax, 3                       ; MMIOM_OPEN
        jne .notopen
        mov dword [es:bx + 0x28], 0
        xor ax, ax
        xor dx, dx
        jmp .out
.notopen:
        cmp ax, 0                       ; MMIOM_READ
        jne .notread
        mov cx, [bp + 6]                ; the count
        les di, [bp + 10]               ; the buffer
        mov si, wxyz
        push cx
.copy:  jcxz .copied
        lodsb
        stosb
        dec cx
        cmp si, wxyz + 4
        jb .copy
        mov si, wxyz
        jmp .copy
.copied:
        pop ax
        les bx, [bp + 16]
        add [es:bx + 0x28], ax
        adc word [es:bx + 0x2a], 0
        xor dx, dx
        jmp .out
.notread:
        cmp ax, 2                       ; MMIOM_SEEK
        jne .notseek
        mov ax, [bp + 10]
        mov dx, [bp + 12]
        mov [es:bx + 0x28], ax
        mov [es:bx + 0x2a], dx
        jmp .out
.notseek:
        cmp ax, 4                       ; MMIOM_CLOSE
        jne .other
        xor ax, ax
        xor dx, dx
        jmp .out
.other: xor dx, dx
        add ax, [bp + 10]
        adc dx, [bp + 12]
        add ax, [bp + 6]
        adc dx, [bp + 8]
.out:   pop cx
        pop bx
        pop di
        pop si
        pop es
        pop ds
        pop bp
        retf 12

; put: the zero-ended text in line into the file and COM1.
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
task     dw 0
spsave   dw 0
pbuf     dw buf, 0
pbuf2    dw 0, 0
pcaps    dw buf + 6, 0
pmlname  dw mline + 56, 0
pmltarget dw mline + 134, 0
pmcname  dw mctrl + 36, 0
plogp    dw plogbuf, 0
r1       dw 0
r2       dw 0
r3       dw 0
r4       dw 0
val      dd 0
wlen     dw 0
wstart   dw 0
tcount   dw 0
tid      dw 0
tmsg     dw 0
tuser    dw 0
tdw      dw 0
id1      dw 0
id2      dw 0
id3      dw 0
id4      dw 0
wavedevs dw 0
mididevs dw 0
mixdevs  dw 0
hwave    dw 0
hmidi    dw 0
hmix     dw 0
hmmio    dw 0
mcount   dw 0
mhandle  dw 0
mmsg     dw 0
muser    dw 0
mparam   dd 0
pcount   dw 0
plog     dw 0
caps     times 16 db 0
mmt      times 16 db 0
msg      times 18 db 0
ofs      times 136 db 0
pcm      dw 1, 1
         dd 11025, 11025
         dw 1, 8
mhdr     times 64 db 0
sysex    db 0xf0, 0x7e, 0x7f, 0x09, 0x01, 0xf7
ck1      times 20 db 0
ck2      times 20 db 0
info     times 0x44 db 0
mline    times 170 db 0
mlc      times 24 db 0
mctrl    times 148 db 0
mcd      times 24 db 0
werrors  dw 0, 1, 2, 3, 5, 6, 8, 9, 10, 11, 12, 20, 21, 31, 32, 33, 34, 35, 36, 64, 99, 0xffff
merrors  dw 0, 1, 2, 5, 11, 20, 21, 32, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 99, 0xffff
wxyz     db 'WXYZ'
outname  db 'C:\MMSYS16.TXT', 0
comname  db 'COM1', 0
riffname db 'C:\MMIO16.RIF', 0
riffname2 db 'C:\MMIO16B.RIF', 0
nosuch   db 'C:\NOSUCH16.RIF', 0
xyzname  db 'C:\TEST.XYZ+ABC', 0
digits   db '0123456789'
letters  db 'ABCDEF'
s_wave   db 'wave', 0
s_ab     db 'ab', 0
s_long   db 'abcdef', 0
s_empty  db 0
s_high   db 'a', 0xe4, 'b', 0
s_waveaudio db 'waveaudio', 0
s_all    db 'all', 0
s_nosuchdev db 'nosuchdevice', 0
s_sysinfo db 'sysinfo all quantity', 0
s_opennew db 'open new type waveaudio alias w16', 0
s_alias  db 'w16', 0
s_close  db 'close w16', 0
s_nosuchdrv db 'nosuch16.drv', 0
s_debug  db 'debug', 13, 10, 0
plogbuf  times 210 db 0
hexline  times 100 db 0
buf      times 400 db 0
ubuf     times 512 db 0
line     times 600 db 0
data_end:

section fix
fix_end:
