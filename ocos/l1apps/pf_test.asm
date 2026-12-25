; SPDX-License-Identifier: Apache-2.0
; Copyright 2026 cubestudio-dev <cubestudio@qq.com>
;
; BUG-0044 repro (P1, A1-3): page-fault handler semantics.
;
; Stage A (child 1): write to a page that was made read-only, at an
;   address inside the stack-growth window (the 64 KiB below RSP).  A
;   write fault there is a PROTECTION violation (P=1).
;   Pre-fix: the handler discarded error_code, took the stack-growth
;   path, swapped in a fresh zero page (old page data dropped, old frame
;   leaked) and resumed - so the write "succeeds" and the program prints
;   "PF-A LEAKED". Post-fix: P=1 is rejected, the process is killed by
;   the dispatcher.
;   WP-11b-realtek-wired-nic-fix2: the page is now the LAST page of the
;   mmap window (0x3FFEF000, the page right below the stack), mmap'ed RW
;   and then mprotect()ed read-only.  Until this package the stage
;   mprotect()ed the stack's own bottom pages: since BUG-0281 the stack
;   is outside the mmap window and that call is refused (-1); its result
;   was not checked, the writes hit ordinary writable stack pages, and
;   "PF-A LEAKED" printed on every run for a leak that was not happening.
;   If the stage cannot be built (hint refused, mprotect refused) it
;   prints "PF-A N/A" and exits 1 - a failure, never a silent pass.
;
; Stage B (child 2): move RSP down page by page past the initial 64 KiB
;   stack and touch memory.  The first page below the stack is the
;   kernel's identity mapping (present, supervisor-only): the CPU raises
;   a P=1 fault there, growth is out of the question, the process is
;   killed.  (The 8 MiB growth floor of BUG-0044 (b) is never reached on
;   this kernel: a user stack cannot grow past its initial 64 KiB.)
;   Pre-fix: unbounded growth - "PF-B GROWN" prints.
;
; Verdict (WP-11b-realtek-wired-nic-fix2): the parent waits for BOTH
;   children by pid and reads each exit status through wait4.  A child
;   killed by the kernel's exception path leaves 128 + vector, i.e. 142
;   for a #PF.  "pf_test: PASS" is printed only when both wait4 calls
;   returned the child's pid and the statuses are 142; anything else (a
;   leaked child, a stage not built, a child that exited on its own, a
;   child the kernel lost) is "pf_test: FAIL" with the statuses and the
;   wait4 return values.  Before this package the parent only spun for a
;   while and printed "PF-T DONE" whatever the children had done.

bits 64
global _start

%define SYS_EXIT      0
%define SYS_WRITE     1
%define SYS_FORK      10
%define SYS_WAIT4     12
%define SYS_MMAP      30
%define SYS_MPROTECT  32
%define SYS_MEMINFO   76

PF_KILL_STATUS equ 142           ; 128 + 14: exception-kill exit code of a #PF

section .data
msg_a_leak:  db "PF-A LEAKED (P=1 fault grew stack: data lost + frames leaked)", 10
msg_a_len    equ $ - msg_a_leak
msg_a_na:    db "PF-A N/A (mmap hint or mprotect refused - stage not built)", 10
msg_a_na_len equ $ - msg_a_na
msg_b_grown: db "PF-B GROWN (stack grew past its initial 64 KiB into the kernel mapping)", 10
msg_b_len    equ $ - msg_b_grown
msg_sa:      db "PF-A status = "
msg_sa_len   equ $ - msg_sa
msg_sb:      db "PF-B status = "
msg_sb_len   equ $ - msg_sb
msg_pass:    db "pf_test: PASS (both children killed by #PF: P=1 rejected, growth bounded)", 10
msg_pass_len equ $ - msg_pass
msg_fail:    db "pf_test: FAIL (expected both children at status 142 = 128+14)", 10
msg_fail_len equ $ - msg_fail
msg_wa:      db "pf_test: wait4 return A = "
msg_wa_len   equ $ - msg_wa
msg_wb:      db "pf_test: wait4 return B = "
msg_wb_len   equ $ - msg_wb

section .text
print:
    ; rsi=buf, rdx=len
    mov rdi, 1
    mov rax, SYS_WRITE
    int 0x80
    ret

print_u64:
    ; rdi = value, printed as decimal followed by a newline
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
    ret

_start:
    mov rax, SYS_FORK
    int 0x80
    test rax, rax
    jz .child_a
    mov r12, rax                 ; pid of child A

    mov rax, SYS_FORK
    int 0x80
    test rax, rax
    jz .child_b
    mov r13, rax                 ; pid of child B

    ; ---- parent: wait for both children, check how each one ended ----
    sub rsp, 32
    mov rdi, r12
    mov rsi, rsp                 ; status
    xor rdx, rdx
    mov rax, SYS_WAIT4
    int 0x80
    mov rbx, rax                 ; wait4 return value for child A
    mov r14d, [rsp]              ; child A's exit status
    mov rdi, r13
    mov rsi, rsp
    xor rdx, rdx
    mov rax, SYS_WAIT4
    int 0x80
    mov rbp, rax                 ; wait4 return value for child B
    mov r15d, [rsp]              ; child B's exit status
    add rsp, 32

    lea rsi, [rel msg_sa]
    mov rdx, msg_sa_len
    call print
    mov rdi, r14
    call print_u64
    lea rsi, [rel msg_sb]
    mov rdx, msg_sb_len
    call print
    mov rdi, r15
    call print_u64

    cmp rbx, r12                 ; the kernel must report WHICH child it reaped
    jne .fail
    cmp rbp, r13
    jne .fail
    cmp r14d, PF_KILL_STATUS
    jne .fail
    cmp r15d, PF_KILL_STATUS
    jne .fail
    lea rsi, [rel msg_pass]
    mov rdx, msg_pass_len
    call print
    mov rax, SYS_EXIT
    xor rdi, rdi
    int 0x80

.fail:
    lea rsi, [rel msg_fail]
    mov rdx, msg_fail_len
    call print
    lea rsi, [rel msg_wa]
    mov rdx, msg_wa_len
    call print
    mov rdi, rbx
    call print_u64
    lea rsi, [rel msg_wb]
    mov rdx, msg_wb_len
    call print
    mov rdi, rbp
    call print_u64
    mov rax, SYS_EXIT
    mov rdi, 1
    int 0x80

    ; ---- child A: write to a read-only page inside the growth window ----
.child_a:
    ; Map the last page of the mmap window (the page right below the
    ; stack), read-write; the address hint must be honoured exactly.
    mov rdi, 0x3FFEF000
    mov rsi, 0x1000
    mov rdx, 3                  ; PROT_READ|PROT_WRITE
    mov rax, SYS_MMAP
    int 0x80
    cmp rax, 0x3FFEF000
    jne .a_na
    mov qword [rax + 0xF00], 0x41424344     ; a real, writable page

    ; Make it read-only.  Inside the mmap window, so this must succeed.
    mov rdi, 0x3FFEF000
    mov rsi, 0x1000
    mov rdx, 1                  ; PROT_READ only
    mov rax, SYS_MPROTECT
    int 0x80
    test rax, rax
    jnz .a_na

    ; 0x3FFEFF00: this process's RSP is about 0x3FFFFEE0, so the address
    ; lies inside the 64 KiB below RSP.  The write is a P=1 fault there.
    mov rdi, 0x3FFEF000
    mov r13, 1
.wl:
    mov qword [rdi + 0xF00], 0x41424344
    add rdi, 0x1000
    dec r13
    jnz .wl

    ; Reached only when the kernel gave the P=1 fault a fresh writable
    ; page instead of rejecting it.
    lea rsi, [rel msg_a_leak]
    mov rdx, msg_a_len
    call print
    mov rax, SYS_EXIT
    mov rdi, 1
    int 0x80

.a_na:
    ; The stage could not be built: report it and fail (exit 1).
    lea rsi, [rel msg_a_na]
    mov rdx, msg_a_na_len
    call print
    mov rax, SYS_EXIT
    mov rdi, 1
    int 0x80

    ; ---- child B: walk RSP down past the initial 64 KiB stack ----
.child_b:
    mov r13, 0x940              ; 0x940 pages = 9.4 MB (> 8 MiB floor)
.bl:
    sub rsp, 0x1000             ; move one page down
    mov [rsp], r13              ; touch: vaddr < previous rsp -> growth
    dec r13
    jnz .bl
    ; Reached only when the kernel grows the stack beyond any limit.
    lea rsi, [rel msg_b_grown]
    mov rdx, msg_b_len
    call print
    mov rax, SYS_EXIT
    mov rdi, 1
    int 0x80
