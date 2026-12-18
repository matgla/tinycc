# source/opt/flat/scalar/const_var_prop.c

## `tcc_ir_opt_const_var_prop__timed`

- hash: aaf1208afb
- status: draft
- report: const-var-prop-neg-vreg-replaces-address-of-temp-slot.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Replaces reads of VARs (and frontend temp slots with negative vregs) that have a single constant (immediate or symref) definition by that constant, NOPs the then-useless definition, and refuses when the def does not provably precede all uses.

**Needs.**
1. The VAR is not address-taken or volatile (addrtaken flag correct, including the stale-flag refresh).
2. The VAR has exactly one write, and every write is visible as a dest of an op (no hidden writer: TEMP coalesced arm, asm output, postinc on a src).
3. The single def dominates every use (no entry into the range def..use, no use before def).
4. A use that takes the address of the local (LEA / local operand without lval) is never replaced by the value.
5. Value, btype and signedness of the constant equal what the use reads (width, 64-bit halves, symref lval).
6. Phase 3: the def is NOPed only if no read of the VAR remains (src1, src2, MAC accumulator).
7. Phase 4 (negative vregs): single def, never written through an alias, uses are plain value reads of the whole slot.
8. Variadic calls with stack args, and functions with static-chain features, are left alone.

**Checked by.**
1. 321 (interval addrtaken/volatile); refresh_stale_var_addrtaken 26-226 (has_live_lea, asm "m", embedded stackoff). A MAC accumulator is not counted as a read at 92-128 (not reproduced).
2. 328/404 def_count; comment 406-434; STORE/dest-lval counts as def (299, dest vreg).
3. 435-488 (branched_into bitmap incl. is_jump_target, JUMP/JUMPIF targets, use-before-def).
4. 502 and 544 for phases 1-3; NOTHING in phase 4 (698-747): BUG, see report.
5. 333 (not lval, not local), 338-340, 519-527; the INT64 half-read hazard is guarded only in phase 4 (670-671); phase 1 keeps the 64-bit value for any use.
6. 578-632 (has_use from src1, src2, accumulator).
7. 660-690 def_count only; NOTHING for aliasing or address-of.
8. 271, 37.

**Tried.**
- 3 (switch fallthrough, computed goto, setjmp, `||` chains, loops): no difference (a2, b2, b3, a4); the guard refuses nearly every VAR in a function that has any label, so the fold hardly fires there.
- 1 via MLA accumulator hiding a LEA read (b1.c): no difference, MLA not formed before this pass in those programs.
- 5 narrow/64-bit/double/float/bool constants through calls (c3, e1, p1): no difference.
- symref defs with single and multiple uses (c2): no difference.
- variadic stack args (p2): no difference.

**Open.**
- Phase 4 aliasing: a temp slot with one imm store and a later write through its address (needs a union/complex temp that is written through a pointer); only the address-of replacement is shown.
- MAC accumulator read missed by the var_read/tmp_read walk (92-128) in refresh_stale_var_addrtaken: not constructed.
- Phase 2 src2/neg-vreg lines 693-736 barely covered by non-union programs (negative vregs show up only with GNU union casts, complex, vector, cond temps).
- Weak: the pass only fires inside label-free stretches, so most programs never reach lines 507-535.

## `refresh_stale_var_addrtaken`

- hash: c91e486ec0
- status: draft
- report: const-var-prop-mla-accum-lea-judged-dead.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Clears `addrtaken` on every VAR that has no LEA with a used result, no stack-address operand and no asm
memory operand, and returns the number cleared.

**Needs.**
1. Every read of a LEA's TEMP or VAR destination, in any operand slot, is seen.
2. A store through the destination (non-lval store base) counts as a read.
3. A VAR destination whose own address is taken keeps the LEA live.
4. A destination of any other kind (parameter, none) keeps the LEA live.
5. An address held as a stack-address operand, not made by LEA, keeps the VAR's home.
6. An asm memory operand on the VAR keeps its home.
7. A nested function that reaches locals through the static chain stops the clearing.
8. A non-local goto (all locals marked `addrtaken` with no address taken) stops the clearing.
9. `addrtaken` set for any other non-address reason (setjmp, 64-bit ubsan temporaries) is not needed after clearing.
10. A failed bitset allocation does not make a live LEA look dead.

**Checked by.**
1. NOTHING for operand slot 3 (lines 92-128 visit slots 0-2): the bug in the report. Slots 0-2: lines 99-127.
2. Lines 106-109.
3. Lines 89, 185.
4. Lines 176, 183-188 (`dest_read` stays 1).
5. Lines 155-165.
6. Lines 142-148.
7. Lines 37-38.
8. Lines 37-38, only indirectly: the call of the jumping nested function carries SET_CHAIN.
9. setjmp: regalloc.c sets the flag itself (near line 555). ubsan.c near line 194: NOTHING.
10. Lines 63-65, 133-134, 195-196. Line 71 is unchecked; line 188 treats a NULL `tmp_read` as read, but line 126 then
    records nothing, which is consistent.

**Tried.**
- 1: `mla.c` hit at -O2/-Os; with -fno-mla-fusion no difference. `out/h.c` hit too: its `g` is `mla.c`'s function (same report).
- 8: non-local goto with locals declared before the nested function (a2.c, b2.c): same, line 38 returned.
- 6: asm "m" input on a local, and an "r" pointer input with a memory clobber (e.c): same, attacked, not guarded.
- 3: pointer to pointer selected at run time (d.c): same.
- 9: not run.

**Open.**
- Lines 161-165 (stack-address operands) never ran in any program that reported coverage.
- Which pass builds the MLA was not pinned down: TCC_DISABLE_PASS=gen:mla_fusion did not remove it,
  -fno-mla-fusion did.
- Whether `interval->addrtaken` is cleared for a VAR that a later pass needs in memory was checked only for the
  cases above.

## `tcc_ir_opt_const_var_prop`

- hash: faa13eba5b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Pass entry wrapper that returns 0 if `"const_var_prop"` is disabled and otherwise runs `tcc_ir_opt_const_var_prop__timed(ir)` under `TCC_PASS_TIMED`.

**Needs.**
1. None beyond the types (`ir` non-NULL when not disabled).

**Checked by.**
1. `tcc_ir_opt_const_var_prop:251-254` (trivial pass-gating and timing wrapper; note `const-var-prop-mla-accum-lea-judged-dead.md` and `const-var-prop-neg-vreg-replaces-address-of-temp-slot.md` belong to `const_var_prop__timed` / helpers).

**Tried.**
- Trivial (4/4 lines covered in all runs, e.g. `out/t01_vt_store.c`).

**Open.**
- Nothing.

## `ir_has_variadic_stack_arg_call`

- hash: fbe2ed49ef
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if any `FUNCCALLVAL`/`FUNCCALLVOID` in `ir` targets a direct `FUNC_ELLIPSIS` callee with `argc > 4`, and 0 otherwise.

**Needs.**
1. Every variadic call that passes anonymous arguments on the stack in ARM AAPCS is a direct call (`callee != NULL`) with `callee->type.ref->f.func_type == FUNC_ELLIPSIS`.
2. Every variadic call that passes anonymous arguments on the stack has `argc > 4` (i.e., no 64-bit / double-word aligned arguments push an argument onto the stack while `argc <= 4`).

**Checked by.**
1. NOTHING — `ir_has_variadic_stack_arg_call:237-239` skips indirect calls (`callee == NULL`) through variadic function pointers.
2. NOTHING — `ir_has_variadic_stack_arg_call:241-243` checks only `argc > 4`, ignoring 64-bit arguments (`long long`, `double`) that consume two argument registers (or align to `r2:r3`) so a 3rd/4th argument lands on the stack (`argc <= 4`).

**Tried.**
- `out/t11_variadic.c` (`same`, testing indirect variadic call `fn(x, a, b, c, d, e)` with 6 args and `vsum(x, b, c)` with `long long b` and `argc == 3`; `const_var_prop` did not miscompile these).

**Open.**
- Both gaps are unchecked in the predicate, though `const_var_prop` only triggers the underlying lower-level ABI bug on specific call-region shapes (like varargs seed 31282).
