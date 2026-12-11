# source/opt/ssa/loop/dead_loop.c

## `rewrite_loop_exit_phis_guarded`

- hash: 72139862ee
- status: draft
- report: dead-loop-guarded-narrow-store.md, dead-loop-guarded-address-use.md, dead-loop-guarded-endless-loop.md, dead-loop-guarded-leftovers.md, dead-loop-proves-trip-of-loop-that-never-runs.md
- by: Strata (Qwen3.8-Flash-Next), 2026-12-02
- kind: rewrites

**Says.** When a pure counting loop may run zero times, the value its header phis deliver after the loop is the
preheader constant if the header test fails on its first evaluation and the latch constant if it passes — the rewrite
materializes exactly that as a SELECT on the header CMP's flags and deletes the loop.

**Needs.**

1. The loop is a closed region whose blocks are exactly the run [header, hi], entered only through the header and
   left only by the header's JUMPIF to `exit_target`; deleting [jpf_idx, hi] and jumping from the header to
   `exit_target` preserves every path.
2. No body block reaches the exit block directly: a mid-body break would put a third value (a middle trip's) on the
   exit edge, which no two-armed SELECT can name.
3. The body is pure: no store, call, or volatile access — deleting it changes only values nothing outside reads.
4. The header's first non-NOP instruction is the CMP and the next non-NOP is the JUMPIF, so `info->cmp_idx` /
   `info->jpf_idx` are still the header's terminators and the header holds nothing else.
5. Each candidate phi's latch operand computes the same constant on every trip (its SSA def is one copy chain ending
   at an immediate, and it really executes on each trip), and its preheader operand resolves to a constant too.
6. If the loop runs at all, the candidate's exit value is the latch constant for every trip count >= 1; for zero
   trips it is the preheader constant.
7. The candidate has no instruction use inside the loop (its mid-loop values are unobservable once the body dies)
   and no phi use outside the header.
8. No other header phi — the IV phi and any phi this function skipped (operand not constant, btype not
   lowerable) — is read after the loop: the latch-edge drop makes every one of them read its entry value, which is
   the exit value only for zero trips.
9. No TEMP defined in the overwritten or NOPed region [jpf_idx, hi] is used outside it; phi-uses at in-loop blocks
   are fine because those phis die with the body.
10. `entry_tok` is the exact inverse of the JUMPIF's condition token, so the SELECT takes `c_latch` iff the first
    CMP evaluation would have entered the loop.
11. The flags of the preserved CMP are live at every one of the `num_cands` SELECTs: nothing between `cmp_idx` and
    the last SELECT clobbers them, and each SELECT's lowering consumes the flags without clobbering them for the
    next SELECT.
12. The immediates built with `irop_make_imm32` carry the candidate's value at the phi's width — no truncation.
13. `num_cands` SELECT slots plus one JUMP slot exist from `jpf_idx` to `hi`, and the `MAX_CANDS` cap is an
    all-or-nothing bail, never a partial rewrite.
14. `exit_target` is read before the JUMPIF's slot is overwritten with the first SELECT, and is a real instruction
    index.
15. The new TEMP vregs have vinfo entries (def_instr = their SELECT) before any consumer reads them.
16. The preserved CMP, reading the IV phi whose latch operand was just dropped, still evaluates the first-trip
    comparison (init vs bound) — that is what the SELECT's condition must be.
17. Every use of a candidate outside the loop is moved to the SELECT: after the edge is dropped the phi is the preheader value.
18. A moved use keeps its own width and sign; the value operand of a STORE_INDEXED decides the width of the store.
19. The loop ends for every value of the bound.
20. No body instruction writes memory, whatever its opcode: an ALU result may go straight into a frame slot.
21. A second rewrite in the same run still finds a true CFG and true use lists: the loops and the CFG are computed once.

**Checked by.**

1. `dead_loop_body_hi` (100-201), re-run here at 669: the predecessor closure plus `in_loop[b] != inside` (168-174)
   forces the marked blocks to be exactly the contiguous run [header..hi]; the successor scan (177-182) allows no
   outside successor but `exit_block`; 185-193 rejects IJUMP / SWITCH_TABLE / SWITCH_LOAD / RETURN / jumps past the
   last instruction; 129-138 require `0 <= exit_target < num_instrs` and that it starts a block.
2. The caller `ssa_opt_dead_loop` (1347, `loop_has_mid_body_exit`) with the same `hi` (1346 — same function, same
   inputs, no IR change in between, so 669 recomputes the same value).
3. The caller: 1321 (`func_has_volatile_access`) and 1337 (`loop_body_has_side_effects`); stores re-checked here at
   755-757. Both go by opcode only, see 20.
4. `analyze_loop_entry` (296-337), run by the caller at 1341 before anything is modified; 305 rejects a header that
   does not open with a CMP, 329-336 that the next non-NOP is the JUMPIF; `info` is passed in unchanged.
5. 698-701 with `resolve_const_through_copies` (52-71): TEMP-only, def_count == 1, ASSIGN chain to an immediate.
   Single latch: a candidate needs `phi->num_operands == 2` with one operand from `latch_block` (685-695), and the
   IV phi is checked the same way in `analyze_loop_entry` (354) — a phi carries one operand per header pred edge,
   so the header has exactly the preheader and `latch_block` as preds; the latch operand's def dominates the latch
   block, so it runs on every trip.
6. The argument in 5 plus 783-838: `sel_cond = entry_tok` is true exactly when the first CMP evaluation enters the
   loop, i.e. trip count >= 1; the then-arm is `c_latch`, the else-arm `c_pre`. Tested for 0, 1, 2 and 3 trips
   (t7, t10, t12, t13 below).
7. 707-715.
8. 733-740: every non-candidate header phi must pass `dl_uses_confined` or the whole rewrite returns 0. Tested:
   t2 (IV live out), t4 (phi with non-constant latch operand live out) — both bail, output correct.
9. 751-781.
10. `dl_invert_cond_token` (251-266) maps all six comparison pairs of tcc.h:3279-3292 (ULT/UGE, EQ/NE, ULE/UGT,
   LT/GE, LE/GT); the default `tok ^ 1` inverts 0x98/0x99 (Nset/Nclear) correctly. Tested through the real
   compiler: signed `<` (t7, t9-t13), unsigned `<` (328_ssa_dead_loop_runtime_bound.c), `!=` / EQ entry (t11),
   `>` (t13).
11. NOTHING here (it is a codegen fact): `tcc_gen_machine_select_mop` (arm-thumb-call.c:4401) emits
   `IT <cond>; MOV; MOV` against the live CMP flags (a constant that needs several instructions is loaded before the IT,
   `mach_ensure_in_reg`; tested with four SELECTs of 32-bit constants) — IT and predicated MOV do not modify flags, so a following
   SELECT sees the same flags; the CMP→SELECT SUBS+IT peephole (codegen.c:4942, 5657-5745) consumes at most one
   `#1/#0` EQ/NE SELECT and also leaves flags intact. Nothing sits between `cmp_idx` and `jpf_idx` but NOPs (4).
   Tested: t12 emits four SELECTs after one CMP, t7 two, t11 the peephole shape plus a second candidate — all
   correct.
12. The SELECT's own immediates only; the uses are 18. 688 `irop_btype_select_lowerable` (tccir_operand.c:1785-1789) admits only INT32/INT16/INT8, whose consumers
   read at most 32 bits, and `(int32_t)c` keeps the low 32 bits. Tested: t5 (short candidates, negative constants).
13. 743-748 (slot arithmetic) and 717 (`return 0` on the 5th candidate, not a partial rewrite). Tested: t12 —
   f4 gets exactly four SELECTs, f5 bails; both print the correct values.
14. 798-801 (`/* Capture the exit target before clobbering the JUMPIF */`) and 1 (129-138 in `dead_loop_body_hi`).
15. 783-796 (`tcc_ir_vreg_alloc_temp`, `ssa_opt_vinfo_grow`) and 832-837 (def bookkeeping).
16. `ra_resolve_phis` (regalloc_phi.c:642) materializes every remaining phi as copies before register allocation,
   and `phi_simplify` replaces single-operand phis with their operand (opt/ssa/include/opt/ssa/phi.h:19), so the
   preserved CMP reads the IV's initial constant — the first-trip evaluation. Visible in every guarded test: the
   zero-trip arm (`f(0)`) prints the preheader value.
17. NOTHING: `dl_subst_uses` (445) skips `is_lval` sources, STORE destinations and the MLA accumulator, and 874-876 goes on when it
    reports no hit.
18. NOTHING: 869 passes `adopt_width` = 0; `rewrite_loop_exit_phis` (546) passes 1.
19. NOTHING: the rotated arm has `dl_cond_terminates` (1009), this one no test.
20. NOTHING: 759 skips a destination without a vreg, which is what a STACKOFF destination is.
21. NOTHING: the caller (1333) goes on with the old CFG and loops. The dead blocks stay in it as successors and predecessors.

**Tried.**

- t7.c (two candidates, parameter bound; `TCC_DISABLE_PASS=ssa:loop_rotate` keeps the un-rotated shape): the guarded
  arm fires — two `SELECT cond=0x9c` after the CMP — and QEMU prints 13 / 79 / 78 for 0 / 3 / 1 trips, matching
  gcc -O0.
- t9.c, t10.c, t13.c (`while (i < n)` with `i = i + 1` written as an assignment, and `while (i > n)` with `i - 1`
  — shapes `ssa:loop_rotate` declines, so they reach the guarded arm in the normal pipeline): SELECTs emitted by
  `ssa:dead_loop`, output identical to gcc at -O0/-O1/-O2/-Os, zero-trip and multi-trip.
- t12.c (4 candidates vs 5): four SELECTs share one CMP's flags (condition 11 at MAX_CANDS); the 5-candidate loop
  bails; both correct at every level.
- t11.c (`i != n`, EQ entry, a `#1/#0` candidate — the CMP+SELECT peephole shape — plus a second candidate):
  correct at every level.
- t2.c, t4.c (IV live out; phi with a non-constant latch operand live out): the rewrite bails via 733-740, output
  correct.
- t14.c (a non-candidate phi `a = a + 1` used only inside the loop does not block the candidate rewrite): correct.
- t15.c (volatile read in the body): no rewrite at any level (caller guard 1321), correct.
- t1.c, t8.c (global-bound and nested-loop variants): in the normal pipeline `ssa:loop_rotate` rotates them first
  and the rotated arm or a bail handles them; correct at every level. All programs also ran clean under gcc -O0.
- Need 10 and 11 with other comparisons: `<`, `<=`, `>`, `>=` on int, unsigned, long long and unsigned long long and `!=` on
  long long, bounds on both sides of the start value: correct, SELECTs emitted.
- Need 17, MLA: `a + x * y` is still MUL and ADD when the pass runs; correct.
- Need 20: `_Complex int`, a union and a struct written in the body: the value reaches the variable by a STORE each time, so the
  loop stays; correct.
- Need 20, why nothing broke: an ALU result goes straight into a slot only for a temporary of the frontend (the parts of
  `p + p`). The value reaches the variable by STOREs in the same trip, and `loop_body_has_side_effects` refuses those. Tried with a local,
  a pointer to it, an inlined function and a variable read only when n > 0.
- Need 21: two loops one after the other, a loop inside a loop, with the inner variable read and not read by the outer one: correct,
  SELECTs emitted.
- Stale CFG and NOPed uses after the pass: `TCC_IR_VERIFY=1` is silent on 11 programs of this card.

**Settled.** A constant outside int32 cannot matter: the candidate is at most 32 bits wide (12). `mapcc` knows 12 tokens, the six pairs
and TOK_Nset / TOK_Nclear, and `dl_invert_cond_token` inverts all of them. An instruction that reads a candidate twice (`a * a`) leaves one
stale entry in the phi's use list and one too few in the SELECT's: `a * a`, `a + a`, `a ^ a` came out right, the count is wrong all the same.

**Open.** Whether a pass that asks for `use_count == 1` (reassoc.c:184, narrow.c:105, gvn.c:1150) can be misled by that count.
Whether a later change of the frontend or a pass puts an ALU result into the slot of a variable (need 20). The x86_64
backend's SELECT (need 11) was not tried. `goto *p` and `asm goto` cannot occur: no SSA is built for such a function (`ssa.c:156`, 2026-12-03).

- verified: Claude Opus 5.5, 2026-12-02: needs 17-21 were missing, 17, 18 and 19 are bugs; the fault of `analyze_loop_entry` and the one
  of ssa:sccp were found on the way. First phase of the review is done; the compiler is not fixed.

## `try_kill_rotated_loop`

- hash: e411ef0ef8
- status: draft
- report: dead-loop-endless-loops-proven-and-rotated-arm.md
- by: Claude Opus 5.5, 2026-12-03
- kind: rewrites

**Says.** A pure bottom-tested counting loop whose live-out values are constants may run its body once.

**Needs.**
1. The loop has one entry, one latch and one exit, the latch's fall-through.
2. The body has no effect, and every value read after it is the same after trip 1 and trip N.
3. The loop ends for every value of the limit.
4. The CFG and the use lists are still true after an earlier loop of the run was rewritten.

**Checked by.**
1. `dl_collect_body`, `dl_only_latch_exits`, `dl_single_latch`, from the CFG; the detector's range is used for `header_idx` and `end_idx` only.
2. `dl_body_has_side_effects`; `dl_collect_varying_defs` with `dl_any_cand_read_outside`. A destination without a vreg is skipped
   before the `is_lval` test: an ALU result put straight into a slot would pass, NOTHING here (the same as need 20 of `rewrite_loop_exit_phis_guarded`).
3. `dl_cond_terminates`, for step 1 only. See the report.
4. NOTHING; only a back edge goes, so the old CFG has too many edges, not too few.

**Tried.**
- The pass changed the loop, output right: one constant out, nested loops with a constant out of the inner one, two loops in one run.
- The pass left the loop alone, output right: an array element updated in the body (a STORE each time), a value of the previous trip read after the loop, a conditional constant, an early exit.

**Open.** Need 2 with an ALU result in a slot: no program found. 64-bit counters in this arm.

The proven arm (`rewrite_loop_exit_phis`, `try_kill_loop_body`) was attacked with nine functions whose limit becomes constant after `ssa:sccp`: int, char, short, long long and float results,
the counter read after the loop, a second loop behind it. Right, with five rewrites seen. A header that compares `*p` does not match: the dereference is a LOAD of its own in front of the CMP.

## `rewrite_loop_exit_phis`

- hash: 425f3db787
- status: draft
- report: dead-loop-proves-trip-of-loop-that-never-runs.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  For a header phi with two operands whose latch operand is an int/pointer-sized constant and which has no use inside the loop,
replaces every instruction use (after the loop) of the phi result by that constant; phi uses keep the vreg. Returns the number of phis changed.

**Needs.**
1. The loop runs at least once, so the phi value at exit is the latch value, not the preheader value.
2. The only way out is the header's exit branch (a use after the loop is reached only through it).
3. The phi has exactly two operands, one from the latch block, the other the single entry.
4. The latch operand is a constant on the latch edge (single-def temp, chain of copies to an immediate).
5. No instruction use of the phi inside [start_idx, hi]; a phi use in the header counts as in-loop.
6. The constant survives the 32-bit immediate: 64-bit and FP phis are skipped; narrow phis take the use-site width.

**Checked by.**
1. NOTHING in the function; caller ssa_opt_dead_loop takes `info.proven_runs` from analyze_loop_entry 411-422, which is wrong for unsigned compares (known bug).
2. dead_loop.c 1347 loop_has_mid_body_exit and dead_loop_body_hi (called at 478 and 1346).
3. 485, 490-497.
4. 499 (resolve_const_through_copies 56-76: TEMP only, def_count <= 1, ASSIGN of non-lval immediate).
5. 507-521.
6. 525-533 (skip), 546 (dl_subst_uses with adopt_width).

**Tried.**
1. a1.c, a3.c: `unsigned i = 0xFFFFFFFF; i < 5` loop that never runs, x set to 7 in it: tcc -O2/-Os return 7 instead of 1 (hit, needs ssa:loop_const_sim, first_iter_exit, loop_rotate, sccp disabled; at default passes earlier passes fold the loop). Known bug dead-loop-proves-trip-of-loop-that-never-runs.md.
2. d2.c (use before overwrite in loop, nested loop), d3.c (down-counting, <=, i used after the loop): same.
Narrow phis (d1.c, e1.c: unsigned char = 200 / 300, short = -3): d1 same but the rewrite lines did not run; e1 missed.

**Open.**  Weak: at default passes the function almost never runs (loop_const_sim, first_iter_exit and sccp fold constant-trip loops first), so
everything here was attacked with those passes disabled, and even then lines 536-555 (the rewrite) ran in few programs. Condition 6 for narrow
types (latch constant wider than the phi type, e.g. 300 into unsigned char) was not reached. Condition 1 for unknown but loop-invariant bounds is
handled by the guarded sibling, not looked at.

## `try_kill_loop_body`

- hash: 6ff5e318e6
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Returns 1 and deletes a loop whose header is `CMP; JUMPIF` and whose body is pure: it NOPs the CMP and every
instruction from `jpf_idx + 1` to `hi`, turns the JUMPIF into an unconditional JUMP to `exit_target`, and drops the header phi's
operands on the two dying edges; returns 0 and changes nothing when a precondition fails.

**Needs.**
1. `hi` is the true end of the natural loop: every path from the header stays inside `[header_idx, hi]`, the header's exit branch
   is the only way out, and no jump in the body leaves the range or enters it from outside.
2. The first non-NOP instruction at or after `loop->header_idx` is a CMP, and the next non-NOP after it is the leaving JUMPIF.
3. `exit_target` is the index of a real block start, and that block is reached only by leaving the loop.
4. The loop runs at least one trip (otherwise the preheader value, not the latch value, is what survives).
5. The body has no observable effect: no store, call, asm, volatile access, VLA, trap or non-local control transfer.
6. No body instruction writes memory through a dest operand on an opcode that is not a STORE (an lval or stack-offset dest on a
   non-STORE op).
7. No body instruction writes a vreg other than its own dest (LOAD_POSTINC updates its pointer).
8. Every value defined in the body is a TEMP and is used only inside the loop.
9. No header phi value is used outside the loop: no instruction use at an index above `hi`, no phi use in a block other than the
   header.
10. No phi of a non-header in-loop block is used after the loop.
11. The header phi's operands on both dying edges (preheader into the body, latch into the header) are dropped before the
    instructions are NOP'd, and no other edge into the header is left alive.
12. Exactly the instructions in `[jpf_idx + 1, hi]` are NOP'd, and the CMP and the JUMPIF's condition operands are removed with
    them.
13. Nothing else can enter the body region: a computed jump or `asm goto` landing inside `[jpf_idx + 1, hi]` would run NOPs.
14. The loop has no exit from inside the body.
15. The loop terminates (a killed endless loop would become a fall-through).
16. The use lists walked by `ssa_drop_phi_edge` and `ssa_opt_nop_instr` record every operand position of every NOP'd instruction.

**Checked by.**
1. dead_loop.c:568 (with `dead_loop_body_hi`, dead_loop.c:100-201)
2. dead_loop.c:574-585, 587-594
3. dead_loop.c:596-597 and `dead_loop_body_hi` dead_loop.c:126-138
4. caller `ssa_opt_dead_loop` dead_loop.c:1345-1349 through `analyze_loop_entry` dead_loop.c:411-422
5. caller `loop_body_has_side_effects` dead_loop.c:235-248 and `ssa_opt_dead_loop` dead_loop.c:1321, 1338
6. NOTHING
7. NOTHING
8. dead_loop.c:605-626
9. dead_loop.c:629-632
10. NOTHING
11. dead_loop.c:635-642
12. dead_loop.c:645-649, 652-655
13. NOTHING
14. caller `loop_has_mid_body_exit` dead_loop.c:205-224, called at dead_loop.c:1343
15. NOTHING
16. `source/opt/ssa/engine/use_def.c: ssa_opt_scan_instr_uses` (gaps found only in op4 of opcodes created after regalloc)

**Tried.**
6. Searched every generator for an opcode that names memory in its dest without being STORE/STORE_INDEXED/STORE_POSTINC/BLOCK_COPY:
   none exists before regalloc, and `irverify.c` does not forbid one, so this is a latent hole, not a reachable one.
7. LOAD_POSTINC is the only such opcode; it is created only in `source/opt/ra/regalloc_post.c:1853`, after every SSA pass, and
   `ssa_opt_has_side_effects` whitelists it.
10. `out/c1.c`, `out/c2.c`, `out/d1.c`, `out/d2.c`, `out/e4.c`, `out/e5.c` were dumped to look for a body with a phi in a non-header
   block: `c1`, `c2`, `d1`, `e4` were rotated to bottom-test before `ssa:dead_loop` and `d2`, `e5` got a second exit inside the body,
   so none reached this function (`e4`, `e5` judged `missed`, the others not judged).
13. `goto *p` and `asm goto` into the body were analysed, not judged: the only values that leave a killed loop are latch constants
   (rewritten before the kill) or nothing, so an entry into the NOP'd region cannot change a printed result.
15. Judged `out/a1.c`- `out/a4.c`, `out/g1.c`- `out/g4.c`, `out/e3.c`: 54-55 of 69 lines ran each, all `same`; every kill went through
   lines 635-657, and a killed loop that did not terminate would have shown as a hang or a wrong value.
8, 9, 11, 12. Judged `out/c3.c` (bail at 622, VAR dest), `out/c4.c`, `out/e2.c`, `out/f3.c`, `out/f4.c` (bail at 631, header phi read
   after the loop or by a later phi), `out/f1.c`, `out/f2.c` (bail at 631, 64-bit latch constant): all `same`.
Widths. Judged `out/g1.c`- `out/g4.c` (signed short -300, unsigned short 65535, signed int -5 to unsigned long long), `out/a1.c`-
   `out/a4.c` (unsigned int 0x80000000 to long long, unsigned char 200, signed char -5): all `same`, so the constant the exit-phi
   rewrite installs is right for narrow and cross-signedness uses.

**Open.**
- Lines 638-640 were never run with a first body block other than the header or with `body_first_block == exit_target`: every loop
  with two edges into the header got a second exit inside the body. The block-versus-instruction-index comparison there is already
  filed as `dead-loop-guarded-leftovers`.
- Never executed in any judged program: 570, 577, 582, 585, 589-591, 594, 602, 608, 612, 615, 619, 625. All are early bails or NOP
  skips that the caller already excludes, except 619 (a body dest with no vreg) and 625 (a body value used outside the loop),
  which need a shape that valid SSA did not produce.
- 64-bit and floating latch constants never reach the rewrite: `rewrite_loop_exit_phis` skips INT64/FLOAT32/FLOAT64 phis
  (dead_loop.c:530-536), so `out/f1.c` and `out/f2.c` only exercised the bail at 631.
- `rewrite_loop_exit_phis_guarded` (dead_loop.c:660-840) and `try_kill_rotated_loop` (1180-1300) were read but attacked only through
  `out/e4.c` (killed there, judged `missed`) and `out/d1.c` (killed there, dumped only, never judged).
- `out/b2.c` is my own invalid program (deref of a returned local, `unclean`); `out/b1.c` and `out/b4.c` judged `missed`.
- Conditions 4 and 15 rest on known bugs (`dead-loop-proves-trip-of-loop-that-never-runs`,
  `dead-loop-endless-loops-proven-and-rotated-arm`); no program in this review hit either.

## `resolve_const_through_copies`

- hash: 46dda9ced7
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 and the immediate when `vr` is a single-def chain of TEMP `ASSIGN vreg` copies that ends in an immediate operand; 0 otherwise (after 8 hops too).

**Needs.**
1. Every link is a TEMP with one instruction definition, so the value is the same on every path to the use.
2. No link loads memory (`is_lval`) or stops in something that is not an immediate.
3. The callers that compare or re-emit the value treat it at the right width and sign (int64 from `irop_get_imm64_ex`, IMM32 sign-extended).

**Checked by.**
1. 57-61 (`def_count > 1` is the instruction count; a phi-defined vreg has `def_instr < 0`).
2. 63-73.
3. `dead_loop.c: rewrite_loop_exit_phis` (INT64/FLOAT phi skipped, `ssa_cprop_imm_for_use` at the use) and `dead_loop.c: analyze_loop_entry` (NOTHING: `proven_runs` compares the sign-extended values as signed int64; unsigned entry tests — open report dead-loop-proves-trip-of-loop-that-never-runs.md).

**Tried.**  Nothing new for 3: the unsigned entry case is the open report and was not reproduced.

**Open.**  A chain of copies through a *narrower* ASSIGN (btype of the link differs from the source) is followed without truncating the constant; not seen in a dump (narrow counters come as UBFX, not ASSIGN).

## `loop_max_idx`

- hash: 127e6a18a8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The largest instruction index of the loop: `end_idx` or any of `body_instrs`.

**Needs.**  none beyond the types (`body_instrs` may be NULL/empty, `m` only grows).

**Checked by.**  NOTHING. **Tried.** nothing. **Open.** nothing.

## `loop_has_mid_body_exit`

- hash: a147b01d65
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when a block of the loop other than the header has a CFG successor outside `[header_idx, hi]` (a break to the header's exit).

**Needs.**
1. Every block of the loop is tested: all blocks whose `start_idx` lies in the range are either in the loop or irrelevant. Guaranteed when `dead_loop_body_hi` succeeded (the range is exactly the natural loop); when it returned -1 the caller only wants "is there a break", answer 1 is safe.
2. An exit without a CFG edge (return, computed jump) is not missed.
3. `cfg->instr_to_block[loop->header_idx]` is a valid block.

**Checked by.**
1. `dead_loop.c: dead_loop_body_hi` (the marked blocks are exactly the run); 1347 calls it first.
2. `dead_loop.c: dead_loop_body_hi` (returns -1 on RETURN*, IJUMP, SWITCH_*, jump to the epilogue) — for the rotated arm `dl_only_latch_exits` has the same list.
3. NOTHING (index comes from `tcc_ir_detect_loops`).

**Tried.**  p13.c (g: `for (i=0;i<5;i++) { if (i==5) break; if (c) x=3; }`): same, 11 of 12 lines ran.

**Open.**  When `dead_loop_body_hi` returns -1 the function runs on the detected span only; a mid-body exit by fall-through into a block that starts before `header_idx` (a block shared with code before the loop) is not seen. No program: such a block is not laid out that way.

## `dl_instr_has_side_effects`

- hash: 09b51afed2
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  0 for NOP, JUMP, JUMPIF, CMP, TEST_ZERO, else whatever `ssa_opt_has_side_effects` says.

**Needs.**  Every op that is not one of the five exempt and has an observable effect is a side effect in `ssa_opt_has_side_effects` (calls, stores, asm, alloca); the five exempt ones only move control or set flags.

**Checked by.**  `rewrite.c: ssa_opt_has_side_effects` (op property table); the five by `tccir.h`. NOTHING for "no op outside the table is pure".

**Tried.**  p3, p7, p9, p11, p12, p13-p17: 6 of 6 lines, all same.

**Open.**  Volatile loads are pure here; `ssa_opt_dead_loop` returns early on `func_has_volatile_access`.

## `loop_body_has_side_effects`

- hash: a770d8a15a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when any instruction in `[start_idx, hi]` of the detected loop has a side effect.

**Needs.**
1. The range covers every instruction of the loop (superset is fine: 1 is the safe answer).
2. `start_idx <= hi` and `hi < next_instruction_index` (guarded at 243).

**Checked by.**  1. 238-242 (`dead_loop_body_hi` gives the exact loop, -1 falls back to `loop_max_idx`, which is what `tcc_ir_detect_loops` padded). 2. 243. NOTHING for `start_idx` being valid; it comes from the loop detector.

**Tried.**  p3, p7, p9, p11, p13-p17: same; the return 1 path (246) ran in p15 (float ops lowered to calls).

**Open.**  nothing.

## `dl_invert_cond_token`

- hash: 00264f3de4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The comparison token with the opposite truth value (EQ/NE, LT/GE, LE/GT, ULT/UGE, ULE/UGT; anything else `tok ^ 1`).

**Needs.**  The token is one of the ten comparison tokens.

**Checked by.**  254-263 against `tcc.h:3442-3453` (0x92 ULT, 0x93 UGE, 0x94 EQ, 0x95 NE, 0x96 ULE, 0x97 UGT, 0x9c LT, 0x9d GE, 0x9e LE, 0x9f GT): all ten pairs match. The default (`tok ^ 1`) is only reached for another token: NOTHING.

**Tried.**  p13.c: same, 3 of 13 lines (only `>=S` -> `LT` ran).

**Open.**  The default branch is untested; a non-comparison token in a JUMPIF would give a nonsense token rather than a refusal.

## `dl_uses_confined`

- hash: cfdffab1aa
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when every recorded use of `vr` is an instruction inside `[start, hi]` or a phi of `header_block`; a NULL vinfo counts as no use.

**Needs.**
1. The use lists of the vinfo are complete: every instruction that reads `vr`, and every phi operand, is in `vi->uses` (or `vi` is NULL because the vreg really has no use).
2. `start`/`hi` cover the whole loop (a use inside the loop at an index outside the range is read as "outside": safe) and the header block is the block of the header.
3. A phi of the header that reads `vr` is fine to keep when the latch edge dies: the caller only keeps such phis when they are the rewritten ones.

**Checked by.**
1. NOTHING (built by `use_def.c`, per pass; a temp created after the build has an empty vinfo).
2. `dead_loop.c: dead_loop_body_hi` (hi) and the loop detector (start); 624/630.
3. `dead_loop.c: rewrite_loop_exit_phis` (in-loop use check) and `dead_loop.c: rewrite_loop_exit_phis_guarded` (every non-candidate header phi must be confined).

**Tried.**  Not reached: in 14 programs the header arm that ends in `try_kill_loop_body` did not get past `analyze_loop_entry` unless the loop had a break, and with a break the loop is left alone (p13 g). Nothing ran in this function.

**Open.**  Whether `vi->uses` can miss a use of a temp a later pass re-pointed at the phi's vreg (the comment at 1093 says the lists *over*-report after a NOP; under-reporting is the dangerous direction).

## `dl_subst_uses`

- hash: 91f991f104
- status: draft
- report: dead-loop-guarded-narrow-store.md, dead-loop-guarded-address-use.md
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Replaces the non-lval src1 and src2 of `uq` that read `vr` with `repl` (width/sign adopted from the use when `adopt_width`), returns 1 if any was.

**Needs.**
1. `repl` is the right value for every use: the loop ran at least once and the latch operand is that constant (callers).
2. The use keeps its width and sign (`ssa_cprop_imm_for_use`); a use that is an lval (store through the value, address use) is left alone — and the caller refuses those.
3. No other operand slot of `uq` reads `vr` (MLA accum, SELECT's cc is an immediate): not rewritten, the use stays, nothing is lost.
4. The instruction is not barrel-shift annotated with `vr` in src2 (the substituted immediate would be folded unshifted); the annotation only sits on immediate src2, so the case cannot arise.
5. Replacing src1 of a CMP whose flags are read further away keeps the flags identical (constant vs vreg with that constant): true by 1.

**Checked by.**
1. `dead_loop.c: rewrite_loop_exit_phis` (`analyze_loop_entry: proven_runs`, `resolve_const_through_copies`).
2. 450, 457, 451, 458. The address/lval case: open reports.
3. 448-461 (only src1/src2); NOTHING for the rest.
4. NOTHING (argument from the annotator, see `tcc_ir_set_src2` tripwire).

**Tried.**  Not reached (same as `dl_uses_confined`); the address use and the narrow store are the open reports and were not reproduced.

**Open.**  `tcc_ir_op_set_src2` (the non-index setter used here) has no barrel-shift tripwire, unlike `tcc_ir_set_src2`.

## `dl_block_in_body`

- hash: 563cb89594
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether block `b` is in range and marked in the body set.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING. **Tried.** nothing. **Open.** nothing.

## `dl_instr_in_body`

- hash: c75a5b3c44
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether instruction `idx` lies in a body block; 0 for an index outside the CFG (a jump to the epilogue).

**Needs.**  `cfg->instr_to_block[idx]` is right for every instruction of a block.

**Checked by.**  NOTHING beyond 921-922.

**Tried.**  p3, p7, p9, p11-p17: same, 3 of 4 lines (922 never ran: no epilogue jump in a body loop).

**Open.**  nothing.

## `dl_collect_body`

- hash: fd042e663d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks the header, the latch and every block that reaches the latch without passing the header; returns 0 when a walked block has no predecessor or a bad one.

**Needs.**
1. The walk marks exactly the blocks of the natural loop (the blocks that can reach the latch backward from it, stopping at the header): true by construction; the header's own preds are not walked.
2. No block of the loop is left out: every block that executes in the loop reaches the latch without passing the header, or is the header. A block that leaves to the latch only through the header would be a second back edge: `dl_single_latch` refuses it.
3. A body block with no listed predecessor means an entry from outside around the header: 0 (946-947). A body block entered from *outside* the loop by a listed predecessor (a `goto` into the loop) is allowed: the condition is left to the caller, and no caller checks it.
4. `work` holds each block once: size `nb` (937), a block is pushed only when first marked.
5. Memory: `DLBlockSet_init`/`DLIntSeq_init` failures return 0; `work_owner` is not freed on the two early returns inside the loop (946-951).

**Checked by.**  1-2: 939-957 and `dead_loop.c: dl_single_latch`. 3: 946-951, and NOTHING for the `goto` into the loop. 4: 935, 952-954. 5: 932-936; the leak: NOTHING.

**Tried.**  p3, p7, p9, p11-p17 (single block, diamond with `continue`, nested loops): same; 21 of 25 lines (the failure paths did not run).

**Open.**  A jump into the middle of the loop body from outside it is not refused by any function of this group; the rewritten loop then exits after one pass on that entry instead of looping. Not written as a program: the entry leaves the loop variables at whatever the caller had, so the hosts are free to differ from the expected result too. `work_owner` leaks when 0 is returned from inside the `while` (a `small_sequence` that is never destroyed).

## `dl_skip_copies`

- hash: 6d2670ecd9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Follows TEMP `ASSIGN vreg` copies (single definition, phi included in the count) to the origin; `vr` itself when it is not such a copy or after 8 hops.

**Needs.**
1. Each hopped copy is the only definition of its vreg (`ssa_opt_def_total == 1`, 969).
2. The copies are value-preserving at the width the caller compares at: an ASSIGN with a narrower btype is hopped as if it kept all bits.

**Checked by.**  1. 966-976. 2. NOTHING.

**Tried.**  p6 (an `unsigned short` counter, later deleted: its hosts loop forever, it was an invalid test): the truncation is a UBFX, not an ASSIGN, so the hop stops and the loop is kept. p3, p7, p9, p11-p17: same, up to 14 of 16 lines.

**Open.**  Whether a truncating copy can be an ASSIGN (never seen in the dumps); `resolve_const_through_copies` has the same hop with the stricter `def_count > 1` test, the two disagree only for a vreg with both an instruction and a phi definition, which SSA does not produce.

## `dl_vreg_untouched_in_body`

- hash: b7cdd88a51
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when no instruction of a body block defines `vr` and no phi of a body block has it as destination.

**Needs.**
1. Every definition of `vr` in the body is an instruction with a dest slot or a phi destination (a store through a non-TEMP is not a definition of a TEMP).
2. The body blocks and their `[start_idx, end_idx)` ranges are complete.
3. `vr < 0` is refused (988): an immediate bound is checked by the caller first.

**Checked by.**  1. 994-1001 (`has_dest` covers LOAD, ASSIGN, arithmetic; MLA and friends have a dest). 2. `dead_loop.c: dl_collect_body`. 3. 987-988.

**Tried.**  p7, p13, p14: same, 15 of 18 lines (the "touched" answer 997 and a phi destination 1001 did not run).

**Open.**  The bound is only required to survive the body; that it is not *read* differently before the loop is the caller's (nothing to check: it is the same vreg).

## `dl_cond_terminates`

- hash: 9f787c0c09
- status: draft
- report: dead-loop-guarded-endless-loop.md, dead-loop-endless-loops-proven-and-rotated-arm.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when the back-edge token walks toward the bound: up with LT/ULT/LE, down with GT/UGT/GE.

**Needs.**
1. The counter moves by the positive step at the width and signedness of the compare (narrow counters are truncated by the caller's `dl_skip_copies` stop).
2. The step cannot jump over the bound and wrap (unsigned), and no signed overflow (UB): **the counter cannot jump over the limit** — open report.
3. A loop guarded by an inner `break` ends for every limit — open report.
4. Unsigned LE/GE going toward the extreme are excluded: 1011-1013.

**Checked by.**  1. `dead_loop.c: try_kill_rotated_loop` (step immediate > 0, compare int, no barrel shift) and `dl_skip_copies`. 2-3: NOTHING, open reports. 4. 1012-1013.

**Tried.**  p3, p4, p5, p7, p9, p11-p17: same, 3 of 4 lines (the going-down answer never ran). The open reports were not reproduced.

**Open.**  Going down (1013) never ran: `do i--; while (i > 0)` with a non-constant start was not among the programs.

## `dl_operand_is_int`

- hash: 67a1d491de
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  0 for a FLOAT32/FLOAT64 operand, 1 otherwise.

**Needs.**  none beyond the types (a wrong "int" on some other btype is only dangerous if that btype is a float).

**Checked by.**  NOTHING. **Tried.** p3, p4, p5, p7, p9, p11-p17: same, 2 of 2 lines. **Open.** nothing.

## `dl_only_latch_exits`

- hash: bf29a0ce4d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when no body block has a successor outside the body except the latch's fall-through, and no body instruction returns, computed-jumps, table-jumps or jumps to the epilogue.

**Needs.**
1. Every way out of the loop has a CFG successor: a return, IJUMP, SWITCH_TABLE/LOAD, a jump past the last block are caught at 1043-1047.
2. A body JUMPIF/JUMP other than the latch whose target is in the body is harmless: 1046-1047.
3. `jpf_idx + 1` is the fall-through of the latch and belongs to the block after it: `try_kill_rotated_loop` checks `fallthru_block` is not in the body.
4. The body set is the natural loop: `dl_collect_body`.
5. Hidden entries are not exits; an IJUMP anywhere makes `dl_single_latch` refuse.

**Checked by.**  1. 1043-1044, 1046-1047. 2. 1046-1047. 3. `dead_loop.c: try_kill_rotated_loop` (1223). 4. `dead_loop.c: dl_collect_body`. 5. `dead_loop.c: dl_single_latch` (1075-1078). An `asm goto` whose target is a body block: NOTHING.

**Tried.**  p12 (break and return in a rotated loop): the loop is kept, same, 11 of 21 lines (the two refusals ran). p3, p4, p5, p7, p9, p11, p13-p17: same, up to 18 of 21 lines.

**Open.**  `asm goto` into a body block from outside the loop is not in the CFG and not refused here (the `asm` itself is a side effect only if it is in the body).

## `dl_body_has_side_effects`

- hash: e86d88bf8f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when any instruction of a body block has a side effect (`dl_instr_has_side_effects`).

**Needs.**  The body blocks cover the loop (`dl_collect_body`); the per-op judgment (`dl_instr_has_side_effects`).

**Checked by.**  1056-1060; `dead_loop.c: dl_collect_body` for the range.

**Tried.**  p3, p4, p5, p7, p9, p11-p17: same, 7 of 8 lines (a body with a side effect was never reached here: `loop_body_has_side_effects` refused it first).

**Open.**  The "yes" answer (1061) is redundant with the earlier test and did not run.

## `dl_single_latch`

- hash: 2b1e3b1305
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when exactly one JUMP/JUMPIF in the whole function targets the header, it is `jpf_idx`, and no computed or table jump exists outside the body (one inside is refused too).

**Needs.**
1. Every back edge is a JUMP/JUMPIF whose dest operand is the header index (a computed or table jump anywhere is refused: 1075-1078).
2. A jump to the header from after it that is not in the body (a `goto` from below the loop) counts as a back edge and is refused: 1084-1087.
3. An entry from before the header is the normal one: 1084.
4. A hidden entry (address-taken label, `asm goto`, setjmp) is not an edge: NOTHING.

**Checked by.**  1. 1075-1082. 2. 1084-1087. 3. 1084. 4. NOTHING.

**Tried.**  p11 (nested loops, the outer back edge goes to a block before the inner header): same, the inner loop is not killed, 13 of 17 lines.

**Open.**  The IJUMP refusal (1076-1078) never ran; `setjmp` in the function is not looked at.

## `dl_collect_varying_defs`

- hash: 7543cdaa6c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Collects every TEMP defined by a non-constant instruction or a phi of a body block; returns 0 on a non-TEMP or lval destination or when the list is full.

**Needs.**
1. Every instruction of the body that defines a value has a dest slot and is not NOP/JUMP/JUMPIF: 1108-1110.
2. A value that is constant on every iteration (`resolve_const_through_copies` through a single-definition chain) is the same on trip 1 and trip N: the constant is the *whole* value at the width of the destination. NOTHING for a chain through a narrower ASSIGN.
3. A destination that is a store or a non-TEMP means observable state: 1116-1117.
4. Every phi of a body block is a candidate, with no look at its operands: 1127-1130.
5. Overflow of the list refuses: 1123-1124, 1128-1129.

**Checked by.**  1. 1108-1110. 2. 1119-1122. 3. 1116-1117. 4. 1127-1130. 5. 1123-1124, 1128-1129.

**Tried.**  p3, p7, p9 (a pointer assigned in the loop: `p = &h` is an immediate, skipped as constant), p11-p17: same, up to 24 of 28 lines; the refusal paths (1114, 1117, 1124, 1129) never ran.

**Open.**  The body blocks that `dl_collect_body` did not mark because they leave to the latch through the header are not scanned (refused by `dl_single_latch`, so consistent).

## `dl_in_cands`

- hash: 948b40c49b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether `vr` (>= 0) is one of the candidates.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING. **Tried.** p3, p4, p7, p9, p11-p17: same, up to 7 of 7 lines. **Open.** nothing.

## `dl_any_cand_read_outside`

- hash: 668ad1dd7b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when any instruction outside the body reads a candidate in src1, src2, the MLA accumulator or its dest slot, or a phi of a non-body block has a candidate as operand.

**Needs.**
1. Every operand slot a reader can hold is scanned: dest, src1, src2, slot 3. Slot 3 is scanned for MLA only; UMAAL, SMLABB..SMLATT, FMA/FMS/FNMS, LOAD_INDEXED/STORE_INDEXED and SELECT also have one.
2. The non-body instructions are every instruction outside the loop: 1152-1154 (all indices, body skipped).
3. Phis of the header are covered as body phis (their destinations are candidates) and the phis of every other non-body block are scanned for operands: 1172-1179.
4. A NOP is skipped safely: a NOP reads nothing.
5. A candidate read as an lval (a store through it) is a dest slot read: 1167-1169.

**Checked by.**
1. 1158-1166 (src1, src2, MLA); NOTHING for the other slot-3 ops. At the time `ssa:dead_loop` runs (three times before `ssa_phi_opt`) none of those ops exists yet: FMA and SMLA are made by `opt/ra` passes, UMAAL by `ra:umaal`, LOAD/STORE_INDEXED keep the index in src2 and SELECT's slot 3 is an immediate.
2. 1152-1154.
3. 1172-1179, `dead_loop.c: dl_collect_varying_defs`.
4. 1156-1157.
5. 1167-1169.

**Tried.**  p3, p7, p9, p11-p17: same, 16 to 24 of 29 lines; a candidate read outside (1160-1169, 1176-1178) ran only as "no".

**Open.**  Nothing refuses a reader in slot 3 of an op other than MLA; safe today by pass order only.

## `analyze_loop_entry`

- hash: 76a6cd7bff
- status: draft
- report: dead-loop-proves-trip-of-loop-that-never-runs.md, dead-loop-guarded-endless-loop.md, dead-loop-endless-loops-proven-and-rotated-arm.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  For a loop whose header is `CMP iv, bound; JUMPIF exit` with a constant start and a constant positive step, returns 1 with the parts of the entry test, and sets `proven_runs` when the body surely runs at least once.

**Needs.**
1. The header's first real instructions are the CMP and then the JUMPIF that reads its flags.
2. The JUMPIF leaves a closed natural loop, and falling through stays in it.
3. CMP src1 is the counter's value itself, not memory read through it.
4. The bound is a value; if it is not an immediate, the SELECT built on the entry flags is still right when it changes inside the loop.
5. The counter is a header phi with one entry edge and one latch edge, so the non-latch operand is the value on every entry.
6. All entries are counted (computed goto, asm goto, switch into the loop).
7. `init_val` is the value the CMP sees first, at the CMP's width.
8. The latch value is counter +/- a positive constant, at the counter's width.
9. `proven_runs` means the entry test (inverse of `exit_tok`) is true on (init, bound), with the right signedness and width.
10. The callers' deletion needs the loop to end (or the source must allow assuming that it does).

**Checked by.**
1. 297-308, 330-336.
2. 291-294 (`dead_loop_body_hi`, 167-182).
3. NOTHING: 311 takes the vreg and does not test `is_lval` of src1. 326 and 354 ensure only that the vreg is a header phi.
4. NOTHING: 319 tests the operand kind, not invariance (the comment at 314 claims it).
5. 354-367; 291 for an entry from inside the range. NOTHING says that the non-latch operand is not a second back edge.
6. `ir/cfg.c: cfg_build_edges` gives edges for IJUMP, asm goto and switch tables; 291 then rejects extra entries.
7. 362 (`resolve_const_through_copies`, 53-77); it ignores the width of each ASSIGN.
8. 390-396 for op, counter and step; 383-388 follows ASSIGNs without looking at their width.
9. 414-421, wrong: unsigned tokens compared as signed, and `>=` at 420 (report dead-loop-proves-trip-of-loop-that-never-runs.md). No width test.
10. NOTHING (the two endless-loop reports).

**Tried.**  Programs in `out/`; no new difference.
- 3: d.c `while (*p > n) p++`, `arr[i] > n`: same. A constant start for a dereferenced pointer needs a fixed address, so no valid host program was found.
- 4: b.c bound decremented or reassigned in the body, `i < i + s`: same.
- 5: e.c two back edges to a header at the function's start: missed (the function never ran); i.c g, entry by `goto` with two starts: same.
- 6: c.c computed goto and switch into the loop; i.c h `asm goto`: same.
- 7, 8: a.c, p.c narrow and 64-bit counters, `!=` with a wrapping `unsigned short`, latch through a copy: same.
- 9 (signed and 64-bit only): p.c, i.c k and m, with bounds made constant late by `(x^x)&3`: same. r.c: hit, the known unsigned case.

**Open.**
- Weak on 3 and 5: neither was brought to the state where it would be false.
- The loop list and CFG are not rebuilt between loops in `ssa_opt_dead_loop`; analysis of a second or outer loop after a rewrite was not attacked.
- Why e.c never reached the function was not looked at.

## `dead_loop_body_hi`

- hash: 0136e537ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns the last instruction of the back-edge's natural loop if that loop is the single run [header, hi] leaving
only to the header JUMPIF's target; -1 if not; the unchecked detected span if the header is not CMP + JUMPIF.

**Needs.**
1. The unchecked span (header not CMP + JUMPIF) is never used to rewrite.
2. The header index starts a block, and the exit target is a block start inside the function.
3. The header is the only entry, including computed goto, asm goto and switch table entries.
4. The exit block is not part of the loop.
5. The blocks in [header, hi] are exactly the loop's blocks.
6. No CFG edge leaves the loop except to the exit block.
7. No exit without an edge: return, indirect or table jump, jump to the epilogue, noreturn call.
8. Only the header leaves to the exit block (a break or a bottom test gives the exit another value).
9. The CFG still covers the IR after earlier loops in the same run were rewritten.

**Checked by.**
1. dead_loop.c: analyze_loop_entry and try_kill_loop_body repeat the CMP/JUMPIF match (rewrite_loop_exit_phis_guarded
   gets it through `info`); loop_body_has_side_effects only scans with it.
2. 129-138.
3. 149-158 with 171: an outside predecessor is marked and then fails the range test. The edges come from
   cfg.c: cfg_build_edges (IJUMP to every label, asm goto, switch table).
4. 167.
5. 170-174.
6. 177-182.
7. 187-193. A noreturn call has no test here: its block cannot reach the latch, so 171 or 178 rejects it, and a call
   is also a side effect (loop_body_has_side_effects).
8. Not here: dead_loop.c: loop_has_mid_body_exit, called by ssa_opt_dead_loop (1347).
9. NOTHING. ctx->cfg and the IRLoop list are not rebuilt between loops. By reading, the old edges are still a superset
   of the real ones for the rewrites made (inner header to exit already was an edge); this is an argument, not a test.

**Tried.**  All "same" (attacked, not guarded).
- 9: nested counted loops, inner constant or variable bound, 2-3 candidate phis, two loops in a row (c.c, e.c).
- 3: computed goto into and out of the body, Duff's device, asm goto into the body, goto into the middle (a.c, d.c, f.c).
- 6, 8: break, return, goto out, do-while with break, asm goto out, noreturn call (b.c, f.c).
- 5: switch inside and around loops, rotated goto layouts, exit code that jumps back to the header (c.c, d.c, f.c).

**Open.**  Lines 122-124, 138 and 193 never ran in any program (no JUMPIF after the CMP; exit target inside a block;
jump to the epilogue inside the body). 9 was not checked in a pass dump. Programs are in out/.

## `ssa_opt_dead_loop`

- hash: d2ff7e4803
- status: draft
- report: dead-loop-endless-loops-proven-and-rotated-arm.md, dead-loop-guarded-address-use.md, dead-loop-guarded-endless-loop.md, dead-loop-guarded-leftovers.md, dead-loop-guarded-narrow-store.md, dead-loop-proves-trip-of-loop-that-never-runs.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  For each detected loop with no side-effecting op, deletes it or replaces header-phi values read after it (constants if proven to run, SELECTs if not, rotated arm otherwise); returns the number of changes.

**Needs.**
1. No volatile access is removed.
2. The scanned region covers every instruction that gets deleted, and none of them is observable (store, call, asm, memory destination).
3. The region is entered only through the header, including computed goto, switch and asm goto.
4. The region is left only through the header's exit edge (no break, return, goto out).
5. The loop ends, or the source allows assuming so.
6. `proven_runs` is true only if the first entry test passes, with the compare's signedness and width.
7. Values read after the loop get their true exit value, at the use's width and in every operand position.
8. No value defined in the deleted body is read afterwards.
9. cfg, vinfo and the loop list, computed before earlier rewrites, stay conservative for later loops.

**Checked by.**
1. 1321 (flag set in `tccir_operand.c` and `vstore.c`).
2. 1329 with `dead_loop_body_hi`; 614, 621. A destination with no vreg is skipped at 658: NOTHING beyond the op list used by 1329. The rotated arm checks at 1285.
3. `dead_loop_body_hi` 149-174 (as far as the CFG has the edges); rotated arm 1281-1292.
4. `dead_loop_body_hi` 177-193, 1347; rotated arm 1283.
5. Rotated arm 1286 only; proven and guarded arms: NOTHING (reported).
6. 415-420, signed compare of the int64 values only (reported).
7. 522, 624-632; guarded arm: partly (reported: address use, narrow store).
8. 624, rotated arm 1299.
9. NOTHING explicit.

**Tried.**  (programs in out/, all "same"; several also with TCC_DISABLE_PASS=ssa:loop_rotate, which is needed to reach the header-test arms for most simple loops)
- 1: `v.c`, volatile read through an inline function and `*p;` in a loop: loads kept in the -O2 disassembly (looked at, not judged).
- 2: no program produced arithmetic with a memory destination inside a loop body.
- 3: `a.c`, `e.c` computed goto, switch (Duff) and asm goto into a loop. In `a.c` no loop reached the rewrite arms, so the asm goto case proves little.
- 4: `c.c`, `e.c` break, goto out, return, continue.
- 7: `b.c`, `d.c`, `f.c` narrow, 64-bit and FP phis; uses as call argument, index, store, switch value, shift; swapped phis.
- 9: `b.c`, `c.c`, `d.c`, `f.c` nested and consecutive loops.

**Open.**  The helpers of the rotated arm (`dl_collect_body`, `dl_only_latch_exits`, `dl_single_latch`, `dl_collect_varying_defs`) and `resolve_const_through_copies` were not read. Weak spot: most simple loops are rotated before SSA, so the proven and guarded arms ran on few shapes at default flags. It is not shown that the CFG has asm-goto edges at this point.
