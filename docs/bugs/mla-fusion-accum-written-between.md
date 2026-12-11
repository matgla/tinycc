# ir_gen_mla_fusion moves the accumulator read up to the MUL over a write to an address-taken or stored parameter

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `ir_gen_mla_fusion`, judge verdict "hit") · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

The flat generator `mla_fusion` (-O2 and -Os, `opt_mla_fusion`) turns `T = a * b; ...; D = T + acc` into one
`D = a MLA b + acc` placed at the MUL. The accumulator is therefore read at the MUL, not at the ADD. When `acc` is a
PARAM that is written between the two instructions (a `P <-- T [STORE]` of the home slot, a store through `&p`,
a call that gets `&p`), the MLA reads the old value. The long form (SMLAL/UMLAL, accumulator stored straight back)
has the same fault. Not in docs/bugs/README.md.

## Reproducer

`/home/mateusz/.cache/tinycc-review/son55/gens_fusion__ir_gen_mla_fusion/`b1_accum_param_written.c`

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b, int s, int n) {
  int r = a * b + (s = s + n, s);
  s = s ^ 0x55;
  return r + s * 3;
}
int main(void) {
  printf("%d\n", f(3, 4, 5, 7));
  printf("%d\n", f(-9, 11, 100, -3));
  return 0;
}
```

| level | output |
|---|---|
| clang -fsanitize=address,undefined, clang -O2, gcc -O2, tcc -O0, tcc -O1 | `291` `154` |
| tcc -O2, tcc -Os | `284` `157` |

IR before the generator (`dump b1_accum_param_written.c 2`, after `compact_nops_pre_jthread`):

```
0000: T0 <-- P0 MUL P1
0001: T1 <-- P2 ADD P3
0002: P2 <-- T1 [STORE]
0003: V0 <-- T0 ADD P2
```
after (`compact_nops_pre_slfwd`): `0000: V0 <-- P0 MLA P1 + P2` and the ADD is gone; the `P2 <-- T1 [STORE]` now comes after the MLA.

More programs, same cause:

- `b1b_long_accum_written.c`: 64-bit, `acc = (long long)e1(a) * e2(b) + (acc = acc ^ k, acc);` gives `P0 <-- T0 MLA T4 + P0` (SMLAL) above `T9 <-- P0 XOR P3`. want `116058203537 -102776`, tcc -O2/-Os `116058203529 -102760`.
- `b1c_accum_param_address_taken.c`: `int *q = &p; r = a*b + (*q = p + 5, p);` and `setp(&p, ...)` between. want `76 84 57`, tcc -O2/-Os `61 63 57`.

## Root cause

`source/opt/flat/fusion/gens_fusion.c: ir_gen_mla_fusion`, lines 297-302 (and 292-295):

```c
int32_t accum_vr = irop_get_vreg(accum_op);
if (accum_vr >= 0) {
  int adef = ir_opt_du_def(du, accum_vr, i);
  if (adef >= 0 && adef >= mul_idx) return 0;
}
```

This is the only test that the accumulator keeps its value from the MUL to the ADD. It sees only a DU "def":

- `ir_opt_du_build_mode` (analysis/du_chains.c) counts a `P <-- T [STORE]` as a use of P (`dest_is_addr_use`), not as a def, so a parameter written by STORE has no def at all (`adef == -1`);
- a store through `&p` and a call that writes `p` are no def in any case;
- `ir_opt_du_def` returns only the *last* def of the vreg, and -1 when that one is after the ADD, so an earlier redefinition between MUL and ADD is forgotten.

The memory test at lines 307-309 (`ir_xform_range_preserves_memory`) is only run for an lvalue accumulator, which line 292-294 (`ir_gen_operand_derived_from_memory`) has already refused.

Missing condition: the accumulator operand must have the same value at the MUL as at the ADD, i.e. nothing between `mul_idx` and `i` may write its vreg, its home slot (STORE with dest = accum vreg), its address (store through a pointer, call) when it is a PARAM.

## Regression lock

none

## Likely fix

When `accum_op` is a PARAM (or any vreg with `def_cnt != 1`), scan `(mul_idx, i)` and refuse if an instruction has the accumulator vreg as `dest` (including STORE-form dests), or if the parameter's address is taken (`LEA`/`&P` anywhere in the function) and the range has a store through a pointer or a call. Simplest: for PARAM accumulators refuse unless the range holds only pure register ops.

**Fix complexity:** M
