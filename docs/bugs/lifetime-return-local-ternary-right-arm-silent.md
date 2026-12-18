# `-Wreturn-local-addr` (`lt_return_local_check`): `return k ? NULL : &x;` is silently missed

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `lt_return_local_check`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`lt_return_local_check` tracks frame addresses in temporaries in a single forward linear scan over `ir->compact_instructions` without joining across basic-block arms. For `return k ? &x : NULL;`, the merge instruction `T2 <-- T1` copies `frame[T1] == 1` over `frame[T2] == 0` and warns; for `return k ? NULL : &x;`, the merge instruction `T2 <-- T1` overwrites `frame[T2] == 1` with `frame[T1] == 0`, so `RETURNVALUE T2` produces no warning at any `-O` level.

## Reproducer
`out/l5_return_local.c` (judge verdict `o0`):
```c
// diag: -Wreturn-local-addr
#include <stddef.h>

__attribute__((noinline)) int *f_ret_ternary_left(int k)
{
  int x = k;
  return k ? &x : NULL; // expect-warning: address of a local variable
}

__attribute__((noinline)) int *f_ret_ternary_right(int k)
{
  int x = k;
  return k ? NULL : &x; // expect-warning: address of a local variable
}

int main(void)
{
  return f_ret_ternary_left(0) != NULL || f_ret_ternary_right(1) != NULL;
}
```
`armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wreturn-local-addr -c`:

| compiler / level | line 7 (`k ? &x : NULL`) | line 13 (`k ? NULL : &x`) |
|---|---|---|
| host (`gcc -O2` / `clang -O2`) | `warning: function returns address of local variable` | `warning: function returns address of local variable` |
| tcc -O0, -O1, -O2, -Os | `warning: 'f_ret_ternary_left' returns the address of a local variable` | nothing |

## Root cause
Pass: none (diagnostic, `-Wreturn-local-addr` on raw IR).
- `source/ir/lifetime.c:lt_return_local_check` (lines 8273-8324): maintains a single `frame[temp]` array linearly across all instructions (`frame[dest] = f;`, line 8322). In `k ? NULL : &x`, arm 1 sets `T1 <-- 0` (`frame[T1] = 0`), arm 2 sets `T2 <-- &x` (`frame[T2] = 1`), and the merge block executes `T2 <-- T1 [ASSIGN]` which overwrites `frame[T2]` with `0` before `RETURNVALUE T2`.
- Distinct from `docs/bugs/dp-ternary-merge-into-var-not-followed.md` (which is in `lt_dangling_check` for `int *p = k ? &x : &y; return p;`).

Missing condition: `lt_return_local_check` must join (OR) `frame[dest]` across definitions of a temporary from different CFG arms (or run forward over the CFG), rather than letting one arm's merge assignment overwrite another arm's frame address.

## Regression lock
none

## Likely fix
When `dest` is a temporary written more than once (or on CFG join edges), OR (`|=`) or propagate `frame` over the CFG instead of overwriting linearly; note `f` carries `1` or `2 + id` so a multi-def join can merge with precedence or per-temp bitmask/CFG state.

**Fix complexity:** S
