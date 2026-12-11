# x86_64 `ssa:sum_idiom` rewrites a do-while sum loop as if its test came first: entered with `i >= n` it loses its one trip

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review of `si_walk` in source/opt/flat/loop/sum_idiom.c) · **Reported by:** GLM-5.4 (found), Claude Opus 5.5 (checked on x86_64-tcc)

## Summary
`tcc_ir_opt_x86_sum_idiom` rewrites `for (; i < n; i++) acc += base[i]` into `acc += __tcc_sum_T(base, i, n); i = n;`.
It accepts two shapes; the bottom-tested one (`H: body; CMP i,bound; JUMPIF H if <S`) is the shape loop
rotation leaves for a `do { ... } while (i < n)` too, and a do-while has no entry guard: its body runs once
before the test. Nothing checks for the guard. Entered with `i >= n` the loop must run one trip (sum `base[i]`,
leave `i + 1`); the rewrite sums nothing (the helper returns 0 for `i >= bound`) and leaves `i == n`.
x86_64 only, -O2 (pass `ssa:sum_idiom`; disabled at -Os).

## Reproducer
`-O2` wrong on x86_64 (checked 2026-12-04: 9 at -O2, 631 at -O1 and with `TCC_DISABLE_PASS=ssa:sum_idiom,ssa:vectorize`).
```c
#include <stdio.h>
int a[64];
__attribute__((noinline)) int sum_do(int lo, int n) {
  int s = 0, i = lo;
  do { s += a[i]; i++; } while (i < n);
  return s * 10 + i;
}
int main(void) {
  for (int k = 0; k < 64; k++) a[k] = k * 3 + 1;
  printf("%d\n", sum_do(20, 9));   /* one trip: a[20] == 61, i == 21 */
  printf("%d\n", sum_do(3, 9));    /* six trips */
  return 0;
}
```
Output (x86_64-tcc -ccompat -w -O2, the judge's compiler armv8m-tcc does not contain this pass):
- tcc -O0, tcc -O1, tcc -Os, gcc -O2, clang -O2, clang -O0 with ASan/UBSan: `631` / `1059`
- tcc -O2: `9` / `1059`
- tcc -O2 with TCC_DISABLE_PASS=ssa:sum_idiom: `20` / `1059` -- that is the known vectorizer report
  `vectorize-dowhile-skips-first-iteration.md`; with TCC_DISABLE_PASS=ssa:vectorize and the sum idiom on it is `9` again,
  so this is the sum idiom's own result.

IR of `sum_do` after ssa:licm_field_ptr (the input of si_walk):
```
0001: V1 <-- P0 [LOAD]
0002: T0 <-- V1 [LOAD]
...
0006: T9 <-- GlobalSym(1811) LOAD_INDEXED T3
0007: V0 <-- V0 ADD T9
0008: T6 <-- V1 [ASSIGN]
0009: V1 <-- T6 ADD #1
0010: CMP V1,P1
0011: JMP to 2  if "<S"
```
and after ssa:sum_idiom:
```
0002: PARAM0[call_0] GlobalSym(1811)
0003: PARAM1[call_0] V1
0004: PARAM2[call_0] P1
0005: CALL GlobalSym(2355) --> T10
0006: V0 <-- V0 ADD T10
0007: V1 <-- P1 [ASSIGN]
```
More programs with the same wrong result at -O2: `c2_dowhile2.c` (`g1(20, 9)` prints 9, want 631),
`c3_dowhile3.c` (`f4(2, 20, 9)` prints 1293, want 631: the do-while nested in a for).

## Root cause
source/opt/flat/loop/sum_idiom.c: tcc_ir_opt_x86_sum_idiom, the `bottom-tested` branch (lines 438-446): it takes
any `JUMPIF H if <S` over a CMP of a plain int variable as a loop whose test precedes its body, and calls si_walk
on [H, CMP-1]. Its comment at line 26 says "(entry guarded)" but no instruction looks at the slots before H.
si_walk (lines 183-382) sees only the body and cannot know. Missing condition: the bottom-tested shape is entered
only through an `i >= bound` exit test in front of H; a do-while is not.

## Regression lock
none

## Likely fix
In the bottom-tested branch require the entry guard: the two instructions before H (skipping NOPs) are
`CMP ivo,bound` and `JUMPIF >=S` to an index after the loop (the same test the top-tested branch relies on);
otherwise `continue`. A do-while then stays a loop, as it did before the pass existed.

**Fix complexity:** S
