# ir_opt_eval_const_u64 reads a loop-carried variable as constant when its address is taken after the use

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
`ir_opt_eval_const_u64` treats a single-def vreg as its initialiser if no `LEA` of it sits in `[0, use_idx)`. In a loop the `LEA` (and the store through the pointer) can come textually after the use and still run before it on the next iteration. `string_calls` then rewrites `memcmp(a, b, n)` with `n` evaluated as the stale `1`.

## Reproducer
Program: `~/.cache/tinycc-review/batch2/ir_opt_eval_const_u64/out/e_f.c`

```c
__attribute__((noinline)) int f(const char *a, const char *b, int rounds)
{
  unsigned n = 1;
  unsigned *p = 0;
  int r = 0;
  for (int i = 0; i < rounds; i++)
  {
    r += memcmp(a, b, n) != 0;
    p = &n;
    *p = 0;
  }
  return r;
}
/* f("ba", "ca", 3) */
```
Hosts (clang ASan/UBSan, clang -O2, gcc -O2) and tcc -O0: `1`. tcc -O1, -O2, -Os: `3`.
(`e_h.c` is the same with `&n` handed to a noinline function.)

IR after `string_calls`: `0000: V0 <-- #1`, `0013: CALL memcmp` (param 2 nopped, callee changed to the 1-byte compare), `0017: V1 <-- &V0`, `0019: T3***DEREF*** <-- #0 [STORE]`, `0020: JMP to 7` (back edge).

## Root cause
Pass `string_calls` (`source/opt/flat/scalar/const_string_calls.c:88`) -> `ir_opt_eval_const_u64` (`source/opt/util/const_eval.c`, line 121): `ir_opt_vreg_address_taken_between(ir, vr, 0, use_idx)` only scans instructions before `use_idx`.
Missing condition: the vreg's address is not taken anywhere in the function that can reach `use_idx` (a `LEA` after `use_idx` in a loop, or any `LEA` at all).

## Regression lock
none

## Likely fix
Refuse when any `LEA` of `vr` exists in the whole function (scan `0..next_instruction_index`), or use `tcc_ir_vreg_index` address-taken info; the "between" form is only sound outside loops.

**Fix complexity:** S

## Full program

```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) void setp(unsigned **pp, unsigned *q) { *pp = q; }
__attribute__((noinline)) int f(const char *a, const char *b, int rounds)
{
  unsigned n = 1;
  unsigned *p = 0;
  int r = 0;
  for (int i = 0; i < rounds; i++)
  {
    r += memcmp(a, b, n) != 0;
    p = &n;
    *p = 0;
  }
  return r;
}
int main(void){ printf("%d\n", f("ba","ca",3)); return 0; }
```

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output. Right with `TCC_DISABLE_PASS=string_calls`. The same test (`address_taken_between(ir, vr, 0, use_idx)`) stands in `const_eval.c:301` and `const_string_eval.c:46`. The same program with `strncmp(a, b, n) != 0` and `*p = 1` from `n = 0` gives 0 in place of 2 from -O1 up; `TCC_IR_EXEC` names `ssa_string_fold`. No single pass switched off makes that one right, so its cause is read from the code, not shown.
