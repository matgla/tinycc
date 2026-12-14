# uninit_ub collapses a function on a read that sits after __builtin_longjmp / __builtin_trap

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of tcc_ir_opt_uninit_local_ub) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The entry-block scan does not stop at ops that never fall through (LONGJMP, TRAP), so it takes
a read that never executes for an unconditional read of an uninitialized local. If the dead
tail ends in an endless loop, `udr_function_provably_noreturn` also skips the side-effect guard.
The whole body, including the longjmp or trap, becomes `b .`.

## Reproducer
```c
#include <stdio.h>
void *buf[5];
volatile int sink;
__attribute__((noinline)) void thrower(int v) { int x; __builtin_longjmp(buf, 1); sink = x + v; for (;;) {} }
int main(void) { if (__builtin_setjmp(buf) == 0) { thrower(1); } puts("back"); return 0; }
```
The program has no UB: `x` is never read at run time.

| level | output |
|---|---|
| hosts, tcc -O0, tcc -O1 | `back` |
| tcc -O2, -Os | nothing (QEMU timeout: `thrower` hangs) |
| tcc -O2, -Os with `TCC_DISABLE_PASS=uninit_ub` | `back` |

(Judged `hit` as out/h.c; levels re-run with tcc_run. The pass is O2-only, line 522.)

IR before the pass: longjmp; `T0 <- V0 ADD P0`; STORE; `JMP 3`. After: `JMP 0`.

The same happens with `__builtin_trap()` in place of the longjmp (out/j.c; not runnable against the hosts, which die on the trap):
`TRAP; ...; CALL printf; JMP 5` becomes `JMP 0` (IR dump), and the judge's IR interpreter flags it (`irexec`, -O2, pass uninit_ub: "still running after 2005 steps; the program takes 1"), so a trap turns into a hang.

## Root cause
Pass: uninit_ub (disabling it fixes the reproducer).
source/opt/flat/dce/uninit_ub.c: `udr_entry_block_reads_uninit` (line 508) lists the terminators
without TCCIR_OP_LONGJMP, NL_LONGJMP, TRAP and BUILTIN_RETURN. `udr_function_provably_noreturn`
(line 153; LONGJMP/TRAP fall to its `default: break` at 219-220, and the tail ends in a JUMP) then calls such a function noreturn, which disables the guard at line 545.

Missing condition: the read must be reached on every execution, so no earlier op in the scan may leave the function or stop the program.

## Regression lock
none

## Likely fix
End the scan (line 508) at TRAP, LONGJMP, NL_LONGJMP and BUILTIN_RETURN.
BUILTIN_APPLY is a call and belongs in the same list.

**Fix complexity:** S
