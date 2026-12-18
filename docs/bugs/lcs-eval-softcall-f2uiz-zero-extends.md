# `lcs_eval_softcall` zero-extends `__aeabi_f2uiz` / `__aeabi_d2uiz` results to 64 bits, breaking 32-bit comparisons in `loop_const_sim`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `lcs_eval_softcall`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`lcs_eval_softcall` stores the 32-bit unsigned result of `__aeabi_f2uiz` and `__aeabi_d2uiz` zero-extended in an `int64_t` (`(int64_t)(uint32_t)fa.f`), whereas `lcs_truncate` and `lcs_apply_barrel_shift` sign-extend 32-bit `IROP_BTYPE_INT32` values (`(int64_t)(int32_t)(uint32_t)v`), and `evaluate_compare_condition` compares the full 64-bit `int64_t` operands. For converted values `>= 0x80000000u`, `ssa:loop_const_sim` evaluates `==`, `!=`, `<u`, `>=u` comparisons against other 32-bit values wrong at `-O2` and `-Os` (with `-mfloat-abi=soft`).

## Reproducer

`out/p01_lcs_f2uiz_cmp.c`:

```c
#include <stdio.h>
#include <stdint.h>

__attribute__((noinline))
int test_f2uiz_clean(void) {
    float x = 3000000000.0f;
    double d = 3000000000.0;
    unsigned int u = 0;
    unsigned int ud = 0;
    int cnt = 0;
    unsigned int target = 3000000000u;
    for (int i = 0; i < 4; i++) {
        u = (unsigned int)x;
        if (u == target + (unsigned int)(i * 256)) cnt++;
        if (u >= 3000000000u) cnt += 10;
        x += 256.0f;
    }
    for (int i = 0; i < 4; i++) {
        ud = (unsigned int)(d + (double)i);
        if (ud == 3000000000u + (unsigned int)i) cnt += 100;
        if ((ud >> 31) != 0) cnt += 1000;
    }
    return cnt + (int)(u - 3000000000u) + (int)(ud - 3000000000u);
}

int main(void) {
    printf("%d\n", test_f2uiz_clean());
    return 0;
}
```

Output:
- clang (ASan+UBSan), clang -O2, gcc -O2, tcc `-O0`, tcc `-O1`: `5215`
- tcc `-O2`, tcc `-Os`: **`4771`**
- tcc `-O2` with `TCC_DISABLE_PASS=ssa:loop_const_sim`: `5215`

IR after `ssa:loop_const_sim` at `-O2 -mfloat-abi=soft`:
```
0007: V2 <-- #-1294966528 [ASSIGN]
0008: V4 <-- #0 [ASSIGN]
...
0031: V3 <-- #-1294967293 [ASSIGN]
0032: V4 <-- #4000 [ASSIGN]
```
Both `u == target + i*256` (`+3000000000LL == -1294967296LL`) and `u >= 3000000000u` (`(uint64_t)+3000000000LL >= (uint64_t)-1294967296LL`) and `ud == 3000000000u + i` evaluated false, folding `cnt` to `4000` instead of `4444`.

## Root cause

`source/opt/flat/loop/const_sim.c:lcs_eval_softcall`, lines 432 (`case 6: f2uiz`) and 458 (`case 12: d2uiz`):

`result = (int64_t)(uint32_t)fa.f;` and `result = (int64_t)(uint32_t)da.d;` leave bit 31 zero-extended into bits 32..63 while `*out_btype = IROP_BTYPE_INT32`, disagreeing with `lcs_truncate` (`const_sim.c:343-348`), which sign-extends all 32-bit `IROP_BTYPE_INT32` values to `int64_t`.

Missing condition: **Every 32-bit `IROP_BTYPE_INT32` result stored in `LcsState` must share the canonical 64-bit representation (`(int64_t)(int32_t)(uint32_t)val`) expected by `evaluate_compare_condition`.**

## Regression lock

None.

## Likely fix

In `lcs_eval_softcall` (`source/opt/flat/loop/const_sim.c:432,458`), sign-extend the 32-bit conversion results via `(int64_t)(int32_t)(uint32_t)fa.f` and `(int64_t)(int32_t)(uint32_t)da.d` (matching `lcs_truncate`).

**Fix complexity:** S
