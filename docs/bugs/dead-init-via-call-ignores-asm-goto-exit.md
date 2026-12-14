# dead_init_via_call deletes a store that the label of an asm goto reads

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_opt_dead_init_via_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The backward scan from a call stops at jumps, switch tables and calls, but walks past an `asm goto`. A store before the
`asm goto` is deleted because the call after it overwrites the slot, although the branch to the label skips the call.
Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
int g;
__attribute__((noinline)) void set(int *p) { p[0] = 1; }
__attribute__((noinline)) void f(int n, int v)
{
  int x[1];
  x[0] = v;
#ifdef __TINYC__
  asm goto("cmp %0, #0\n\tbne %l1" : : "r"(n) : "cc" : out);
#else
  if (n) goto out;
#endif
  set(x);
out:
  g = x[0];
}
int main(void) { f(1, 42); printf("%d\n", g); f(0, 42); printf("%d\n", g); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `42` `1` |
| tcc -O0 | `42` `1` |
| tcc -O1, -O2, -Os | `0` `1` |

Judge verdict `hit` (`out/asmgoto2.c`); every level also run on QEMU through `tcc_run`. A variant with two returns,
`out/asmgoto.c`: expected `342` `4`, -O1/-O2/-Os print `300` `4` (judge `hit`, QEMU runs agree).

## Root cause

Pass: `dead_init_via_call` (no TCC_DISABLE_PASS name; runs under `opt_dead_store`, `-fno-dead-store-elim`),
`source/opt/flat/memory/dead_init_via_call.c:tcc_ir_opt_dead_init_via_call`, lines 60-68: the backward scan from the
call stops at a jump target, JUMP, JUMPIF, IJUMP, SWITCH_TABLE or a call, but not at an inline asm with goto labels.
In the -O1 IR dump of `f` (`-dump-ir-passes=ZZ_iglh,ZZ_dead_init_via_call`) `0001: StackLoc[-8] <-- T0 [STORE]` is
present after `ZZ_iglh` and is `NOP` after `ZZ_dead_init_via_call`; the label's load (`0007`) is after the call, so
the scan never meets its jump-target mark.

Missing condition: every path from the deleted store reaches the call.

## Regression lock

none

## Likely fix

Break the scan at an inline asm that has goto labels (or at any inline asm, which also covers asm that reads the slot through memory).
Not built.

**Fix complexity:** S
