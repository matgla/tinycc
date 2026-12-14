# canonicalize_zig_counter deletes the header copy A = B although a store through a pointer writes A inside the loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (card of `canonicalize_zig_counter`) · **Reported by:** MiniMax-M4 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

The rewrite is right only if `B == A` at every arrival at the loop header: the latch copy `B = A` establishes it on the
back edge, and `A` keeps its value on a path that jumps back to the header without the latch. Lines 243-245 check that
A is defined inside the loop only by the header copy and the increment, but only for instructions whose **dest vreg** is A.
A store through a pointer to A's slot changes A without naming it, so a `continue` that skips the latch now re-enters the
loop with the value the pointer wrote instead of B's.

Wrong code at -O2 and -Os, plain C. With `TCC_DISABLE_PASS=ssa:loop_unroll` the header copy `V0 <-- V1` stays and the
program is right.

## Reproducer

`loop_unroll__canonicalize_zig_counter/`a3b.c`:

```c
#include <stdio.h>
int sum, cnt;
int *gq;
void __attribute__((noinline)) use(int v) { sum += v; cnt++; }
void __attribute__((noinline)) f(int *out)
{
  int a, b;
  gq = &a;
  b = 0;
  *out = 7;
  while (1) {
    a = b;
    if (!(a < 10)) break;
    use(a);
    if (cnt > 6) break;
    if (a == 3) { *gq = 10; continue; }
    a = a + 1;
    b = a;
  }
}
int main(void) { int out[1]; f(out); printf("%d %d %d\n", out[0], sum, cnt); return 0; }
```

| level | output |
|---|---|
| clang -O0 with ASan and UBSan, clang -O2, gcc -O2, tcc -O0, tcc -O1 | `7 15 7` |
| tcc -O2, tcc -Os | **`7 6 4`** |

Pass: `ssa:loop_unroll`. IR of `f` after it: the header copy is a NOP, so the `continue` at 16 goes straight to the test
with the 10 that `*gq` wrote.

```
0005: CMP V0,#10            was 0005: V0 <-- V1 [LOAD]
0006: JMP to 20 if ">="
0007: NOP
...
0014: T2 <-- GlobalSym(1590)***DEREF*** [ASSIGN]
0015: T2***DEREF*** <-- #10 [STORE]      *gq = 10
0016: JMP to 5
```

## Root cause

`source/opt/ssa/loop/loop_unroll.c`, `canonicalize_zig_counter`, lines 243-245: the in-loop test is
`irop_config[q->op].has_dest && tcc_ir_op_dest_vreg(ir, q) == a`, which a store through a pointer does not satisfy; line 268
then NOPs the header copy. The step between the two is only `insn_mentions_vreg` for B (236) and for the values read after
the loop (240), never for A inside the loop.

Missing condition: **A is written inside the loop only by the header copy and the increment, a store through a pointer to A's slot included.**

## Regression lock

None.

## Likely fix

Refuse when A's address is taken (`tcc_ir_vreg_flag_addrtaken_get(ir, a)`) or when a pointer to A escaped through a call.
The same test closes [zig-counter-init-clobbered-through-pointer](zig-counter-init-clobbered-through-pointer.md), the same
blind spot before the loop.

**Fix complexity:** S
