# `__atomic_exchange` / `__atomic_compare_exchange` on `float` under `-mfloat-abi=hard` pass and return in VFP `s0` instead of `r*`

**Status:** closed (fixed 2026-12-23: frontend already used `atomic_uint_type(size)` for floating atomics; `fold_call_result_store` in `call_result.c` now refuses to fold across an int/FP boundary or differing FP widths so hard-float calls keep reading `r0` instead of `s0`/`d0`) · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (review of `parse_atomic`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
Under `-mfloat-abi=hard` (`-mfpu=fpv5-sp-d16`), scalar `float` atomic operations that fall back to runtime library helpers (`__atomic_exchange_4`, `__atomic_compare_exchange_4`) call `gen_internal_call` (and cast arguments via `parse_atomic` `case 'l'`/`'v'`) using `atom` (`float`) instead of an unsigned integer type of matching width. The ABI marshaller therefore passes the float value in `s0` instead of `r1`/`r2` (shifting `order` into the wrong core register) and reads the returned word from `s0` instead of `r0`. Wrong code at `-O0`, `-O1`, `-O2`, `-Os`.

## Reproducer
`/tmp/tinycc-review/atomic_flt2.c` (`float_abi: hard`, QEMU `mps2-an505`):
```c
#include <stdio.h>
__attribute__((noinline)) float exch(float *p, float v) {
    float ret = 0.0f;
    __atomic_exchange(p, &v, &ret, __ATOMIC_SEQ_CST);
    return ret;
}
__attribute__((noinline)) void st(float *p, float v) {
    __atomic_store(p, &v, __ATOMIC_SEQ_CST);
}
__attribute__((noinline)) float ld(float *p) {
    float ret = 0.0f;
    __atomic_load(p, &ret, __ATOMIC_SEQ_CST);
    return ret;
}
int main(void) {
    float x = 1.5f;
    float old = exch(&x, 2.5f);
    float cur = ld(&x);
    st(&x, 4.5f);
    float cur2 = ld(&x);
    printf("%.1f %.1f %.1f %.1f\n", old, cur, cur2, x);
    return 0;
}
```
- `gcc -O2` and `clang -O2 -fsanitize=undefined`: `1.5 2.5 4.5 4.5`
- `armv8m-tcc -mfloat-abi=hard -mfpu=fpv5-sp-d16` at `-O0`, `-O1`, `-O2`, `-Os`: `2.5 0.0 4.5 4.5`

Disassembly of `exch` (`-O0`) confirms `bl __atomic_exchange_4` receives `v` in `s0`, `order` (`#5`) in `r1` instead of `r2`, and copies the result from `s0` instead of `r0`:
```
  12: ed94 0a00  vldr s0, [r4]
  16: 2105       movs r1, #5
  18: f7ff fffe  bl   __atomic_exchange_4
  1c: ee10 0a10  vmov r0, s0
```
`__atomic_compare_exchange` exhibits the same corruption under `-mfloat-abi=hard` (`cas_f` overwrites `*p` with a bogus core-register word instead of `desired = 3.5f`, giving `1.0 0.0 1.5 7.5` vs host `1.0 3.5 1.5 7.5`).

## Root cause
Pass: none (front end). `source/frontend/gen/expr/atomic.c`:
- `parse_atomic` (lines 475-480, 509, 537): casts operand values (`'l'`, `'v'`) to `atom` and calls `gen_internal_call(buf, arg - save, &ct)` with `ct = *atom` (`VT_FLOAT`).
- `inline_atomic_access` (line 76) and `inline_atomic_rmw` (line 268) also pass `atom` to `gen_internal_call`.

Missing condition: the runtime helper functions (`__atomic_*_N`, `__tcc_ax_*`) have integer ABI signatures (`uintN_t`); arguments and return values of sized helpers must use the unsigned integer type of width `size` (then bitcast/reinterpreted back to `atom`), not a VFP-ABI floating type. (Related to `atomic-aggregate-operand-not-passed-as-integer.md` and `atomic-aggregate-result-left-in-register.md`, which cover structs and `_Complex` under soft float.)

## Regression lock
none.

## Likely fix
In `parse_atomic` (and the helper-call paths of `inline_atomic_access` / `inline_atomic_rmw`), map floating/aggregate `atom` types of size 1/2/4/8 to the corresponding unsigned integer type (`uint8_t`/`uint16_t`/`uint32_t`/`uint64_t`) for the helper call parameters and result, then copy bits between the integer register value and `*atom`.

**Fix complexity:** M
