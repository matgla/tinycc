# rotate_fusion reads an address-taken parameter at the OR, after a call or pointer store changed it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `ir_gen_rotate_fusion`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`a = x << 8; bump(&x); return a | (x >> 24);` rotates the new `x`. Pass: flat fusion group, generator `rotate_fusion` (the only producer of `ROR`).

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void bump(unsigned *p) { *p += 0x01010101u; }
__attribute__((noinline)) unsigned f(unsigned x)
{
  unsigned a = x << 8;
  bump(&x);
  return a | (x >> 24);
}
__attribute__((noinline)) unsigned g(unsigned x)
{
  unsigned a = x << 8;
  x += 0x01000000u;
  return a | (x >> 24);
}
__attribute__((noinline)) unsigned h(unsigned x, unsigned *q)
{
  unsigned *p = &x;
  unsigned a = x << 8;
  *p = *q;
  return a | (x >> 24);
}
int main(void)
{
  unsigned q = 0xfedcba98u;
  printf("%08x\n", f(0x12345678u));
  printf("%08x\n", g(0x12345678u));
  printf("%08x\n", h(0x12345678u, &q));
  return 0;
}
```
| level | f, g, h |
|---|---|
| hosts, tcc -O0 | `34567813`, `34567813`, `345678fe` |
| -O1, -O2, -Os | `35577913`, `34567813`, `dcba98fe` |

IR: `V0 <-- P0 SHL #8; CALL; T1 <-- P0 SHR #24` becomes `CALL; T2 <-- P0 ROR #24`.

## Root cause
Pass: rotate_fusion, the OR generator of the flat fusion table (`fusion_gens`, run from run_opt_pipeline,
source/opt/function_pipeline.c:82). It has no TCC_DISABLE_PASS switch (`tcc_ir_opt_run_gens` asks none), so
`gen:rotate_fusion` changes nothing; shown by `-dump-ir-passes=all` at -O1: the ROR first appears between the
compact_nops_pre_jthread and compact_nops_pre_slfwd dumps, and gens_fusion.c:126 is the only line that makes a ROR.
`source/opt/flat/fusion/gens_fusion.c`: `ir_gen_rotate_fusion`, `rot_source_stable`, lines 29-40: `addrtaken` is asked only when the operand is `is_lval`; a PARAM read by value goes to the loop, which sees only instructions whose destination is the vreg, not calls or stores through its address.

Missing condition: the source's value is unchanged from the first shift to the OR, including writes through its address.

## Regression lock
none

## Likely fix
Move the live-interval `addrtaken` / `is_volatile` test out of the `is_lval` branch (refuse, or require no store or call in the range).

**Fix complexity:** S
