; SPDX-License-Identifier: Apache-2.0
; Copyright 2026 cubestudio-dev <cubestudio@qq.com>

; BUG-010 test: multi-process mmap independence
; Parent mmaps "PAAA" and forks.  The child inherits that page (fork
; deep-copies the address space), maps its own page one page on and
; writes "CBBB", then overwrites its inherited copy of the parent's
; page.  After wait4 the parent must still read "PAAA", and the child
; must have exited with status 0.
;
; WP-11b-realtek-wired-nic-fix2 (two stale expectations removed):
;   - the child used to require its own address to be 1006632960
;     (0x3C000000, "a fresh per-process base").  Since BUG-0274 fork
;     copies the parent's allocation cursors together with the address
;     space, so the child's first anonymous mmap lands at the parent's
;     address + 4096.  The old check printed "BAD child addr" on every
;     run while the parent - which never looked at the child's status -
;     still printed PASS.  The child now requires parent + 4096.
;   - the parent now reads the child's exit status and requires 0.
;   - the child now writes its inherited copy of the parent's page:
;     before, the child never touched it, so nothing ever checked that
;     a child's writes stay out of the parent's pages.

bits 64
global _start
section .text

%define SYS_WRITE   1
%define SYS_FORK     10
%define SYS_WAIT4    12
%define SYS_EXIT2    16
%define SYS_MMAP     30

; print_str(rdi=str_ptr, rsi=len)
print_str:
    push rdi
    push rsi
    mov rdx, rsi
    mov rsi, rdi
    mov rdi, 1
    mov rax, SYS_WRITE
    int 0x80
    pop rsi
    pop rdi
    ret

; exit_with(rdi=code)
exit_with:
    mov rax, SYS_EXIT2
    int 0x80
    ; not reached
    jmp $

; print_u64(rdi=value) - print decimal followed by a newline
print_u64:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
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
    mov rax, SYS_WRITE
    int 0x80
    add rsp, 24
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    ret

_start:
    ; --- Parent: mmap 1 page ---
    mov rax, SYS_MMAP
    xor rdi, rdi
    mov rsi, 4096
    mov rdx, 3
    int 0x80
    cmp rax, -1
    je .mmap_fail
    mov r12, rax

    ; Write "PAAA" to parent's mmap page
    mov dword [r12], 0x41414150

    ; Print parent mmap addr
    lea rdi, [rel p_mmap_msg]
    mov rsi, p_mmap_len
    call print_str
    mov rdi, r12
    call print_u64

    ; --- Fork ---
    mov rax, SYS_FORK
    int 0x80
    cmp rax, -1
    je .mmap_fail                 ; fork refused: nothing to wait for
    test rax, rax
    jz .child

    ; --- Parent: wait for the child and read its exit status ---
    sub rsp, 16
    mov rax, SYS_WAIT4
    xor rdi, rdi
    mov rsi, rsp
    xor rdx, rdx
    int 0x80
    mov r13d, [rsp]               ; child's exit status
    add rsp, 16

    lea rdi, [rel c_status_msg]
    mov rsi, c_status_len
    call print_str
    mov rdi, r13
    call print_u64
    cmp r13d, 0
    jne .c_status_bad

    ; Parent: read back its mmap page
    mov eax, dword [r12]
    cmp eax, 0x41414150
    jne .p_fail

    ; Print parent readback
    lea rdi, [rel p_ok_msg]
    mov rsi, p_ok_len
    call print_str

    ; Print PASS
    lea rdi, [rel pass_msg]
    mov rsi, pass_len
    call print_str
    xor rdi, rdi
    call exit_with

.p_fail:
    lea rdi, [rel p_fail_msg]
    mov rsi, p_fail_len
    call print_str
    mov rdi, 1
    call exit_with

.c_status_bad:
    lea rdi, [rel c_status_bad_msg]
    mov rsi, c_status_bad_len
    call print_str
    mov rdi, 1
    call exit_with

.mmap_fail:
    lea rdi, [rel mmap_fail_msg]
    mov rsi, mmap_fail_len
    call print_str
    mov rdi, 1
    call exit_with

.child:
    ; --- Child: mmap its own page (addr hint 0 = next free) ---
    mov rax, SYS_MMAP
    xor rdi, rdi
    mov rsi, 4096
    mov rdx, 3
    int 0x80
    cmp rax, -1
    je .c_mmap_fail
    mov r13, rax

    ; Print child mmap addr
    lea rdi, [rel c_mmap_msg]
    mov rsi, c_mmap_len
    call print_str
    mov rdi, r13
    call print_u64

    ; The parent's page was inherited at r12; the next free page is one
    ; page on.  Anything else (r12 itself would alias the parent's
    ; page) is the wrong address.
    lea rax, [r12 + 4096]
    cmp r13, rax
    jne .c_addr_wrong

    ; Write "CBBB" to child's own mmap page and read it back
    mov dword [r13], 0x42424243
    mov eax, dword [r13]
    cmp eax, 0x42424243
    jne .c_fail

    ; Overwrite the inherited copy of the parent's page.  The parent
    ; reads its page after the wait: it must still be "PAAA".
    mov dword [r12], 0x43434343

    ; Print child readback
    lea rdi, [rel c_ok_msg]
    mov rsi, c_ok_len
    call print_str
    xor rdi, rdi
    call exit_with

.c_addr_wrong:
    lea rdi, [rel c_addr_msg]
    mov rsi, c_addr_len
    call print_str
    mov rdi, 1
    call exit_with

.c_fail:
    lea rdi, [rel c_fail_msg]
    mov rsi, c_fail_len
    call print_str
    mov rdi, 1
    call exit_with

.c_mmap_fail:
    lea rdi, [rel c_mmap_fail_msg]
    mov rsi, c_mmap_fail_len
    call print_str
    mov rdi, 1
    call exit_with

section .rodata
p_mmap_msg:       db "parent: mmap=", 0
p_mmap_len        equ $ - p_mmap_msg
c_mmap_msg:       db "child: mmap=", 0
c_mmap_len        equ $ - c_mmap_msg
c_status_msg:     db "child status = "
c_status_len      equ $ - c_status_msg
p_ok_msg:         db "parent: readback=PAAA", 10
p_ok_len          equ $ - p_ok_msg
c_ok_msg:         db "child: readback=CBBB", 10
c_ok_len          equ $ - c_ok_msg
pass_msg:         db "mmap_multi: PASS", 10
pass_len          equ $ - pass_msg
p_fail_msg:       db "mmap_multi: FAIL parent (its page no longer reads PAAA)", 10
p_fail_len        equ $ - p_fail_msg
c_fail_msg:       db "mmap_multi: FAIL child (own page readback)", 10
c_fail_len        equ $ - c_fail_msg
c_addr_msg:       db "mmap_multi: BAD child addr (expected parent mmap + 4096)", 10
c_addr_len        equ $ - c_addr_msg
c_mmap_fail_msg:  db "mmap_multi: FAIL child mmap", 10
c_mmap_fail_len   equ $ - c_mmap_fail_msg
c_status_bad_msg: db "mmap_multi: FAIL child status (expected 0)", 10
c_status_bad_len  equ $ - c_status_bad_msg
mmap_fail_msg:    db "mmap_multi: FAIL mmap/fork", 10
mmap_fail_len     equ $ - mmap_fail_msg
