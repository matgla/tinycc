# source/opt/ssa/scalar/reassoc.c

## `reassoc_combine`

- hash: e70539c4a0
- status: draft
- report: reassoc-wraps-signed-add-constant.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Merges the immediates of `(x inner c1) outer c2` into one opcode and constant, or returns 0 when the pair does not reassociate or a shift sum reaches 32.

**Needs.**  1. Both ops are the same associative op, or an ADD/SUB mix.
2. 32-bit wraparound of the constant matches the operand width (callers must pass 32-bit-wide values only).
3. Shift sum c1+c2 stays in 0..31 (SHL/SHR/SAR); ROR sum is taken mod 32.
4. The SUB result is flipped to ADD/SUB with a nonnegative magnitude (INT_MIN negates through unsigned).
5. Signed ADD/SUB merge does not overflow (open report).

**Checked by.**  1. lines 43-58: op equality tests. 2. lines 44-55 unsigned arithmetic; the width is the callers' job (reassoc_bin does not exclude 64-bit, but 64-bit constants never arrived as IMM32 pairs in my runs). 3. line 65, line 68. 4. lines 46-52. 5. NOTHING here (report reassoc-wraps-signed-add-constant.md).

**Tried.**  a2.c: unsigned/INT_MIN/0x80000000 edge constants for every ADD/SUB pair, MUL, AND/OR/XOR, SHL/SHR/SAR sums of 31 and 32, ROR; 26 of 29 lines ran, same. a1.c/c1.c: 64-bit and narrow-type chains never reach the body (casts separate; 64-bit not combined): same.

**Open.**  Lines 54-55 (SUB,SUB) and 69 (default) not reached by any program; ROR combination only reached through a source rotate idiom that may not produce TCCIR_OP_ROR.

## `reassoc_consts_cancel`

- hash: 69001d62b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the signed sums c1*s1 + c2*s2 of the two ADD/SUB immediates are zero, computed in 64 bits.

**Needs.**  1. Immediates are read at full width (32-bit operands only).
2. Op1 and op2 are each ADD or SUB (else the else-branch treats it as SUB).

**Checked by.**  1. line 81-82 irop_get_imm32 truncates an I64 pool constant to 32 bits; NOTHING here prevents a 64-bit pair, but add_cancel's callers never let one through (f1.c: consts_cancel ran, base_unchanged did not, so it returned 0 or 64-bit constants did not arrive). 2. lines 229-230 in the caller.

**Tried.**  f1.c: (a+0x100000005LL)+(a-5LL) and variants, where truncation would give a false cancel; same. e1.c: all 6 lines ran on 32-bit pairs incl. 0x80000000, same.

**Open.**  Why the 64-bit pair is rejected before base_unchanged was not traced; if 64-bit constants ever arrive as IMM32/I64 the truncation is a false cancel.

## `reassoc_base_unchanged`

- hash: 58364ab0b3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when `base` is guaranteed to hold the same value at the outer operation as at the inner producer (`reassoc_bin`, `reassoc_add_cancel`), allowing the outer op to read `base` directly.

**Needs.**
1. Non-`VREG` bases (immediates, `SYMREF`) are constant.
2. Any `VREG` with `addrtaken` set or marked `is_volatile` is rejected (cannot move read across writes/calls).
3. A `TEMP` base has at most one total definition (`ssa_opt_def_total(vi) <= 1`).
4. A `PARAM` base is never written by any instruction in the function (whether via non-lval `VREG` dest, `STACKOFF`/lval `STORE` dest, or `LOAD_POSTINC`/`ASM_OUTPUT`).
5. `VAR` and any other vreg types are rejected.

**Checked by.**
1. `irop_get_tag(base) != IROP_TAG_VREG` at `reassoc.c:97-98`.
2. `tcc_ir_vreg_flag_addrtaken_get(ir, vr)` at `102-103`. `is_volatile` (`tcc_ir_operand_names_volatile_var`): NOTHING.
3. `ssa_opt_def_total(vi) <= 1` at `105-108`.
4. `PARAM` scan at `109-118` checks `irop_get_tag(d) == IROP_TAG_VREG && !d.is_lval && irop_get_vreg(d) == vr`; `d.is_lval && irop_is_local(d)` (`STORE` to param slot), `IROP_TAG_STACKOFF`, and `LOAD_POSTINC` `src1`: NOTHING.
5. `default: return 0` at `119-120`.

**Tried.**  `out/t07_reassoc_param_store.c`, `out/t15_reassoc_cov.c`, `out/t20_reassoc_clean.c`, `out/t24_fold_bits_cov2.c` (`same`, reaching 17/22 lines in `t24`: `TEMP`, `PARAM` rewritten/unwritten, `addrtaken` param, `volatile int` param, `int64_t` param, cancel `a+7` + `a-7`).

**Open.**  Lines `98, 103, 116, 119-120` (`reassoc_symref_def` handles `SYMREF` before `reassoc_bin`; `VAR` is usually promoted before `reassoc`); whether `STORE` to `PARAM` with `d.is_lval` or `STACKOFF` ever reaches `ssa:reassoc` for a non-addrtaken `PARAM`.

## `reassoc_add_cancel`

- hash: 303a299368
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites `(a+c)+(a-c)` and orderings (two single-use TEMP ADD/SUB-by-constant producers of the same base) to `a+a`.

**Needs.**  1. Both producers are single-def single-use TEMPs, no barrel shift.
2. Same base vreg, non-lval, unchanged at the outer op.
3. Constants cancel exactly.
4. Types agree so a+a equals the original sum.
5. Use counts are updated after the rewrite.

**Checked by.**  1. lines 209-222. 2. lines 233-241. 3. line 240. 4. line 242 (btype only; signedness is irrelevant mod 2^32). 5. lines 245-247.

**Tried.**  e1.c: k1..k8 with unsigned, 0x80000000, base reassigned between, loop carried, branch redefinition, signed: all 21 lines ran, same. f1.c 64-bit: guards stop it.

**Open.**  Narrow bases (char) not exercised: casts are separate ops.

## `reassoc_only_address_uses`

- hash: cae174197a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when `vr` (defined by `T1 = x ± c1`) has at least two uses, all in `skip`'s basic block after `vi->def_instr`, and every use other than `skip` only uses `vr` as a memory-access address (and updates `*last_use` to the max use index).

**Needs.**
1. `vr` is a single-def `TEMP` (`vi != NULL`, `vi->def_instr >= 0`, `vi->def_phi_block < 0`), `vi->use_count >= 2`, and `ctx->cfg` is present.
2. `vi->def_instr` and every use `k` of `vr` (which must all be `SSA_USE_INSTR`, no `SSA_USE_PHI`) lie in the same basic block `blk` as `skip`, with `k >= vi->def_instr` for `k != skip`.
3. For `LOAD_INDEXED`/`STORE_INDEXED`, `vr` appears only as the non-lval base (`ops[store ? 0 : 1]`, not value/dest `ops[store ? 1 : 0]`) and the index `ops[2]` is a non-lval `IMM32`.
4. For all other ops, every slot (`dest`/`src1`/`src2`) naming `vr` dereferences it (`is_lval && !is_local && !is_llocal`), and the op has no 4th operand (`MLA`/`is_mac`/`FMA`/`FMS`/`FNMS`) or implicit pointer update (`LOAD_POSTINC`/`STORE_POSTINC`) naming `vr`.
5. `*last_use` is updated to the largest use index `k != skip` so `reassoc_addr_chain` bounds `x`'s extended live range against `x`'s phi operands.

**Checked by.**
1. `vi`, `use_count < 2`, `def_instr < 0`, `!ctx->cfg` at `reassoc.c:259` (`vi->def_phi_block < 0` is left to caller `PAIR(.link = IR_PAIR_DEF_OF_SRC1)`).
2. `def_instr` block check at `262`; `SSA_USE_INSTR` at `265`; `k < vi->def_instr || instr_to_block[k] != blk` at `271`.
3. `LOAD_INDEXED`/`STORE_INDEXED` check at `276-283` (`!ops[2].is_lval`: NOTHING, though `ops[2]` is index imm).
4. Slot loop at `285-293` checks `o.is_lval && !is_local && !is_llocal`; `MLA`/`tcc_ir_op_is_mac` rejected at `294`. `FMA`/`FMS`/`FNMS` and `LOAD_POSTINC`/`STORE_POSTINC`: NOTHING.
5. `*last_use` update at `273-274`.

**Tried.**  `out/t29_reassoc_preinc.c` and `out/t32_reassoc_addr_edge.c` (`same`, reaching 25/37 lines: loop and straight-line `*++p` chains with phi-defined `x` and multiple address uses).

**Open.**  Lines `277-282, 295` (`LOAD_INDEXED`/`STORE_INDEXED` and `MLA` bailouts did not trigger because indexed fusion did not leave `T1 = x + c1` alongside `T2 = T1 + c2` during `reassoc`).

## `reassoc_addsub_dispatch`

- hash: 6de5276ff9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tries symref_def, then reassoc_bin, then reassoc_addr_chain, returning the first nonzero.

**Needs.**  none beyond the types

**Checked by.**  none: the order only matters for which rewrite fires; each is self-guarded.

**Tried.**  none

**Open.**  nothing

## `ssa_opt_reassoc`

- hash: 14b1b05bbd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the switch-dispatched reassoc rules over all instructions (`OPT_SSA_SWITCH_WALK`).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing
