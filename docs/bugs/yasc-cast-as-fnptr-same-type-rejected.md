# `cast<as(T)>(fn)` on an identical function pointer type is rejected

**Status:** open · **Severity:** correctness (valid program rejected) · **Found:** 2026-12-16 (review of `yc_need`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Using `cast<as(T)>(fn)` where `fn` already has function pointer type `T` is rejected with an error whose own suggestion is the exact `cast<as(T)>` the user wrote.

## Reproducer
`out/t_yasc_cast_fn_as.c` (`#pragma yasc`, verdict `error`):
```c
#pragma yasc
#include <stdio.h>

static int fn2(void) { return 7; }

int main(void)
{
    int (*fp2)(void) = cast<as(int (*)(void))>(fn2);
    printf("%d\n", fp2());
    return 0;
}
// expect: 7
```
- Expected: prints `7`.
- `tcc -O0`: `error: cast<as(int (*)())>: 'static int (*)()' to 'int (*)()' is a pointer conversion: cast<as(int (*)())>`.

## Root cause
Pass: none (front end). `source/frontend/gen/type/yasc_cast.c:275-280` (`yc_need`):
```c
if (yc_is_fnptr(&s) || yc_is_fnptr(dt))
{
  if (!compare_types(&s, dt, 1))
    n->perms |= YC_FN, n->unsafe = 1;
  return;
}
```
When `compare_types(&s, dt, 1)` returns `1`, `yc_need` returns early with `n->perms == 0` instead of falling through to line 300 (`if (!n->perms) n->perms = YC_AS;`). `yc_apply:681` then sees `value_perms` (`YC_AS`) with `!(need.perms & YC_VALUE)` and rejects the cast.

Missing condition: when `yc_is_fnptr(&s) || yc_is_fnptr(dt)` and `compare_types(&s, dt, 1)` is true, `yc_need` must set `n->perms = YC_AS` (or fall through to line 300) before returning.

## Regression lock
None.

## Likely fix
In `yc_need` (`yasc_cast.c:277-279`), set `else n->perms = YC_AS;` when `compare_types(&s, dt, 1)` holds.

**Fix complexity:** S
