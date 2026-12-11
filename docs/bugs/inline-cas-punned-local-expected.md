# Inline compare-exchange: `(signed char *)&unsigned_char_local` as expected is compared with the wrong extension

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `inline_atomic_rmw`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
With `-minline-atomics`, when `expected` is `&local` cast to a pointer whose type differs in signedness from the
local (1 or 2 bytes, legal aliasing), the local stays a register variable and is read and written through the
other type without conversion. The CAS stores `desired` but returns false, and the local is overwritten with the
other signedness' extension (an `unsigned char` that reads as -56).

## Reproducer
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-minline-atomics")
#endif
__attribute__((noinline)) void sc(signed char *a, int v)
{
  unsigned char e = (unsigned char)v;
  int r = __atomic_compare_exchange_n(a, (signed char *)&e, 5, 0, 5, 5);
  printf("%d %d %d\n", r, e, *a);
}
int main(void) { signed char a = -56; sc(&a, 200); return 0; }
```
Expected, and -O0: `1 200 5`. -O1, -O2, -Os: `0 -56 5`.

`out/a.c` also fails the other way round (`unsigned short` atomic, `short` local): expected `1 -1 7`, got
`0 65535 7`. `out/g.c`: the same call is right when the address of `e` also escapes elsewhere.

IR (-O1): `T6 <-- V0 [LOAD]` takes the zero-extended variable as the signed expected value, `T9` (old) is
sign-extended, `CMP T9,T6` differs. The failure path has `V0 <-- T11 SAR #24`.

## Root cause
Pass: none found (front end, by reading: -O0 is right because the local is not a register variable there; no
disabling run was made). `source/frontend/gen/expr/atomic.c: inline_atomic_rmw` line 216 takes any `VT_LOCAL`
address as "the variable itself" and `indir()`s it with the cast pointer's type (lines 226-229, 251-255).
`parse_atomic` keeps the local unmarked (`pure`) without comparing the pointer type with the local's type.

Missing condition: the local may stay a register variable only if the type of `*expected` has the same
representation (size and signedness) as the local's declared type.

## Regression lock
None.

## Likely fix
In `parse_atomic`, add to `pure` that the pointed type of `vtop->type` matches `deferred_addr_lval.type`
(btype and `VT_UNSIGNED`); otherwise mark the local address-taken as for any other expression.

**Fix complexity:** S
