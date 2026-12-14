# loop_const_sim reads an integer compare as a float compare after a soft-float compare in the same trip

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `lcs_exec`) · **Reported by:** claude-sonnet-5-5

## Summary

`lcs_eval_softcall` sets `st->cmp_is_fp = 1` for the `__aeabi_cdcmp*`/`cfcmp*` helpers. The `CMP` and `TEST_ZERO` cases of `lcs_exec`
set `cmp_v1`, `cmp_v2`, `cmp_known` but never clear `cmp_is_fp`. The flag is cleared only after a taken jump inside the region
(const_sim.c:1838). An integer `CMP` that follows a float compare on the fall-through path is evaluated by `lcs_evaluate_fp_compare`
on the raw integer bits: negative ints and ints >= 0x7f800001 are NaN, so `==` is false, `!=` true, every order false. The
simulation then folds the loop to wrong constants. Wrong code at -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(void)
{
  int i, c = 0, n = 0;
  for (i = -4; i < 6; i++) {
    if ((double)i <= 2.0) c++;
    if (i & 4) n += 10;
    if (i == -2) n += 100;
    n++;
  }
  return c * 1000 + n;
}
int main(void) { printf("%d\n", f()); return 0; }
```

Expected `7170` (clang, gcc, tcc -O0, -O1); tcc -O2 and -Os print **`7070`**. With `TCC_DISABLE_PASS=ssa:loop_const_sim` the
result is right. Program: `~/.cache/tinycc-review/batch3/lcs_exec/out/e1.c`; judge: `hit`.

## Root cause

Pass `ssa:loop_const_sim`, function `lcs_exec` (const_sim.c) cases `TCCIR_OP_CMP` (754-767) and `TCCIR_OP_TEST_ZERO` (769-781), read
by case `TCCIR_OP_JUMPIF` (815-817). IR before:

```
0009: CALL GlobalSym(1588) CALL #65538      __aeabi_cdcmple  -> cmp_is_fp = 1
0010: JMP to 13  if ">S"
...
0017: CMP V0,#-2                           integer compare, cmp_is_fp still 1
0018: JMP to 20  if "!="
```

after: `V1 <-- #7 ; V2 <-- #70` (the +100 of `i == -2` is missing).

Missing condition: an integer CMP or TEST_ZERO must make the pending compare an integer compare (`st->cmp_is_fp = 0`).

## Likely fix

Set `st->cmp_is_fp = 0;` in the `CMP` and `TEST_ZERO` cases, next to `cmp_known = 1`. A test: the reproducer above in the IR tests at -O2.

**Fix complexity:** S
