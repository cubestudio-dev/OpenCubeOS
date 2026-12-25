; SPDX-License-Identifier: Apache-2.0
; Copyright 2026 cubestudio-dev <cubestudio@qq.com>

; Open Cube OS WP-08a - hello world
bits 64
global _start
section .text
_start:
    mov rax, 1           ; sys_write
    mov rdi, 1           ; fd = stdout
    lea rsi, [rel msg]   ; buf
    mov rdx, msg_len     ; len (21: the message INCLUDING its newline)
    int 0x80
    mov rax, 16          ; sys_exit2
    xor rdi, rdi
    int 0x80
section .rodata
msg: db "hello from userspace", 10
; WP-11b-fix3 (KI-WP11B-31): the length used to be the literal 20, one byte
; short of the 20-character text + newline, so the newline was never written
; and the next prompt ran on the same line ("hello from userspaceush> ").
msg_len equ $ - msg
