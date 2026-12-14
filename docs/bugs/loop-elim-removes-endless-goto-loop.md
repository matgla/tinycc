# ssa:loop_unroll deletes an endless loop: a forward branch inside it is taken for the exit test

**Status:** open · **Severity:** correctness (a program that must hang goes on) · **Found:** 2026-12-03 (verification of the card of `try_eliminate_loop`) · **Reported by:** claude-opus-5-5

## Summary

`find_loop_exit_condition` calls every `CMP iv,#k` + JUMPIF whose target lies in the loop "bottom-tested", with the exit behind the
JUMPIF. When the JUMPIF jumps forward inside the loop, there is no exit at all. `try_eliminate_loop` replaces the loop by nothing.
The program goes on behind a `for (;;)`, at -O2 and -Os.

## Reproducer

Use a time limit. `out` and `wrong` must never be printed.

```c
#include <stdio.h>
__attribute__((noinline)) void f(int k)
{
  int i;
  if (k) {
    puts("in"); fflush(stdout);
    i = 0;
    for (;;) { if (i < 100) goto x; continue; x: i++; }
  }
  puts("out");
}
int main(void) { f(1); puts("wrong"); return 0; }
```

Prints `in` and hangs in clang -O0, at -O0 and -O1. At -O2 and -Os: **`in out wrong`, exit code 0**. Hangs at -O2 with
`TCC_DISABLE_PASS=ssa:loop_unroll`. C17 6.8.5p6 lets a compiler assume that a loop ends only when its controlling expression is
not constant, so not here.

The loop as the pass gets it (from a variant of the program without the `if (k)`); all of it becomes NOP:

```
0005: CMP V0,#100
0006: JMP to 9  if "<S"               forward, inside the loop
0008: JMP to 5
0009: T0 <-- V0 [ASSIGN]
0010: V0 <-- T0 ADD #1
0011: JMP to 5
```

## Root cause

`source/opt/flat/loop/loop_exit_analysis.c`, `find_loop_exit_condition`, 130-184: `jmp_target` in `[start_idx, end_idx]` is enough, the
fall-through is not looked at. `find_loop_exit_condition_op`, 393-415, reads the same; one program for it (`i < n`) was not taken.

Missing condition: **the JUMPIF goes back to the header, and its fall-through leaves the loop**.

## Regression lock

None.

## Likely fix

In both functions, accept the bottom-tested shape only when the next non-NOP behind the JUMPIF is outside the loop's range.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: find_loop_exit_condition and find_loop_exit_condition_op in loop_exit_analysis.c must require that the fall-through behind the JUMPIF leaves the loop.)

## Second way
loop-elim-removes-endless-goto-loop.md shows `find_loop_exit_condition` taking a forward JUMPIF that stays inside the
loop for the exit test (ssa:loop_unroll deletes an endless loop at -O2). ssa:ptr_iv_exit_subst calls the same function
(`ptr_iv_exit_subst.c:271`) and gives a wrong value at -O1, -O2 and -Os (out/d1.c):

```c
#include <stdio.h>
__attribute__((noinline)) int f(void) {
  int a[16]; int *p = a; int i = 0; int s = 0;
  do {
    if (i >= 7)
      s += (int)(p - a);
    p++;
    i++;
  } while (i < 10);
  return s;
}
int main(void) { printf("%d\n", f()); return 0; }
```

| gcc/clang | tcc -O0 | -O1 | -O2 | -Os | -O1/-O2 with TCC_DISABLE_PASS=ssa:ptr_iv_exit_subst |
|---|---|---|---|---|---|
| 24 | 24 | 21 | 21 | 21 | 24 |

IR after ssa:ptr_iv_exit_subst at -O1: `0003: CMP V1,#7` / `0004: JMP to 8 if "<S"` (forward, inside the loop) is taken
for the exit with trip count 7, and the post-loop walk starts at 0005, inside the loop body:
`0005: T0 <-- Addr[StackLoc[-40]] SUB Addr[StackLoc[-68]]` (`p` replaced by `a + 7`), so each of the three additions adds 7.

The fix proposed in loop-elim-removes-endless-goto-loop.md (accept the bottom-tested shape only when the JUMPIF's
fall-through leaves the loop) closes this way too.
