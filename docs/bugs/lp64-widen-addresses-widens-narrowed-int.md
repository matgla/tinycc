# x86_64 `ra_lp64_widen_addresses` widens an `int` that holds an address truncated to 32 bits: `i < 0` and `i >> 3` run at 64 bits

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `ra_lp64_widen_addresses`) · **Reported by:** MiniMax-M4 (high, found on x86_64-tcc; not judged, the judged compiler is 32-bit), Claude Opus 5.5 (checked on x86_64-tcc)

## Summary

`ra_lp64_widen_addresses` (`source/ir/regalloc_entry.c`, under `#if PTR_SIZE == 8`, so x86_64 only) marks vregs that
hold addresses and rewrites their INT32 operands to INT64. A vreg that holds a value derived from an address and then
narrowed to `int` (`int i = (int)m;` with `m = (long long)p | 0x80000000`) is marked too, and its INT32 *uses* are
widened, although the comment at the rewrite says "a narrow USE may be a deliberate low-word read (long -> int), so
uses keep their btype". `i < 0` then compares the whole 64-bit value (positive) and `i >> 3` shifts it at 64 bits.

## Reproducer

`x86_64-tcc -O1`, `-O2`, `-Os` wrong; `-O0`, gcc and clang right. Checked by hand on 2026-12-04 (the judge's compiler
is armv8m-tcc, where the function is not compiled).

```c
#include <stdio.h>
__attribute__((noinline)) static int f(int n) {
  int a[4] = {1, 2, 3, 4};
  int *p = &a[n & 3];
  long long m = (long long)p | 0x80000000LL;
  int i = (int)m;
  printf("%d\n", i < 0);
  return 0;
}
int main(void) { f(2); return 0; }
```

gcc -O2, clang -O2, x86_64-tcc -O0: `1`; x86_64-tcc -O1/-O2/-Os: `0`. The conversion of an out-of-range value to `int`
is implementation-defined, but tcc -O0 and every other level must agree, and a second form shows the inconsistency
inside one program: `volatile int slot = i; int r = slot; printf("%d\n", (i >> 3) == (r >> 3));` prints `1` with gcc
and tcc -O0, `0` with tcc -O1/-O2/-Os. The same code with `p` a pointer parameter (not marked by the pass) is right at
every level.

## Root cause

`source/ir/regalloc_entry.c`, the operand rewrite (2457-2479): every INT32 vreg operand whose vreg is marked as an
address (`ra_addr_slot`) gets btype INT64, uses included. The marking follows ASSIGNs from address values without
looking at the dest's width, so a narrowing `(int)` keeps the mark.

## Regression lock

None.

**Missing condition:** a vreg defined by a narrowing ASSIGN (dest INT32 from a 64-bit source) is not an address; and
INT32 uses of a marked vreg keep their btype, as the comment says.

## Likely fix

Do not propagate the mark through an ASSIGN whose dest btype is narrower than its source's, or skip the rewrite for
uses (`k != 0`) of a marked vreg and widen only definitions.

**Fix complexity:** S
