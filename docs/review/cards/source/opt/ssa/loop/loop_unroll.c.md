# source/opt/ssa/loop/loop_unroll.c

## `canonicalize_zig_counter`

- hash: e34aac4774
- status: draft
- report: zig-counter-init-clobbered-through-pointer.md, zig-counter-header-copy-loses-pointer-write.md, zig-counter-step-skipped-on-exit-path.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Rewrites a loop whose counter the Zig C backend spells with two locals (`B = init` before the loop, `A = B` at
the header, `B = A` at the latch) into `A = init; loop: if (!(A < n)) ...; A += step`, with the exit test first in the
loop; returns 1 when it rewrote, 0 otherwise.

**Needs.**

1. The first real instruction of the loop is a copy `A <- B` between two distinct plain 32-bit VARs, and it reads B's own
   value.
2. Every instruction between that copy and the CMP computes a value equal to A: a copy of A or of such a copy, or an AND
   with all ones.
3. The CMP reads one of those values and compares it with an immediate.
4. The next real instruction after the CMP is a JUMPIF whose target lies outside the loop.
5. The loop's last three real instructions are `A <- A + #step`, `B <- A`, `JUMP`.
6. B is initialised with an immediate by an ASSIGN in the same straight line as the header (no JUMP, JUMPIF or jump
   target between the init and the loop).
7. A is neither defined nor read between that init and the loop.
8. No instruction of the function but the init, the header copy and the latch copy names B.
9. Neither A nor any value copied from it is read after the loop.
10. Inside the loop A is defined only by the header copy and the increment.
11. No jump enters the loop behind the header copy, and no jump lands between the header copy and the exit test.
12. The value steps may be moved behind the exit test: nothing reads them on the exit path or after the loop, and they
    have no other effect there.
13. A step spelled `V <- A [STORE]` writes a variable, so that turning it into an ASSIGN changes nothing.

**Checked by.**

1. 146, with `is_var_copy` (49-62).
2. 158-168, with `cz_value_step` (79-118).
3. 171-177.
4. 179-182.
5. 185-198.
6. 201-218.
7. 222-227 for instructions that name A; a store through a pointer to A's slot is not seen: report
   zig-counter-init-clobbered-through-pointer.md.
8. 236-237.
9. 240-242 for instructions that name the vreg; a read through a pointer to its slot is not seen: report
   zig-counter-step-skipped-on-exit-path.md.
10. 243-245 for instructions whose dest vreg is A; a store through a pointer is not seen: report
    zig-counter-header-copy-loses-pointer-write.md.
11. 250-260, for JUMP and JUMPIF only.
12. NOTHING.
13. NOTHING.

**Tried.**

- 12: `a9v.c`, `a9w.c`, `a12.c` (a step into a local, or into an inlined function's copy, read through a pointer after the
  loop) - tcc keeps such a local in a register and does not write its home slot, so the read after the loop is not a
  discriminator. `a13.c` and `a13c.c` (a step that writes a parameter's slot) break it: report. `a13b.c` reads the same
  parameter directly and the pass refuses (57 of 112 lines ran): line 240 is the guard for named readers.
- 13: in `a13.c` and `a13c.c` the step is a `STORE` to a PARAM's slot and is turned into an ASSIGN; the wrong values 9
  and 6 are the last body value, so the ASSIGN did reach the slot and the loss comes from the reordering, not from the
  conversion. No C program I wrote makes a step whose dest is not a variable's slot.
- 11: `a4.c` and `a4b.c` (`goto *p` to a label inside the loop, from inside and from before it): the loop is not a
  candidate at all (0 of 112 lines ran), so the hole cannot be reached from C. `asm goto` cannot be written for the host
  and for the ARM target at once.
- 2: `c3.c` (`c = a & 0xffff`): the pass refuses (11 of 112 lines ran).
- 3, 5, 6: `d1.c` (variable limit), `d2.c` (variable step), `d3.c` (variable init): the pass refuses (16, 28 and 36 lines).
- 8: `c1.c` (b read after the loop) and `c2.c` (b written through a pointer inside the loop, its address handed to a
  call): the pass refuses (51 and 46 lines), the `&b` LEA is what line 236 sees.
- 7: `a1.c`, `a1b.c`, `a2.c` (the address forwarded by an earlier pass, so the access names A and 222 refuses) and
  `a1d.c` (report).
- 9, 10: `a23c.c` and `a11.c` hit known bugs, see Open.
- `b0.c`, `b1.c` (plain shape) and `d4.c` (a second exit in the body): the rewrite runs (85 of 112 lines) and is right.

**Open.**

- `a23c.c` (A read through a pointer after the loop, loop eliminated, `7 5 45` for `7 10 45`) and `a11.c` (the reader is
  the test of an enclosing loop, `7 9 3` for `7 3 1`) hit the known bugs loop-elim-ignores-address-of-iv and
  loop-unroll-drops-final-counter-value: both scans live in `try_eliminate_loop` and the unroller, and line 240 has the
  same two weaknesses (it does not see a reader that does not name the vreg, and it does not see a reader that stands
  before the loop but is reached over an enclosing loop's back edge). No report written for them.
- `ns < CZ_MAX_SLOTS` at 286 can never be false: header + at most 8 steps (`CZ_MAX_CHAIN`) + CMP + JUMPIF is 11 slots
  and `CZ_MAX_SLOTS` is 12, so the reordering always runs.
- `goto *p` and `asm goto` into the chain: not looked at in the pass, unreachable from C because the loop is not a
  candidate.
- The TEMP-mask path of `cz_value_step` (103-118): no C program I wrote produces a TEMP mask; the single-def scan
  covers the whole function and does not ask whether the def dominates the AND.
- A vreg-backed STACKOFF with a nonzero offset: `irop_set_vreg` at 262-267 keeps the offset of the init's dest and of
  the CMP's src, so a member of a struct would be written or read at the wrong place. `a5.c` shows a struct member's slot
  is a bare `StackLoc` without a vreg, so the pass does not fire; not reachable from C.
- Lines 262-306 (the rewrite and the reordering) were read and are exercised by the programs above; no separate program
  was written for the jump-target flags of the moved quads.

## `mx_unroll`

- hash: 05554384f9
- status: draft
- report: mx-narrow-forward-ignores-write-to-addrtaken-param.md, mx-entry-state-ignores-computed-goto-label.md, mx-entry-ignores-asm-goto-to-header.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  For a single-header loop with no calls whose every branch is decided by constants known above it, replaces the loop by N (2..16) renamed copies of its body without the back edge, after forwarding narrow inlined-parameter STOREs and turning known indexes into immediates.

**Needs.**
1. Nothing but the fall-through into the header enters [start..end] by a JUMP, JUMPIF or switch table.
2. No `asm goto` outside the range names a label in it, the header above all.
3. No label whose address is taken (`goto *p`) lies in the range, the header included.
4. [start..end] ends in the only back edge, a JUMP to its first real instruction; no other back edge, no backward jump out.
5. The body holds nothing the copy cannot repeat (call, return, asm, VLA, trap, post-increment, non-local, branch other than JUMP/JUMPIF, odd 4-slot ops).
6. A constant taken from above the loop holds on every path into the header (no join, label, branch or other definition between).
7. A vreg whose value is simulated is not written behind the simulation (address taken, asm operand, store through a pointer); VAR and PARAM alike.
8. The simulation computes each op as the machine does: width and extension of a narrow read, 32-bit wrap of ADD/SUB/AND/OR, signed and unsigned conditions, TEST_ZERO, no barrel-fused CMP; any other write makes the vreg unknown.
9. Every branch is decided by known values and the trip count is not below the real number of iterations (<= 16 trips, <= 192 instructions).
10. Every TEMP defined in the body is private to one iteration (one def, all uses after it inside, no join between), so a fresh vreg per copy is right.
11. Narrow STORE forwarding: the VAR lives only between the STORE and its unsigned reads, no join between, no other definition of it.
12. X (the stored value) has at each read the value it had at the STORE: not redefined, not written through memory (escaped VAR, address-taken PARAM, a load through a pointer with a write in between).
13. The forwarded value has the right width and extension (`x & mask`, zero-extending load of V's type, immediate masked).
14. The copies are the body: jump targets inside shift by k*L, exits after the loop shift with the insertion, target flags set, slot 3 and orig-index annotations copied, the back edge gone in every copy.
15. An index or addend becomes an immediate only where the walk knows its value at that point, with the operand's extension.
16. Side tables follow the insertion: switch tables, label positions, frame scopes.

**Checked by.**
1. loop_unroll.c 1122-1130 (JUMP/JUMPIF from outside), 1131-1139 (switch tables).
2. NOTHING for the header (the loop at 1122 looks at JUMP/JUMPIF only). A label inside the range: dominance test in mx_try_candidate 1271.
3. loop_cand.c: lcs_mark_headers 111-126 (a label block in the loop drops the header); cfg.c 277-285, 318-330 (IJUMP edges, label blocks).
4. 1091-1095, 1113-1120.
5. 1104-1112.
6. 690-734 for jump targets (695, 713, 732). NOTHING for a label that only `goto *p` reaches.
7. 567-589 and 592-602 for a VAR (LEA, asm operands, addrtaken flag, 32 VARs). For a PARAM NOTHING in the simulation's own lines: it stays right only because a write to an address-taken PARAM is a STORE, which makes the value unknown (867).
8. 629-656 (mx_read), 667-682 (mx_cond), 784-785 (barrel), 836-865 (ops, INT32 dest only), 795-796 (SETIF).
9. 771-807, 748, 763, 1142-1144.
10. 879-945 (mx_temp_local), 1167-1184, rename 1198-1219.
11. 985-1033, 1041-1045 (jump target between), 1149-1160.
12. 1046-1047 for a load through a pointer, 1048-1052 for a redefinition, 997 for an escaped VAR. NOTHING for an address-taken PARAM read from its home.
13. 1020-1030, 1061-1079.
14. 1191-1247, loop_ir_mutate.c 43-77 (insert_instr_at), 1233-1234.
15. 808-827, 629-656.
16. loop_ir_mutate.c 66-77 (switch tables), frame.c 399 (labels), 1252 (frame scope).

**Tried.**
- 2: h4.c (`asm goto` to the loop header, other counter value): HIT, new bug mx-entry-ignores-asm-goto-to-header.md. h2.c (the asm goto label sits above the header): same, the label is a flagged jump target.
- 3: h6.c (`goto *p` to a label at the header): missed, the loop is not offered (header marked 2); h1.c below shows the label above the header is not guarded.
- 6: h1.c (`goto *p` to a label between `i = 0` and the loop, with i = -3): HIT, new bug mx-entry-state-ignores-computed-goto-label.md. h5.c (plain `goto` into the header): same, 1129. h3.c (switch cases above the loop): not unrolled, the case labels are flagged.
- 7: b1.c (PARAM counter, address taken, written through a pointer): same; the entry `P0 <- #0` is a STORE so the value is unknown (31 lines ran, trips 0). The PARAM shape of this need was therefore not reached.
- 12: c3.c (`h(unsigned char b)` always_inline, `*gp = 7` with gp = &n, n an `unsigned char` PARAM): HIT, new bug mx-narrow-forward-ignores-write-to-addrtaken-param.md. c4.c (same with n a VAR): same, 997 stops it. c5.c (`h(*p)`, x_mem): same, 1046 stops it.
- Not NOTHING, attacked, not guarded by a "same": a1.c (data-dependent exit) missed; a2.c, a3.c (mid-exit counters), d1.c (computed-goto labels after the loop), g1.c, g2.c, g3.c (int, short, struct and long long indexed loads and stores, decreasing index), k1.c (unsigned wrap, signed compare), k3.c (AND/OR/SUB control, 7 trips), k5.c (narrow casts of the index), m1.c (switch after the loop), m2.c (block-scope arrays in the body): all same, 92-99 of 123 lines ran.

**Open.**
- Weak: lines 1148-1159 (the narrow plan) ran only in c1/c3/c4/c5 (and ended in a refusal in all but c3); I never got a loop that was both unrolled and forwarded an immediate or a `V <- *p` load, so 1074-1077 and 1068-1073 did not run, nor did the 16-bit and the INT8-into-INT16 read variants of 1024-1030. A direct (ASSIGN) write to an address-taken VAR between a `V <- *p` STORE and its read looks unguarded (the hazard mask has no flag for it) but I found no valid C that produces it.
- Not reached: MX_MAX_ESC overflow (32 escaped VARs), 48-vreg state limit, the 96-instruction entry scan limit, trips 16/17, a failing insert_instr_at (1193), a mid-body JUMP that skips code, SETIF decided by the walk, fused barrel shifts, floats and doubles in the body (renamed TEMPs get no type from tcc_ir_vreg_alloc_temp; g3.c only tried long long), the second run of the pass after the register allocator.
- Need 2 for labels at non-header positions of the range is only argued from mx_try_candidate's dominance test, not tried.
- Need 6: other join kinds that are not `is_jump_target` were not looked for (only labels of `goto *p` and switch cases).
- The three reports share no code line; each fix is small, but the entry-state and the header checks could be done together.
- Lines not reviewed: none of the function (1087-1255); helper mx_walk was read in full, loop_ir_mutate.c and cfg.c only where cited.

## `insn_mentions_vreg`

- hash: 3e7a7a3975
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns whether a non-NOP instruction names `vr` in its destination, first or second source, or vreg-bearing fourth operand.

**Needs.** 1. Operand metadata must identify the first three vreg slots.
2. Every fourth operand that can contain a vreg must be covered by the MAC/indexed test.
3. Callers must not treat a syntactic mention scan as an alias analysis.

**Checked by.** 1. `loop_unroll.c:26-31` checks the configured destination/source slots.
2. `loop_unroll.c:32-33` covers MACs and indexed memory operations; `tcc_ir_op_is_mac` includes the FMA variants, while SELECT's fourth item is an immediate condition token.
3. The caller guards are separate; the reported pointer-alias gaps are in `canonicalize_zig_counter`, not evidence that this scan misses an operand slot.

**Tried.** `out/select_counter.c`, `out/zig_basic.c`, `out/zig_copy.c`, `out/zig_mask.c`, `out/zig_narrow_step.c`, and `out/mla_final_counter.c` judged `same`.

**Open.** Nothing for the syntactic scan itself; indirect memory effects remain the callers' responsibility.

## `src_reads_vreg_value`

- hash: 0f55cff813
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Classifies register rvalues and STACKOFF operands as reads of a vreg's own value, excluding pointer dereferences and linked-local operands.

**Needs.** 1. Non-vreg and linked-local operands must be rejected.
2. A VREG value read must not be an lvalue dereference.
3. An accepted STACKOFF must be an lvalue slot read rather than an address-form operand.

**Checked by.** 1. `loop_unroll.c:43-44`.
2. `loop_unroll.c:46` tests `!s.is_lval` for VREG.
3. NOTHING: `loop_unroll.c:46` accepts every positive-vreg STACKOFF without testing `s.is_lval`, unlike `mx_read` and `mx_value_read`.

**Tried.** For 3, `out/zig_basic.c`, `out/zig_copy.c`, `out/zig_mask.c`, and `out/zig_narrow_step.c` judged `same`; none produced a demonstrated non-lvalue STACKOFF at this predicate.

**Open.** Whether an address-form, non-lvalue STACKOFF can reach `is_var_copy` or `cz_value_step` in valid IR was not established.

## `is_var_copy`

- hash: e72f9408be
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes an ASSIGN or LOAD that copies a full 32-bit VAR value into another VAR and returns both vreg ids.

**Needs.** 1. Only operations with copy semantics may be accepted.
2. Both operands must be full-width VARs, with a defining destination and an own-value source read.
3. The source classification must distinguish a slot value from its address or a pointer dereference.

**Checked by.** 1. `loop_unroll.c:52-53`.
2. `loop_unroll.c:54-59` checks both vreg types, both widths, destination definition, and calls `src_reads_vreg_value`.
3. `loop_unroll.c:57` delegates to `src_reads_vreg_value`; its unchecked STACKOFF-form condition is recorded there.

**Tried.** `out/zig_basic.c`, `out/zig_copy.c`, `out/zig_mask.c`, and `out/zig_narrow_step.c` judged `same`; `out/select_counter.c` and `out/mx_narrow_inline.c` also exercised rejection paths.

**Open.** No independent missing condition beyond the unresolved STACKOFF form in `src_reads_vreg_value`.

## `next_real`

- hash: 73becddf47
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the first non-NOP instruction index at or after `i`, stopping after `end`.

**Needs.** None beyond the types and the caller-supplied bounds.

**Checked by.** `loop_unroll.c:67-68`; callers explicitly handle an index beyond `end`.

**Tried.** No dedicated program needed; several judged loop programs exercised it.

**Open.** Nothing.

## `prev_real`

- hash: ff0635f011
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the last non-NOP instruction index at or before `i`, stopping before `start`.

**Needs.** None beyond the types and the caller-supplied bounds.

**Checked by.** `loop_unroll.c:74-75`; callers explicitly handle an index below `start`.

**Tried.** No dedicated program needed.

**Open.** Nothing; judged Zig-carrier programs exercised nearby callers but this helper's own dynamic coverage was not established.

## `cz_value_step`

- hash: b288370f7a
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes a defining copy, STORE, or AND-with-all-ones whose result equals one of the supplied counter-equivalent vregs.

**Needs.** 1. The operation and destination must define a 32-bit value from an accepted own-value source.
2. The source must be one of `same`.
3. The source read must preserve the full 32-bit value for that equality claim.
4. An AND mask must be unfused and equal to `0xffffffff`; a TEMP mask must have exactly one defining assignment of that value.

**Checked by.** 1. `loop_unroll.c:83-89` checks the opcode, defining destination, source form, and destination width.
2. `loop_unroll.c:90-94`.
3. NOTHING: only the destination width is checked at `loop_unroll.c:88`; the source width is not checked.
4. `loop_unroll.c:98-118` rejects barrel shifts, checks immediate masks, and scans all definitions of a TEMP mask.

**Tried.** For 3, `out/zig_narrow_step.c` judged `same`, but the cast became a separate SBFX, so it did not prove acceptance of a narrowing source. `out/zig_copy.c` and `out/zig_mask.c` judged `same` for ordinary copy/mask chains.

**Open.** A valid IR shape where a narrow read of a `same` vreg is accepted directly by `cz_value_step` was not found; if one exists, the missing source-width check can invalidate the equality.

## `unroll_try_candidate_at`

- hash: 703b533bdd
- status: draft
- report: loop-unroll-drops-final-counter-value.md, loop-unroll-ignores-address-of-counter.md, zig-counter-header-copy-loses-pointer-write.md, zig-counter-init-clobbered-through-pointer.md, zig-counter-step-skipped-on-exit-path.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Builds loop metadata for a bounded CFG candidate, canonicalizes a Zig carrier counter, then attempts elimination or ordinary unrolling.

**Needs.** 1. The candidate must be a valid bounded single-entry loop span.
2. Zig canonicalization must preserve all direct and indirect counter/value-step effects.
3. Elimination and unrolling must preserve final counter values and reject unsupported counter writes.
4. The synthetic one-loop record must remain valid if the IR grows.

**Checked by.** 1. `loop_unroll.c:316-327` obtains and copies `LcsSpan` metadata from `lcs_cand_span`.
2. `loop_unroll.c:328` invokes the canonicalizer; the three reported pointer/exit-effect gaps are listed above.
3. `loop_unroll.c:330-340` delegates to the elimination/unroller guards; the final-counter and address-of-counter reports are listed above.
4. `loop_unroll.c:335-340` supplies the sibling loop record required by `try_unroll_loop_ex`.

**Tried.** `out/select_counter.c`, `out/zig_basic.c`, `out/zig_copy.c`, `out/zig_mask.c`, `out/zig_narrow_step.c`, and `out/mla_final_counter.c` judged `same`; no listed report was reproduced.

**Open.** The shared elimination/unrolling implementations were inspected for their call contract, not exhaustively re-reviewed.

## `unroll_try_candidate`

- hash: b91b1c606c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Offers an outermost-loop candidate to `unroll_try_candidate_at` at depth one.

**Needs.** 1. The delegated candidate transformation must be correct for depth one.

**Checked by.** 1. `loop_unroll.c:345`; all substantive conditions and known reports are recorded under `unroll_try_candidate_at`.

**Tried.** `out/select_counter.c`, `out/mla_final_counter.c`, and the Zig carrier programs judged `same` and reached this wrapper.

**Open.** Nothing in the wrapper itself.

## `unroll_inner_candidate`

- hash: 746c68d6a6
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Offers a leaf-loop candidate to `unroll_try_candidate_at` at depth two.

**Needs.** 1. The delegated candidate transformation must be correct for the nested-loop depth.

**Checked by.** 1. `loop_unroll.c:350`; substantive checks are in `unroll_try_candidate_at` and `lcs_run_leaf`.

**Tried.** `out/mx_narrow_inline.c` and other judged programs reached the wrapper with `same`; no dedicated nested-loop failure was found.

**Open.** Nothing in the wrapper itself.

## `ssa_opt_loop_unroll`

- hash: d6140b2ea9
- status: draft
- report: loop-unroll-drops-final-counter-value.md, loop-unroll-ignores-address-of-counter.md, zig-counter-header-copy-loses-pointer-write.md, zig-counter-init-clobbered-through-pointer.md, zig-counter-step-skipped-on-exit-path.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Runs bounded outermost-loop unrolling and, unless optimizing for size or disabled, a second leaf-loop phase, returning the total change count.

**Needs.** 1. Candidate iteration must rebuild the CFG as transformations require and obey pass limits.
2. The inner phase must be selected only under its intended option conditions.
3. Both callbacks must preserve loop semantics and return accurate change counts.

**Checked by.** 1. `loop_unroll.c:355,359` delegates to `lcs_run_outermost` and `lcs_run_leaf` with the pass limits.
2. `loop_unroll.c:357-359`.
3. The callbacks delegate to `unroll_try_candidate_at`, whose checks and five open reports apply here.

**Tried.** `out/select_counter.c`, `out/mla_final_counter.c`, and the four Zig carrier programs judged `same`; no known report was reproduced.

**Open.** No new wrapper-level issue; reported transformation gaps remain open in the callee.

## `late_unroll_value`

- hash: ddd7ac9537
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes a plain, non-llocal, full-width 32-bit VREG rvalue suitable for a late counter.

**Needs.** None beyond the types.

**Checked by.** `loop_unroll.c:365-366` tests every part of the predicate.

**Tried.** No dedicated program needed for this rejecting predicate.

**Open.** The late candidate path was not dynamically reached by the judged programs.

## `late_unroll_def`

- hash: 1c13f6ccf9
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Finds the unique defining instruction for `vr` in an inclusive range, returning `-1` for no definition or multiple definitions.

**Needs.** 1. Every real defining destination in the range must be counted exactly once.
2. The range must be valid for the current instruction array.
3. The caller must validate that the returned definition has the required copy/increment semantics.

**Checked by.** 1. `loop_unroll.c:372-381` checks non-NOP configured destinations and `irop_dest_defines_vreg`, rejecting a second definition.
2. `late_unroll_candidate` supplies bounds from `lcs_cand_span` or a preceding definition (`loop_unroll.c:402,411`).
3. `loop_unroll.c:406-420` follows copies and requires an unshifted `ADD vr, vr, #1` form before constructing the IV.

**Tried.** No targeted program established coverage of this helper; `out/mla_final_counter.c` judged `same` on the ordinary-unroll path.

**Open.** Late-candidate behavior was reviewed statically; dynamic coverage of the definition-chain walk remains unestablished.

## `ssa_opt_loop_unroll_late`

- hash: 16cdaddd42
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Runs the specialized late outermost-loop candidate pass with the standard unroll pass limit.

**Needs.** 1. Candidate iteration and the specialized candidate must enforce their respective contracts.

**Checked by.** 1. `loop_unroll.c:510` delegates to `lcs_run_outermost`; `late_unroll_candidate` validates the span, IV, tiny trip range, table read, opcode set, and external uses before unrolling.

**Tried.** Judged programs entered the pass but did not establish coverage of `late_unroll_value` or `late_unroll_def`; `out/mla_final_counter.c` judged `same` after earlier generic unrolling instead.

**Open.** No dynamically exercised successful late unroll was obtained.

## `mx_collect_escaped`

- hash: 206a1f5499
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Collects VAR vregs exposed by LEA or inline-assembly input/output markers, with a conservative overflow flag.

**Needs.** 1. Every explicit LEA/asm VAR escape must be recorded or set overflow.
2. Other address-taken cases must be recognized by the complementary vreg flag or caller logic.

**Checked by.** 1. `loop_unroll.c:571-588` scans all instructions and records the three escape forms.
2. `mx_escaped` checks `tcc_ir_vreg_flag_addrtaken_get` at `loop_unroll.c:596`; the known non-VAR/PARAM blind spot is recorded under that function.

**Tried.** `out/midexit_basic.c`, `out/mx_param_entry_write.c`, and `out/mx_narrow_inline.c` judged `same` and exercised collection/rejection paths.

**Open.** The address-taken-PARAM issue is already reported; no additional escape form was established.

## `mx_escaped`

- hash: afdc1f25c7
- status: draft
- report: mx-narrow-forward-ignores-write-to-addrtaken-param.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Reports whether a VAR is address-taken, explicitly escaped, or protected by escape-table overflow; non-VARs return false.

**Needs.** 1. VAR overflow and address-taken flags must be conservative.
2. The explicit escape list must be searched.
3. Every non-VAR kind that can have a writable stack home must either be impossible in protected callers or be treated as escaped.

**Checked by.** 1. `loop_unroll.c:596-597`.
2. `loop_unroll.c:598-600`.
3. Reported missing condition: `loop_unroll.c:594-595` returns false for every PARAM, including an address-taken parameter's stack home.

**Tried.** `out/mx_param_entry_write.c` judged `same`; parameter assignments became STOREs, not immediate ASSIGN entry constants, so it did not reproduce a wrong result. `out/mx_narrow_inline.c` also judged `same` without reaching narrow forwarding.

**Open.** The listed known PARAM bug was analyzed but not reproduced; no distinct new path was established.

## `mx_find`

- hash: 4949bce5cd
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the state-table index for `vr`, or `-1` if absent.

**Needs.** None beyond the types and a valid initialized `MxState`.

**Checked by.** `loop_unroll.c:606-609` performs the exact linear lookup.

**Tried.** No dedicated program needed; judged mid-exit programs exercised it.

**Open.** Nothing.

## `mx_set`

- hash: c8befb8fc8
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Inserts or updates a vreg's known/value state and fails without mutation when a new entry would exceed capacity.

**Needs.** None beyond the types and a valid initialized `MxState`.

**Checked by.** `loop_unroll.c:615-624` reuses existing entries, checks `MX_MAX_VARS`, then stores all fields.

**Tried.** No dedicated program needed; `out/midexit_basic.c` and other mid-exit programs judged `same`.

**Open.** Nothing.

## `mx_read`

- hash: 44faa0d211
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Reads a known 8-, 16-, or 32-bit integer operand and applies the operand's unsigned or signed narrow extension.

**Needs.** 1. Unsupported widths must be rejected.
2. Immediates and vregs must be distinguished, and vreg operands must be own-value reads rather than addresses or dereferences.
3. Escaped or unknown vregs must not be read from the constant table.
4. Narrow results must be truncated and extended according to source signedness.

**Checked by.** 1. `loop_unroll.c:631-633`.
2. `loop_unroll.c:634-644` handles immediates separately and requires VREG rvalue or STACKOFF lvalue form.
3. `loop_unroll.c:645-650` checks `mx_escaped`, table presence, and `known`.
4. `loop_unroll.c:652-655` applies the exact uint/int casts.

**Tried.** `out/midexit_basic.c`, `out/mx_param_entry_write.c`, and `out/mx_narrow_inline.c` judged `same`; the PARAM probe exercised rejection rather than a new miscompile.

**Open.** It inherits the reported non-VAR escape blind spot from `mx_escaped`; no separate missing condition was established.

## `mx_has_barrel`

- hash: e78fbe537c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns whether a valid original-instruction annotation marks the instruction as barrel shifted.

**Needs.** None beyond the types.

**Checked by.** `loop_unroll.c:663-664` checks table presence, index bounds, and the entry.

**Tried.** No dedicated program needed; `out/midexit_basic.c` and `out/mx_narrow_inline.c` exercised the predicate with `same`.

**Open.** Nothing.

## `mx_cond`

- hash: 39964e216d
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Evaluates supported signed and unsigned comparison tokens and rejects unknown tokens.

**Needs.** None beyond the types; signed and unsigned comparisons are explicitly distinguished.

**Checked by.** `loop_unroll.c:669-682` covers EQ/NE/LT/GE/LE/GT and their unsigned variants with uint32_t casts.

**Tried.** No dedicated program needed for the table lookup; judged mid-exit programs exercised comparison simulation through its caller.

**Open.** The judge did not report direct execution of this helper in the final narrow-store probe; no semantic gap was found statically.

## `mx_entry_state`

- hash: 95749156eb
- status: draft
- report: mx-entry-state-ignores-computed-goto-label.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Scans up to 96 preceding non-NOP instructions to derive nearest known 32-bit immediate assignments, marking other used definitions unknown.

**Needs.** 1. The backward scan must stop at every control-flow boundary or unsafe operation.
2. The nearest preceding definition must win, and non-immediate definitions must make a used vreg unknown.
3. Only full-width immediate ASSIGNs may become known constants.
4. Every possible entry path, including hidden computed-goto entries, must be accounted for.

**Checked by.** 1. `loop_unroll.c:690-702,713-715,732-733` stops at branches, hazards, and jump targets, with the step bound at line 690.
2. `loop_unroll.c:703-730` records only the first backward definition and defaults `known` to zero; lines 709-711 use the full operand-mention scan to select relevant vregs.
3. `loop_unroll.c:719-725` requires ASSIGN, INT32 destination/source, non-llocal destination, and an immediate.
4. Reported missing condition: `is_jump_target` alone does not exclude a label reached only by computed goto.

**Tried.** `out/midexit_basic.c` and `out/mx_param_entry_write.c` judged `same`; the latter confirmed STORE parameter bindings do not become immediate ASSIGN entry constants.

**Open.** The listed computed-goto bug was not reproduced; no new entry-state issue was established.

## `mx_value_read`

- hash: 9946e4ac4b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes a non-llocal VREG rvalue or STACKOFF lvalue as an own-value vreg read.

**Needs.** None beyond the types.

**Checked by.** `loop_unroll.c:951-952` checks vreg presence, llocal exclusion, tag, and the appropriate lvalue state.

**Tried.** No dedicated program needed for this rejecting predicate; `out/mx_narrow_inline.c` did not reach it.

**Open.** Successful narrow-store forwarding remains dynamically untested.

## `mx_slot`

- hash: 87a5a77578
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Copies operand slot zero through three into `*o`, returning false when that slot is absent.

**Needs.** None beyond the types and the IR slot metadata contract.

**Checked by.** `loop_unroll.c:958-962` checks destination/source metadata or `IROP_A_SLOT3` and fetches the corresponding operand.

**Tried.** No dedicated program needed; judged mid-exit programs used it through simulation/unrolling callers.

**Open.** Nothing.

## `mx_narrow_store_apply`

- hash: a5419bce4b
- status: draft
- report: mx-narrow-forward-ignores-write-to-addrtaken-param.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: rewrites

**Says.** Replaces each planned narrow-VAR read with an unsigned reload, masked immediate, or AND-masked source value, then removes the original STORE.

**Needs.** 1. `mx_narrow_store_plan` must have validated every read, source form, width, destination, and intervening definition.
2. Moving a memory read later must not cross a relevant memory write, call, volatile access, or join.
3. Replacement values must equal the original store's low 8 or 16 bits with the planned extension.
4. NOP-slot writes must have valid operands and annotations, and the STORE must be removed only with all replacements.

**Checked by.** 1. `mx_unroll` calls this only after `mx_narrow_store_plan` succeeds (`loop_unroll.c:1148-1159,1186-1187`); plan checks are at `loop_unroll.c:981-1035`.
2. `loop_unroll.c:1036-1052` checks joins and memory hazards; the reported address-taken-PARAM write gap remains.
3. `loop_unroll.c:1060-1079` selects the mask from destination width and emits unsigned LOAD, masked immediate, or AND.
4. `loop_unroll.c:1064-1067,1080-1082` writes only NOP reads, preserves line numbers, and NOPs the STORE after the loop.

**Tried.** `out/mx_narrow_inline.c` judged `same`, but the judge reported this function and `mx_value_read` did not run, so it did not test the rewrite.

**Open.** Successful apply coverage was not obtained; the listed known source-alias bug was not reproduced.

## `mx_try_candidate`

- hash: a1c427a024
- status: draft
- report: mx-entry-ignores-asm-goto-to-header.md, mx-entry-state-ignores-computed-goto-label.md, mx-narrow-forward-ignores-write-to-addrtaken-param.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Collects a header-dominated leaf-loop span and delegates its simulation and unrolling to `mx_unroll`.

**Needs.** 1. Every collected block must be dominated by the header and the span must begin at the header.
2. `mx_unroll` must reject every non-header entry, including entries absent from the CFG.
3. Simulation, store forwarding, renaming, and cloning must preserve all memory and vreg effects.

**Checked by.** 1. `loop_unroll.c:1262-1276` collects members, computes bounds, checks dominance, and rejects an invalid/non-header start.
2. `mx_unroll` checks external JUMP/JUMPIF and switch targets (`loop_unroll.c:1122-1139`); the listed asm-goto header entry remains unguarded, and computed-goto entry state is reported in `mx_entry_state`.
3. `loop_unroll.c:1277` delegates to `mx_unroll`, whose checks include hazards, narrow-store planning, TEMP locality, cloning, and target repair; the listed PARAM alias gap remains.

**Tried.** `out/midexit_basic.c`, `out/mx_param_entry_write.c`, and `out/mx_narrow_inline.c` judged `same`; no listed known bug was reproduced.

**Open.** Hidden-entry coverage is limited to the static review and known reports; successful narrow-store apply coverage was not reached.

## `ssa_opt_loop_unroll_midexit`

- hash: 314afe7295
- status: draft
- report: mx-entry-ignores-asm-goto-to-header.md, mx-entry-state-ignores-computed-goto-label.md, mx-narrow-forward-ignores-write-to-addrtaken-param.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Runs up to 24 leaf-loop mid-exit unroll passes, stopping after the first change in each run.

**Needs.** 1. Leaf-loop iteration must maintain a valid CFG and obey its change/pass contract.
2. The candidate callback must preserve semantics for every accepted loop.

**Checked by.** 1. `loop_unroll.c:1284` delegates to `lcs_run_leaf` with limits 24 and 1.
2. `mx_try_candidate` and `mx_unroll` provide the substantive checks; their three known entry/alias reports apply to this pass.

**Tried.** `out/midexit_basic.c`, `out/mx_param_entry_write.c`, and `out/mx_narrow_inline.c` judged `same`; no known bug was dynamically reproduced.

**Open.** No new wrapper-level issue; hidden-entry cases and successful narrow-store forwarding remain open only as described in the callee cards.

## `late_unroll_candidate`

- hash: 54e663ec00
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Fully unrolls (through try_unroll_loop_ivs) a top-tested, straight-line, store-free table-reading loop of an
INT32 TEMP counter that starts at a constant >= 0, steps by 1 and has a constant limit at most 4 above the start.

**Needs.**
1. The span is one natural loop entered only at its header; no computed-goto or asm-goto entry into the body.
2. The header's first instruction compares the counter with the constant limit, and its branch is the only exit.
3. The counter is defined in the loop exactly once, and that value is counter + 1 (no shift, no truncation).
4. On every entry to the loop the counter holds the init constant.
5. Nothing outside the loop reads or writes the counter, apart from the init.
6. Every body instruction runs once per iteration, in layout order.
7. Cloning an instruction N times is valid: no stores, calls, flag readers or side-effect operands.
8. Reads of the counter before and after its update get the old and new value.
9. No flags set in the loop are read after it.
10. Body temporaries renamed per copy carry no value between iterations or out of the loop.
11. Growing the IR (the one-loop IRLoops at 510-512 allows it in multi-loop functions, which the shared unroller
    refuses otherwise) keeps every index-keyed record and later regalloc state valid.
12. A symbol substituted for a table-address temp (shared unroller) is the value that temp holds at every use.

**Checked by.**
1. loop_cand.c: lcs_cand_span (dominance), lcs_mark_headers (label blocks); lcs_run_outermost.
2. 402-406; loop_exit_analysis.c: find_loop_exit_condition, compute_trip_count, collect_body_instructions (JUMPIF).
3. 410-429, 456; btype of the copy-back destination: NOTHING (harmless for values 0..5).
4. 430-452. NOPs are skipped before the is_jump_target test (434 before 445); 451 and 460-463 cover the rest.
5. 459-463.
6. 486-488; loop_exit_analysis.c: collect_body_instructions; try_unroll_loop_ivs side-of-test check.
7. 469-483.
8. flat/loop/loop_unroll.c: try_unroll_loop_ivs (after_inc, relative to def_idx = update).
9. NOTHING explicit (SETIF/SELECT are refused in the body at 478; a reader after the exit is not looked for).
10. flat/loop/loop_unroll.c: try_unroll_loop_ivs rejects temps mentioned outside; carried-only temps: NOTHING.
11. loop_ir_mutate.c: insert_instr_at (jumps, switch tables, labels, frame scopes). Regalloc state: regalloc_entry.c
    rebuilds the CFG and block_phis after the pass; anything else: NOTHING.
12. flat/loop/loop_unroll.c: unroll_const_symbol_temp (single definition, const symbol).

**Tried.**  Judge (no disabled passes): c.c and i.c `same`; a.c, b.c, d.c, e.c, f.c `missed` (7-9 lines, the early
unrollers take the loops); g.c `unclean` (left shift of a negative value, the program's own UB). Sonnet's own runs: all
"same". Most of those set TCC_DISABLE_PASS=ssa:loop_unroll,ssa:loop_unroll_midexit,ssa:loop_unroll_partial
(some also ssa:iv_strength_reduction), because the early passes take these loops first.
- 3: s[i++] form, header-copy temp `j = i` (out/d.c, out/i.c).
- 4: goto and asm goto to the loop top between init and loop; loop inside an outer loop (out/i.c, out/e.c).
- 8, 10: previous-value temp across iterations, reads after i++, last body value used after the loop (out/d.c, out/i.c, out/f.c).
- 9: no program (no C form found that reads the loop's flags after it).
- 11: two loops in one function, switch after the loop, asm goto label after the loop, setjmp/longjmp (out/d.c, out/e.c, out/f.c).
- 12: signed char, unsigned short and const volatile tables, many body temps (out/f.c).

**Open.**
- Weak: without disabled passes the rewrite was hardly shown to run. out/a.c and out/b.c ran 7 of 96 lines, out/c.c 38;
  no natural program was confirmed to reach 498-513.
- Coverage is per file, so which function of a program was unrolled was mostly not confirmed. In the dump of out/b.c the
  computed-goto function keeps a VAR counter (refused at 408), so computed goto plus growth is untested.
- Line 429 ran only in some programs; 409, 412, 421, 446, 452, 458, 463 (several refusals) never ran.
- A weak const table overridden from another unit (12) cannot be tested by the one-file judge.

## `mx_walk`

- hash: 53dd8ebbdb
- status: draft
- report: mx-walk-takes-volatile-entry-constant.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Returns the trip count of [start..end] simulated from the entry constants (0 = undecidable); with `rewrite`, turns known indexes of LOAD/STORE_INDEXED and ADD/SUB src2 in the unrolled copies into immediates.

**Needs.**
1. Every entry constant holds on every entry of the header.
2. Every write to a tracked vreg in the body updates or kills its value.
3. No tracked value can change behind the IR (pointer, static chain, asm).
4. A volatile variable is never taken as known, and none of its reads is replaced by a constant.
5. An operand is read as a value, never as an address or a dereference, at its own width and signedness.
6. Each modelled op computes what the machine does; an unmodelled or barrel-shifted one yields unknown.
7. A branch is followed only if the CMP just above it decides it; other readers of flags get no wrong value.
8. `back + 1` is the number of copies the real execution needs.
9. In the rewrite walk, a rewritten instruction runs only with the simulated value.
10. An immediate index means the same address as the register index (scale, signedness).

**Checked by.**
1. 753 `mx_entry_state` (698-741); hidden entries are open reports (mx-entry-*).
2. 840-876; STORE is not modelled, so it kills; UPDATES_SRC, calls, asm: loop_unroll.c: mx_unroll.
3. 653 for VAR only (602-604). PARAM: NOTHING (602 returns 0 for it).
4. 804 for the SETIF dest only. Otherwise NOTHING: 727-734, 817-823, 828-834, 850-854 never ask.
5. 640, 650-651, 660-663; lvalue immediates by `irop_is_immediate`.
6. 844, 848-873.
7. 784, 787, 792, 814-815; a second SETIF/SELECT falls to 871/875.
8. 769-773; loop_unroll.c: mx_unroll (one back edge, header is the only entry).
9. 797-809 (every branch decided, so one path); loop_unroll.c: mx_unroll (no switch or jump into the range).
10. 823, 834 (value from 660-663); scale is left in slot 3.

**Tried.**
- 3: address-taken PARAM as bound, counter and index, written through the pointer (out/a.c): parameter writes stay STORE, so never became known; judged "missed" (22/95 lines), so proves nothing by run; IR shows f3 unrolled with the index left as P0.
- 4: volatile index and bound (out/v.c): output "same", but at -O2 all three reads of `k` that execute are gone (`movs r2, #1` replaces the load; the only `ldr` of `k` left is in the fourth copy, which exits before it). A real defect the judge cannot see: report mx-walk-takes-volatile-entry-constant.md (verified by disassembly; `TCC_DISABLE_PASS=ssa:loop_unroll_midexit` restores the loop).
- 10, 5, 6: signed char / unsigned short counters, unsigned wrap, down counters, 2-D array (out/b.c, out/c.c): same.
- 7: SETIF feeding the exit and data (out/b.c, out/c.c): same.

**Open.**  Need 4 is violated (IR and disassembly only; report mx-walk-takes-volatile-entry-constant.md). The PARAM gap of need 3 rests only on parameter writes being STORE, which nothing here guarantees. Lines never run: 754, 772, 776, 783, 788, 793, 805, 815, 876, 881 (limits and give-up paths). `mx_entry_state`, `mx_unroll` were not reviewed as functions of their own.

## `mx_narrow_store_plan`

- hash: ab0e61259d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a STORE `V <- x` into a byte/halfword VAR inside a loop to be fully unrolled, decides whether every
read of V can be replaced by `x & mask` (x a value), the masked immediate, or a re-load of `*p` (x a narrow load),
and fills READS with those read indices; 1 if forwardable.

**Needs.**
1. V is a narrow (INT8/INT16) VAR defined in a register, not address-taken, not escaped.
2. X is an immediate, a non-volatile load through a non-escaped pointer at V's width, or a value read of a 8/16/32-bit
   vreg that is not escaped.
3. V has no other definition and no other use anywhere in the function: every other mention is a `T <- V`
   (LOAD/ASSIGN, src1 only) after S and inside the loop body.
4. Each read zero-extends V: unsigned at V's width, into a word or an unsigned value at least V's width (exactly V's
   type when the read becomes a load).
5. Each read is reached from S by straight line only (no join between S and the last read).
6. X keeps its value from S to every read: no redefinition of X; for a load, no memory write, call, asm or volatile
   access in between, and the pointer vreg not redefined.
7. A read does not overwrite X (or V) itself before a later read.

**Checked by.**
1. 993-994
2. 996-1000 (load: width 998, escape and volatile 999), 1003-1007 (value)
3. 1013-1027 (mentions anywhere in the function; i < s, i > end, mentions != 2, op kind)
4. 1030-1036 (and mx_narrow_store_apply 1079 sets the forwarded load unsigned)
5. 1052
6. 1054 (mem_hz hazards, loads only), 1059 (X / the pointer vreg redefined)
7. 1037

**Tried.**
- 1-7: out/b1.c (uint8_t parameter bound from `x>>i` and from `p[i]`), out/c1.c (signed byte load bound to an
  unsigned char parameter, a store into the loaded array between binding and read, an unsigned value truncated to a
  halfword then changed, immediate arguments): same, 48 and 47 of 58 lines ran, the accepting `return 1` reached.
- out/a1.c, out/a2.c (loops with a data-dependent break): missed, the loop is not fully unrolled so the function is
  not called.

**Open.**  The rejecting returns 995, 1000, 1007, 1027, 1038, 1043, 1053-1057 and 1060 never ran, so the escape,
volatile, jump-target and X-redefinition refusals were not attacked in a case that reaches them; the x_mem branch
(1034) never accepted.  Value X updated by an op that writes its src (post-increment) between S and a read is
checked only for loads (1054), by dest for values; not tried.
