# source/opt/flat/scalar/stack_addr_fold.c

## `tcc_ir_opt_stack_addr_simplify`

- hash: 1c9f788b85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  In a function with no backward JUMP/JUMPIF and no IJUMP, rewrites a STORE/LOAD/ASSIGN dereference of a pointer proven to be a frame address into a direct stack-slot access, folds a SUB of two such addresses into a constant, and returns the number of rewrites.

**Needs.**
1. No back edge makes instruction order differ from execution order.
2. `sav_dest_is_def` (with `irop_dest_defines_vreg`) counts a STORE naming the variable itself as a def; POSTINC
   write-back, asm and writes through a pointer's address are still not seen (the addrtaken/volatile checks cover those).
3. A parameter's entry value counts as a def.
4. The unique def reaches the use.
5. The backward walk never crosses a merge.
6. The def's source is the address itself, not a value loaded from it.
7. The copy that carries the address keeps all its bits (no narrowing ASSIGN or ADD).
8. The new operand keeps the access's width, signedness, complex, long double and volatility/alignment marks.
9. The rewritten `is_lval` operand is a dereference of the vreg, not a read or write of the variable itself.
10. A STRUCT-typed rewrite encodes the offset where STRUCT STACKOFF readers look (`u.s.aux_data`) and keeps the struct type.
11. A dest with `is_lval` found by the walk is not taken as a def of the pointer.
12. SUB fold: both operands are values, in the same offset space, and the difference fits 32 bits.

**Checked by.**
1. 280 (36-45) for JUMP, JUMPIF, IJUMP; NOTHING for SWITCH_TABLE or asm goto targets.
2. `sav_dest_is_def` counts a STORE naming the variable as a def (fixed, was `sav_is_def_op` excluding every STORE,
   docs/bugs/cmp-stack-addr-fold-ignores-store-redefinition.md; 1067_cmp_stack_addr_fold_store_redef.c). POSTINC
   write-back, asm and writes through a pointer's address are not defs; 242 and 252 reject lvalue sources, which only covers reads that are still marked as memory reads.
3. 120.
4. NOTHING at 195 (`only != at_idx`, not `only < at_idx`); relies on an unreached use being uninitialized, which also depends on 2.
5. 214, 233; the flags are rebuilt for jumps, switch tables and asm in `regalloc_phi.c` (940-958).
6. 202, 242, 252.
7. NOTHING (238-244, 198-207 do not look at the dest's width).
8. 300-304, 321-325.
9. 294-295, 315-316 exclude only a non-llocal local STACKOFF.
10. NOTHING. 300 and 321 use `irop_make_stackoff`, which writes `u.imm32`; `irop_get_stack_offset` and `irop_get_imm64_ex` read `u.s.aux_data` for STRUCT.
11. 120-121 for the unique-def path; NOTHING in the walk (224-228).
12. 340, 343, 349.

**Tried.**  All "same"; none of these is a guard.
- 1: out/d.c switch with fallthrough that redefines the pointer (asm goto not tried).
- 2: out/a.c, f.c, g.c, i.c: `*pp = &b`, `set(&p, &b)`, memcpy over the pointer, asm output; also a.c, e.c, f.c, i.c with `ptr_local_fwd` disabled.
- 4: out/a.c `f2`, f.c `n1`: write through `pp`, use, then the only visible def; h.c `r3`: def on one path only.
- 7: out/c.c `h1`, `h2`: address truncated to 16/8 bits, then subtracted.
- 9: no program isolates it; the same programs as 2.
- 10: out/b.c `g1`: struct assignment through pointers; no STRUCT operand was seen to reach the rewrite.
- 11: no program.

**Open.**
- Weak: the ASSIGN/LOAD rewrite (321-327) ran in none of the 9 program files, the STORE rewrite (300-306) only in out/b.c, and the SUB fold (351-355) only in out/c.c. Presumably earlier passes resolve these addresses first.
- Condition 2 was the doubtful one and is fixed for the STORE-naming-the-variable shape (sav_dest_is_def, 2026-12-18);
  a STORE through a pointer's address or asm is still not a def the walk sees.
- Condition 10 is wrong by reading the code if a STRUCT operand ever gets here; not shown reachable.
- Not reviewed: nothing in 274-362.

## `tcc_ir_opt_cmp_stack_addr_fold`

- hash: df8a922259
- status: draft
- report: cmp-stack-addr-fold-ignores-address-taken-var.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  When both CMP operands resolve to the same stack offset, rewrites the following JUMPIF or SELECT as if the
operands were equal and NOPs the CMP; returns the number of folds.

**Needs.**
1. Each resolved value comes from the def that reaches the CMP, counting every instruction that defines the vreg.
2. The vreg is not changed through its address (call, asm, pointer store).
3. No hidden or merging entry between the def and the CMP.
4. An operand that dereferences a vreg is not taken for the vreg's value.
5. No def or copy on the chain narrows the value.
6. Equal offsets mean equal addresses (local and parameter offset spaces do not collide).
7. The condition evaluated for equal operands is right.
8. The CMP's flags have no reader other than the instruction at i+1.
9. The JUMPIF/SELECT at i+1 is not entered from elsewhere.

**Checked by.**
1. 120-123, 195, 224: was wrong for STORE (`sav_dest_is_def` now counts a STORE naming the variable as a def;
   fixed, docs/bugs/cmp-stack-addr-fold-ignores-store-redefinition.md, tests/ir_tests/1067_cmp_stack_addr_fold_store_redef.c).
2. NOTHING (see report).
3. 373 (computed goto), 214, 233. The single-def path (193-210) skips 214/233 and relies on one def; the comment's
   "backward control flow is refused" (190) has no line.
4. 242, 252 for ASSIGN/ADD sources only; NOTHING for the CMP operand itself (175, 195-208).
5. NOTHING (the resolver never looks at btype).
6. NOTHING (`is_param` is recorded at 171/206/265 but not compared at 392).
7. 399/422 `evaluate_compare_condition`, 400/423.
8. NOTHING.
9. NOTHING.

**Tried.**
- 4: out/j.c, out/l.c: `*p == x` after a call; never resolved (same, rewrite lines not run).
- 5: out/a.c, out/h.c `f`: (unsigned char)/(unsigned short) of an address became UBFX, which is not followed (same).
- 6: out/o.c: by-value struct parameter against a local; not resolved (same, rewrite lines not run).
- 8, 9: out/h.c `g`, `k`: several relational compares of equal addresses (same); no IR with two readers was produced.
- 3: out/g.c (if, loop), out/n.c (asm goto, switch): not resolved (same, rewrite lines not run).

**Open.**  Conditions 3-6, 8, 9 are attacked weakly or not at all: most "same" programs never passed line 389.
The SELECT path (418-432) was not seen to run in any program: it is unreviewed by test. The resolver's other callers in the file were
not reviewed.

## `ir_has_backward_control_flow`

- hash: 3fa93c07d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the function has a JUMP/JUMPIF whose target index is <= its own index, or any IJUMP; else 0. tcc_ir_opt_stack_addr_simplify bails on 1.

**Needs.**  1. every loop back edge is a JUMP/JUMPIF with a dest-imm target or an IJUMP (SWITCH_TABLE, asm goto, setjmp re-entry are not looked at).
2. a 'no' only has to mean what the caller assumes: no loop-carried value.

**Checked by.**  1. NOTHING for SWITCH_TABLE/asm goto, but a switch table case reaching backwards needs a JUMP to a lower label which this sees; asm goto lowers to jumps (not verified).
2. stack_addr_fold.c:280 is the only user; the unique-def shortcut (line 183-211) only needs 'def reaches use or uninit', which holds with loops too. tcc_ir_opt_cmp_stack_addr_fold does not call it at all (only IR_FN_IJUMP check, line 373).

**Tried.**  t1.c (post-increment pointer in loops compared to base), t2.c (merge and unique-def shortcuts): same, no miscompile.

**Open.**  Did not check whether asm goto targets are marked is_jump_target; the predicate is conservative-only so a miss shows up only if some later rule relied on forward-only flow, which the code does not.

## `ir_resolve_stack_addr_value`

- hash: bb7a65eeca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper of the _ex resolver: returns 1 and the frame offset when op provably equals a constant stack address.

**Needs.**  1. all conditions of ir_resolve_stack_addr_value_ex (value, not memory, same on every path, not changed in between).
2. is_param of the result is dropped: two addresses with equal offsets but different is_param compare equal.

**Checked by.**  1. stack_addr_fold.c: ir_resolve_stack_addr_value_ex lines 164-272.
2. NOTHING (cmp_stack_addr_fold compares off1 != off2 only, lines 388-393).

**Tried.**  t2.c g(): two vregs with distinct targets, not folded. A param-vs-local equal offset needs a param whose offset equals a local offset: not constructed (param offsets live in a separate space; hit not tried).

**Open.**  Whether is_param offsets and local offsets can coincide in the cmp fold was not tested; I did not spend a program on it.

## `sav_dest_is_def`

- hash: c054973a89
- status: draft
- report: none
- by: Qwen4 35B-A3B Q8_0 (Strata 0.2.31), 2026-12-18
- kind: fact

**Says.**  Predicate: does q's destination (re)define its vreg?  Every op with a dest does, except FUNCPARAMVAL and the store forms whose dest is the address written through (a pointer dereference, or the base STORE_INDEXED/STORE_POSTINC carries).  A STORE naming the variable itself (`V <-- x [STORE]`, dest a STACKOFF lvalue over the VAR/PARAM vreg) is a def of V: it replaced `sav_is_def_op`, which excluded every STORE and let `p == x` fold from an earlier `p = x` after a STORE redefined p (docs/bugs/cmp-stack-addr-fold-ignores-store-redefinition.md).

**Needs.**  1. `irop_dest_defines_vreg` classifies the STORE dest correctly: a VREG lvalue is a write through the pointer it holds (a use), a STACKOFF lvalue over a VAR/PARAM is the variable itself (a def), is_llocal is a write through.
2. STORE_INDEXED/STORE_POSTINC dests carry the base they store through, never a def here.

**Checked by.**  1. tccir_operand.h `irop_dest_defines_vreg` and its doc comment; tests/ir_tests/1067_cmp_stack_addr_fold_store_redef.c (`*pp = q` then `p == x`).
2. frame_ptr.c `fp_defines` carries the same exclusion for the same reason.

**Tried.**  1067_cmp_stack_addr_fold_store_redef.c: redefinition through a double pointer, plus the still-correct shapes (no redefinition, write through p, direct reassignment).

**Open.**  POSTINC writeback of the pointer itself (if the op exists when the pass runs) still not counted as a def of it; LOAD_POSTINC likewise.

## `sav_build_def_map`

- hash: 68ac7ea28f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds per-vreg 'has any def' and 'sole def index' tables (-2 = more than one, or lval write, or param).

**Needs.**  1. every def of a vreg is counted (dest has_dest ops via `sav_dest_is_def`: a STORE naming the variable counts, stores through a pointer and funcparamval do not, not NOP).
2. maxpos covers every vreg position.
3. PARAM vregs and lval dests make the vreg non-unique.
4. table is rebuilt per pass and freed.

**Checked by.**  1. lines 83-84, 102-103, 120-123.
2. lines 85-91 (first loop over the same set; the second loop skips dvr from tcc_ir_op_get_dest identical to dest_vreg).
3. line 120.
4. callers lines 283/360 and 375/435; early returns at 281 (and 370, 374) precede the build.

**Tried.**  t1.c and t2.c, defs inside branches and loops: same. Second loop skips types outside 1..3 while maxpos uses all vregs: harmless.

**Open.**  Defs not written as a dest (post-increment writeback, inline asm outputs, setjmp) not exercised.

## `sav_free_def_map`

- hash: 37a8a2b65d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees both tables and resets the globals.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none

**Open.**  nothing

## `sav_vreg_unique_def`

- hash: 648a0be2f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the instruction index of vr's only def, or -1 when there are none or several (or vr is a param).

**Needs.**  1. a returned index is truly the only def.
2. out-of-range vreg returns -1.

**Checked by.**  1. map built by sav_build_def_map (lines 120-123).
2. line 143 (pos > maxpos) and 140.

**Tried.**  t2.c: vregs with two defs in different branches: not treated as unique.

**Open.**  nothing beyond sav_build_def_map's open item

## `sav_vreg_has_no_def`

- hash: c2d195cdcf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when vr surely has no def in the function (so the resolver can give up), else 0.

**Needs.**  1. 1 only if no def exists; an unknown/out-of-range vreg is claimed to have none.
2. map unbuilt gives 0 (safe).

**Checked by.**  1. lines 156-158; a vreg above maxpos has no def by construction of maxpos. Type outside 1..3 (e.g. non-VAR/TMP/PARAM types) returns 1 and so is never resolved: safe 'no'.
2. line 152.

**Tried.**  t1/t2 same.

**Open.**  nothing

## `ir_resolve_stack_addr_value_ex`

- hash: 37ac2848f8
- status: draft
- report: cmp-stack-addr-fold-ignores-address-taken-var.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Resolves operand `op` at `at_idx` to a constant stack offset (`out->off`, `out->is_param`) via a direct `STACKOFF`, a single-def `ASSIGN`/`LEA` fast path, or a single-BB backward scan through `ASSIGN`/`ADD`/`SUB`-imm chains, returning 1 on success and 0 otherwise.

**Needs.**
1. `op` when resolved as a value (`tcc_ir_opt_cmp_stack_addr_fold`) is not an `is_lval` dereference, whereas `tcc_ir_opt_stack_addr_simplify` intentionally passes `dest`/`src` with `is_lval == 1` to obtain the slot address.
2. Any `VAR` or `PARAM` tracked by `sav_vreg_unique_def` or the backward scan is not modified by an aliasing store/call/asm (`addrtaken`) or a `STORE` whose destination is the `VAR`/`PARAM` itself, and `only` reaches `at_idx` without backward control flow.
3. Neither `at_idx` nor any skipped instruction in `[j+1, at_idx]` is a control-flow merge point (including `IJUMP` and `asm goto` targets).
4. Callers comparing two resolved addresses compare both `out->off` and `out->is_param`.

**Checked by.**
1. `stack_addr_fold.c:168` checks `!op.is_lval` for direct `STACKOFF`; lines `242` and `252` check `src.is_lval` / `s1.is_lval` inside `ASSIGN`/`ADD`/`SUB`. Entry for `VREG` (`175-210`) does NOT check `op.is_lval` (required by `stack_addr_simplify`); `tcc_ir_opt_cmp_stack_addr_fold` relies on `V0.is_lval` or `LOAD` stopping resolution (`t07_stack_addr2.c`, `t31_cmp_deref_add.c`), except a single-def `TEMP` `ASSIGN`ed a `STACKOFF` and used as `*T` in `CMP` would not be blocked by `op.is_lval`.
2. `sav_dest_is_def` (used by the walk and `sav_build_def_map`) counts a STORE naming the VAR/PARAM as a def, so the
   walk gives up on it (fixed, docs/bugs/cmp-stack-addr-fold-ignores-store-redefinition.md); `addrtaken` is still
   the open report `cmp-stack-addr-fold-ignores-address-taken-var.md` (and `sav_build_def_map` rejects `PARAM` from `sav_def_only`).
3. `stack_addr_fold.c:214-216, 233-234` check `is_jump_target`; `tcc_ir_opt_stack_addr_simplify:280` checks `ir_has_backward_control_flow` (excluding `IJUMP` and backward jumps, though not `asm goto` targets); `tcc_ir_opt_cmp_stack_addr_fold:373` checks `IR_FN_IJUMP`.
4. `tcc_ir_opt_stack_addr_simplify:343` checks `a1.is_param == a2.is_param`; `ir_resolve_stack_addr_value:52-58` (for `cmp_stack_addr_fold`) drops `is_param` (though `&P` is `LEA` of `PARAM`, not `STACKOFF`, until stack layout, and `STACKOFF` locals have negative offsets while `is_param` offsets are non-negative).

**Tried.**
- `out/t07_stack_addr2.c`, `out/t28_stack_is_param.c` (`same`, 38/61 lines including `ADD`/`SUB` `252-253`), `out/t31_cmp_deref_add.c` (`same`).

**Open.**
- Whether a `TEMP` defined once by `ASSIGN T <-- Addr[StackLoc]` can reach `CMP *T, Addr[StackLoc]` without `stack_addr_simplify` rewriting `*T` first is not observed in `t07`/`t31`.
