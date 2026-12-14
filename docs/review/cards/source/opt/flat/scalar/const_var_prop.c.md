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
- report: asm-input-marker-symref-not-rebuilt.md, const-var-prop-mla-accum-lea-judged-dead.md, const-var-prop-neg-vreg-replaces-address-of-temp-slot.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  A 7-line wrapper: returns 0 if the pass is switched off by name, else returns the change count of `tcc_ir_opt_const_var_prop__timed(ir)` (the real pass), optionally timed.

**Needs.**

1. When the pass is disabled (TCC_DISABLE_PASS=const_var_prop) nothing is rewritten and 0 is returned.
2. `r` is always assigned before it is returned, whether or not pass timing is on.
3. The return value is the real pass's change count, unaltered, so the callers' fixpoint loops (pipeline_table.c:81-89, 220-233) see every change.
4. The wrapper must not run the pass without the opt_const_prop flag (the gate is outside, in the pipeline table).
5. The body (`__timed`) rewrites only what is provably constant; that is NOT decided in this function.

**Checked by.**

1. const_var_prop.c:251 (`tcc_ir_opt_pass_disabled` returns early).
2. opt.h:476-484, TCC_PASS_TIMED assigns `res` on both branches (the timed branch was read only as far as line 484).
3. const_var_prop.c:253-254: `r` is returned unchanged.
4. pipeline_table.c:122 (PASS_GATED with FLAG(opt_const_prop)); the callers at pipeline_table.c:84 and 223/230 call it directly, without the flag. NOTHING in the wrapper itself.
5. NOTHING in this function: it lives in `tcc_ir_opt_const_var_prop__timed`, which code.md does not show.

**Tried.**  Verifier (claude-opus-5-5, 2026-12-11): out/k1.c (constants through branches, a loop and a reassigned mask): same, 4 of 4 lines of the wrapper ran. Sonnet ran nothing. Condition 4: the direct callers at pipeline_table.c:84, 223, 230 call the pass without the FLAG(opt_const_prop) gate. I did not check whether those groups are gated by the same flag. Condition 5: I wrote no programs. The three open reports on the `- report:` line are the known failures of the body.

**Open.**  Weak: one program (k1.c, added by the verifier) ran the wrapper. The wrapper is trivial, and the whole body (`__timed`, const_var_prop.c:257 onward) was not reviewed. Whether the direct callers in pipeline_table.c respect FLAG(opt_const_prop) was not checked. The pass timer's end branch (opt.h after line 484) was not read.
