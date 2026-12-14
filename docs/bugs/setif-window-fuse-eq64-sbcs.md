# setif_window_fuse separates a 64-bit ==/!= CMP from its consumer; the backend then emits CMP+SBCS and Z is wrong

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `setif_window_fuse`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`CMP64 a,b; t <- SETIF ==; STORE; TEST_ZERO t; JUMPIF` is fused to `CMP64 a,b; STORE; JUMPIF`. The ARM backend picks
the 64-bit equality lowering (`cmp; it eq; cmpeq`) only when the next instruction after the CMP, skipping NOP, ASSIGN
and JUMP, is a SETIF/JUMPIF/SELECT with EQ/NE. The STORE (or any other window op) stops that scan, so it emits the
relational `cmp; sbcs`, whose Z flag reflects the high word only.

## Reproducer
`out/eq64.c` (judged "hit"):
```c
#include <stdio.h>
__attribute__((noinline)) void say(int v) { printf("say %d\n", v); }
__attribute__((noinline)) void yell(int v) { printf("yell %d\n", v); }
__attribute__((noinline)) void f(long long a, long long b, int *p)
{
  int t = a == b;
  *p = 7;
  if (t) { say(1); say(2); } else { yell(3); say(4); yell(5); }
}
__attribute__((noinline)) void g(unsigned long long a, unsigned long long b, int *p)
{
  int t = a != b;
  *p = 8;
  if (t) { say(6); say(7); } else { yell(8); say(9); yell(10); }
}
int main(void)
{
  int r = 0;
  f(1, 2, &r); f(2, 2, &r); f(0x100000001LL, 0x100000002LL, &r);
  g(1, 2, &r); g(2, 2, &r); g(5, 3, &r);
  printf("%d\n", r);
  return 0;
}
```
Hosts and tcc -O0: the last call `g(5,3)` prints `say 6`, `say 7`. tcc -O1, -O2, -Os: it prints `yell 8`, `say 9`,
`yell 10`. All other lines agree.

Code of `f` at -O1:
```
cmp r0, r2 ; sbcs.w lr, r1, r3 ; ldr r0, [sp,#16] ; mov.w r1, #7 ; str r1, [r0] ; bne
```
With `TCC_DISABLE_PASS=ra:setif_fuse` the CMP is `cmp; it eq; cmpeq` again.

## Root cause
Pass `ra:setif_fuse`, source/opt/flat/scalar/branch.c: `setif_window_fuse` (window walk from line 1006; rewrite at 1116-1121) moves the flag consumer away from the CMP across ops that source/ir/codegen.c (case TCCIR_OP_CMP, "64-bit EQ/NE peephole", lines 5657-5724; the consumer scan at 5682-5698) does not skip.
Missing condition: when the CMP is 64-bit and the new condition is EQ/NE, the backend must still find that consumer
behind everything left in the window.

## Regression lock
none

## Likely fix
In the backend scan, step over every op that neither reads nor writes flags (up to the first flag reader) instead of
only NOP/ASSIGN/JUMP. Or in `setif_window_fuse`, decline a 64-bit CMP with an EQ/NE result when the window holds
anything but NOP/ASSIGN.

**Fix complexity:** S
