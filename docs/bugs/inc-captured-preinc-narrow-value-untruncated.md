# Pre-increment/decrement on a narrow `VT_LOCAL` with `vr == -1` evaluates to the untruncated `int` value

**Status:** open · **Severity:** correctness (wrong result at -O0 and up) · **Found:** 2026-12-16 (review of `inc`) · **Reported by:** Antigravity, 2026-12-16

## Summary

Pre-increment (`++x`) or pre-decrement (`--x`) on an `unsigned char`, `signed char`, `unsigned short`, `short`, or `_Bool` lvalue represented as `VT_LOCAL | VT_LVAL` with `vr == -1` (such as a local array element `++arr[0]` or a variable captured by a GNU nested function) evaluates to the untruncated `int` result of `gen_op('+')` (e.g. `256`, `-129`, `65536`, `2`) instead of the value converted to the operand's type (`0`, `127`, `0`, `1`).

## Reproducer

`out/t01b_inc_local_agg.c` (also `out/t22_inc_local_narrow_all.c`, `out/t13_inc_captured_nested.c`):
```c
#include <stdio.h>
int main(void) {
  unsigned char arr[1] = { 255 };
  int r = ++arr[0];
  printf("%d\n", r);
  return 0;
}
```
- Hosts (`clang` ASan/UBSan, `clang -O2`, `gcc -O2`): `0` (and in `t01b_inc_local_agg.c`: `0 0 127 0 1 0\n11 11 4 21 1 4\n`; in `t22_inc_local_narrow_all.c`: `127 0 32766 1 0\n`; in `t13_inc_captured_nested.c`: `1\n`)
- `tcc -O0` (judge verdict `o0`): `256` (`256 0 127 0 1 0\n11 11 4 21 1 4\n` for `t01b`, `-129 65536 32766 2 0\n` for `t22`, `2562\n` for `t13`)

## Root cause

Pass: none (front end). `source/frontend/gen/decl/attribute.c:inc` (lines 51-57, 69-74):

```c
  if (!post && tcc_state->ir && (vtop[-1].r & VT_VALMASK) == VT_LOCAL && vtop[-1].vr == -1 && (vtop[-1].r & VT_LVAL))
  {
    saved_new_value = *vtop; /* save computed new value (N+1 / N-1) */
    captured_preinc = 1;
  }
  ...
  vstore();
  ...
  else if (captured_preinc)
  {
    *vtop = saved_new_value;
  }
```

`saved_new_value` snapshots `*vtop` after `gen_op('+')` (which promoted narrow integers and `_Bool` to `int`), *before* `vstore()` calls `gen_cast` / `force_charshort_cast` to convert the stored value to the destination type. Restoring `*vtop = saved_new_value` discards that conversion and leaves the promoted `int` result on the stack.

Missing condition: `saved_new_value` (or the expression result restored for `captured_preinc`) must be converted to the destination lvalue's type (as `vstore()` does, or reloaded from the stored value / converted with `gen_cast` before saving).

## Regression lock

None.

## Likely fix

In `inc()`, before saving `saved_new_value = *vtop` (or after `vstore()` when `captured_preinc`), convert the saved value to `vtop[-1].type` (handling narrow integers, `_Bool`, and bit-fields as `vstore()` does), or leave the non-`vr` lvalue / converted source on `vtop` for non-volatile destinations.

**Fix complexity:** S
