# `c ? a : b` on two VLAs yields the base-pointer slot addresses instead of the arrays

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-16 (review of `source/frontend/gen/value/load.c:gaddrof`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a runtime conditional `c ? a : b` selects between two variable-length arrays `int a[n]; int b[n];`, the result pointer receives the address of `a`'s or `b`'s frame slot (which holds the VLA base pointer) rather than the VLA base pointer itself. Dereferencing `p[0]` then reads the stored base-pointer integer instead of `a[0]`/`b[0]`.

## Reproducer
`out/p18_vla_ternary.c` (judge verdict `o0`):
```c
#include <stdio.h>

__attribute__((noinline)) int f(int n, int c)
{
  int a[n];
  int b[n];
  a[0] = 10;
  b[0] = 20;
  int *p = c ? a : b;
  return p[0];
}

int main(void)
{
  printf("%d %d\n", f(3, 1), f(3, 0));
  return 0;
}
```

| build | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `10 20` |
| tcc -O0 | `-2130706496 -2130706512` (slot contents / stack addresses) |
| tcc -O1, -O2 (IR dump of `out/p05_vla_decay.c`) | emits `Addr[StackLoc[-20]]` / `Addr[StackLoc[-8]]` |

## Root cause
Pass: none (front end).
- `source/frontend/gen/expr/cond.c:286,344` only decay `VT_ARRAY` (not `VT_VLA`), and `combine_types` keeps `VT_VLA` when both arms are VLAs; `source/frontend/gen/type/cast.c:1389` only clears `VT_ARRAY` (not `VT_VLA`).
- When `cond.c:329,368` calls `gv(rc)` for the runtime conditional (`c < 0`), `source/frontend/gen/value/load.c:571-575` (`gv`) treats `VT_VLA` identically to `VT_ARRAY` (`if ((vtop->r & VT_LVAL) && (vtop->type.t & (VT_ARRAY | VT_VLA))) { gaddrof(); ... }`), calling `gaddrof()` on the `VT_LOCAL | VT_LVAL` slot instead of loading the base pointer from it.
- Missing condition: for a `VT_VLA`, array-to-pointer decay must load the base pointer stored in the VLA's frame slot, not take the slot's address with `gaddrof()`.

Same underlying invariant as `vla-address-of-gives-slot-address.md` (`&a` via `unary_take_address`) and `cleanup-of-vla-gets-slot-address.md` (`cleanup` attribute via `cleanup.c`), on a path neither report covers (pure VLA array-to-pointer decay in `?:`, without `&` or `cleanup`).

## Regression lock
none

## Likely fix
In `source/frontend/gen/value/load.c:571` (`gv`) (and `cond.c:286`/`313`/`344`), handle `VT_VLA` separately from `VT_ARRAY`: strip `VT_VLA` and leave `VT_LVAL` set so `gv()` loads the base pointer from the stack slot instead of calling `gaddrof()`.

**Fix complexity:** S
