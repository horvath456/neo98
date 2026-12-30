; SPDX-License-Identifier: GPL-2.0-or-later
; A DOS game's use of its CD (tools/test_dos_cd_music.py): asks MSCDEX for the
; tracks of drive D:, finds where track 3 starts and plays one second of it,
; then waits until the drive says it is done.
;
; The exit code: 42 when all went well; 1 no table of contents; 2 not three
; tracks; 3 track 1 is not data; 4 track 3 is not audio; 5 PLAY AUDIO failed;
; 6 the drive was not playing; 7 it never ended.
bits 16
org 0x100

start:
    push cs
    pop es
    mov [ioctl + 16], cs        ; the segment of the control block
    mov byte [block], 10        ; audio disc info
    call ask
    mov al, 1
    jc quit
    mov al, 2
    cmp word [block + 1], 0x0301 ; first track 1, last track 3
    jne quit
    mov word [block], 0x010b    ; audio track info of track 1
    call ask
    mov al, 1
    jc quit
    mov al, 3
    test byte [block + 6], 0x40
    jz quit
    mov word [block], 0x030b    ; of track 3
    call ask
    mov al, 1
    jc quit
    mov al, 4
    test byte [block + 6], 0x40
    jnz quit
    mov eax, [block + 2]        ; frame, second, minute
    mov [play + 14], eax
    mov bx, play
    call send
    mov al, 5
    jc quit
    call busy
    mov al, 6
    jz quit
    mov ah, 0
    int 0x1a
    mov [began], dx
wait_end:
    call busy
    jz ended
    mov ah, 0
    int 0x1a
    sub dx, [began]
    cmp dx, 18 * 8
    jb wait_end
    mov al, 7
    jmp quit
ended:                          ; the last of the sound leaves the mixer
    mov ah, 0
    int 0x1a
    mov [began], dx
.wait:
    mov ah, 0
    int 0x1a
    sub dx, [began]
    cmp dx, 6
    jb .wait
    mov al, 42
quit:
    mov ah, 0x4c
    int 0x21

; ZF clear while the drive plays: bit 9 of the status of any request.
busy:
    mov byte [block], 6         ; device status
    call ask
    test word [ioctl + 3], 0x0200
    ret

ask:
    mov bx, ioctl
send:                           ; CF set when the request failed
    push bx
    mov cx, 3                   ; D:
    mov ax, 0x1510
    int 0x2f
    pop bx
    mov ax, [bx + 3]
    shl ax, 1                   ; bit 15: an error
    ret

ioctl:
    db 26, 0, 3
    dw 0
    times 8 db 0
    db 0
    dw block, 0                 ; +14
    dw 16
    dw 0
    dd 0
play:
    db 22, 0, 132
    dw 0
    times 8 db 0
    db 1                        ; +13: minutes, seconds and frames
    dd 0                        ; +14
    dd 75
began: dw 0
block: times 16 db 0
