// SPDX-License-Identifier: GPL-2.0-or-later
// x86_64 cooperative contexts (System V and Windows x64 ABIs).
// Slots 10, 11 and 12 retain the frame, continuation and stack conventions
// used by Fiber::SavedFrame.
#ifdef __APPLE__
#define SYM(name) _##name
#else
#define SYM(name) name
#endif
.text
.p2align 4
.globl SYM(neo98_switch_context)
#ifdef __ELF__
.type neo98_switch_context,@function
#endif
#ifdef _WIN32
// Microsoft x64 ABI: from=%rcx, to=%rdx. Callee-saved: rbx, rbp, rdi, rsi, r12-r15.
SYM(neo98_switch_context):
    movq %rbx, 0(%rcx)
    movq %r12, 8(%rcx)
    movq %r13, 16(%rcx)
    movq %r14, 24(%rcx)
    movq %r15, 32(%rcx)
    movq %rdi, 40(%rcx)
    movq %rsi, 48(%rcx)
    movq %rbp, 80(%rcx)
    movq (%rsp), %rax
    movq %rax, 88(%rcx)
    leaq 8(%rsp), %rax
    movq %rax, 96(%rcx)
    stmxcsr 176(%rcx)
    fnstcw 184(%rcx)
    movq 0(%rdx), %rbx
    movq 8(%rdx), %r12
    movq 16(%rdx), %r13
    movq 24(%rdx), %r14
    movq 32(%rdx), %r15
    movq 40(%rdx), %rdi
    movq 48(%rdx), %rsi
    movq 80(%rdx), %rbp
    movq 96(%rdx), %rsp
    ldmxcsr 176(%rdx)
    fldcw 184(%rdx)
    jmp *88(%rdx)
#else
SYM(neo98_switch_context):
    movq %rbx, 0(%rdi)
    movq %r12, 8(%rdi)
    movq %r13, 16(%rdi)
    movq %r14, 24(%rdi)
    movq %r15, 32(%rdi)
    movq %rbp, 80(%rdi)
    movq (%rsp), %rax
    movq %rax, 88(%rdi)
    leaq 8(%rsp), %rax
    movq %rax, 96(%rdi)
    stmxcsr 176(%rdi)
    fnstcw 184(%rdi)
    movq 0(%rsi), %rbx
    movq 8(%rsi), %r12
    movq 16(%rsi), %r13
    movq 24(%rsi), %r14
    movq 32(%rsi), %r15
    movq 80(%rsi), %rbp
    movq 96(%rsi), %rsp
    ldmxcsr 176(%rsi)
    fldcw 184(%rsi)
    jmp *88(%rsi)
#endif
#ifdef __ELF__
.size neo98_switch_context,.-neo98_switch_context
#endif
.p2align 4
.globl SYM(neo98_fiber_entry)
#ifdef __ELF__
.type neo98_fiber_entry,@function
#endif
#ifdef _WIN32
SYM(neo98_fiber_entry):
    // 16-byte align rsp + 32-byte shadow space for Win64 call.
    subq $40, %rsp
    movq %rbx, %rcx
    call SYM(neo98_fiber_run)
    ud2
#else
SYM(neo98_fiber_entry):
    subq $8, %rsp
    movq %rbx, %rdi
    call SYM(neo98_fiber_run)
    ud2
#endif
#ifdef __ELF__
.size neo98_fiber_entry,.-neo98_fiber_entry
#endif
#ifdef __ELF__
.section .note.GNU-stack,"",@progbits
#endif
