; SPDX-License-Identifier: GPL-2.0-or-later
; A DOS program in mode 12h (640x480) that moves a pointer of its own by the
; mouse's motion counters, INT 33h function 0Bh, the way Arachne does
; (tools/test_dos_mouse_steps_host.py). With "P" on its command line it
; takes the driver's place instead, function 3, as most programs do.
;
; Every key but Enter notes the sums of the counters and the place in the
; next of four slots; Enter writes C:\STEPS.TXT and ends:
;   steps X Y        the counters summed since the start, signed
;   place X Y        the driver's place now
;   at N X Y PX PY   slot N: the sums and the place when its key came
;
;   nasm -f bin -o STEPS.COM tools/dos_mouse_steps_fixture.asm
        cpu 386
        org 0x100

start:  mov si, 0x81
.tail:  lodsb
        cmp al, 13
        je .mode
        and al, 0xdf
        cmp al, 'P'
        jne .tail
        mov byte [by_place], 1
.mode:  mov ax, 0x0012
        int 0x10
        xor ax, ax
        int 0x33

poll:   cmp byte [by_place], 0
        jne .key
        mov ax, 0x000b
        int 0x33
        movsx eax, cx
        add [sum_x], eax
        movsx eax, dx
        add [sum_y], eax
.key:   mov ah, 1
        int 0x16
        jz poll
        xor ah, ah
        int 0x16
        cmp al, 13
        je done
        movzx bx, byte [slots]
        cmp bx, 4
        jae poll
        inc byte [slots]
        shl bx, 4
        mov eax, [sum_x]
        mov [slot + bx], eax
        mov eax, [sum_y]
        mov [slot + bx + 4], eax
        push bx
        mov ax, 3
        int 0x33
        pop bx
        movzx eax, cx
        mov [slot + bx + 8], eax
        movzx eax, dx
        mov [slot + bx + 12], eax
        jmp poll

done:   mov ax, 3
        int 0x33
        movzx eax, cx
        mov [place_x], eax
        movzx eax, dx
        mov [place_y], eax
        mov ax, 0x0003
        int 0x10
        mov di, text
        mov si, s_steps
        call copy
        mov eax, [sum_x]
        call number
        mov eax, [sum_y]
        call number
        mov si, s_place
        call copy
        mov eax, [place_x]
        call number
        mov eax, [place_y]
        call number
        xor bx, bx
.slot:  cmp bl, [slots]
        jae .write
        mov si, s_at
        call copy
        movzx eax, bl
        call number
        push bx
        shl bx, 4
        mov eax, [slot + bx]
        call number
        mov eax, [slot + bx + 4]
        call number
        mov eax, [slot + bx + 8]
        call number
        mov eax, [slot + bx + 12]
        call number
        pop bx
        inc bx
        jmp .slot
.write: mov si, s_end
        call copy
        mov ah, 0x3c
        xor cx, cx
        mov dx, file
        int 0x21
        jc .exit
        mov bx, ax
        mov ah, 0x40
        mov cx, di
        sub cx, text
        mov dx, text
        int 0x21
        mov ah, 0x3e
        int 0x21
.exit:  mov ax, 0x4c00
        int 0x21

; Copies the zero-ended string at SI to DI.
copy:   lodsb
        or al, al
        jz .end
        stosb
        jmp copy
.end:   ret

; Writes " " and EAX as a signed decimal number at DI.
number: mov byte [di], ' '
        inc di
        or eax, eax
        jns .plus
        mov byte [di], '-'
        inc di
        neg eax
.plus:  mov ecx, 10
        xor si, si
.div:   xor edx, edx
        div ecx
        push dx
        inc si
        or eax, eax
        jnz .div
.out:   pop ax
        add al, '0'
        stosb
        dec si
        jnz .out
        ret

by_place: db 0
slots:    db 0
sum_x:    dd 0
sum_y:    dd 0
place_x:  dd 0
place_y:  dd 0
slot:     times 64 db 0
file:     db 'C:\STEPS.TXT', 0
s_steps:  db 'steps', 0
s_place:  db 13, 10, 'place', 0
s_at:     db 13, 10, 'at', 0
s_end:    db 13, 10, 0
text:
