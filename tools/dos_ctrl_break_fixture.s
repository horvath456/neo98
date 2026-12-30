# SPDX-License-Identifier: GPL-2.0-or-later
# See test_ctrl_break_host.py. DOS real-mode COM, no external files needed.
.code16
.org 0x100
.global start
start:
    # Queue an old keystroke. Break must discard it, notify INT 1Bh
    # and leave a zero word for INT 16h before the next ordinary key.
    mov $0x3062, %cx
    mov $5, %ah
    int $0x16
    test %al, %al
    jnz failed
    mov $0x351b, %ax
    int $0x21
    push %es
    push %bx
    mov $on_break, %dx
    mov $0x251b, %ax
    int $0x21
    mov $2, %ah
    int $0x16
    mov %al, locks
wait_break:
    hlt
    cmpb $0, count
    je wait_break
    xor %ax, %ax
    int $0x16
    mov %ax, first
    xor %ax, %ax
    int $0x16
    mov %ax, second
    mov $2, %ah
    int $0x16
    mov %al, final
    pop %dx
    pop %ds
    mov $0x251b, %ax
    int $0x21
    push %cs
    pop %ds
    mov $filename, %dx
    xor %cx, %cx
    mov $0x3c, %ah
    int $0x21
    jc failed
    mov %ax, %bx
    mov $record, %dx
    mov $(filename-record), %cx
    mov $0x40, %ah
    int $0x21
    mov $0x3e, %ah
    int $0x21
    mov $0x4c00, %ax
    int $0x21
failed:
    mov $0x4c01, %ax
    int $0x21
on_break:
    push %ds
    push %ax
    mov $0x40, %ax
    mov %ax, %ds
    incb %cs:count
    mov 0x71, %al
    mov %al, %cs:flag
    mov 0x17, %al
    mov %al, %cs:shift
    pop %ax
    pop %ds
    iret
record:
count: .byte 0
flag: .byte 0
shift: .byte 0
locks: .byte 0
final: .byte 0
first: .word 0
second: .word 0
filename: .asciz "C:\\ZBREAK.BIN"
