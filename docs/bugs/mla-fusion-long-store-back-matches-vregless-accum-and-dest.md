# mla_fusion's 64-bit store-back test matches a constant accumulator and a store to a global: the store is lost or the MLA cannot be lowered

**Status:** open · **Severity:** correctness (miscompile; compiler error on a valid program) · **Found:** 2026-12-10 (Opus rework of the `ir_gen_operand_aliases_accum_low` card section) · **Reported by:** claude-opus-5-5 (program, verification, cause)

## Summary
For a 64-bit multiply-add (UMULL/SMULL + ADD) `ir_gen_mla_fusion` (-O2, -Os, `opt_mla_fusion`) folds the following
STORE into the MLA when "the result stores straight back to the accumulator's slot". The test is
`irop_get_vreg(st_dest) == accum_vr`. With a constant accumulator (`#100`, no vreg: -1) and a store to a global
(`GlobalSym***DEREF***`, no vreg: -1) both sides are -1 and the test passes, though the store has nothing to do with the
accumulator. The result is `GlobalSym***DEREF*** <-- a MLA b + #100`: an MLA with a memory destination and an
immediate accumulator, which is neither in place nor lowerable.

Two outcomes:
- a body whose only effect is that store: `tcc_ir_opt_useless_function_body` does not count an MLA with a memory
  destination as an effect (only STORE/STORE_INDEXED/... are essential) and deletes the whole body: the function becomes
  `bx lr` and the global keeps its old value;
- any other body: codegen gets the MLA, `tcc_gen_machine_mlal_accum_mop` refuses it (dest is not a register pair equal
  to the accumulator) and tcc stops with `compiler_error: unable to lower 64-bit MLA`.

The multiply inputs must not come from a widened variable (that widening is a LOAD, which the memory-derived gate at
gens_fusion.c:295-298 refuses); computed operands such as `(a + 1)` or call results get through.

## Reproducer
`out/g8.c` (lost store), `out/g9.c` (compile error):
```c
#include <stdio.h>
unsigned long long g = 0x1111111111111111ULL;
__attribute__((noinline)) void h1(unsigned a, unsigned b) { g = 100 + (unsigned long long)(a + 1) * (b ^ 3); }
__attribute__((noinline)) unsigned h5(unsigned a, unsigned b) { g = 100 + (unsigned long long)(a + 1) * (b ^ 3); return a * 7u; }
int main(void) {
  h1(0xfffffffeu, 0x80000001u);
  printf("%llu\n", g);
  return 0;
}
```

| | g8.c (h1 + three more stores of the same shape) | g9.c (h5) |
|---|---|---|
| gcc, clang (ASan, UBSan), tcc -O0, tcc -O1 | `9223372043297226850` ... | `4294967282 9223372043297226850` |
| tcc -O2, -Os | `1229782938247303441` (g unchanged) | `t.c:5: error: compiler_error: unable to lower 64-bit MLA` |

Judge verdicts: g8.c `hit` (O2, Os: the first three lines keep the old globals; h4, whose constant is subtracted,
is right), g9.c `hit` (O2, Os: compile error). With `-fno-mla-fusion` at -O2 h1 compiles to
`adds r2,r0,#1; eor r0,r1,#3; umull r4,r5,r2,r0; adds/adc #100; strd r0,r1,[g]` (correct); without it to a lone
`bx lr`. IR (`-dump-ir-passes`, -O2) after compact_nops_pre_slfwd: `GlobalSym(1239)***DEREF*** <-- T0 MLA T2 + #100`;
it stays so through ra:redundant_cmp.

## Root cause
Pass: mla_fusion (OPT_GEN in fusion_gens, gate `-fno-mla-fusion`; `TCC_DISABLE_PASS=gen:mla_fusion` does not switch
it off: the flat gens runner, source/opt/engine/run_gens.c, reads no disable list).
- source/opt/flat/fusion/gens_fusion.c:324: `irop_get_vreg(st_dest) == accum_vr` holds for -1 == -1.
  Missing condition: `accum_vr >= 0` (and the store's destination being the accumulator's own home, not merely an
  operand with the same, absent, vreg).
- The consequences: source/opt/flat/dce/body_essential.c:194-273 (`ir_opt_op_is_essential`: an MLA with an lval dest
  is not essential; called from `tcc_ir_opt_useless_function_body`, regalloc.c:1274) and source/ir/codegen.c:5376-5380
  (64-bit MLA lowering only in place, else `tcc_ice`).

## Regression lock
none

## Likely fix
In gens_fusion.c:324 require `accum_vr >= 0` before taking the store-back path, so a constant accumulator keeps the
UMULL/SMULL + ADD + STORE. Optionally make `ir_opt_op_is_essential` treat any instruction with an lval destination as a
memory write.

**Fix complexity:** S
