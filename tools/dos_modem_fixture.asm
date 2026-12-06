; SPDX-License-Identifier: GPL-2.0-or-later
; MODEM.COM host:port - a terminal program as DOS had them: COM1's 16550 at
; 3F8h programmed by hand (38400 baud, 8N1, DTR and RTS), ATZ, ATE0, then
; ATD"host:port", "hello" once connected, and the line that comes back.
; Everything the modem says goes to C:\MODEM.TXT. Exit code: 0 the server's
; answer came, 1 no OK to ATZ, 2 no OK to ATE0, 3 no CONNECT, 4 no answer.
; tools/test_dos_network_host.py.
        org 100h
COM     equ 3f8h

start:  ; the line: 38400 baud (divisor 3), 8 data bits, no parity, one stop bit
        mov dx, COM + 3
        mov al, 80h
        out dx, al
        mov dx, COM
        mov al, 3
        out dx, al
        inc dx
        xor al, al
        out dx, al
        mov dx, COM + 3
        mov al, 3
        out dx, al
        mov dx, COM + 1
        xor al, al
        out dx, al
        mov dx, COM + 4
        mov al, 3
        out dx, al
        ; the target from the command line
        mov si, 81h
        mov di, target
.skip:  lodsb
        cmp al, ' '
        je .skip
.copy:  cmp al, 0dh
        je .copied
        cmp al, ' '
        je .copied
        stosb
        lodsb
        jmp .copy
.copied:
        mov al, '"'
        stosb
        mov al, 0dh
        stosb
        mov [target_end], di

        mov si, atz
        call send
        mov si, ok
        mov bl, 1
        call expect
        mov si, ate0
        call send
        mov si, ok
        mov bl, 2
        call expect
        mov si, atd
        call send
        mov si, target
        mov cx, [target_end]
        sub cx, si
        call send_n
        mov si, connect
        mov bl, 3
        call expect
        mov si, hello
        call send
        mov si, answer
        mov bl, 4
        call expect
        mov byte [code], 0
        jmp finish

; Sends the zero-ended string at SI.
send:   lodsb
        or al, al
        jz .done
        call put
        jmp send
.done:  ret
; Sends CX bytes at SI.
send_n: jcxz .done
.next:  lodsb
        call put
        loop .next
.done:  ret
put:    push dx
        push ax
        mov dx, COM + 5
.wait:  in al, dx
        test al, 20h
        jz .wait
        pop ax
        mov dx, COM
        out dx, al
        pop dx
        ret

; Reads what comes for at most ten seconds until the zero-ended string at SI
; has come; otherwise ends with the code in BL.
expect: mov [want], si
        mov [fail], bl
        mov [matched], word 0
        push ds
        xor ax, ax
        mov ds, ax
        mov ax, [46ch]
        pop ds
        mov [since], ax
.poll:  push ds
        xor ax, ax
        mov ds, ax
        mov ax, [46ch]
        pop ds
        sub ax, [since]
        cmp ax, 182
        ja .late
        mov dx, COM + 5
        in al, dx
        test al, 1
        jz .poll
        mov dx, COM
        in al, dx
        mov di, [log_end]
        cmp di, log + 4000
        jae .full
        mov [di], al
        inc word [log_end]
.full:  mov si, [want]
        add si, [matched]
        cmp al, [si]
        jne .reset
        inc word [matched]
        cmp byte [si + 1], 0
        jne .poll
        ret
.reset: mov word [matched], 0
        mov si, [want]
        cmp al, [si]
        jne .poll
        mov word [matched], 1
        jmp .poll
.late:  mov al, [fail]
        mov [code], al
        add sp, 2
        jmp finish

finish: mov ah, 3ch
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

atz     db 'ATZ', 0dh, 0
ate0    db 'ATE0', 0dh, 0
atd     db 'ATD"', 0
hello   db 'hello', 0ah, 0
ok      db 'OK', 0
connect db 'CONNECT', 0
answer  db 'HELLO', 0
file    db 'C:\MODEM.TXT', 0
code    db 9
fail    db 0
want    dw 0
matched dw 0
since   dw 0
target_end dw 0
log_end dw log
target  times 80 db 0
log:
