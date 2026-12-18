# source/opt/analysis/du_chains.c

## `ir_opt_du_idx`

- hash: d267a26496
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps a vreg to its slot in the du arrays (VAR | TEMP | PARAM layout), or -1.

**Needs.**  1. negative / non-VAR-TEMP-PARAM vreg gives -1
2. in TMP_ONLY mode VAR and PARAM give -1 (no slots)
3. the index is below du->total

**Checked by.**  1. line 18, 38-39. 2. lines 26, 34. 3. line 41 (pos is not checked against max_var/max_tmp alone, only the total: a TEMP with pos>=max_tmp aliases a PARAM slot, but du sizes come from next_temporary_variable, so every live vreg fits).

**Tried.**  p1.c (params, address-taken locals) gave no difference.

**Open.**  Whether a vreg position can exceed its class limit (aliasing into the next class) was not checked.

## `ir_opt_du_build`

- hash: 09da5f35e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds def/use/def_cnt tables in FULL mode.

**Needs.**  none beyond the types

**Checked by.**  trivial: forwards to ir_opt_du_build_mode.

**Tried.**  p1.c and p2.c ran it (3 of 3 lines), same.

**Open.**  nothing

## `ir_opt_build_def_count`

- hash: ab9ec69c84
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a per-vreg saturating def count (0..2) table indexed [type*stride+pos]; a param with one def is bumped to 2 for its implicit entry def.

**Needs.**  1. stride covers every position that is looked up
2. every instruction that redefines a vreg is counted (and counting extra is the safe direction)
3. a param never reads as single def

**Checked by.**  1. NOTHING in this function: stride is the max DEST position, so DC_IS_SINGLE_DEF (opt_du.h:55, no pos<stride test, unlike cmp_expr_fold.c: cef_single_def_reaches) can read another type's row or past the 16*stride buffer for a source-only vreg. Callers then require a defining instruction (find_defining_instruction>=0), which implies the vreg is a dest, so I found no reachable case. 2. lines 156-168 (STORE dests are counted as defs too: conservative). 3. lines 176-181.

**Tried.**  p1.c (params written through a pointer, address-taken local) no difference; the stride overrun was reasoned only, no program.

**Open.**  DC_IS_SINGLE_DEF callers that do not require a def (cmp_expr_fold.c:153 reads xor_vr first; add_reassoc.c:165 inner_vr may be a never-defined vreg) were not driven with pos>=stride. Writes of a vreg's home slot or through its address are not defs in either table.

## `ir_opt_du_def`

- hash: b067f89d72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the recorded (last) defining instruction index of vreg if it is before before_idx, else -1.

**Needs.**  1. the recorded def is the only def (callers check single def)
2. -1 for unknown vregs

**Checked by.**  1. callers: assign_fuse.c via ir_opt_du_is_single_def. 2. lines 190-191, 193.

**Tried.**  p1.c ran it, no difference.

**Open.**  def[] is the LAST def, not the first; correct only with the single-def check.

## `ir_opt_du_uses`

- hash: 382408bb44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the saturating (0..2) use count of vreg, 0 if unknown.

**Needs.**  1. all reads counted incl. 4th MAC operand and lval-dest stores (build_mode lines 87-126)

**Checked by.**  1. du_chains.c: ir_opt_du_build_mode 87-126.

**Tried.**  p1.c no difference.

**Open.**  uses that bypass operand slots (call args, asm operands, jump tables) not checked.

## `ir_opt_du_def_count`

- hash: 105919f381
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns saturating def count of vreg, 0 if unknown.

**Needs.**  none beyond the types

**Checked by.**  trivial: lookup.

**Tried.**  p2.c (verifier-added: 64-bit pack, shift+add, byte OR chain, reloads, copy assign): ran through ir_opt_du_is_single_def, same.

**Open.**  nothing

## `ir_opt_du_is_single_def`

- hash: c89ce0cf68
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the def count is exactly 1.

**Needs.**  none beyond the types

**Checked by.**  trivial: wrapper; a miscount in build_mode (e.g. the open ternary report) is what makes it wrong, not this line.

**Tried.**  p2.c (verifier-added; the pack64/barrel_shift/shl32_or_chain/assign_fuse/load_cse callers): ran, same.

**Open.**  nothing

## `ir_opt_du_build_mode`

- hash: 4e4d2ae6a5
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated from Sonnet 5.5)
- kind: fact

**Says.**  Builds, for every TEMP (and in FULL mode every VAR and PARAM) vreg, the index of its last defining instruction, a saturating use count (0..2) and a saturating def count (0..2), from one scan of the non-NOP instructions. Supports plain `TCCIR_OP_STORE` with `!dest.is_lval` (e.g. non-lval TEMP dest) as a definition while keeping lvalue `STORE`, `STORE_INDEXED`, `STORE_POSTINC`, and other lval-dest ops as address uses.

**Needs.**
1. The arrays are sized for every vreg position that can occur, and an out-of-range position gives -1, never another vreg's slot.
2. Every read of a vreg counts as a use: dest of STORE-family and of lval-dest ops, src1, src2, the MLA-family accumulator.
3. Every write of a vreg counts as a def (def_cnt, def index): ops with a dest that is not an address use, and the pointer that STORE_POSTINC/LOAD_POSTINC advance.
4. A parameter has an implicit entry def: one explicit def must give def_cnt 2.
5. Stores through a vreg (STORE, lval dest) are a use of the pointer, not a def of it.
6. The def index is the last def in instruction order (the caller must not read it as dominating when def_cnt > 1).
7. The ops that read a vreg through an operand slot other than dest/src1/src2/accum are counted (SELECT and the indexed scale slot are immediates).
8. The scan does not read a stale layout: du is rebuilt after any instruction or vreg change.

**Checked by.**
1. NOTHING for the lower bound of a VAR/TEMP position (only `idx < du->total`, du_chains.c:41 in ir_opt_du_idx: a VAR position >= max_var or a TEMP position >= max_tmp lands in the next range instead of -1 in FULL mode); TMP_ONLY: line 26-27, 34-35 and total = max_tmp reject it.
2. lines 87-89 (dest), 108-113 (src1), 114-119 (src2), 121-126 (accum, the MLA path was never reached by my programs: lines 123-125 "not run").
3. lines 100-105 for dest; NOTHING for POSTINC pointer advance (irop_config has IR_HZ_UPDATES_SRC but the scan ignores it; these ops are created by the ARM post-RA pass, so no du consumer sees them as far as I looked).
4. lines 131-136 (hit by a2.c).
5. lines 87-89, 95-99.
6. line 102 (`def[idx] = i`, last wins); users must check def_cnt (ir_opt_du_is_single_def), not read here.
7. lines 87-126 plus the op table in op_props.c (SLOT3 is an immediate for SELECT/indexed ops).
8. ctx.c: tcc_ir_opt_ctx_require_du_mode (generation compare); direct callers (assign_fuse.c, pack64.c, lea_fold.c, load_cse.c, global_addr_hoist.c) build once and mutate afterwards: not examined.

**Tried.**
- a1.c, a3.c, a4.c: params and locals whose address is taken and written through a pointer between a read and a later read: same.
- a2.c: param assigned once, in a branch, in a loop (line 135 ran): same.
- b1.c: MLA/accumulate at all levels, 64-bit multiply-accumulate: same (all 54 lines ran).
- b2.c: inline asm "+r", "=r", "memory" clobber with a store through the address (stated output): same.
- c1.c: shifted-index folds with a param modified through its address between def and use: same.

**Open.**  Weak: the code is simple and ran in full (54 of 54 lines on b1.c), but the programs only show that no consumer broke on them. Not looked at: whether any FULL-mode consumer allocates a new TEMP after building du and then queries it (position == max_tmp would alias the first PARAM slot, condition 1); the POSTINC pointer def (condition 3) and whether any consumer ever sees POSTINC before RA; consumers' use of def_cnt for VAR/PARAM whose address escapes (a STORE through the home slot is not a def here).
