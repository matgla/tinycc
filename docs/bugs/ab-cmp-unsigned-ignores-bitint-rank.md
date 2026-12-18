# `-Warray-bounds`: `ab_cmp_unsigned` ignores `_BitInt(N)` rank rules and misses out-of-bounds loop access

**Status:** open · **Severity:** wrong diagnostic (missing warning at `-Warray-bounds` and `-Warray-bounds=2`) · **Found:** 2026-12-16 (review of `source/frontend/gen/builtin/objsize.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Under C23 usual arithmetic conversions (`compare.c:combine_types`), `int` (32 value bits) outranks `unsigned _BitInt(20)` (20 value bits), so `i <= (unsigned _BitInt(20))5` is a signed `int` comparison. `ab_cmp_unsigned` only checks `(t & VT_UNSIGNED)` and `VT_BTYPE`, sees `unsigned _BitInt(20)` has `VT_INT | VT_UNSIGNED`, and wrongly classifies the comparison as unsigned, causing `objsize_for_phase` to drop loops with negative `c0` (`i = -1`) and miss the out-of-bounds warning at every `-O` level.

## Reproducer
`out/t07_bitint_cmp.c` (`// diag: -Warray-bounds`, judge verdict `o0`; also `out/t17_lvl2_missed.c` at `-Warray-bounds=2`, verdict `o0`):
```c
// diag: -Warray-bounds
void test_bitint_signed_cmp(void) {
  int a[6];
  for (int i = -1; i <= (unsigned _BitInt(20))5; i++) {
    a[i + 1] = i; // expect-warning: above array bounds
  }
}
```
| compiler / level | output (`-Warray-bounds` / `-Warray-bounds=2`) |
|---|---|
| host (`gcc` / `clang`) | `5: warning: above array bounds` |
| `armv8m-tcc` `-O0`, `-O1`, `-O2`, `-Os` | *(no warning)* |

## Root cause
Pass: none (front end diagnostic, `source/frontend/gen/builtin/objsize.c`, every `-O` level).
In `ab_cmp_unsigned` (lines 1823-1831), `ua`/`ub` treat any `VT_INT | VT_UNSIGNED` or `VT_LLONG | VT_UNSIGNED` type as an `int`/`long long` rank unsigned type, ignoring `IS_BITINT` and `BITINT_WIDTH`. `objsize_for_phase` (line 1895) then sees `c0 < 0 && ab_cmp_unsigned(&l->cmp_a, &l->cmp_b)` and bails out to `out`.

Missing condition: `ab_cmp_unsigned` must follow C23 `_BitInt` conversion rank (`combine_types`), or inspect the converted comparison type produced by `combine_types` directly.

## Regression lock
none

## Likely fix
Record whether the converted comparison type in `gen_op_impl` has `VT_UNSIGNED`, or handle `IS_BITINT` widths in `ab_cmp_unsigned` using the same rank logic as `combine_types`.

**Fix complexity:** S
