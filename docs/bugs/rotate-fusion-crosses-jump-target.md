# rotate_fusion fuses across a jump target: the path that skips the shift loses its value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `ir_gen_rotate_fusion`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`a = y; if (c) a = x << 8; return a | (x >> 24);` becomes `return x ROR 24` on both paths. Pass: flat fusion group, generator `rotate_fusion` (the only producer of `ROR`).

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) unsigned f(unsigned x, unsigned y, int c)
{
  unsigned a = y;
  if (c)
    a = x << 8;
  return a | (x >> 24);
}
int main(void)
{
  printf("%08x\n", f(0x12345678u, 0xa0000000u, 1));
  printf("%08x\n", f(0x12345678u, 0xa0000000u, 0));
  return 0;
}
```
| level | output |
|---|---|
| hosts, tcc -O0 | `34567812`, `a0000012` |
| -O1, -O2, -Os | `34567812`, `34567812` |

## Root cause
Pass: rotate_fusion, the OR generator of the flat fusion table (`fusion_gens`, run from run_opt_pipeline,
source/opt/function_pipeline.c:82). It has no TCC_DISABLE_PASS switch (`tcc_ir_opt_run_gens` asks none), so
`gen:rotate_fusion` changes nothing; shown by `-dump-ir-passes=all` at -O1: the ROR first appears between the
compact_nops_pre_jthread and compact_nops_pre_slfwd dumps, and gens_fusion.c:126 is the only line that makes a ROR.
`source/opt/flat/fusion/gens_fusion.c`: `ir_gen_rotate_fusion`, line 120 (and lines 57-58 take the last positional definition without asking `def_cnt`). `ir_xform_same_block` (`source/opt/util/xform.c:17`) leaves `IR_HZ_JOIN` and `IR_HZ_JOIN_END` out of its mask (`IR_LEGACY_GAP_HZ`), so a label between the shift and the OR is not seen.

Missing condition: no jump target lies between the first shift and the OR (the OR included).

## Regression lock
none

## Likely fix
Use a range test that includes `IR_HZ_JOIN | IR_HZ_JOIN_END` here.

**Fix complexity:** S
