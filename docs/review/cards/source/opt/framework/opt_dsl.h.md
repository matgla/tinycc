# source/opt/framework/opt_dsl.h

## `opt_dsl_set_src1_imm`

- hash: 54515c4c3d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces src1 of quad i with a vreg-less INT32 immediate v of btype bt, via irop_make_imm32 and tcc_ir_set_src1.

**Needs.**  1. The op has a src1 slot (otherwise tcc_ir_set_src1 silently returns).
2. The caller's rewrite is semantically valid for imm v/bt (guard is the caller's).
3. For STORE_INDEXED/POSTINC src1: narrow width kept by tcc_ir_set_src1 (tccir_operand.c:1679).

**Checked by.**  1. tccir_operand.c:1671/1699 (has_srcN, silent no-op). 2. caller (guards in each REWRITE site). 3. tccir_operand.c:1679-1683.

**Tried.**  1 no-op on ops without the slot: wrapper is a faithful forwarder. out/p1.c (verification: constant fold x-x, (a|3)^(a|3), c1&0xf0|c2<<4 via fold.c): 'same', 3 of 3 lines.

**Open.**  Nothing.

## `opt_dsl_set_src2_imm`

- hash: 11eb7c108d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces src2 of quad i with a vreg-less INT32 immediate v of btype bt, via irop_make_imm32 and tcc_ir_set_src2.

**Needs.**  1. The op has a src2 slot (otherwise tcc_ir_set_src2 silently returns).
2. The caller's rewrite is semantically valid for imm v/bt (guard is the caller's).
3. src2 must not carry a barrel-shift annotation (debug tripwire tccir_operand.c:1709 aborts; release builds do not check).

**Checked by.**  1. tccir_operand.c:1671/1699 (has_srcN, silent no-op). 2. caller (guards in each REWRITE site). 3. NOTHING in release; CONFIG_TCC_DEBUG only.

**Tried.**  1 no-op on ops without the slot: wrapper is a faithful forwarder. out/p1.c (verification: unsigned x*8, y/16, x%32 via strength.c sr_mul/sr_udiv/sr_umod): 'same', 3 of 3 lines.

**Open.**  Condition 3 of src2 is left to callers; not probed with a program (no caller produces it that I found in strength.c:63/74, fold.c:269, but barrel-shift interplay not checked).

## `opt_dsl_set_src1_ref`

- hash: 3d8f05efad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Forwards *v by value to tcc_ir_set_src1 for quad i.

**Needs.**  none beyond the types (v non-NULL, valid).

**Checked by.**  none

**Tried.**  out/p1.c (sr_mul) and out/p2.c (narrow_mull_lo): 'same', 3 of 3 lines.

**Open.**  nothing

## `opt_dsl_set_src2_ref`

- hash: 1736efa3a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Forwards *v by value to tcc_ir_set_src2 for quad i.

**Needs.**  none beyond the types (v non-NULL, valid).

**Checked by.**  none

**Tried.**  out/p2.c (verification: the low word of a widening multiply, narrow_mull_lo, narrow.c:319): 'same', 3 of 3 lines.

**Open.**  nothing
