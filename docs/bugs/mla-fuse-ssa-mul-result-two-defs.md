# ssa_gen_arm_fuse_mul_add_to_mla fuses a MUL whose result temp has a second definition: the other arm's value is lost

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `ssa_gen_arm_fuse_mul_add_to_mla`, judge verdict "hit") · **Reported by:** claude-sonnet-5-5 (high)

## Summary

The SSA generator `arm_mla_fusion` takes `vi->use_count == 1` as proof that the MUL's result temp is defined by the MUL
alone and read by the ADD alone. It never looks at the number of definitions (`ssa_opt_def_total(vi)`). In a function
whose multi-def temps were not turned into phi-renamed variables, the join temp of `c ? x * 7 : a * b` has two
definitions, one per arm, and one reader, the ADD after the join. The MUL of the second arm is fused with that
ADD, which is deleted: the sum is now computed by the MLA in the join block whatever arm ran, and the first arm's
value is dropped.

`ra_promote_multidef_temps_to_vars` (regalloc_entry.c) returns early when `ir->func_has_label_addr` or the function has an
`IJUMP`/`SETJMP`, so any function that takes the address of a label (`&&L`, GNU) keeps such temps. With a promoted
temp the ADD's use is a phi use (`SSA_USE_PHI`) and line 117 refuses. The flat `mla_fusion` has the same fault in
another function (known: mla-fusion-mul-result-two-defs.md, -O2/-Os, needs the VAR form); this one is in the SSA
generator, runs at -O1, and does not need that VAR form. Not in docs/bugs/README.md.

## Reproducer

`/home/mateusz/.cache/tinycc-review/son55/ssa_opt_arm__ssa_gen_arm_fuse_mul_add_to_mla/out/c4_labeladdr_only.c`
(also `c1b_labeladdr_ternary_nopragma.c`, with a `goto *tab[k & 1]`; the `c1_...` / `c4_` files with
`#pragma comment(option, "-fno-mla-fusion")` give the same result, so the flat generator is not involved)

```c
#include <stdio.h>
void *keep;
__attribute__((noinline)) int g(int c, int a, int b, int x) {
  keep = &&L;
L:
  return (c ? x * 7 : a * b) + x;
}
int main(void) {
  printf("%d %d\n", g(1, 3, 4, 7), g(0, 3, 4, 7));
  printf("%d %d\n", g(1, -3, 4, 100), g(0, -3, 4, 100));
  return 0;
}
```

| level | output |
|---|---|
| clang -fsanitize=address,undefined, clang -O2, gcc -O2, tcc -O0 | `56 19` `800 88` |
| tcc -O1, tcc -O2, tcc -Os | `19 19` `88 88` |

IR before `ssa:target_gens` (the fallback schedule, `tcc_ir_ssa_opt_run_fallback`: no variable was promoted):

```
0003: T0 <-- P3 MUL #7
0004: JMP to 7
0005: T1 <-- P1 MUL P2         ; arm 2: T1 defined
0006: JMP to 8
0007: T1 <-- T0 [ASSIGN]       ; arm 1: T1 defined again
0008: T2 <-- T1 ADD P3
```
after:
```
0005: NOP
0007: T1 <-- T0 [ASSIGN]       ; dead now
0008: T2 <-- P1 MLA P2 + P3    ; a*b + x for both arms
```

## Root cause

`source/backend/arch/arm/ssa_opt_arm.c: ssa_gen_arm_fuse_mul_add_to_mla`, lines 112-114:
`if (!vi || vi->use_count != 1) return 0;`. `vi->use_count` is true (one reader), but that reader sees two writers
(`vi->def_count == 2`). The helper `ssa_opt_def_total` exists and `mla_source_holds` (line 47) already uses it for the MUL's
sources, not for its result. `ssa_opt_arm.c:1514` (another generator) does test `ssa_opt_def_total(vi) != 1`.

Missing condition: the MUL's result vreg has exactly one definition (the MUL itself): `ssa_opt_def_total(vi) == 1`.

## Regression lock

none

## Likely fix

After line 114 add `if (ssa_opt_def_total(vi) != 1) return 0;` (phi included).

**Fix complexity:** S
