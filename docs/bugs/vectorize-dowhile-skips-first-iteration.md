# x86 vectorizer: bottom-tested loop (do-while) skips its mandatory first iteration when the bound is <= the start

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of tcc_ir_opt_x86_vectorize) · **Reported by:** claude-sonnet-5-5

## Summary
For a `do { a[i] = b[i] + 1; i++; } while (i < n);` loop the pass puts `CMP i,bound; JUMPIF >=S exit` after the `__tcc_vloop` call, before the scalar loop. A do-while must run the body once even when `i >= n` on entry. With n <= 0 (i starts at 0) the vector call does nothing, the check jumps to the exit, and the body never runs. x86_64 only, -O2 (pass ssa:vectorize).

## Reproducer
Program: ~/.cache/tinycc-review/hi13/vectorize__tcc_ir_opt_x86_vectorize/out/p6.c (judge86 verdict "hit").
```c
__attribute__((noinline)) int f(int *a, const int *b, int n){
  int i = 0;
  do { a[i] = b[i] + 1; i++; } while (i < n);
  return i;
}
```
Called with n = 0 and n = -3: want return 1 and a[0] == b[0]+1 == 1.
- tcc -O0, -O1, gcc, clang: `0:1:1,-3:1:1,...`
- tcc -O2: `0:0:-5,-3:0:-5,...` (returns 0, a[0] untouched)
- TCC_DISABLE_PASS=ssa:vectorize at -O2: correct.
For n >= 1 all agree (the check is right once the vector call has advanced i or the loop was entered with i < n).

## Root cause
source/opt/flat/loop/vectorize.c: tcc_ir_opt_x86_vectorize, lines 2572-2578: for `exit_to >= 0` (bottom-tested form, JUMPIF at the loop end) it emits `CMP ivo,bound; JUMPIF >=S exit_to` unconditionally. That is the test of a top-tested loop. Missing condition: the exit test may only be taken if the vector call advanced the induction variable (or the entry test `i < bound` held); a bottom-tested loop runs its body once before testing.

## Regression lock
none

## Likely fix
Emit the exit check only when the call advanced i (compare r/i with the value it had before the call), or guard the whole transformation of a bottom-tested loop with an entry test `i < bound`, or jump over the check when i is unchanged.

**Fix complexity:** S
