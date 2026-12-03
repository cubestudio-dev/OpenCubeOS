---
title: "v3.0.0-WP-gpfault-language-switch-fix — The #GP that was a half-committed context switch"
---

# v3.0.0-WP-gpfault-language-switch-fix: The #GP that was a half-committed context switch

## Version information

| | |
|---|---|
| **Version** | `v3.0.0-WP-gpfault-language-switch-fix` |
| **Build** | 552 (`git rev-list --count HEAD` 531 + offset 21) |
| **Date** | 2026-12-03 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-gpfault-language-switch-fix) |
| **Assets** | 4 (opencube ISO / OCSE medium / OTA package / source zip) |

## The defect

Typing `lang en`, then `cat`, then pressing any key crashed the kernel with
`#GP` at the interrupt stub's `iretq` — deterministically, every single time.

The `#GP` was a symptom, not the disease. `cat` with no arguments blocks in
`sys_read(0)` on a `sti; hlt` loop, so the shell sleeps and the CPU spends
almost all of its time inside the scheduler. That is what made the defect
visible: it needs the CPU to be at an interruptible point *inside the context
switch itself*, which a busy shell rarely is.

## Root cause: the context switch was not atomic

`core_sched_switch_to()` ran its whole commit sequence — publish `g_current`,
switch CR3, update `TSS.rsp0`, then call `arch_context_switch()` — with
interrupts in whatever state the caller left them. `core_sched_yield()` and
`core_kthread_block()` are both reachable from task context with `IF=1`, so the
timer tick could fire in the middle of that sequence.

The proof came from the CPU itself, not from reading the source.
`qemu-system-x86_64 -d int` recorded (trace index 169429):

```
169429: v=28 e=0000 i=0 cpl=0 IP=0018:000000000010ef68 SP=0010:00000000003f0cc0
RAX=0000000000acd000 RBX=000000000033fd30 RCX=000000000033f3a0 RSP=00000000003f0cc0
RIP=000000000010ef68 RFL=00000206
```

Decoded against the disassembly:

```
0x10ef2d  mov %rbx, g_current      ; g_current = next   (committed)
0x10ef65  mov %rax, %cr3           ; CR3       = next   (committed)
0x10ef68  cmpq $0, 0xf8(%rbx)      ; <-- the tick lands HERE, IF=1
```

| Register | Value | Meaning |
|---|---|---|
| `RBX` | `0x33fd30` | `&g_tasks[3]` — the **incoming** task (`ush`) |
| `RCX` | `0x33f3a0` | `&g_tasks[0]` — the **outgoing** task (`idle`) |
| `RSP` | `0x00000000003F0CC0` | the **boot stack** — physically still on the outgoing task |
| `RFL` | `0x206` | `IF=1` |

So the tick observed a scheduler that had *already* published the incoming task
as current, while the CPU was still physically running on the outgoing task's
stack. Its handler re-entered `core_sched_switch_to()`, which saved the
outgoing context into the **incoming** task's `task_t` — overwriting `ush`'s
saved `rsp` with a boot-stack address — and then re-entered
`arch_context_switch()` while the outer call was still mid-flight.

When `ush` was later resumed it ran on the boot stack. The interrupt stub's
`iretq` popped slots that were never a frame, and the CPU raised `#GP` with a
data-segment value as the selector: `err=0x5320`, `rip` at
`arch_isr_common`'s `iretq`.

## The fix

Make the commit sequence atomic with respect to interrupts. From the moment
`g_current` is republished until `arch_context_switch()` has restored the
incoming task's registers, there is no consistent state for an interrupt to
observe.

```c
static void core_sched_switch_to(task_t *next) {
    task_t *old = g_current;
    if (old == next) return;

    u64 flags;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) :: "memory");
    ...
    arch_context_switch(old, next);

    if (flags & 0x200) __asm__ volatile("sti" ::: "memory");
}
```

`flags` lives in this function's frame, which the saved `RIP` returns into, so
the value survives the round trip and is the caller's true pre-`cli` state.
This is not a delay and not a functional restriction: a timer tick that arrives
during the window stays pending in the PIC and is delivered the moment the
target task's own `RFLAGS`/`IRET` path re-enables `IF`. Nothing is lost.

## Evidence: A/B causality test

The claim "this `cli` is the fix" was not assumed — it was tested by removing
exactly that one instruction and rebuilding:

| Build | `cat` + keypress repro |
|---|---|
| Guard **removed** (only the `cli` dropped) | **5 / 5 PANIC** |
| Guard **present** | **110 / 110 clean** |

## Gates

| Gate | Result |
|---|---|
| `make all` | 0 errors, 0 warnings |
| `cat` + keypress stress | **110 / 110 clean, 0 #GP** |
| Strict matrix (`-cpu qemu64,enforce -machine vmport=off -boot strict=on`) | BIOS **GREEN** + UEFI **GREEN** |
| `dhtest` | 5/5 correctness + all fixed vectors PASS |
| Host regression | 13 passed, 7 pre-existing BUILD-FAILs |
| Boot banners | OCBL / kernel / OCIRE all `... build 552` |

The 7 host BUILD-FAILs are `impossible constraint in asm`: x86 inline assembly
cannot compile on this ARM64 build host, in files this release does not touch.
Verified identical on pristine `HEAD` with the fix stashed.

## What was ruled out

Three hypotheses were investigated and discarded before the real cause was
found. They are recorded because each looked plausible:

| Hypothesis | Why it was wrong |
|---|---|
| `r15` borrowed across `arch_isr_dispatch` | A real latent hazard (a task switch can clobber the borrowed register), but not this bug: the `cli` fix alone makes the crash unreachable, and the trace shows the fault precedes any stub epilogue. |
| `TSS.rsp0` pointing at a destroyed task's stack | Fixed separately (destroy-time invalidation), but the trace shows the faulting entry used the boot stack, not `rsp0`. |
| `arch_irq_frame_t` struct/frame mismatch | A genuine defect in its own right, but it only affected how the *panic report* was formatted, not the crash. |

## Known technical debt

| Item | Status |
|---|---|
| `arch_irq_frame_t` declares 5 CPU-pushed quadwords; a ring-0 fault pushes 3 | Harmless for dispatch (`int_no`/`error_code` offsets are correct) but the panic report prints garbage `rsp`/`ss` for ring-0 faults. Diagnostic-only. |
| `r15` borrowed across `arch_isr_dispatch` | Latent; not reachable now that the switch is atomic. Worth cleaning up. |
| `core_kthread_create` sets `ss = 0x10` (a data selector) into `task_t.ss` | Reaches the live `SS` only via `arch_context_switch`'s restore path, which is guarded. |
