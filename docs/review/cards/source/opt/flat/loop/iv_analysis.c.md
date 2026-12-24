# source/opt/flat/loop/iv_analysis.c

## `find_induction_vars_ex`

- hash: 78f73b13d7
- status: draft
- report: loop-unroll-ignores-address-of-counter.md
- by: Claude Opus 5.5, 2026-12-03
- kind: fact

**Says.**  Each V of the answer has the value `init_val` whenever the loop is entered, and its only change in the loop is `V = V + step` at `def_idx`.

Callers: `loop_unroll.c:197`, `const_sim.c:1664`, `loop_eliminate.c:28` and `:264`, `iv_strength_reduction.c:1278`, `ptr_iv_exit_subst.c:258`.

**Needs.**

1. The instruction adds a constant to the value of V, not to what V points to, and writes V, not what V points to.
2. The copy `T = V` in front (copy-through) still holds V's value at the ADD.
3. No other instruction of the loop writes V by name.
4. Nothing writes V in another way: a store through a pointer, a callee with its address, a nested function.
5. The ADD runs exactly once per trip: not under a condition, not in an inner loop.
6. The init is the last write of V before the loop on every way in; a later branch into the loop does not skip it.
7. Init, step and V are 32 bits wide; V is not volatile.
8. `start_idx..end_idx` holds all of the loop's instructions that write V.
9. A caller does not take "not in the list" as "does not change".

**Checked by.**

1. dest: the type is VAR (41) and INT32 (48); `is_lval` is not asked, NOTHING for `*V = V + c`. src1: the vreg is compared (81), `is_lval` is not asked:
   NOTHING for `V = *V + c`. `V0 <-- T3***DEREF*** ADD #4` exists, see Tried.
2. 64-79: the copy is the nearest non-NOP in front, at most three back. Its src1 is compared by vreg, not by `is_lval`.
3. 86-96, by `tcc_ir_op_dest_vreg`.
4. NOTHING. See the report.
5. NOTHING here. `loop_unroll.c` through `collect_body_instructions` (`loop_exit_analysis.c:237`): no inner JUMPIF. `loop_eliminate.c` by its body
   whitelist (65-96). The other callers were not read for this.
6. 104-120: five instructions back from the preheader, stops at another write of V and at a jump target. 126-140: a JUMP or JUMPIF from outside
   into (init, end]. SWITCH_TABLE, IJUMP and `asm goto`: only the `is_jump_target` flag of the instructions between init and preheader, nothing for a target
   in the loop.
7. 48, 56.
8. NOTHING: the comment at 26 says the original range, not `body_instrs`. Not attacked; see the card of `tcc_ir_detect_loops`, need 3.
9. Not read.

**Tried.**

- 4: `*p = 10` in the body with `p = c ? &i : &x`: wrong at -O2 and -Os, the report. With `p = &i` only: right, the store names V after folding.
  `*p += 1` and `*p += 2` with 40 trips and with n trips, also with `a[i]` in the body: right, the trip count is too large to unroll or unknown.
- 4: the address given to a callee, kept in a global, a nested function that adds to `i`: right; for the unroller because
  `collect_body_instructions` refuses a call.
- 5: `if (p[k] & 1) i++`, `i++` in an inner loop, as the counter of the exit test and not (6 functions): right.
- 6: a `switch` with nine cases, eight of them in the body of a `for`; `goto` into the body behind the init: right. Which line refused was not traced.
- 1: `p = *(int *)p + 4` with `p` from a parameter, `p = *(int *)p + 8` from the address of a static array, `i = tab[i] + 1`: right. The dump has
  `V0 <-- T3***DEREF*** ADD #4`, so the operand does arrive. The functions with it have no immediate init, which is needed for an answer; with one,
  the first trip reads a fixed address, and there is no clean program for the host.

**Open.**  1 with a fixed address, a table of hardware addresses for example: valid on the target, not run. 5 in strength reduction, const_sim and
`ptr_iv_exit_subst`: programs only. 6 with `asm goto` into the body. 8 and 9.

## `find_derived_ivs`

- hash: c4f6efafa1
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Lists the derived induction variables of a loop (address `base + stride*iv` as ADD+SHL/MUL, MLA, LOAD/STORE_INDEXED incl. affine `iv+-k`, unscaled `base+iv`) that the driver may turn into a pointer walk, each only if base is invariant and the counter is removable.

**Needs.**
1. The index/SHL operand really is the counter's value at the use (a copy of it is not older than an update of the counter).
2. The base is loop-invariant (not redefined in the loop).
3. The counter's other reads are only the ones the transform removes (eliminability, no read after the loop, no address taken).
4. SHL/MUL result has exactly one use (ADD), so it can be NOPed.
5. Stride and offset fit (scale 0..3, offset within +-4095, k within +-1024, shift < 31).
6. Affine `iv +- k` temp is single-use and feeds only an indexed access that actually becomes a DIV (else its read of the counter survives).
7. Value type INT32 for the indexed passes (post-increment fusion only handles it).
8. Unscaled pass: exactly one operand is a counter, the other is not a counter and not immediate.

**Checked by.**
1. NOTHING (iv_analysis.c 1216-1218 and iv_find_through_copy 632-644 take any ASSIGN/STORE copy; iv_strength_reduction.c sr_use_follows_iv_update looks at order only).
2. Pass 1 and MLA-ADD: iv_strength_reduction.c transform_derived_iv (sr_memory_base_invariant, vreg redefined check ~384); pass 3: lines 1245-1269 (note: only loop->start_idx..end_idx, not body_instrs); pass 2 MLA: 1104-1125; pass 4: 1387-1402.
3. iv_ctr_eliminable* (lines 359-416, 226 iv_read_reachable_outside) called at 978, 1047, 1286-1288, 1404, and via postinc_viable.
4. Line 930-932.
5. Lines 1230, 1272-1277; shift in pass 1 (line 919) is not range-checked (shift comes from IR, IR shifts >= 32 are UB in C).
6. Lines 800, 806-819 (single use + indexed access with immediate scale); but the access can later fail the INT32 test (1200), the base test or the eliminability test: the affine def stays on group_allow regardless; the driver then keeps the read and declines (iv_strength_reduction.c comment "A member left alone keeps its counter read").
7. Line 1200.
8. Lines 1351-1382.

**Tried.**
- Condition 1: hit, see report (d1.c, d3.c, e3.c; a[i++] at -O2/-Os).
- Condition 6: a1.c (b[i-3] as unsigned char next to a[i-3] int): same; g2.c step 2, g3.c count-down affine: same.
- Condition 2: a3.c (p += 3 in loop, pass 1), a4.c: same.
- Condition 3: g1.c (counter read after loop through `+ i`), c1-c4 (copy before update, LOAD form, counter not eliminable): same.
- Pass 4 local-array byte walks: g1.c same.
- Pointer-copy variants (b2, d4, e1, e2: stride 12 MLA with i++): the DIV was not found or same; MLA through-copy with i++ not reached.

**Open.**
- Condition 1 for the ADD/SHL and MLA passes (iv_find_through_copy with post-increment) not reached by any program: the same missing check, probably the same bug.
- Not checked: IVScan caches in iv_find_shl_mul_def (non-canonical vregs path), the 16-entry affine and 8-entry multi-base limits (IV_AFFINE_MAX / IV_MULTI_MAX overflow of `group_allow`, size IV_AFFINE_MAX+8), the mla_scan_end extension loop (749-757), multi-base group admission (1023-1068).
- Pass 3 base-invariance scan ignores body_instrs (detached body) unlike pass 4.

**Fix reviewed** (Claude Opus 5.5, 2026-12-04; 1be83424eb): the third pass's inline ASSIGN/STORE chase now calls `iv_find_through_copy`, which refuses an index copy when the counter is redefined between the copy and the use (`a[i++]` copies before the update). Linear-order scan, matching the straight-run shapes the callers accept. Correct.

## `iv_canon_base`

- hash: f6e645d5e5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Returns the constant address behind a single-def TEMP copy (`T = sym`), else the operand unchanged.

**Needs.**
1. Only a non-lval TEMP vreg is looked through.
2. The TEMP has exactly one definition, and it is an ASSIGN whose source carries no vreg (symbol / stack slot / constant).
3. The source is the same value at every place the caller compares it (the copy is not stored through, the TEMP is not reused).

**Checked by.**
1. line 176.
2. line 178 (has_single_def), line 180-181 (def found before the end of the function), line 184 (ASSIGN), line 187 (source without vreg).
3. line 178: one definition of a TEMP, and a STORE through `T` does not change `T`; nothing else.

**Tried.** p5_share.c (copies `p = g.x`, `t = s->x` as VAR bases: left alone, line 177), p9_canon.c (`(&a[0])[i]`, `(a+0)[i]`, `(&loc[0])[i]`, `(loc+0)[i]` against `b[i]`): same at every level. Lines 186-189 (the look-through itself) did not run: every copy of a constant address was already folded to the symbol or held in a VAR.

**Open.** The success path (return src, line 189) was never reached by a program; its correctness rests on the reading of lines 176-188 only.

## `iv_same_base`

- hash: 455e6a0263
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Decides whether two derived-IV bases are one address, so that two walks share a pointer.

**Needs.**
1. Both sides canonicalised the same way (iv_canon_base on each).
2. Tag and lval-ness equal.
3. IMM32 / STACKOFF: the immediate equal; VREG: the same vreg (and a real one).
4. No other tag compares equal (symbol vs vreg vs stack slot).

**Checked by.**
1. lines 194-195.
2. line 198.
3. line 201; line 206 (`va >= 0 && va == vb`).
4. line 208 (`return 0`).

**Tried.** p5_share.c: four scaled walks on `g.x` (direct and through a copy), `s->x`, `s->y` -- same at every level; the line 202-208 vreg branch ran. p9_canon.c: `&a[0]`/`a+0` against direct `a`, local `loc` forms against `b`: same.

**Open.** Two STACKOFF operands with the same offset but a different meaning (a slot holding an address vs the variable itself) would compare equal: lval-ness is compared, `is_local`/`llocal` is not. No program found that produces it; the look-through of iv_canon_base never fired.

## `iv_loop_range`

- hash: 5021184c20
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Gives [lo, hi] = the loop's start..end widened by its first and last body instruction.

**Needs.** None beyond the types (body_instrs sorted ascending, num_body_instrs consistent with them -- the loop finder's job).

**Checked by.** NOTHING (lines 217-223 only read the IRLoop fields).

**Tried.** Nothing attacked: a wrong range can only make the scans in iv_read_reachable_outside, iv_limit_reg_invariant and iv_ctr_eliminable_list_ex look at the wrong instructions, and every program below (p2, p5, p6, p9, p10: rotated and un-rotated loops, a loop with an `if (...) break`) agreed with the hosts.

**Open.** Lines 220-222 (a detached body before start_idx or past end_idx) ran in no program.

## `iv_limit_reg_invariant`

- hash: 0ef77e8e53
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Decides whether the register R of `CMP iv, R` may serve as the loop's trip limit: no instruction of the loop defines it and nothing can reach it through its address.

**Needs.**
1. R is a plain, not 64-bit, vreg value (not an lvalue dereference, not none).
2. If R is a VAR: its address is never taken (flag, or a LEA of it anywhere in the function), so no store through a pointer, no call and no nested function writes it.
3. No instruction inside the loop range defines R.
4. `loop` is the loop whose CMP is rewritten (NULL refuses, line 326).

**Checked by.**
1. line 326.
2. lines 331-333 (flag, LEA between indices 1 and n-2).
3. lines 336-344.
4. line 326; `iv_ctr_eliminable` passes NULL on purpose (iv_analysis.c: iv_ctr_eliminable); `sr_iv_cmp_jumpif` passes the loop (iv_strength_reduction.c).

**Tried.** p2_mla.c, p5_share.c, p9_canon.c (`for (i = 0; i < n; i++)` with n a parameter): lines 335-346 ran, same at every level. p6_limit.c (`int m = n; h(&m); for (i < m) a[i]`): the limit is reloaded in the loop, refused, same. p3_idxaddr.c, p4_lea0.c, p10_copy.c: same.

**Open.** A write to R in the loop that leaves no instruction with R in its dest slot: the LEA scan starts at index 1, so a LEA at instruction 0 is not seen -- no program reaches that (a LEA of &m needs m's initialisation first). Line 344 (a definition found in the loop) ran in no program.

## `iv_ctr_eliminable_list_ex`

- hash: b2e6a9d401
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Decides whether the loop counter may go: inside the loop it may be read only by the whitelisted instructions, an indexed access, the `T = V` copy just before the increment, and up to two CMPs; outside the loop only where the counter is still reachable.

**Needs.**
1. The range scanned is the whole loop (with `loop`), and nothing outside it can still read the counter.
2. Every whitelisted index really is an instruction the transform takes over (the SHL/MUL, an affine `iv - k`).
3. A LOAD_INDEXED / STORE_INDEXED reading the counter uses it as the index, not as the base.
4. An ASSIGN reading the counter within 3 instructions before the increment is a copy-through temp whose old value stays correct.
5. A CMP counts only with the counter as src1 and an immediate or an invariant register limit.
6. No other src1/src2/MLA-accumulator read of the counter anywhere in the range; at least one CMP.
7. The answer "yes" is safe only as a gate: `try_eliminate_iv_counter` repeats a whole-function use count before it removes anything.

**Checked by.**
1. line 367 (iv_loop_range), line 368 (iv_read_reachable_outside).
2. NOTHING here -- the callers fill `allow` (iv_analysis.c: find_derived_ivs, passes 1-3).
3. line 388 (src2 only; a base slot falls through to line 410/412, which do not look at dest).
4. lines 392-394. A copy to a variable is a LOAD op in this IR (p1_last.c: `V0 <-- V2 [LOAD]`), so it is refused by line 410: checked by the operand form, not by this function.
5. lines 400-403, with iv_limit_reg_invariant for a register.
6. lines 410-413 (src1, src2); the accumulator slot is NOT read here; line 415 (`cmp_count > 0`).
7. iv_strength_reduction.c: try_eliminate_iv_counter lines 842-896.

**Tried.** p1_last.c (`last = i` beside `a[i] = 7`, then `return last`): counter kept, same. p2_mla.c (`b[i] = a[i]*k + i`, the counter as an addend): same. p6_limit.c (`if (i == 5) {...break;}` with two CMPs): same. p8_esc.c (`q = a + i`, whole-function form): same. p3_idxaddr.c, p10_copy.c: same.

**Open.** The accumulator of an MLA/SMLA/UMAAL and the base slot of an indexed access are not read at lines 410-413, and try_eliminate_iv_counter has the same two holes. At the IV pass the MLA is not fused yet (p2_mla.c: MUL then ADD), so the gap is unreachable from C as far as tried; an MLA formed earlier, or a pointer-typed counter used as the base of an indexed access, was not obtained. The window here is 3 instructions, in try_eliminate_iv_counter 2: a copy at -3 passes this gate and is then refused there (lost work only). Lines 369, 375-377, 394-395 ran in no program (a read reachable outside a loop, NOPs, the copy-through).

## `iv_ctr_eliminable_list`

- hash: 1a07ab5727
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  The loop form of iv_ctr_eliminable_list_ex: reads inside judged by the rules, outside by reachability, the register limit judged in the same loop.

**Needs.** None beyond the types (it passes `loop` for both roles; iv_ctr_eliminable_list_ex needs the loop to be the one rewritten).

**Checked by.** NOTHING beyond the types; both callers in iv_analysis.c (find_derived_ivs) pass the loop being transformed.

**Tried.** p2_mla.c, p5_share.c, p9_canon.c, p10_copy.c: both lines ran, same at every level.

**Open.** Nothing.

## `iv_ctr_eliminable`

- hash: 067f0af738
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  The whole-function form of iv_ctr_eliminable_list_ex with up to two whitelisted indices: any read of the counter anywhere counts, a register limit is never accepted.

**Needs.**
1. Up to two allow indices, negative ones skipped.
2. With `loop` NULL a register limit is refused (iv_limit_reg_invariant line 326), so only `CMP iv, #imm` counts.

**Checked by.** 1. lines 430-433. 2. line 431 (NULL passed as loop).

**Tried.** p2_mla.c (`iv_ctr_eliminable_list` ran with `CMP V1, P0`, whole-function form with the same limit: refused there by NULL, same), p4_lea0.c, p6_limit.c, p8_esc.c, p10_copy.c: same at every level.

**Open.** Lines 431-433 ran in no program (no allow index given).

## `iv_vreg_canon`

- hash: 509af12d16
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Tells whether a vreg is canonically encoded (its type and position re-encode to itself).

**Needs.** None beyond the types; "no" only sends iv_div_addr_is_dereffed to its linear scan.

**Checked by.** NOTHING beyond the types.

**Tried.** No program: a wrong "no" costs a scan, a wrong "yes" needs an encoding TCCIR_ENCODE/DECODE disagree on.

**Open.** Line 499 (a non-canonical dereferenced vreg) ran in no program.

## `iv_scan_free`

- hash: 52aedf2692
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Frees the three scratch arrays of an IVScan.

**Needs.** None beyond the types (tcc_free accepts NULL; find_derived_ivs has no early return between the allocations and line 1457).

**Checked by.** NOTHING beyond the types.

**Tried.** Nothing (it ran in every program under ASan with no report).

**Open.** Nothing.

## `iv_deref_vreg_at`

- hash: 23aeb7f983
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Gives the vreg a LOAD/LOAD_INDEXED reads through or a STORE/STORE_INDEXED writes through, or -1.

**Needs.** None beyond the types (the address slot is src1 of a load, dest of a store; "no" only loses a deref).

**Checked by.** NOTHING beyond the types.

**Tried.** p1_last.c, p2_mla.c (loads and stores, plain and indexed): both branches ran, same at every level.

**Open.** Nothing.

## `iv_div_addr_is_dereffed`

- hash: 6a2f56f538
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Tells whether a derived address value is ever loaded or stored through (a bitmap over the function, built once per scan).

**Needs.**
1. `dest_vr < 0` is "no".
2. The bitmap covers every instruction of the function, indexed [type * stride + position] with stride > every position.
3. The IR is not modified between the build and the last query.
4. A non-canonical vreg anywhere sends every query to the linear scan.

**Checked by.**
1. line 487.
2. lines 493 and 507 (both `j < next_instruction_index`), lines 500-501 (max position), line 506 (8 * stride bytes: room for 8 types).
3. find_derived_ivs (iv_analysis.c): read-only until line 1457; no return between (checked: the only returns before are in helpers).
4. lines 498-499 and 515.

**Tried.** p1_last.c, p2_mla.c, p3_idxaddr.c, p5_share.c, p8_esc.c, p10_copy.c (scaled and unscaled addresses, a walk address stored as a value): same at every level.

**Open.** Lines 487, 499, 520-523 (negative vreg, a non-canonical deref, the linear scan) ran in no program. A wrong "no" only sends a scaled DIV down the historical path, a wrong "yes" only admits the fourth-pass walk whose uses the transform rewrites anyway: seen as a gate on profit, not on correctness.

## `iv_scaled_deref_pure_walk`

- hash: 1cfd7cd72d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Decides whether a scaled walk will end in a post-indexed access: every use of the address value is the address slot of a plain INT32 LOAD/STORE with a register value, one of them in the loop, stride 1..255.

**Needs.**
1. The pass is not disabled and the stride fits the post-index immediate (1..255).
2. Every LOAD/STORE whose address slot is the value has INT32 address and value, a register (non-lval) value, and for a load the same signedness on both.
3. No other read: src1, src2, a STORE/STORE_INDEXED/STORE_POSTINC/FUNCPARAMVAL dest, an MLA accumulator.
4. At least one qualifying access lies in `start_idx..end_idx`.

**Checked by.**
1. lines 549-552.
2. lines 569-576.
3. lines 581-583, 589-592, 593-599, 601-602.
4. lines 577-578, 604.

**Tried.** p8_esc.c (`q = a + i` stored into a global, `*q`; `c[i]` beside `*p`): the escape at line 589, same. p2_mla.c, p5_share.c, p9_canon.c (plain INT32 stores through the walk address, the viable shape): same.

**Open.** In-loop uses of the address value in an inline asm input or a nested call argument are caught by the generic src1/src2 test only if the op has those slots (ASM_INPUT, CALLARG_*): not checked in the source, no program. The loop test of line 577 ignores a detached body (iv_loop_range): that refuses a walk, lost work only. Lines 550-552, 583, 592, 599, 602 ran in no program.

## `iv_scaled_deref_postinc_viable`

- hash: 5d7a516576
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Admits a scaled deref walk when the walk is pure and the counter goes away with the given instructions whitelisted.

**Needs.**
1. iv_scaled_deref_pure_walk holds for the value and stride.
2. The counter is eliminable with the whitelisted SHL/MUL or MLA index (up to two, negative skipped).

**Checked by.** 1. line 610. 2. lines 615-619 (iv_ctr_eliminable_list).

**Tried.** p2_mla.c, p5_share.c, p9_canon.c (line 610 ran, the second index is -1 at every call site): same at every level.

**Open.** Line 618 (a second allow index) is dead: find_derived_ivs passes -1 for allow_b at all three call sites.

## `iv_find_by_vreg`

- hash: 631f963f8f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Gives the index of the induction variable with that vreg, or -1.

**Needs.** None beyond the types.

**Checked by.** NOTHING beyond the types.

**Tried.** Nothing (ran in every program, including the -1 return, line 628, in p2, p3, p6, p10).

**Open.** Nothing.

## `iv_vreg_defined_between`

- hash: 63114f3875
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Tells whether an instruction strictly between two indices defines a vreg in its dest slot.

**Needs.**
1. The two indices are in straight-line order (lo before hi, one run of instructions).
2. "Defines" covers every way the counter changes: a dest slot holding the vreg, an lvalue dest included.

**Checked by.**
1. NOTHING here; iv_find_through_copy (iv_analysis.c), whose comment accepts straight-run shapes only.
2. line 640 (slot holds the vreg, lval or not).

**Tried.** p10_copy.c (`s += a[i++]` with `i` used after the loop; `j = i; b[j]` inside the loop): lines 635-642 ran, same at every level. p3_idxaddr.c (`int idx = i; if (flag) set(&idx, 1); a[idx]`): a copy of the counter changed through its address between the copy and the use -- same; the copy is a LOAD op there, so the copy-through path was not entered.

**Open.** A counter written through its own address between the copy and the use has no dest slot; iv_find_through_copy does not check the address-taken flag itself (the loop finder may refuse such a counter: not read). Lines 639 and 643 (a definition found; the clean "no") ran in no program.

## `iv_find_through_copy`

- hash: fe38d0f35e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the IV named by iv_vr, or of the IV that the ASSIGN/STORE defining iv_vr before idx copies, else -1.

**Needs.**
1. The defining instruction found is the one that reaches idx (the copy is the only def of iv_vr that can reach the use).
2. The copied vreg is an IV, and holds the same value at idx as at the copy (not redefined between).
3. The copy is inside the loop, so the copy tracks the counter and is not a loop-invariant snapshot.

**Checked by.**
1. NOTHING when iv_vr has several defs: tcc_ir_find_defining_instruction takes the nearest def before idx in linear order, so a def on another path or later in the loop body (a use reached by a back edge) is not seen. Only ASSIGN/STORE copies are accepted (VAR to VAR copies appear as LOAD, which is rejected).
2. Line 669 iv_vreg_defined_between(src_vr, def, idx), linear order only. IV found by line 659.
3. NOTHING: a copy made before the loop, with the IV update after idx, passes line 669.

**Tried.**  a2 to a6 (iv_analysis copy shapes): a pre-loop `j = i`, a loop-carried `j = i; i++` copy, a two-armed `t = 5 / t = i`, a MUL-scaled variant and a ternary SELECT. All "same". In those programs VAR-to-VAR copies lowered to LOAD, and the copy never reached lines 658-671 as an ASSIGN of an IV. Only the postinc-temp form (`T = V [ASSIGN]` then `V = T+1`) reaches it, and that is covered by line 669 and the docs/bugs report cited in the comment.

**Open.**  Whether a TEMP copy with several defs (conditional or loop-carried ASSIGN from an IV) can be produced; none was.

## `iv_vreg_use_count`

- hash: 0b61b3c9c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts src1/src2 reads of vr (plus store dests when asked) outside instruction skip, stopping at `enough`.

**Needs.**
1. Every read of vr is counted (all operand slots, all ops).
2. The wrap-around walk covers every instruction except skip.

**Checked by.**
1. Lines 688-695: src1, src2 and, only with with_store_dest, the dest of STORE/STORE_INDEXED/STORE_POSTINC. The SHL-result call (line 958 of the caller) passes with_store_dest=0, so a SHL temp used as the pointer dest of a store is not counted. NOTHING further.
2. Lines 682-686: k runs n times, j==skip skipped; correct.

**Tried.**  Could not build a valid program: the SHL temp would have to be both added to a base and used as a store pointer, and a shifted counter is not a valid address. a1 to a6 gave "same".

**Open.**  The with_store_dest=0 case for a SHL temp that is a store base; likely unreachable.

## `iv_find_shl_mul_def`

- hash: 6d24cef11b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the body index of the first in-loop SHL/MUL defining TEMP operand t, if no body instruction up to it is at or past i; else -1.

**Needs.**
1. That SHL/MUL is the def of t that reaches i (t has no other def, SHL/MUL or not, in between).
2. The def precedes i in linear order.

**Checked by.**
1. NOTHING: the table keeps the first SHL/MUL def, and non-SHL defs of t are not looked at. Temps are normally single-def, so this is only a doubt.
2. Line 744 (body_max[j] < i) and line 749 for the non-canon path.

**Tried.**  a1, a6 (SELECT/ternary shape) reached lines 740-745; the temp was single-def. "same".

**Open.**  A TEMP with two defs (inlining or unrolling output) was not constructed. Lines 746-756 (non-canon vreg) never ran.

## `iv_read_reachable_outside`

- hash: 992bb43cc9
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if `iv_vr` may be address-taken or read along any control-flow path leaving `loop`, or 0 if `iv_vr` is dead on every exit.

**Needs.**
1. `iv_vr` is not address-taken anywhere in the function (including `LEA` at index `0` or `n-1`, `&iv_vr` in `ASSIGN`/`STORE`/`FUNCPARAMVAL`, and nested-function static-chain capture via `tcc_ir_vreg_flag_addrtaken_get`).
2. Every exit from `[lo, hi]` is enqueued: `JUMP`/`JUMPIF` leaving `[lo, hi]`, fall-through past `hi`, `IJUMP`, `SWITCH_TABLE`, and `INLINE_ASM` (`asm goto` exits).
3. Every outside instruction reachable from an exit checks all operand slots that can read `iv_vr` (`src1`, `src2`, `MLA` `accum`, `STORE_INDEXED` base, `ASM_INPUT`, `RETURNVALUE`) BEFORE killing the path on a direct redefinition (`continue`).
4. Indirect writes through `iv_vr` (`d.is_lval` non-local) or paths re-entering `[lo, hi]` conservatively return 1, and every successor of `k` (`JUMP`, `JUMPIF`, fall-through, `IJUMP`, `SWITCH_TABLE`, `asm goto`) is walked.

**Checked by.**
1. Line 231 calls `ir_opt_vreg_address_taken_between(ir, iv_vr, 0, n - 1)`, which loops `start_idx + 1 .. end_idx - 1` (NOTHING checks index `0` or `n - 1`, `StackLoc` `&iv_vr` in non-`LEA` ops, or `tcc_ir_vreg_flag_addrtaken_get`).
2. Lines 241-257 handle `IJUMP`, `SWITCH_TABLE`, `JUMP`, `JUMPIF`, and `hi + 1` fall-through; NOTHING checks `INLINE_ASM` (`asm goto` targets) in `[lo, hi]`.
3. Lines 282-301 check `has_src1`, `has_src2`, and `MLA` `accum` before line 289 (`has_dest` redefinition).
4. Lines 265-269, 276-280, 294-300, 303-312; NOTHING checks `INLINE_ASM` (`asm goto` targets) in the outside BFS.

**Tried.**  `out/p07_iv_nested_addrtaken.c` (`same`), `out/p08_iv_asm_goto_exit.c` (`same`), `out/p09_iv_addr_at_idx0_or_assign.c` (`same`, 42/60 lines), `out/p21_iv_switch_and_redef.c` (`same`), `out/p22_insert_realloc_and_switch.c` (`same`, 42/60 lines including `SWITCH_TABLE` outside loop).

**Open.**  In `p07`/`p08`/`p21`, `iv_strength_reduction` already declined `addrtaken`/`INLINE_ASM` loops upstream before calling `iv_read_reachable_outside`, so no miscompile was triggered from the missing `addrtaken` / `asm goto` checks here.
