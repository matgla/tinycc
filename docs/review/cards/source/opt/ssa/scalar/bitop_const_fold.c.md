# source/opt/ssa/scalar/bitop_const_fold.c

## `bitop_classify`

- hash: 471e932629
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a helper name to (op, 64-bit flag); BOP_NONE otherwise.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  Name table checked against chk.c/fp2.c emitters only by eye; t1.c/t2.c exercised all 18 lines.

## `bitop_eval`

- hash: b6bb6e0bfe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes the bit operation of v at 32 or 64 bits into *out; 0 when clz/ctz of 0.

**Needs.**
1. 32-bit ops use only the low 32 bits of v.
2. clz/ctz of 0 are not folded.
3. is64 only for helpers whose argument is 64 bits.
4. bswap only 32-bit (is64 bswap hits default: 0).

**Checked by.**
1. line 66 (uint32_t cast).
2. lines 57,58,68,69.
3. bitop_classify lines 32-44 (flag set per name).
4. line 63/75 default.

**Tried.**  t1.c, t2.c: clz/ctz/popcount/parity/ffs/clrsb/bswap on 32- and 64-bit constants at edge values (0x80000000, 0xFFFFFFFF, -5, 0): all same.

**Open.**  Lines 68-69 and 57-63 mostly folded earlier by the front end, so reached little; math reviewed by hand.

## `tcc_ir_bitop_const_eval`

- hash: 81809cbc12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Unit-test entry point: classifies `name` via `bitop_classify` and evaluates `val` via `bitop_eval`, returning `1` (`*out` set) when foldable or `0` otherwise.

**Needs.**  none beyond the types (`out != NULL` when `bitop_classify(name).kind != BOP_NONE`; `name == NULL` is handled safely by `bitop_classify`).

**Checked by.**  `source/opt/ssa/scalar/bitop_const_fold.c:83-89` (`bitop_classify` checks `if (name)` and returns `BOP_NONE` on mismatch; `bitop_eval` enforces `clz`/`ctz` of `0` guards and `op.is64` width).

**Tried.**  Unit-test-only helper (not called by compiler `source/`); exercised directly by `tests/unit/arm/armv8m/test_ssa_opt_bitop_const_fold.c` (`test_bcf_popcount_parity`, `test_bcf_clz_ctz_ffs`, `test_bcf_clrsb`, `test_bcf_bswap`, `test_bcf_no_fold`), while `bitop_classify`/`bitop_eval` run end-to-end via `bitop_call_fold` in IR tests.

**Open.**  Nothing.

## `bitop_call_fold`

- hash: c3e270c470
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the folded result when the callee is a known library bit helper with an immediate first argument.

**Needs.**
1. callee is the library helper, not a user function of the same name.
2. argument 0 is a plain immediate (not an lval/sym).
3. 64-bit immediate widened correctly (IMM32 sign-extended).
4. call has exactly one argument.

**Checked by.**
1. purity.c: ir_opt_helper_table_name via ir_opt_sym_is_library_helper.
2. line 106 tag check (IMM32/I64 only; irop tags separate lval flag, not tested here).
3. tccir_operand.c: irop_get_imm64_ex line 1866; result only matters for 32-bit op or sign-consistent 64-bit.
4. NOTHING (helper signatures fix arity).

**Tried.**  t1.c, t2.c with unsigned 64-bit constants 0x80000000ULL, 0xFFFFFFFFULL, 0x100000000ULL, negative values: same at all levels.

**Open.**  IMM32 with is_lval was not tried; the operand is a FUNCPARAMVAL src1 so likely a value.

## `bitop_fold`

- hash: 5069465e5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites a foldable FUNCCALLVAL into ASSIGN of an int immediate, nopping the params.

**Needs.**
1. guard bitop_call_fold true.
2. result type is int and the call's dest is int.
3. params and call-id src2 are cleared consistently.

**Checked by.**
1. line 116.
2. line 120 VT_INT; all handled helpers return int.
3. lines 118-119.

**Tried.**  t1.c/t2.c: 8 of 8 lines ran, outputs identical at every level.

**Open.**  Setjmp class from past reports does not apply: pure constant fold.

## `tcc_ir_ssa_opt_bitop_const_fold`

- hash: dfa2326c86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the generators and rebuilds use-def chains when anything changed.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing
