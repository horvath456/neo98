; SPDX-License-Identifier: GPL-2.0-or-later
; PKT.COM port - a DOS program with a TCP/IP stack of its own, as small as it
; gets: it looks for a packet driver at INT 60h to 80h ("PKT DRVR"), takes
; the types of IP and ARP with a receiver of its own, asks DHCP for an
; address, connects to port `port` of 10.0.2.2 (the computer the machine
; runs on), sends "hello" and waits for the server's answer. What it saw goes
; to C:\PKT.TXT. Exit code: 0 the answer came, 1 no driver, 2 no class 1 or
; no handle, 3 no DHCP offer, 4 no SYN-ACK, 5 no answer.
; tools/test_dos_network_host.py.
        org 100h

start:  ; the port from the command line, decimal
        mov si, 81h
        xor bx, bx
.digit: lodsb
        cmp al, ' '
        je .digit
        sub al, '0'
        cmp al, 9
        ja .parsed
        xor ah, ah
        xchg ax, bx
        mov cx, 10
        mul cx
        add bx, ax
        jmp .digit
.parsed:
        xchg bl, bh
        mov [port], bx
        ; the driver
        xor ax, ax
        mov es, ax
        mov bx, 60h * 4
.look:  les di, [es:bx]
        add di, 3
        mov si, signature
        mov cx, 8
        repe cmpsb
        je .found
        xor ax, ax
        mov es, ax
        add bx, 4
        cmp bx, 81h * 4
        jb .look
        mov byte [code], 1
        jmp finish
.found: xor ax, ax
        mov es, ax
        mov ax, [es:bx]
        mov [driver], ax
        mov ax, [es:bx + 2]
        mov [driver + 2], ax
        shr bx, 2
        mov al, bl
        call log_hex
        mov si, t_found
        call log_str
        push ds
        push cs
        pop es
        mov ax, 01ffh
        call pd
        pop ds
        mov byte [code], 2
        jc finish_far
        cmp ch, 1
        jne finish_far
        ; the types: IP and ARP
        mov si, type_ip
        call access
        jc finish_far
        mov [h_ip], ax
        mov si, type_arp
        call access
        jc finish_far
        mov [h_arp], ax
        mov ah, 6
        mov bx, [h_ip]
        push cs
        pop es
        mov di, mymac
        mov cx, 6
        call pd
        jmp dhcp
finish_far:
        jmp finish

; DHCP: DISCOVER until an OFFER comes, five times a second at most.
dhcp:   mov byte [code], 3
        mov byte [tries], 5
.again: call build_dhcp
        mov si, frame
        mov cx, 14 + 20 + 8 + 300
        call send
        mov word [wait_ticks], 18
.wait:  call next_frame
        jc .retry
        ; UDP from 67 to 68 with our xid
        cmp word [rx + 12], 0008h
        jne .wait
        cmp byte [rx + 14 + 9], 17
        jne .wait
        cmp word [rx + 34], 4300h
        jne .wait
        cmp word [rx + 36], 4400h
        jne .wait
        cmp word [rx + 42 + 4], 'NE'
        jne .wait
        ; the address and the router's card
        mov ax, [rx + 42 + 16]
        mov [myip], ax
        mov ax, [rx + 42 + 18]
        mov [myip + 2], ax
        mov si, rx + 6
        mov di, gwmac
        mov cx, 6
        push cs
        pop es
        rep movsb
        mov si, t_dhcp
        call log_str
        mov si, myip
        call log_ip
        mov si, t_nl
        call log_str
        jmp connect
.retry: dec byte [tries]
        jnz .again
        jmp finish

; TCP: SYN to 10.0.2.2:port, the SYN-ACK, "hello", the answer.
connect:
        mov byte [code], 4
        mov byte [tries], 5
.again: mov byte [flags], 02h
        mov word [seq + 2], 0010h      ; 1000h, big-endian
        mov cx, 0
        call build_tcp
        call send
        mov word [wait_ticks], 18
.wait:  call next_frame
        jc .retry
        call is_ours
        jne .wait
        mov al, [rx + 34 + 13]
        and al, 12h
        cmp al, 12h
        jne .wait
        ; theirs + 1 is what we acknowledge
        mov ax, [rx + 34 + 4]
        xchg al, ah
        mov dx, [rx + 34 + 6]
        xchg dl, dh
        add dx, 1
        adc ax, 0
        xchg al, ah
        mov [ack], ax
        xchg dl, dh
        mov [ack + 2], dx
        mov si, t_synack
        call log_str
        jmp talk
.retry: dec byte [tries]
        jnz .again
        jmp finish

talk:   mov byte [code], 5
        mov word [seq + 2], 0110h       ; 1001h
        mov byte [flags], 18h
        mov cx, 7
        call build_tcp
        call send
        mov word [wait_ticks], 182
.wait:  call next_frame
        jc .gone
        call is_ours
        jne .wait
        ; data: the TCP header's length, then the bytes
        mov al, [rx + 34 + 12]
        shr al, 4
        xor ah, ah
        shl ax, 2
        mov si, rx + 34
        add si, ax
        mov cx, [rx + 16]
        xchg cl, ch
        sub cx, 20
        sub cx, ax
        jbe .wait
        cmp word [si], 'HE'
        jne .wait
        push cx
        push si
        mov si, t_data
        call log_str
        pop si
        pop cx
        mov di, [log_end]
        push cs
        pop es
        rep movsb
        mov [log_end], di
        mov byte [code], 0
        ; a reset ends the connection at once
        mov byte [flags], 14h
        mov word [seq + 2], 0810h       ; 1008h
        mov cx, 0
        call build_tcp
        call send
.gone:  jmp finish

; Whether the frame in rx is TCP from 10.0.2.2:port to us: ZF.
is_ours:
        cmp word [rx + 12], 0008h
        jne .no
        cmp byte [rx + 14 + 9], 6
        jne .no
        mov ax, [port]
        cmp [rx + 34], ax
        jne .no
        cmp word [rx + 34 + 2], 0d204h  ; our port 1234
.no:    ret

; ------------------------------------------------------------ frames
; The Ethernet and IP headers in `frame`: to the router's card (or all for
; DHCP), protocol AL, BX to the destination's address, CX bytes after.
ether_ip:
        push cx
        push cs
        pop es
        mov di, frame
        mov si, gwmac
        movsw
        movsw
        movsw
        mov si, mymac
        movsw
        movsw
        movsw
        mov ax, 0008h
        stosw
        mov ax, 0045h
        stosw
        pop cx
        push cx
        add cx, 20
        xchg cl, ch
        mov [di], cx
        mov word [di + 2], 0
        mov word [di + 4], 0
        mov byte [di + 6], 64
        mov al, [protocol]
        mov [di + 7], al
        mov word [di + 8], 0
        mov si, myip
        mov ax, [si]
        mov [di + 10], ax
        mov ax, [si + 2]
        mov [di + 12], ax
        mov ax, [bx]
        mov [di + 14], ax
        mov ax, [bx + 2]
        mov [di + 16], ax
        mov si, frame + 14
        mov cx, 20
        xor dx, dx
        call sum
        not dx
        mov [frame + 14 + 10], dx
        pop cx
        ret

build_dhcp:
        mov di, gwmac
        mov ax, 0ffffh
        mov cx, 3
        push cs
        pop es
        rep stosw
        mov word [myip], 0
        mov word [myip + 2], 0
        mov byte [protocol], 17
        mov bx, all
        mov cx, 8 + 300
        call ether_ip
        mov di, frame + 34
        mov cx, (8 + 300) / 2
        xor ax, ax
        rep stosw
        mov word [frame + 34], 4400h    ; 68
        mov word [frame + 36], 4300h    ; 67
        mov word [frame + 38], 3401h    ; 308
        mov di, frame + 42
        mov byte [di], 1
        mov byte [di + 1], 1
        mov byte [di + 2], 6
        mov word [di + 4], 'NE'
        mov word [di + 6], 'O9'
        mov si, mymac
        lea di, [di + 28]
        movsw
        movsw
        movsw
        mov di, frame + 42 + 236
        mov ax, 8263h
        stosw
        mov ax, 6353h
        stosw
        mov ax, 0135h
        stosw
        mov ax, 0ff01h
        stosw
        ret

; A TCP segment from port 1234 to 10.0.2.2:port with `flags`, `seq`, `ack`
; and CX bytes of "hello" behind it: SI the frame, CX its length.
build_tcp:
        push cx
        mov byte [protocol], 6
        mov bx, router
        add cx, 20
        call ether_ip
        mov di, frame + 34
        mov word [di], 0d204h
        mov ax, [port]
        mov [di + 2], ax
        mov ax, [seq]
        mov [di + 4], ax
        mov ax, [seq + 2]
        mov [di + 6], ax
        mov ax, [ack]
        mov [di + 8], ax
        mov ax, [ack + 2]
        mov [di + 10], ax
        mov byte [di + 12], 50h
        mov al, [flags]
        mov [di + 13], al
        mov word [di + 14], 0010h       ; window 4096
        mov word [di + 16], 0
        mov word [di + 18], 0
        pop cx
        push cx
        mov si, hello
        lea di, [di + 20]
        push cs
        pop es
        rep movsb
        ; the checksum: the pseudo header, then the segment
        pop cx
        push cx
        add cx, 20
        mov ax, cx
        xchg al, ah
        mov [pseudo + 10], ax
        mov ax, [myip]
        mov [pseudo], ax
        mov ax, [myip + 2]
        mov [pseudo + 2], ax
        mov ax, [router]
        mov [pseudo + 4], ax
        mov ax, [router + 2]
        mov [pseudo + 6], ax
        mov word [pseudo + 8], 0600h
        push cx
        mov si, pseudo
        mov cx, 12
        xor dx, dx
        call sum
        pop cx
        mov si, frame + 34
        call sum
        not dx
        mov [frame + 34 + 16], dx
        pop cx
        add cx, 14 + 20 + 20
        mov si, frame
        ret

; The ones' complement sum of CX bytes at SI onto DX, in the order of memory.
sum:    shr cx, 1
        pushf
        jcxz .odd
.word:  lodsw
        add dx, ax
        adc dx, 0
        loop .word
.odd:   popf
        jnc .done
        lodsb
        xor ah, ah
        add dx, ax
        adc dx, 0
.done:  ret

; ------------------------------------------------------------ the driver
; Calls the driver as its interrupt would.
pd:     pushf
        call far [cs:driver]
        ret
; access_type for the two bytes at SI: AX the handle, CF on failure.
access: mov ax, 0201h
        mov bx, 0ffffh
        xor dl, dl
        mov cx, 2
        push cs
        pop es
        mov di, receiver
        call pd
        ret
; send_pkt: SI the frame, CX its length.
send:   mov ah, 4
        call pd
        ret
; The next frame into rx within `wait_ticks`; CF when none came.
next_frame:
        mov byte [rx_full], 0
        push ds
        xor ax, ax
        mov ds, ax
        mov ax, [46ch]
        pop ds
        mov [since], ax
.poll:  cmp byte [rx_full], 0
        jne .got
        push ds
        xor ax, ax
        mov ds, ax
        mov ax, [46ch]
        pop ds
        sub ax, [since]
        cmp ax, [wait_ticks]
        jb .poll
        stc
        ret
.got:   inc word [frames]
        clc
        ret

; The receiver: AX=0 asks for a buffer of CX bytes in ES:DI, AX=1 says it
; is filled. One frame at a time; the next is dropped until it is read.
receiver:
        or ax, ax
        jnz .filled
        cmp byte [cs:rx_full], 0
        jne .drop
        cmp cx, 1514
        ja .drop
        push cs
        pop es
        mov di, rx
        retf
.drop:  xor di, di
        mov es, di
        retf
.filled:
        mov byte [cs:rx_full], 1
        retf

; ------------------------------------------------------------ the log
log_str:
        push cs
        pop es
        mov di, [log_end]
.next:  lodsb
        or al, al
        jz .done
        stosb
        jmp .next
.done:  mov [log_end], di
        ret
log_hex:
        push ax
        shr al, 4
        call .nibble
        pop ax
        and al, 0fh
.nibble:
        add al, '0'
        cmp al, '9'
        jbe .put
        add al, 7
.put:   mov di, [log_end]
        mov [di], al
        inc word [log_end]
        ret
; The address at SI as a.b.c.d.
log_ip: mov cx, 4
.next:  lodsb
        push cx
        push si
        call log_dec
        pop si
        pop cx
        cmp cx, 1
        je .done
        mov di, [log_end]
        mov byte [di], '.'
        inc word [log_end]
.done:  loop .next
        ret
log_dec:
        xor ah, ah
        mov bl, 10
        xor cx, cx
.div:   div bl
        push ax
        inc cx
        xor ah, ah
        or al, al
        jnz .div
.out:   pop ax
        mov al, ah
        add al, '0'
        mov di, [log_end]
        mov [di], al
        inc word [log_end]
        loop .out
        ret

finish: ; the handles go back
        mov bx, [h_ip]
        or bx, bx
        jz .no_ip
        mov ah, 3
        call pd
.no_ip: mov bx, [h_arp]
        or bx, bx
        jz .no_arp
        mov ah, 3
        call pd
.no_arp:
        mov si, t_code
        call log_str
        mov al, [code]
        call log_hex
        mov si, t_nl
        call log_str
        mov ah, 3ch
        xor cx, cx
        mov dx, file
        int 21h
        jc .exit
        mov bx, ax
        mov ah, 40h
        mov cx, [log_end]
        sub cx, log
        mov dx, log
        int 21h
        mov ah, 3eh
        int 21h
.exit:  mov ah, 4ch
        mov al, [code]
        int 21h

signature db 'PKT DRVR'
type_ip   db 08h, 00h
type_arp  db 08h, 06h
all       db 255, 255, 255, 255
router    db 10, 0, 2, 2
hello     db 'hello', 0dh, 0ah
file      db 'C:\PKT.TXT', 0
t_found   db 'h: driver', 0dh, 0ah, 0
t_dhcp    db 'dhcp: ', 0
t_synack  db 'synack', 0dh, 0ah, 0
t_data    db 'data: ', 0
t_code    db 'code: ', 0
t_nl      db 0dh, 0ah, 0
code      db 9
tries     db 0
protocol  db 0
flags     db 0
rx_full   db 0
port      dw 0
driver    dd 0
h_ip      dw 0
h_arp     dw 0
since     dw 0
wait_ticks dw 0
frames    dw 0
seq       dd 0
ack       dd 0
myip      dd 0
mymac     times 6 db 0
gwmac     times 6 db 0
pseudo    times 12 db 0
log_end   dw log
log       times 600 db 0
frame     times 1514 db 0
rx        times 1514 db 0
