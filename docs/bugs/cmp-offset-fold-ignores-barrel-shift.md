# cmp_offset_fold ignores the barrel shift on CMP's second operand

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`CMP T, X LSL #1` is folded as `CMP T, X`.

## Reproducer
`out/one.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  int t = x + 4;
  return t > (x << 1);
}
int main(void)
{
  printf("%d\n", f(5));
  return 0;
}
```

Hosts and tcc -O0 print `0`; tcc -O1, -O2 and -Os print `1`.

## Root cause
Pass `ssa:cmp_offset_fold`, `source/opt/ssa/scalar/cmp_offset_fold.c:ssa_opt_cmp_offset_fold`, lines 159-168.
The shift `x << 1` is fused into the CMP before the SSA passes, so the CMP reads `V, P0` plus a barrel shift.
`co_resolve_base` tests `tcc_ir_barrel_shift_at` for the defining ADD/SUB (line 31), but nothing tests it for the CMP.
Also seen with `==` through a SETIF/branch (`out/bs.c`, `out/bs2.c`).

Missing condition: the CMP itself carries no barrel shift.

## Regression lock
None.

## Likely fix
`if (tcc_ir_barrel_shift_at(ir, q)) continue;`

**Fix complexity:** S
