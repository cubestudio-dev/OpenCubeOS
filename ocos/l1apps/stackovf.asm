; SPDX-License-Identifier: Apache-2.0 */
; Copyright 2026 cubestudio-dev <cubestudio@qq.com>

; WP-11-crash_recovery 4.4: ring-3 stack-overflow interception test.
;
; An unbounded recursion with a fat frame (4 KiB per call) burns the
; user stack downward. At the 64 KiB initial-stack boundary the next
; page belongs to the kernel's low-4GiB identity mapping
; (supervisor-only: P=1, USER=0) - the hardware itself raises a
; protection #PF the moment ring 3 touches it, the VMM rejects it
; (BUG-0044 (a): P=1 is never growth), the dispatcher kills the
; process and the KERNEL KEEPS RUNNING. The parent (in SYS_WAIT)
; wakes up (WP-11 fix: exception-kill now wakes the parent) and
; prints the wrap-up. This is the "recursive loop gets intercepted"
; acceptance test.
; WP-11b-realtek-wired-nic-fix2: the parent reads the child's exit
; status (wait4 with a status pointer) and prints the wrap-up only
; when it is 142 (128 + 14: the exception-kill exit code of a #PF).
; Before, the status was never read, so "child killed" was printed
; whatever had become of the child.
bits 64
global _start

%define SYS_EXIT   0
%define SYS_WRITE  1
%define SYS_FORK  10
%define SYS_WAIT  12

section .text
print_str:                       ; rdi=buf, rsi=len
    mov rdx, rsi
    mov rsi, rdi
    mov rdi, 1
    mov rax, SYS_WRITE
    int 0x80
    ret

; infinite recursion: 4 KiB frame per level (a fat local array).
; NOTE: the guard touch is [rsp-8] (STRICTLY below rsp) - the VMM's
; growth window only accepts faults BELOW the faulting rsp
; (in_stack_region: vaddr >= faulting_rsp is rejected), so touching
; [rsp] itself would be refused at every depth regardless of the
; floor. With [rsp-8] each level takes the LEGAL growth path until
; the 8 MiB floor (VMM_STACK_LIMIT_BYTES) rejects it - the true
; "recursion burned through the stack" detection.
recurse:
    sub rsp, 4096
    mov byte [rsp-8], 0x5A       ; touch strictly below rsp: legal growth
    call recurse
    add rsp, 4096                ; never reached
    ret

_start:
    lea rdi, [rel start_msg]
    mov rsi, start_len
    call print_str

    mov rax, SYS_FORK
    int 0x80
    test rax, rax
    jz .child

    ; ---- parent: wait for the doomed child, check how it ended ----
    lea rdi, [rel parent_msg]
    mov rsi, parent_len
    call print_str
    sub rsp, 16
    mov rax, SYS_WAIT
    xor rdi, rdi
    mov rsi, rsp                 ; status
    int 0x80
    mov r12d, [rsp]              ; the child's exit status
    add rsp, 16
    cmp r12d, 142                ; 128 + 14: killed by the kernel's #PF path
    jne .not_killed
    lea rdi, [rel survived_msg]
    mov rsi, survived_len
    call print_str
    mov rax, SYS_EXIT
    xor rdi, rdi
    int 0x80

.not_killed:
    lea rdi, [rel status_msg]
    mov rsi, status_len
    call print_str
    mov rdi, r12
    call print_u64
    lea rdi, [rel fail_msg]
    mov rsi, fail_len
    call print_str
    mov rax, SYS_EXIT
    mov rdi, 1
    int 0x80

    ; ---- child: burn the stack ----
.child:
    lea rdi, [rel burning_msg]
    mov rsi, burning_len
    call print_str
    call recurse
    ; only reached if the growth floor failed to stop us
    lea rdi, [rel leaked_msg]
    mov rsi, leaked_len
    call print_str
    mov rax, SYS_EXIT
    mov rdi, 1
    int 0x80

; print_u64(rdi=value): decimal followed by a newline
print_u64:
    push rax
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
    jnz .pu_loop
    dec rcx
    mov byte [rcx], '0'
    jmp .pu_print
.pu_loop:
    test rax, rax
    jz .pu_print
    xor rdx, rdx
    div rsi
    add dl, '0'
    dec rcx
    mov [rcx], dl
    jmp .pu_loop
.pu_print:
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
    pop rax
    ret

section .rodata
start_msg:     db "stackovf: fork+recursion (4 KiB frames, no handler)", 10
start_len      equ $ - start_msg
parent_msg:    db "stackovf: parent waiting for child", 10
parent_len     equ $ - parent_msg
burning_msg:   db "stackovf: child recursing - expect kill at the boundary", 10
burning_len    equ $ - burning_msg
survived_msg:  db "STACKOVF-TEST DONE (child killed by #PF, status 142, kernel alive)", 10
survived_len   equ $ - survived_msg
status_msg:    db "stackovf: FAIL child status = "
status_len     equ $ - status_msg
fail_msg:      db "STACKOVF-TEST FAIL (child was not killed by #PF; expected status 142)", 10
fail_len       equ $ - fail_msg
leaked_msg:    db "STACKOVF LEAKED (boundary failed!)", 10
leaked_len     equ $ - leaked_msg
