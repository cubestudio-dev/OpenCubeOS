; SPDX-License-Identifier: Apache-2.0
; Copyright 2026 cubestudio-dev <cubestudio@qq.com>

; WP-08a fork test: TRUE POSIX fork
; pid = fork(); if (pid == 0) { child } else { parent }
;
; WP-11b-realtek-wired-nic-fix5 (KI-WP11B-48): before the fork the parent
; mmaps one page, stores a byte in it and protects it PROT_NONE.  A
; PROT_NONE page is mapped PRESENT and owned but without the USER bit, and
; fork used to copy only leaves carrying USER - the child had no mapping
; there.  The child must now be able to make the page readable again and
; must see the stored byte; the parent does the same on its own copy.
bits 64
global _start
section .text
print_str:
    mov rdx, rsi
    mov rsi, rdi
    mov rdi, 1
    mov rax, 1
    int 0x80
    ret
print_u64:
    sub rsp, 24
    lea rcx, [rsp+20]
    mov byte [rcx], 10
    inc rcx
    mov rsi, 10
    mov rax, rdi
    test rax, rax
    jnz .loop
    dec rcx
    mov byte [rcx], '0'
    jmp .print
.loop:
    test rax, rax
    jz .print
    xor rdx, rdx
    div rsi
    add dl, '0'
    dec rcx
    mov [rcx], dl
    jmp .loop
.print:
    lea rdx, [rsp+21]
    sub rdx, rcx
    mov rsi, rcx
    mov rdi, 1
    mov rax, 1
    int 0x80
    add rsp, 24
    ret
_start:
    lea rdi, [rel start_msg]
    mov rsi, 17
    call print_str
    ; the PROT_NONE page (r12): mmap(NULL, 4096, R|W), store 'F', protect NONE
    mov rax, 30          ; sys_mmap
    xor rdi, rdi
    mov rsi, 4096
    mov rdx, 3
    int 0x80
    test rax, rax
    jz .fail_mmap
    mov r12, rax
    mov byte [r12], 'F'
    mov rdi, r12
    mov rsi, 4096
    xor rdx, rdx         ; PROT_NONE
    mov rax, 32          ; sys_mprotect
    int 0x80
    test rax, rax
    jnz .fail_mmap
    mov rax, 10          ; sys_fork
    int 0x80
    test rax, rax
    jz .child
    ; the parent's own PROT_NONE page becomes readable again: the byte is there
    mov rdi, r12
    mov rsi, 4096
    mov rdx, 1           ; PROT_READ
    mov rax, 32
    int 0x80
    test rax, rax
    jnz .fail_parent
    cmp byte [r12], 'F'
    jne .fail_parent
    lea rdi, [rel pn_parent_msg]
    mov rsi, pn_parent_len
    call print_str
    ; Parent
    mov r13, rax
    lea rdi, [rel parent_pid_msg]
    mov rsi, 13
    call print_str
    mov rax, 14
    int 0x80
    mov rdi, rax
    call print_u64
    lea rdi, [rel ppid_msg]
    mov rsi, 6
    call print_str
    mov rax, 15
    int 0x80
    mov rdi, rax
    call print_u64
    lea rdi, [rel child_msg]
    mov rsi, 7
    call print_str
    mov rdi, r13
    call print_u64
    mov rax, 12
    xor rdi, rdi
    xor rsi, rsi
    int 0x80
    lea rdi, [rel reaped_msg]
    mov rsi, reaped_len
    call print_str
    lea rdi, [rel pass_msg]
    mov rsi, 17
    call print_str
    mov rax, 16
    xor rdi, rdi
    int 0x80
.child:
    ; the page must exist in the child: re-protect it and read the byte
    mov rdi, r12
    mov rsi, 4096
    mov rdx, 3
    mov rax, 32
    int 0x80
    test rax, rax
    jnz .fail_child
    cmp byte [r12], 'F'
    jne .fail_child
    lea rdi, [rel pn_copied_msg]
    mov rsi, pn_copied_len
    call print_str
    lea rdi, [rel child_pid_msg]
    mov rsi, 12
    call print_str
    mov rax, 14
    int 0x80
    mov rdi, rax
    call print_u64
    lea rdi, [rel ppid_msg]
    mov rsi, 6
    call print_str
    mov rax, 15
    int 0x80
    mov rdi, rax
    call print_u64
    mov rax, 16
    xor rdi, rdi
    int 0x80
.fail_mmap:
    lea rdi, [rel fail_mmap_msg]
    mov rsi, fail_mmap_len
    call print_str
    mov rax, 16
    mov rdi, 1
    int 0x80
.fail_parent:
    lea rdi, [rel fail_parent_msg]
    mov rsi, fail_parent_len
    call print_str
    mov rax, 16
    mov rdi, 1
    int 0x80
.fail_child:
    lea rdi, [rel fail_child_msg]
    mov rsi, fail_child_len
    call print_str
    mov rax, 16
    mov rdi, 1
    int 0x80
section .rodata
start_msg:      db "fork_test: start", 10
pn_parent_msg:   db "fork_test: parent PROT_NONE page restored", 10
pn_parent_len    equ $ - pn_parent_msg
pn_copied_msg:   db "fork_test: child saw the PROT_NONE page", 10
reaped_msg:     db "fork_test: child reaped", 10
reaped_len      equ $ - reaped_msg
pn_copied_len    equ $ - pn_copied_msg
fail_mmap_msg:   db "fork_test: FAIL mmap/mprotect of the test page", 10
fail_mmap_len    equ $ - fail_mmap_msg
fail_parent_msg: db "fork_test: FAIL parent PROT_NONE page lost", 10
fail_parent_len  equ $ - fail_parent_msg
fail_child_msg:  db "fork_test: FAIL PROT_NONE page not copied to child", 10
fail_child_len   equ $ - fail_child_msg
parent_pid_msg: db "parent: pid=", 0
child_pid_msg:  db "child: pid=", 0
ppid_msg:       db " ppid=", 0
child_msg:      db " child=", 0
pass_msg:       db "fork_test: PASS", 10
