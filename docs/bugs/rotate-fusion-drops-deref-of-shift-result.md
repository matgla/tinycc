# rotate_fusion fuses `*(x << a) | (x >> b)`: the load through the shifted value is dropped

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `ir_gen_rotate_fusion`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The OR reads memory at the address the SHL computed; the pass turns it into `x ROR b`. The `#ifdef` only keeps the host build independent of its pointer size. Pass: flat fusion group, generator `rotate_fusion` (the only producer of `ROR`).

## Reproducer
```c
#include <stdio.h>
#include <stdint.h>
unsigned cell[4] = {0x11223300u, 0, 0, 0};
__attribute__((noinline)) unsigned f(uintptr_t v)
{
#ifdef __TINYC__
  return *(unsigned *)(v << 2) | (v >> 30);
#else
  return *(unsigned *)(v << 2) | ((unsigned)v >> 30);
#endif
}
int main(void)
{
  printf("%08x\n", f((uintptr_t)cell >> 2));
  return 0;
}
```
| level | output |
|---|---|
| hosts, tcc -O0 | `11223300` |
| -O1, -O2, -Os | `80000000` |

IR before: `T2 <-- T0***DEREF*** OR T1`; after: `T2 <-- P0 ROR #30`.

## Root cause
Pass: rotate_fusion, the OR generator of the flat fusion table (`fusion_gens`, run from run_opt_pipeline,
source/opt/function_pipeline.c:82). It has no TCC_DISABLE_PASS switch (`tcc_ir_opt_run_gens` asks none), so
`gen:rotate_fusion` changes nothing; shown by `-dump-ir-passes=all` at -O1: the ROR first appears between the
compact_nops_pre_jthread and compact_nops_pre_slfwd dumps, and gens_fusion.c:126 is the only line that makes a ROR.
`source/opt/flat/fusion/gens_fusion.c`: `ir_gen_rotate_fusion`, lines 51-58: only the vreg of each OR operand is read, never `is_lval`.

Missing condition: each OR operand is the shift's result itself, not a load through it.

## Regression lock
none

## Likely fix
Return 0 if an OR operand is an lvalue that is not the plain read of its own local slot (a TEMP with `is_lval` is a deref; so is `llocal`).

**Fix complexity:** S
