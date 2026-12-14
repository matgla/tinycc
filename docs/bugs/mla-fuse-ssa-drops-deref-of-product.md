# ssa_gen_arm_fuse_mul_add_to_mla fuses `*(T) + c` where T is the product: the load through the product is dropped

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `ssa_gen_arm_fuse_mul_add_to_mla`, judge verdict "hit") · **Reported by:** claude-sonnet-5-5 (high)

## Summary

An ADD operand may be a fused memory read (`is_lval`, printed `T0***DEREF***`): the value at the address held in the
vreg. When that vreg is the result of a MUL (an address that is computed as a product, `*(int *)(base * 1)`, or a
memory-mapped register at `n * stride`), the generator identifies "the MUL's result operand" by `irop_get_vreg(add_srcN) == mul_vr`
only, and does not look at `is_lval`. It builds `MLA a, b, accum`, which adds the product itself, not the word
the product points to. Plain C, no GNU extension, -O1 and up. Not in docs/bugs/README.md.

## Reproducer

`/home/mateusz/.cache/tinycc-review/son55/ssa_opt_arm__ssa_gen_arm_fuse_mul_add_to_mla/out/i1b_deref_of_product_nopragma.c`
(`i1_deref_of_product.c` is the same with `-fno-mla-fusion`: same result, so the SSA generator alone does it)

```c
#include <stdint.h>
#include <stdio.h>
__attribute__((noinline)) int f(uintptr_t base, uintptr_t b, int c) { return *(int *)(base * b) + c; }
int main(void) {
  int x[2] = {300, 4};
  printf("%d\n", f((uintptr_t)x, 1, 5));
  printf("%d\n", f((uintptr_t)&x[1], 1, 7));
  return 0;
}
```

| level | output |
|---|---|
| clang -fsanitize=address,undefined, clang -O2, gcc -O2, tcc -O0 | `305` `11` |
| tcc -O1, tcc -O2, tcc -Os | `-2130706451` `-2130706445` (the stack address of `x` plus c) |

IR before (`ssa:dce`): 
```
0000: T0 <-- P0 MUL P1
0001: T1 <-- T0***DEREF*** ADD P2
```
after the generator: `0001: T1 <-- P0 MLA P1 + P2`.

## Root cause

`source/backend/arch/arm/ssa_opt_arm.c: ssa_gen_arm_fuse_mul_add_to_mla`, lines 134-139:
```c
if (irop_get_vreg(add_src1) == mul_vr) accum = add_src2;
else if (irop_get_vreg(add_src2) == mul_vr) accum = add_src1;
```
`irop_get_vreg` ignores `is_lval`. The flat generator `ir_gen_mla_fusion` has the same fault at -O2 (it is the one that
fuses first there: with the file compiled at -O2 and no `-fno-mla-fusion`, `T1 <-- P0 MLA P1 + P2` appears at
`compact_nops_pre_slfwd`); it is written up in the second site below. At -O1 only this SSA generator runs.

Missing condition: the ADD operand that names the MUL result must be a plain value: `!is_lval` (and not `irop_is_llocal`).

## Regression lock

none

## Likely fix

After the operand is identified (line 139), `if (<that operand>.is_lval || irop_is_llocal(<that operand>)) return 0;`.
Also worth a look in the same place: the ADD's destination (`add_dest`) and the MUL's destination (`mul_dest`) are copied
without a check of `is_lval`; no ALU op with an lvalue destination was found to be generated.

**Fix complexity:** S

## Second site: the flat generator mla_fusion (same cause, one fix pattern)

### Summary

The flat generator `mla_fusion` (-O2, -Os) names the MUL's result in the ADD by `irop_has_vreg(add_src)` and
`ir_opt_du_def(du, vr, i)` only. An ADD source with `is_lval` (printed `T0***DEREF***`, the word the product points
to) is taken for the product itself, and the fused `MLA` adds the product, not the word. Same cause and same program as
mla-fuse-ssa-drops-deref-of-product.md (the SSA generator, which also does it at -O1). Not in docs/bugs/README.md
(the four mla-fusion-* reports there are about accumulator, destination, joins, and a second definition).

### Reproducer

`/home/mateusz/.cache/tinycc-review/son55/ssa_opt_arm__ssa_gen_arm_fuse_mul_add_to_mla/out/i1b_deref_of_product_nopragma.c`
(source in the SSA report): tcc -O0, hosts `305` `11`; tcc -O2 and -Os `-2130706451` `-2130706445`.
At -O2 without `-fno-mla-fusion` the dump shows `0000: T1 <-- P0 MLA P1 + P2` right after `compact_nops_pre_slfwd`,
where the pass before it still had `T1 <-- T0***DEREF*** ADD P2`.

### Root cause

`source/opt/flat/fusion/gens_fusion.c: ir_gen_mla_fusion`, lines 221-243: `add_src1`/`add_src2` are taken as the product
when `irop_has_vreg(...)` and the def of that vreg is a MUL; `is_lval` of that ADD operand is not tested (the later
tests look at `accum_op` and the MUL's sources only).

Missing condition: the ADD operand that names the MUL result is a plain value (`!is_lval`, not llocal).

### Regression lock

none

### Likely fix

In both `if` blocks, add `&& !add_srcN.is_lval && !irop_is_llocal(add_srcN)`.

**Fix complexity:** S
