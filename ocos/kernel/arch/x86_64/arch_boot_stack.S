; SPDX-License-Identifier: Apache-2.0
; Copyright 2026 cubestudio-dev <cubestudio@qq.com>
; Open Cube OS - WP-11b-fix1 (KI-WP11B-11)
; File: kernel/arch/x86_64/arch_boot_stack.S
; Purpose: move the boot context from the static 32 KiB stack of
;          core_boot_entry.S onto the large guarded stack that
;          boot_stack_takeover() (core_boot_main.c) allocated after the
;          memory manager came up.
;
; arch_boot_run_on_stack(rdi = top of the new stack, rsi = fn, rdx = arg)
;   switches the stack and calls fn(arg).  fn never returns (it ends in
;   the idle loop), and neither does this routine.

bits 64

global arch_boot_run_on_stack

section .text
align 16
arch_boot_run_on_stack:
    pushfq
    pop  rcx                 ; the caller's RFLAGS, among them IF
    cli                      ; no interrupt may land between the two stacks
    mov  rsp, rdi
    and  rsp, -16             ; SysV: 16-aligned right before the call
    push rcx
    popfq                    ; same RFLAGS, now on the new stack
    mov  rdi, rdx
    call rsi                 ; fn(arg)
.halt:
    cli
    hlt
    jmp .halt
