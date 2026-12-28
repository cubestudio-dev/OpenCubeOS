; SPDX-License-Identifier: Apache-2.0
; Copyright 2026 cubestudio-dev <cubestudio@qq.com>
;
; P0-3 test: mprotect on a kernel address (0x100000) - must return -1;
; mprotect on a mapped user page - must return 0; and, since
; WP-11b-realtek-wired-nic-fix5 (KI-WP11B-47), mprotect on an UNMAPPED
; user page - must return -1 as well.
;
; History: WP-11b-fix2 fixed hand-counted string lengths here (every run
; printed one extra byte); the old Test 2 asked for mprotect on
; 0x500000 (USER_BRK_BASE), a page this tiny static program never maps -
; the kernel of that time answered 0 because it ignored the answer of
; every page.  The test now mmaps a page of its own for the positive
; case, exercises PROT_NONE and its restoration, and states the negative
; case as its own anchor.
;
; Output on success: "MPROTECT_KERNEL_REJECTED", "MPROTECT_USER_OK",
; "MPROTECT_NONE_RESTORED", "MPROTECT_UNMAPPED_REJECTED", "PASS".
; Any failure prints "BUG: ..." and exits 1.
bits 64
global _start
section .text

; print_str(rsi = string, rdx = length) - sys_write(1, ...)
print_str:
    mov rdi, 1
    mov rax, 1
    int 0x80
    ret

; mprotect(rdi = addr, rsi = len, rdx = prot) -> rax
mprotect:
    mov rax, 32
    int 0x80
    ret

_start:
    ; ---- Test 1: mprotect(0x100000, 0x200000, PROT_READ|PROT_WRITE) - kernel addr, must FAIL
    mov rdi, 0x100000
    mov rsi, 0x200000
    mov rdx, 3
    call mprotect
    cmp rax, 0
    je .fail_kernel
    lea rsi, [rel msg1]
    mov rdx, msg1_len
    call print_str

    ; ---- Test 2: a page of this process: mmap(NULL, 4096, R|W)
    mov rax, 30          ; sys_mmap
    xor rdi, rdi
    mov rsi, 4096
    mov rdx, 3
    int 0x80
    test rax, rax
    jz .fail_mmap
    mov r12, rax         ; the page
    mov byte [r12], 'M'  ; writable now

    ; 2a: mprotect(page, 4096, R|W) - must SUCCEED
    mov rdi, r12
    mov rsi, 4096
    mov rdx, 3
    call mprotect
    test rax, rax
    jnz .fail_user
    lea rsi, [rel msg2]
    mov rdx, msg2_len
    call print_str

    ; 2b: PROT_NONE, then readable again - the page is PRESENT and owned
    ;     without the USER bit; both calls must SUCCEED
    mov rdi, r12
    mov rsi, 4096
    xor rdx, rdx         ; PROT_NONE
    call mprotect
    test rax, rax
    jnz .fail_none
    mov rdi, r12
    mov rsi, 4096
    mov rdx, 1           ; PROT_READ
    call mprotect
    test rax, rax
    jnz .fail_none
    lea rsi, [rel msg3]
    mov rdx, msg3_len
    call print_str

    ; ---- Test 3: mprotect(0x500000, 0x1000, R|W) - a page nothing mapped, must FAIL
    mov rdi, 0x500000
    mov rsi, 0x1000
    mov rdx, 3
    call mprotect
    cmp rax, 0
    je .fail_unmapped
    lea rsi, [rel msg4]
    mov rdx, msg4_len
    call print_str

    ; ---- PASS
    lea rsi, [rel msg_pass]
    mov rdx, msg_pass_len
    call print_str
    mov rax, 16          ; sys_exit2
    xor rdi, rdi
    int 0x80

.fail_kernel:
    lea rsi, [rel msg_bug1]
    mov rdx, msg_bug1_len
    call print_str
    jmp .exit1

.fail_mmap:
    lea rsi, [rel msg_bug0]
    mov rdx, msg_bug0_len
    call print_str
    jmp .exit1

.fail_user:
    lea rsi, [rel msg_bug2]
    mov rdx, msg_bug2_len
    call print_str
    jmp .exit1

.fail_none:
    lea rsi, [rel msg_bug3]
    mov rdx, msg_bug3_len
    call print_str
    jmp .exit1

.fail_unmapped:
    lea rsi, [rel msg_bug4]
    mov rdx, msg_bug4_len
    call print_str
    jmp .exit1

.exit1:
    mov rax, 16          ; sys_exit2
    mov rdi, 1
    int 0x80

section .rodata
msg1:        db "MPROTECT_KERNEL_REJECTED", 10
msg1_len     equ $ - msg1
msg2:        db "MPROTECT_USER_OK", 10
msg2_len     equ $ - msg2
msg3:        db "MPROTECT_NONE_RESTORED", 10
msg3_len     equ $ - msg3
msg4:        db "MPROTECT_UNMAPPED_REJECTED", 10
msg4_len     equ $ - msg4
msg_pass:    db "PASS", 10
msg_pass_len equ $ - msg_pass
msg_bug0:    db "BUG: mmap of the test page failed!", 10
msg_bug0_len equ $ - msg_bug0
msg_bug1:    db "BUG: kernel addr accepted!", 10
msg_bug1_len equ $ - msg_bug1
msg_bug2:    db "BUG: user addr rejected!", 10
msg_bug2_len equ $ - msg_bug2
msg_bug3:    db "BUG: PROT_NONE page not re-protectable!", 10
msg_bug3_len equ $ - msg_bug3
msg_bug4:    db "BUG: unmapped addr accepted!", 10
msg_bug4_len equ $ - msg_bug4
