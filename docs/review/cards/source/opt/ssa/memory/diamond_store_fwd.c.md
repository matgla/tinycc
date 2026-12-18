# source/opt/ssa/memory/diamond_store_fwd.c

## `dsf_is_candidate_store`

- hash: f154c79252
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for STORE and STORE_INDEXED, else 0.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  nothing: trivial

**Open.**  nothing

## `dsf_effect_barrier`

- hash: ae7c20d9c8
- status: draft
- report: diamond-store-fwd-index-vreg-redefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if op (other than candidate stores and JUMP/JUMPIF) writes memory, branches indirectly, calls, or has asm/VLA/nonlocal/trap hazards, so scans must stop.

**Needs.**  1. every op that may write memory or change control flow between store and load is a barrier
2. ordinary ALU ops redefining a vreg the address uses are not barriers, so callers must cover vreg redefinition

**Checked by.**  1: line 38 mask of IR_HZ_FROM_OP minus read/flags/hint/call-param/call-seq
2: NOTHING at the callers (cause of the report)

**Tried.**  p3.c f_idx shows plain ADD is not a barrier and the load is forwarded wrongly.

**Open.**  Instruction-level hazards (IR_HZ_DEST_LVAL: non-STORE ops writing through a dest lval) are not in ir_op_props; not tried.

## `dsf_find_def`

- hash: 8b53bbf05b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Nearest def of vr before an index, skipping stores whose dest slot holds the base pointer.

**Needs.**  1. result is the linearly nearest real def
2. a store's dest-slot vreg is not a def

**Checked by.**  1: tcc_ir_find_defining_instruction (vreg_def_use.c:173 walk)
2: line 49

**Tried.**  p1.c/p3.c ran lines 48-51 without difference.

**Open.**  Nearest def in linear order is not a path property; callers add the single-def check.

## `dsf_vreg_single_real_def`

- hash: fd524e6aab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if exactly one non-store instruction defines vr in the function.

**Needs.**  1. all defs counted, NOPs and stores skipped
2. has_dest ops only

**Checked by.**  1,2: lines 57-66

**Tried.**  p4.c (added by the verifier): f_base_arms / f_base_arms2 compute the base in each arm, so dsf_expr_equal calls it (10 of 11 lines ran, not: 64): same at every level.

**Open.**  Ops with a dest vreg that is also read (POSTINC pointer update) rely on tcc_ir_op_dest_vreg; not examined.

## `dsf_match_scaled_index`

- hash: ca22f29f7b
- status: draft
- report: diamond-store-fwd-index-vreg-redefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Recognizes an address-add operand as vreg = idx << 1..3 and returns idx vreg and shift.

**Needs.**  1. SHL def of side is the one live at the ADD
2. idx vreg still has that value at the store/load
3. shift is an immediate 1..3

**Checked by.**  1: dsf_find_def at addr_def, lines 159-164
2: NOTHING (idx vreg number later compared with no def-between test)
3: lines 165-169

**Tried.**  p4.c (added by the verifier) reaches the plain-STORE path (15 of 21 lines ran; the SHL match itself, lines 164-172, never succeeded: every program's address was folded to STORE_INDEXED or not a SHL), same at every level. Condition 2 is the same defect class as the report.

**Open.**  A successful SHL match (lines 164-172) not reached by any program.

## `dsf_index_same`

- hash: a11c410995
- status: draft
- report: diamond-store-fwd-index-vreg-redefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Two decomposed addresses have the same index kind, shift, and immediate or index vreg number.

**Needs.**  1. same index kind and shift
2. same imm value or same index vreg
3. an index vreg has the same value at both stores and at the later load

**Checked by.**  1,2: lines 242-245
3: NOTHING (vreg number only; the load side is dsf_load_matches_addr:302)

**Tried.**  p3.c f_idx: both arms `p[k]=5; k++`, load `p[k]` -> hit, see report. f_idx2 (k+=2 then k-=2) correct.

**Open.**  index redefined in only one arm before its store is not tried.

## `dsf_find_branch_store`

- hash: 8559ca2b1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Scans [from,limit) of an arm for its last store of a constant and the closing JUMP; -1 on a non-constant store, JUMPIF or barrier.

**Needs.**  1. the arm is straight-line
2. the last store is the one a later load sees
3. value is a constant
4. merge target is the JUMP's target

**Checked by.**  1: lines 271-272
2: store_idx updated at 263 (last store wins; address compared by the caller)
3: line 260
4: line 267

**Tried.**  p1.c ran 17 of 21 lines; no difference.

**Open.**  Earlier arm store aliasing the load address but not last: argued safe (the last store to the same address wins), not run.

## `dsf_cond_chain_end`

- hash: 607ab87f6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the last JUMPIF in a run of CMP/JUMPIF pairs sharing the else target.

**Needs.**  1. only CMP/NOP between chain JUMPIFs
2. all share else_target

**Checked by.**  1: lines 285-286
2: lines 287-288

**Tried.**  p1.c ran 8 of 12 lines (single condition only).

**Open.**  && chains not run.

## `dsf_load_matches_addr`

- hash: 64e5ca0138
- status: draft
- report: diamond-store-fwd-index-vreg-redefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if LOAD_INDEXED q reads the address and size of the stored element.

**Needs.**  1. same index (imm or vreg) and scale
2. same access size
3. base structurally equal
4. index vreg unchanged since the store
5. base not an lval

**Checked by.**  1: lines 297-308
2: lines 309-312
3: 313-316
4: NOTHING for the vreg index (line 302 compares the vreg number only)
5: 314

**Tried.**  p3.c f_idx (k++ in both arms) -> wrong code at O1/O2/Os, see report. f_base (p+=1) correct via dsf_expr_equal.

**Open.**  Immediate-index path (298-300) never ran.

## `dsf_find_merge_load`

- hash: 39a51f3e8a
- status: draft
- report: diamond-store-fwd-index-vreg-redefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  First matching LOAD_INDEXED at or after merge before any jump, store or barrier, else -1.

**Needs.**  1. nothing writes memory or redefines the address between merge and load
2. both arms reach it

**Checked by.**  1: memory: lines 327-329; vreg redefinition: NOTHING (see report)
2: dsf_foreign_edge_into

**Tried.**  p1.c 10/10 lines; p3.c f_idx.

**Open.**  nothing more

## `dsf_foreign_edge_into`

- hash: d8626cdc85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if any IJUMP, switch-table entry, or jump other than the diamond's own enters (then_start, load_idx].

**Needs.**  1. every entry into the range is known
2. switch tables and computed goto are counted

**Checked by.**  1: loop 339-363
2: lines 341-353

**Tried.**  Ran only through line 341 (no switch/goto programs written).

**Open.**  asm goto and setjmp entries not examined; switch table code never ran.

## `dsf_fold_value`

- hash: e6cdfc7750
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Truncates/extends constant c to the load's byte/half width and signedness.

**Needs.**  1. narrow loads extend by their own signedness
2. 32/64 bit and float pass through

**Checked by.**  1: lines 371,373
2: line 375

**Tried.**  p1.c narrow cases never reached it (load size mismatch rejects them); default path ran.

**Open.**  Lines 370-373 never ran.

## `dsf_make_const`

- hash: a9e786e3d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds an immediate operand of the given btype from value: f32 bits, f64 pool, imm32 or i64 pool.

**Needs.**  1. btype and tag agree
2. 32-bit unsigned values above INT_MAX keep their bits

**Checked by.**  1: lines 381-387
2: line 385 puts a u32 > INT_MAX in the i64 pool with btype INT32

**Tried.**  p1.c f_u32 (0xFFFFFFFF both arms) ran 385-386 without difference.

**Open.**  f64 and i64 branches (384, 387) never ran.

## `dsf_rewrite_load_to_assign`

- hash: 7219f073d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Turns the load at load_idx into ASSIGN dest <- src, clearing slots 2-3.

**Needs.**  1. dest preserved
2. operand slots 0..3 exist for the load
3. src fits the dest type

**Checked by.**  1: lines 393-395
2: LOAD_INDEXED has 4 slots (scale at +3)
3: callers dsf_make_const / dsf_fold_value

**Tried.**  p1.c ran all 9 lines; no difference.

**Open.**  nothing

## `dsf_decompose_store_addr`

- hash: 66fb815ae2
- status: draft
- report: diamond-store-fwd-index-vreg-redefined.md, dsf-indexed-store-width-from-pointer.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Describes a candidate store as base + (index << shift) + access width, for a STORE_INDEXED or a STORE through an ADD(base, SHL(index,imm)); returns 0 if it has another shape.

**Needs.**
1. The access width (btype) is the width the store writes.
2. The index (vreg or imm) and shift describe the address the store really used.
3. The index vreg still holds the same value at the load (no redefinition after the SHL / store).
4. For STORE, the address vreg's def found is the one that reaches the store (the nearest earlier def in linear order).
5. A STORE with a dest lval has no extra displacement beyond the address vreg.
6. Shift range / immediate scale is valid; operands are not lvals (no deref'd value used as index or base).

**Checked by.**
1. NOTHING for STORE_INDEXED (line 184 reads the pointer's btype; new bug); line 184 is right for STORE.
2. 195-200, 229-236 (shift 1..3 for SHL, 0..3 for indexed).
3. NOTHING (known report diamond-store-fwd-index-vreg-redefined.md; the STORE form with `*q` and k++ after did not break).
4. NOTHING (dsf_find_def takes the nearest def; multiple defs not tried beyond SSA output).
5. 213 (dest.is_lval, address must be an ADD def); no displacement field read.
6. 190, 193, 196, 202, 157, 171.

**Tried.**
- 3: a1/b1/b2 (k++ / k+=2 after the stores with `int *q = p+k`, loops): same for the STORE form; only the STORE_INDEXED form hits (known).
- 4, 5: a3/a4 (s[k].a vs s[k].b, q[0] vs q[1], different shifts, k vs j): same.
- 2: h in a3 (int vs short store at same shifted address): same.

**Open.**  Only 4 and 5 are weakly covered: the pass ran dsf_decompose lines 229-236 in a4 only, 214-224 never hit the matching-success path with a multiply-defined address vreg. Not looked at: the consumers beyond the callers' conditions.

## `dsf_expr_equal`

- hash: 10f4a1ccb9
- status: draft
- report: dsf-expr-equal-ignores-barrel-shift.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Checks whether two base-address operands `a` (at `a_use`) and `b` (at `b_use`) compute structurally equal expressions across single-definition arithmetic chains.

**Needs.**
1. Immediates have equal values; lvalues (`is_lval`) are rejected.
2. Defining instructions are found along dominating control flow (not crossing sibling diamond arms or skipping non-lval `STORE` definitions to `VAR`s/`PARAM`s, and accounting for SSA phis).
3. When `a_def != b_def`, both `qa` and `qb` have equal opcodes, equal side-table barrel shifts (`tcc_ir_barrel_shift_at`), and commutativity is used only when no barrel shift is present.

**Checked by.**
1. `diamond_store_fwd.c:77-82`.
2. `diamond_store_fwd.c:89-96` (`dsf_find_def` and `dsf_vreg_single_real_def`), which walk textually backward across arms, skip `TCCIR_OP_STORE` even when `!dest.is_lval`, and ignore `def_phi_block` (though `dsf_find_branch_store` rejects non-imm stores in arms).
3. `diamond_store_fwd.c:98-132`: checks `qa->op != qb->op`, but NOTHING checks `tcc_ir_barrel_shift_at(ir, qa) == tcc_ir_barrel_shift_at(ir, qb)` or disables `commutative` when shifted (`out/dsf_barrel.c` -> `hit`, reported in `dsf-expr-equal-ignores-barrel-shift.md`).

**Tried.**  `out/dsf_barrel.c` (`hit`, -O1/-O2/-Os print `11`, hosts/`-O0` `0`, `irexec` `ssa:diamond_store_fwd`); `out/dsf_store_def.c` (`same`).

**Open.**  `dsf-expr-equal-ignores-barrel-shift.md`; `dsf_find_def` textual backward scan / `TCCIR_OP_STORE` skip (`dsf_store_def.c` was rejected by `dsf_find_branch_store` because `STORE` of `P2` was not an immediate).

## `ssa_opt_diamond_store_fwd_core`

- hash: aaa7c3bd38
- status: draft
- report: dsf-foreign-edge-ignores-asm-goto.md, diamond-store-fwd-index-vreg-redefined.md, dsf-indexed-store-width-from-pointer.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Finds `if/else` diamonds whose arms both store constants to the same address and folds a matching merge-point `LOAD_INDEXED` to `ASSIGN` when both folded constants agree.

**Needs.**
1. `then` and `else` arms contain only constant stores to the same address with no intervening side effects or foreign control flow.
2. No foreign control-flow edge (`JUMP`, `JUMPIF`, `SWITCH_TABLE`, `IJUMP`, or `asm goto`) enters `(then_start, load_idx]` other than `else_target` and the diamond's own merge jumps.
3. Stored access width matches `load_idx` width (from `src1` on `STORE_INDEXED`, not `dest`).
4. Index and base vregs are not redefined between the stores and `load_idx`.
5. Neither store nor load is volatile, and the forwarded constant is truncated/sign-extended to `ldest`'s type.

**Checked by.**
1. `diamond_store_fwd.c:414-437` (`dsf_cond_chain_end`, `dsf_find_branch_store`).
2. `diamond_store_fwd.c:463-465` (`dsf_foreign_edge_into`), which checks `IJUMP`, `SWITCH_TABLE`, `JUMP`, `JUMPIF`, but NOTHING checks `TCCIR_OP_INLINE_ASM` (`asm goto`) targets (`out/dsf_asm_goto.c` -> `hit`, reported in `dsf-foreign-edge-ignores-asm-goto.md`).
3. `diamond_store_fwd.c:446-451`: `dsf_decompose_store_addr` reads `btype` from `dest` on `STORE_INDEXED` (open report `dsf-indexed-store-width-from-pointer.md`).
4. `diamond_store_fwd.c:449-454`: `dsf_index_same` does not check index redefinition between stores and load (open report `diamond-store-fwd-index-vreg-redefined.md`); `dsf_expr_equal` checks base.
5. `diamond_store_fwd.c:441-443, 460-461, 467-476` (`dsf_fold_value`, `dsf_make_const`).

**Tried.**  `out/dsf_asm_goto.c` (`hit`, -O1/-O2/-Os print `42`, hosts/`-O0` `7`); `out/dsf_barrel.c` (`hit` via `dsf_expr_equal`).

**Open.**  `dsf-foreign-edge-ignores-asm-goto.md` (new), plus open reports `diamond-store-fwd-index-vreg-redefined.md` and `dsf-indexed-store-width-from-pointer.md`.

## `ssa_opt_diamond_store_fwd`

- hash: c54eaadf3b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial pass wrapper: returns 0 if `ssa:diamond_store_fwd` is disabled, otherwise runs `ssa_opt_diamond_store_fwd_core(ctx->ir)` and rebuilds SSA info if changes were made.

**Needs.**  none beyond the types

**Checked by.**  none needed (`diamond_store_fwd.c:490-495`)

**Tried.**  none (trivial)

**Open.**  nothing
