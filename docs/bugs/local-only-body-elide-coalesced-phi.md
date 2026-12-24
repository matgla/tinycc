# local_only_body_elide deletes a store through a pointer that may also be a parameter

**Status:** closed (fixed 2026-12-24: `tcc_ir_opt_local_only_body_elide` clears and propagates any marked TEMP sharing a physical register or spill slot with a PARAM, VAR, or unmarked TEMP post-RA) · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (while reviewing fp_build, a1/a2.c) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_local_only_body_elide` (-O2/-Os) turns a function whose stores all go through "local-frame pointers" into `return const`. The pointer TEMP is judged local when every definition is a LEA of a local or a copy of a local pointer, but it runs after the allocator, where the phi copy `T2 <-- T3` (T3 = the incoming parameter) was erased because both TEMPs share a register. T2 then has one visible definition, `T2 <-- &x`, and the store `*T2 = v` (which writes the caller's memory when the parameter is taken) is deleted with the whole body.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int *p, int c, int v)
{
  int x = 0;
  int *q = p;
  if (c)
    q = &x;
  *q = v;
  return x * 0 + 1;
}
int (*volatile fp)(int *, int, int) = f;
int main(int argc, char **argv)
{
  int a = 5;
  (void)argv;
  fp(&a, argc > 5, 9);
  printf("%d\n", a);
  return 0;
}
```
(file: ~/.cache/tinycc-review/batch2/fp_build/out/a2.c)
- clang/gcc -O2, tcc -O0, -O1: 9
- tcc -O2, -Os: 5; f compiles to `movs r0,#1; bx lr`.

IR after the last dumped pass (ra:redundant_cmp, same at -O1): `T3 <-- P0; ...; T4 <-- &V0; T2 <-- T4; T2***DEREF*** <-- P2 [STORE]` with `T2 <-- T3` already NOP. -O1 is right because the pass needs optimize >= 2. Not fixed by switching off any single pass in the dump list (the pass has no knob).

## Root cause
source/opt/flat/dce/body_essential.c, tcc_ir_opt_local_only_body_elide, pass 1 (the LP_* greatest fixpoint, ~lines 1176-1240): it relies on seeing every definition of a TEMP, but runs from run_post_alloc_passes, after coalescing removed copies between vregs sharing a register (dead_def.c documents the same hazard). Missing condition: the pass may not run on the post-coalescing stream, or a TEMP whose copy was erased must count as having an unknown definition.

## Regression lock
none.

## Likely fix
Run it before register coalescing, or record the erased copies (a vreg alias map) and treat their sources as definitions.

**Fix complexity:** M
