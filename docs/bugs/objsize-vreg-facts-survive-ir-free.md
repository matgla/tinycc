# `?:` size bounds of one function survive tcc_ir_free and drop `__memcpy_chk` in the next

**Status:** open · **Severity:** correctness (miscompile: a fortify check is removed) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_free`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`fold_math.c` keeps per-vreg upper bounds (recorded for `?:` results) in a static table tagged with the owning
`TCCIRState *`. `tcc_ir_free` does not reset it. The next function's `tcc_ir_alloc` gets the same address, so the
table is taken to be its own, and a vreg with the same number inherits the old function's bound. Here the bound 3 of
`c ? 2 : 3` in `pick` is taken for `n + 1` in `copy`, so `__builtin___memcpy_chk` is judged statically safe and
becomes a plain `memcpy`.

## Reproducer
`out/a.c` (`n + 1`) and `out/c1.c` (`n * n`), judge verdict `o0`; `out/ctl.c` (`pick` returns `c + 1`) is `same`.

```c
#include <stdio.h>
#include <stddef.h>
void *__memcpy_chk(void *d, const void *s, size_t n, size_t os)
{
  if (n > os) { printf("chk fail %d %d\n", (int)n, (int)os); return d; }
  unsigned char *p = d; const unsigned char *q = s;
  for (size_t i = 0; i < n; i++) p[i] = q[i];
  return d;
}
struct S { char a[8]; char rest[56]; } g;
char src[64] = "abcdefghijklmnopqrstuvwxyz0123456789";
__attribute__((noinline)) int pick(int c) { return c ? 2 : 3; }
__attribute__((noinline)) void copy(int n)
{
  __builtin___memcpy_chk(g.a, src, n + 1, __builtin_object_size(g.a, 1));
}
int main(void)
{
  printf("%d\n", pick(1));
  copy(20);
  printf("%d\n", g.a[0]);
  return 0;
}
```

| | output |
|---|---|
| hosts | `2`, `chk fail 21 8`, `0` |
| tcc -O0, -O1, -O2, -Os | `2`, `97` (21 bytes copied into the 8-byte member) |
| control `out/ctl.c` (`pick` returns `c + 1`), tcc -O1 | `2`, `chk fail 21 8`, `0` |

The only difference between `a.c` and `ctl.c` is the body of the earlier function `pick`. Under gdb (-O0):
`objsize_vreg_fact_record(ir=0x8ff410, vreg=0x40000000, valid=1, max=3)` while compiling `pick`, then
`tcc_ir_free(0x8ff410)`, and `copy`'s IR is freed at the same address `0x8ff410`: the address is reused.

## Root cause
Pass: none (front end, IR generation; every level).
`source/frontend/gen/op/fold_math.c`: `objsize_vreg_facts_switch_ir` (83-90) resets `objsize_vreg_fact_count` only
when the IR pointer differs from `objsize_fact_ir` (78). Facts are recorded by `source/frontend/gen/expr/cond.c`
(396); the consumer here is `source/frontend/gen/builtin/chk.c:284` (the explicit-length `*_chk` builtins) through
`svalue_get_conservative_max_u64`. `tcc_ir_free` (`source/ir/gen/state.c:158`) does not touch that table.

Missing condition: no fact keyed on a `TCCIRState` address may outlive that state.

The string-length half of the same table (`objsize_vreg_fact_get_strlen`) shares the flaw; not tried.

## Regression lock
None.

## Likely fix
Export a reset from fold_math.c (`objsize_fact_ir = NULL; objsize_vreg_fact_count = 0;`) and call it from
`tcc_ir_free` (or `tcc_ir_alloc`). Also check any other path that swaps `tcc_state->ir` and returns to an earlier one.

**Fix complexity:** S
