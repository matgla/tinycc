# source/opt/ssa/memory/global_addr_hoist.c

## `tcc_ir_ssa_opt_local_addr_cse`

- hash: ef87bb0854
- status: draft
- report: literal-pool-ldrld-width-dedup.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Per straight-line region, replaces 2+ uses of the same global address (sym+addend) and 3+ uses of the same large pool constant with one hoisted temp vreg defined by an ASSIGN at the first use.

**Needs.**
1. The ASSIGN at the first use dominates every rewritten use (region is single-entry: no label, hidden entry, asm goto target, setjmp re-entry inside it).
2. Nothing between the ASSIGN and a use changes what the temp holds (addresses/constants are link-time constant; no aliasing issue for addresses).
3. The inserted ASSIGN does not clobber flags/carry live between a flag setter and its reader (CMP/ADC_GEN..ADC_USE) when const classes are hoisted.
4. The rewritten operand has the same access semantics: width/btype, lval, volatile, alignment, struct typing, and addend folding for lval derefs.
5. Only ops/slots whose backend accepts a vreg instead of a symref/imm are rewritten.
6. Functions with computed gotos/switch tables are declined; region bounds are right with respect to calls and jumps.
7. Insert positions stay valid after earlier inserts (descending order), labels move ahead of the new ASSIGN.

**Checked by.**
1. 838 (jump target ends region), 840-843 (jumps/calls), 828 (IJUMP/switch); asm goto labels: relies on is_jump_target (NOTHING in this file)
2. 761-762 (lval with addend), classes keyed by sym+addend; aliases give the same address, so no memory fact is used
3. NOTHING (flag preservation of the ASSIGN relies on the backend's mov/ldr/movw not setting flags)
4. 189-193, 212-215, 289 (struct), 279-295 (locals excluded); volatile/ALIGN4 bits dropped conservatively (215)
5. 238-258, 105-127
6. 828-829, 826-827
7. 929-938

**Tried.**
- 3: 64-bit add/sub/compare chains with >=3 uses of pool constants (a1.c, b1.c, c*.c, a6.c f8): same.
- 1: asm goto with a label mid-region and globals used before/after it (a4.c, a5.c): same.
- 4: byte/short/int stores, struct copy, volatile, aliases and weak (a2.c, a3.c, a7.c, b2.c): same / unclean (hosts disagree in a3 alias test, not pursued).
- Bystander bug at -O0 (b1.c g, c2.c g2, c4.c k3, c5.c, c7.c w1: o0): the known docs/bugs/literal-pool-ldrld-width-dedup.md. The 64-bit compare loads the constant's low word with a 32-bit `ldr`, and the 64-bit true arm `ldrd`s the same 4-byte pool entry, reading the next word as the high half (verified in the -O0 disassembly). Not this function; the pack's ternary-llong-arm-equals-compare-const-o0.md is a duplicate of it.

**Open.**  Weak: several programs (a6, b2, c*) had no insert ran (lines 885-896 unrun). Condition 3 (carry across ADC) not shown to actually have an inserted ASSIGN between GEN and USE. Setjmp re-entry, TLS, function-address hoists with thumb bit, LAC_MAX limits (24 classes, 96 temps, 400 instrs) not tried.

## `tcc_ir_ssa_opt_global_addr_hoist`

- hash: 69a8d9f69e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** In a function with calls, puts up to two often-used `&sym+addend` values or pool constants into new temps defined at entry and rewrites their value and address-base uses to those temps.

**Needs.**
1. The parked value is the same at every use (link-time address or literal; aliases need no merging).
2. The entry definition runs before every use on every path, and jump, switch and label targets stay right after the insert.
3. Every rewritten op accepts a register where it had a symbol or immediate, with the same meaning (including LEA).
4. The rewritten operand keeps its access width, signedness, complex-ness and under-alignment.
5. A value use rewritten to PTR btype was 32 bits wide on ILP32 (a wider btype would lose a register half).
6. A constant used by a 64-bit op extends the same from a register as from an immediate.
7. STRUCT operands and local symrefs are never rewritten.
8. Dropping the other aux bits and the symref flags is conservative.
9. The temp survives setjmp, __builtin_setjmp and nonlocal goto.
10. Entry code (incoming parameters, struct-return pointer, static chain, VLA) is not disturbed by the new first instructions.
11. A spilled temp is either correct or correctly undone.

**Checked by.**
1. 279-297 (symref, not local), 81-86 (IMM32, not lval); class key at 304.
2. 472 (position 0); loop_ir_mutate.c: insert_instr_at shifts jumps and switch tables. Label addresses (computed goto): NOTHING in this function.
3. 368, 238-258 (whitelist), 105-127 (constants). LEA with a vreg source: NOTHING.
4. 189-194, 212-215.
5. NOTHING (189-193 tests only sym, !is_lval and the narrow STORE_INDEXED value).
6. 85 and 213 (is_unsigned kept); that the backend reads it alike for register and immediate: NOTHING.
7. 289, 294, 312, 327.
8. 215; tccir_operand.h semantics of the bits (comment, not verified in consumers).
9. NOTHING here (regalloc must handle it).
10. NOTHING here (regalloc live intervals).
11. 471; regalloc_entry.c: ra_unhoist_spilled_intervals / ra_unhoist_one.

**Tried.** All judged "same" unless noted; none proves a condition.
- 2 (labels): e.c, computed goto through a static table with hoisting. b.c did not rewrite.
- 5: a.c, address converted to a 64-bit argument; no wide symref operand was shown to arise. Its first form was "o0" only because it sign-extended a high address (program fault).
- 6: i.c, 32-bit constants in 32x32->64 multiply, 64-bit add, divide, shift. c.c (64-bit ops) did not rewrite.
- 3/4: l.c (packed complex, volatile, double, long long through the parked address), m.c (narrow stores of an address), n.c (alias, weak, varargs).
- 9: o.c (__builtin_setjmp), d.c (setjmp). p.c did not rewrite. k.c (nonlocal goto) rejected by the host clang.
- 10: q.c (VLA, alloca, struct return, six parameters).
- j.c did not rewrite.

**Open.** Whether a symref reaches LEA or carries a 64-bit btype was not established from IR dumps. Nonlocal goto is untested. TLS symbols, -fpic, x86_64 and the unhoist path (11) were not attacked directly. tcc_ir_estimate_hoist_budget only affects profitability and was not read. The sibling loop variant is outside this card.

## `tcc_ir_ssa_opt_loop_addr_hoist`

- hash: e553b9710a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  For each natural loop with a single entry edge, defines temps holding `&sym+addend` (or a pool constant)
ahead of the loop and rewrites hoistable operands in the loop body to use them; returns the number of defs inserted.

**Needs.**
1. Every path that reaches a rewritten use runs the temp's definition first.
2. No edge into the loop is invisible to the CFG (computed goto, switch table, asm goto).
3. A jump or label that is retargeted by the insertion past the def belongs only to paths that already ran it.
4. The def placed before a terminator is not itself skipped by a branch landing on that terminator.
5. The def does not disturb state live across the insertion point (flags between CMP and JUMPIF).
6. The temp's value equals the replaced operand everywhere in the loop (invariant; same object).
7. The rewritten operand means the same access: deref, width, signedness, complex, alignment, volatility.
8. The slot accepts a register in place of a symref or immediate.
9. Every rewritten use gets its def inserted (no failure between rewrite and insert).
10. Recorded positions stay valid while several defs are inserted.
11. Instruction-index side tables (jumps, switch tables, labels) follow the insertion.
12. Pressure bookkeeping stays in bounds after new temps appear in operands.

**Checked by.**
1. global_addr_hoist.c:1020-1021 (header dominates body), 1026-1027 (one entry), 1036 (pre dominates header), 1049-1050.
2. 1085 (IJUMP, SWITCH_*); asm goto edges are in cfg.c: cfg_build_edges.
3. 1026-1027: preds are not deduplicated (cfg.c:45), so asm goto/JUMPIF to the fall-through header counts as two
   entries and is declined. Nothing in this function says so; deduplicating preds would break it.
4. 1045, only through `is_jump_target`, not through the CFG. Whether every earlier pass keeps that flag was not proven.
5. NOTHING in this function (a plain ASSIGN of a pool value; codegen is relied on).
6. By construction: a link-time address or an immediate; classes keyed on (sym, addend) at 1185.
7. 761-762 (addend with deref), 289 (struct), gah_make_use 211-215, gah_use_btype 189-194.
8. gah_op_hoistable / gah_const_slot_ok whitelists.
9. loop_ir_mutate.c: insert_instr_at; pool.c: tcc_ir_pool_ensure grows or exits, so the failure path 1326-1327 (`continue` after the uses were already rewritten at 1305) is not reached in practice.
10. 1320-1321: inserts sorted by lah_insert_cmp (descending) before they are applied.
11. loop_ir_mutate.c: insert_instr_at; frame.c: tcc_ir_frame_scope_insert (labels).
12. du_chains.c: ir_opt_du_idx returns -1 past du.total (a new temp may alias a param bit: heuristic only).

**Tried.**
- 5: cmp.c, small.c: guard of 64-bit signed/unsigned/equality and double compare right before the loop: same.
- 3: asmg.c, ag.c: asm goto to the loop header, backward asm goto, asm goto exits: same (ag.c declined, nothing hoisted).
- 4, 1: entry.c: loop at entry, goto into body, several entries, several back edges, nested loops: same.
- 7: wide.c: packed long long/double/complex, volatile, narrow stores of values and addresses: same.
- 6: sj.c: setjmp/longjmp in a loop, alias symbol with a store through pointer: same.
- 8: many.c, nest.c: 40 globals, pool constants under pressure, by-value struct argument: same.

**Open.**
No hit. "Same" does not show that a given loop was hoisted in the shape intended: no IR dump was inspected.
Condition 4 rests on `is_jump_target` being current; no program made it stale. Not reviewed: lah_live_build and
lah_loop_pressure beyond memory safety (profit only), ra_unhoist_spilled_intervals (what happens to a spilled temp),
PIC/-msingle-pic-base builds (the judge builds without them).

## `tcc_ir_ssa_opt_os_const_share`

- hash: ef74f053ac
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  At -Os, rewrites up to 4 constants (each used >= 3 times as a STORE/STORE_INDEXED/FUNCPARAMVAL/ASSIGN value, 32-bit imm, not 0..255, not pool-needing) to read a fresh temp vreg, and inserts `tv <- imm` at instruction 0 for each; returns the number of inserted defs.

**Needs.**
1. Only plain 32-bit immediate value operands are rewritten (not sym/local/lval/complex, not 64-bit or narrow imm).
2. The rewritten operand is the value (src1) of the instruction, and the replacement keeps btype and signedness.
3. Each shared def dominates every use (def at entry).
4. Inserting at index 0 keeps jump targets, switch tables, label addresses and frame scopes right, including a branch to index 0.
5. The temp vreg is a fresh single-def vreg, not clobbered; its interval must not be rematerialised (it would undo the sharing, not break it).
6. Class table overflow (>16 values) or allocation failure leaves the IR consistent (nothing rewritten on failure).
7. Runs only after the IR is de-SSA'd (no phis to desync) and only when the pass is enabled.

**Checked by.**
1. global_addr_hoist.c:1350-1358 (osk_value_use).
2. global_addr_hoist.c:1412-1415 (btype/is_unsigned copied from src1); NOTHING for "src1 is the value of every listed op" beyond the op switch at 1343 (relies on IR layout of STORE_INDEXED/FUNCPARAMVAL).
3. global_addr_hoist.c:1418-1424 (insert at 0); NOTHING for functions where something must precede the entry (prologue ops); entry has no predecessor-with-state in this IR.
4. loop_ir_mutate.c: insert_instr_at (shifts JUMP/JUMPIF, switch tables, frame scopes); NOTHING for indirect-goto label tables in this function.
5. global_addr_hoist.c:1396 (tcc_ir_vreg_alloc_temp), 1426 (no_remat).
6. global_addr_hoist.c:1379-1380, 1397-1398 (the second loop only rewrites after all allocations succeeded).
7. regalloc_entry.c:3317 (park, optimize_size, pass-disable check).

**Tried.**  
- a1/a2/a5/b1: loops, goto-to-top, switch, many-use constants in stores/params/assigns at 8/16/32-bit widths: same (45-46 of 48 lines ran).
- a3: setjmp/longjmp with volatile locals, long long and float mix: same.
- a4: struct member and array stores incl. signed char/short: same.
- b1 many(): more than 16 distinct constants and >4 shareable classes: same.
- c1: dense switch (jump table), computed goto table with label addresses, VLA: same.
- c2: by-value struct args, struct return, varargs calls: same.
- b2: bool/float/int8/int16/long long dests: pass did not fire (only 35 lines ran), so ASSIGN to narrow or float dests is attacked, not guarded.
- Note: only constants encodable as movw/mod-imm/mvn (e.g. 1000, 40000, -2, -256) are eligible; 0x12345 and -5000 need the pool and are skipped.

**Open.**  ASSIGN with a narrow/float dest (b2 never fired the pass); a function whose entry carries prologue-sensitive ops (nested function static chain, struct param home); asm goto / inline asm at entry; register pressure behaviour of the entry-live temp (spill path, 4 live temps) was only exercised lightly.

## `lah_live_free`

- hash: de4e776a45
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Frees the four buffers of a `LahLive`: `du.def` (the one allocation `ir_opt_du_build` made for def, use and def_cnt), `live_out`, `wide` and `added` (604-607).

**Needs.** none beyond the types.

**Open.** nothing.

## `lah_loop_pressure`

- hash: de21f2a623
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Walks every block of the loop backwards from its `live_out` and reports the largest number of temps live at any point (`*max_live`) and the largest number live just before a call (`*max_call`), each plus the temps already parked through that block (`added[bb]`).

**Needs.**
1. `live_out` must be the fixpoint of the liveness dataflow over this `cfg`, with `words` taken from the same `du.total`.
2. `in_loop` must mark exactly the blocks of the loop being measured.
3. `added[bb]` must hold the temps this pass has already parked through block `bb`, those of an enclosing loop included.
4. The two maxima are a budget only: an over-estimate refuses hoists, an under-estimate parks more temps than there are registers; neither is a fact about correctness.
5. A 64-bit pair must count once.
6. Every op that clobbers caller-saved registers must be seen as a call point.

**Checked by.**
1. `lah_live_build` (528-537, fixpoint 578-597); `words` at 532-534.
2. `lah_collect_body` (959-975) fills it for this loop before the call at 1186.
3. 537 allocates it zeroed; 1246 adds `picked` for every block of the loop just handled.
4. caller: 1187-1192 turn the two maxima into `max_hoists` and are used for nothing else.
5. `lah_popcount` (514) with `wide`, which is set at 553-556.
6. 631 tests `IR_HZ_CALL` only: NOTHING for the FP ops (see Tried).

**Tried.** p14.c puts `FMUL` and `FADD` in a loop next to a real helper `CALL`: the dump shows `T3 <-- T10 FMUL #1069547520` and `T17 <-- T3 FADD T4` as plain FP ops, which carry no `IR_HZ_CALL`, so the call point at 631 does not see them; the trace still reports `call_live=4`, from the conversion helper. The hoist was made anyway (`T19 <-- GlobalSym(1591)` at the header start, back edge `JMP to 6` retargeted to 7) and the program judged `same`, because the allocator models those ops itself (`regalloc.c: ir_op_is_implicit_call_ra`, used in `ra_build_call_prefix`) and keeps the interval out of caller-save registers, so a temp parked across one is spilled, never misread. p1.c (`call_live=3`) and p8.c (a 64-bit accumulator, the pair counted once) judged `same`.

**Open.** Whether `regs - max_live - lah_margin_env()` is a good budget; the margins are tuned, not derived.

## `lah_insert_cmp`

- hash: 56e2326fa4
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Orders `LacInsert` records by descending `pos`, so that inserting at a later position does not shift the positions recorded for the earlier ones (the sort at 897 and 1291 runs before the inserts at 901 and 1295).

**Needs.** none beyond the types.

**Open.** nothing.

## `lac_fn_has_unenumerable_edges`

- hash: 0cbd134016
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Returns 1 when the function contains an IJUMP, a SWITCH_TABLE or a SWITCH_LOAD, that is, an edge whose targets the CFG cannot enumerate.

**Needs.**
1. Every way an edge can enter a region or a loop at a point other than its start must be covered.
2. The scan must cover the whole function.
3. A yes must stop both variants before any rewrite.

**Checked by.**
1. 695-696. The other ops that could open such an edge never reach the pass: `ssa_has_unsupported_ops` (ir/ssa.c:156-168, called at regalloc_entry.c:872) keeps asm goto, SETJMP and NL_SETJMP functions out, and the hoists run later in the same entry function (regalloc_entry.c:3306-3318). This guard is also what keeps `lah_preheader_pos` safe: a preheader ending in a switch can both fall through into the header and jump to it, and the fall-through path at 1016-1020 assumes no second edge exists.
2. 693 loops over `next_instruction_index`.
3. 792 (local variant) and 1052 (loop variant) return before the first rewrite.

**Tried.** p6.c (a switch): no LAH line in the trace, the whole function declined, judged `same`. p12.c (a goto into the loop body) is refused by the dominance test at 987, not here; judged `same`.

**Open.** nothing.

## `lac_breaks_region`

- hash: 92bdfbb170
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Returns 1 when an op ends the straight-line region: control leaves it, or a call clobbers the caller-saved registers the short-lived temp wants to live in.

**Needs.**
1. Every op that transfers control or ends a block must break the region, or the region spans a join and the definition does not dominate its uses.
2. Every op that clobbers caller-saved registers must break it, or the parked temp is dead after it.
3. Ops that only read or write memory, set or read flags, or are hints must not break it, or no region ever holds two uses.
4. The call-argument and chain-slot ops must not break it, or the argument setup of a call splits every region.

**Checked by.**
1. 708-709 keeps every `IR_HZ_FROM_OP` bit but MEM_READ, MEM_WRITE, UPDATES_SRC, FLAGS_SET, FLAGS_READ, HINT and CALL_PARAM; BRANCH, RETURN, CALL, CALL_SEQ, ASM, VLA, NONLOCAL, CHAIN and TRAP all carry one of the bits that remain (op_props.c:92-152), and each of them has `IROP_ENDS_BLOCK` (op_props.h:75). 706-707 adds SWITCH_LOAD, whose only hazard bit is MEM_READ, for its inline value table.
2. CALL and CALL_SEQ carry `IR_HZ_CALL`, so 708 breaks on them. The FP ops carry no hazard bit at all: NOTHING (see Tried).
3. the mask at 708-709.
4. 710 exempts `IR_LEGACY_GAP_OPS(CALLARG_REG, CALLARG_STACK, INIT_CHAIN_SLOT)`.

**Tried.** p13.c shows a region that starts at a label (802 ends the previous one) with two uses of `&g`: the local variant hoisted `T1 <-- GlobalSym(1591)` and rewrote both uses; judged `same`. p14.c shows the gap of condition 2: `FMUL` and `FADD` carry only `IROP_A_FP`, so a region may hold a temp across them; the program judged `same`, because the allocator treats them as calls (`regalloc.c: ir_op_is_implicit_call_ra`) and keeps the interval out of caller-save registers, which costs a reload and not a value.

**Open.** nothing.

## `lac_slot_key`

- hash: 890a4ee7cb
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Returns 1 with the class (sym, addend) of an operand slot when a temp holding `sym+addend` can stand in for it, refusing an lvalue whose addend is not 0.

**Needs.**
1. The class must be the value the temp will hold: `sym+addend` for a value operand, `sym+0` for a dereference, whose addend is folded into the displacement.
2. An operand that is not a hoistable address must be refused.
3. The collecting pass and the rewriting pass must ask the same question about the same operand, or a class gets rewritten that was never counted.
4. The yes must not let through an operand whose width the rewrite would lose.

**Checked by.**
1. 723 defers to `gah_slot_classify`; 725 refuses `sym && op.is_lval && addend != 0`; the rewriter keeps `orig.is_lval` on the temp (884, 1272).
2. 723.
3. both sides pass the operand read by `lac_get_slot` (822 with 735-738, 876 with 871; 1149, 1264 with 1259).
4. the caller: `gah_use_btype` (global_addr_hoist.c) keeps the narrow store width; this function does not need to.

**Tried.** w1b.c (two stores to `s.b` and `s.c`, an lvalue dest with a non-zero addend): the class is refused at 725 and the program judged `same`; the refusal costs a hoist, and I did not check whether the hoisted form would also have been right. The faulty yes of condition 4 is the open report, so no program was spent reproducing it.

**Open.** nothing.
- 2026-12-05 (Claude Opus 5.5): `local-addr-cse-narrow-store-value-widened.md` closed: fixed by 32cfd25c62 (`gah_use_btype` keeps an INT8/INT16 btype on the value of STORE_INDEXED/STORE_POSTINC in all three rewriters); its test 1000_narrow_store_addr_value.c fails on the base at -O1/-O2/-Os per the commit; I read the change, it covers the report's missing condition.

## `lac_get_slot`

- hash: dccef0ff7a
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Returns the operand of `q` in `slot`: src1, src2, dest, or the accumulator for any other slot number (735-738).

**Needs.** none beyond the types.

**Open.** nothing.

## `lac_set_slot`

- hash: a5cdd71860
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Trivial 4-arm switch setter writing `op` into the `src1`, `src2`, `dest`, or `accum` slot of `q`.

**Needs.**  none beyond the types

**Checked by.**  none needed (`global_addr_hoist.c:780-785`)

**Tried.**  none (trivial)

**Open.**  nothing

## `lac_slot_count`

- hash: bc2df7754d
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Lists the operand slots of `q` in which an address may be found: src1, src2, the accumulator of an MLA, and the dest of a plain STORE or a STORE_INDEXED.

**Needs.**
1. The list must be the same in the collecting and the rewriting pass, or a slot gets rewritten that was never counted.
2. It must never name a slot the op does not have.
3. It must be a superset of the slots that can hold a hoistable address; a missing slot only loses a hoist.

**Checked by.**
1. both passes call it: 817 and 869 (local), 1144 and 1257 (loop).
2. 755-757 ask `irop_config[q->op]`; 759 and 771 name the op.
3. 755-757, 759-760, 771-772. `tcc_ir_op_is_mac` is wider than the MLA test at 759 (MLA, UMAAL, FMA, FMS, FNMS, SMLABB..SMLATT), but only MLA is in `gah_op_hoistable` (199), so the difference cannot be reached.

**Tried.** p3.c and p7.c (plain STORE dest and src1 in the local variant), p13.c (a LOAD src1 twice), p10.c (a pool constant, sym == NULL, `T11 <-- #-1640531535`), all judged `same`. No program reached the accumulator slot: the MLA case rests on `gah_op_hoistable` and on `tcc_ir_op_get_accum` and `tcc_ir_op_set_accum` being a matched pair.

**Open.** Whether the accumulator of an MLA is ever a symbol address in practice; the pass allows it.

## `lah_loop_cmp`

- hash: 3940bf78c3
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Orders `LahLoop` records by descending `span`, so the outermost loop is handled first and the temps it parks are counted in the budget of the loops inside it.

**Needs.** none beyond the types.

**Open.** nothing.

## `lah_is_terminator`

- hash: a58d2942cc
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Returns 1 for a JUMP or a JUMPIF, the two ops that end a block with a direct branch.

**Needs.**
1. The list must be every op that can end a block with a direct edge into the loop header, or the caller takes the fall-through path for a block that also jumps.

**Checked by.**
1. 950. The other ops that end a block cannot leave an edge into the header: IJUMP, SWITCH_TABLE and SWITCH_LOAD are declined at 1052; RETURN, TRAP and the NONLOCAL ops have no successor; INLINE_ASM is the one exception, see Open.

**Tried.** p9.c (the preheader ends in a JUMP): the definition went in before the branch, at index 6, with `JMP to 11` after it; judged `same`. p1.c and p14.c (the preheader falls through): the definition went to the header start and the back edge was retargeted past it; judged `same`.

**Open.** INLINE_ASM has `IROP_A_MAY_BRANCH` (op_props.c:131) and plain inline asm does reach the pass, so a preheader ending in asm that branches into the header would take the fall-through path at 1016-1020. Not tested: it needs asm that jumps to a C label, which the hosts do not accept.

## `lah_collect_body`

- hash: 2b8f92ed02
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Marks in `in_loop` the natural loop of the back edge latch to header: the header, the latch, and every block that reaches the latch through predecessors.

**Needs.**
1. `in_loop` must be cleared and sized `cfg->num_blocks` before each use.
2. Every block must be pushed at most once, so the worklist cannot overflow.
3. The result must be the whole loop, or the pressure and the preheader search work on a part of it.
4. The documented contract, returning 0 when the shape is not one a preheader definition can be placed for, must hold, or no caller may rely on it.

**Checked by.**
1. 959.
2. 969-972 set `in_loop[pr]` before pushing, so each block is pushed once; the caller allocates `cfg->num_blocks` entries.
3. 960-975 is the textbook backward walk. When `latch == header` (961) only the header is marked, so blocks that reach the header by another back edge stay out of `in_loop`: the driver collects that edge as a second loop with the same header (1064-1077), and the preheader search then sees two predecessors from outside and refuses (993), which costs hoists only.
4. NOTHING: 975 always returns 1 and the callers (1103, 1117, 1126) ignore the value; the shape test is 987-1020.

**Tried.** p4.c (two nested loops): the outer loop was handled first (`classes=2`) and the inner one after it (`classes=0`), which is the order `lah_loop_cmp` gives; judged `same`. p12.c (a goto into the body) is refused later, at 987; judged `same`.

**Open.** Whether the always-1 return should be removed or made real.

## `lah_preheader_pos`

- hash: f8e2a6df28
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Returns the instruction index at which the loop-invariant address definition must be inserted, or -1 when the loop has no single entry the definition can be placed on.

**Needs.**
1. The loop must be natural: the header must dominate every block of the body.
2. There must be exactly one predecessor from outside the loop.
3. That predecessor must dominate the header.
4. When it ends in a branch, the definition goes before the branch, and no edge may land on the branch itself.
5. When it does not end in a branch, it must be the fall-through predecessor, and the definition goes to the header start, where every jump to that position is moved past it; that is safe only because the jumps to the header start are back edges or come from blocks the header dominates.
6. When there is no predecessor from outside, the header must start at instruction 0, so that every path executes the definition before any jump to it can be reached.
7. Every op that can end a block with an edge into the header must be a terminator here or refused earlier.

**Checked by.**
1. 987.
2. 991-995.
3. 1003.
4. 1009, 1012, 1014.
5. 1016-1020, with `insert_instr_at` (opt/include/opt_loop_utils.h:94) moving the jumps and 987 for the dominance half.
6. 1000-1002.
7. `lah_is_terminator` (950) for JUMP and JUMPIF; 1052 for IJUMP, SWITCH_TABLE and SWITCH_LOAD; nothing for INLINE_ASM, see the Open of `lah_is_terminator`.

**Tried.** One program per path, all judged `same`: p1.c and p14.c (fall-through preheader: the definition at the header start, the back edge retargeted past it, `JMP to 6` becoming `JMP to 7` in p14), p2.c (the definition at the header start), p5.c (the header at instruction 0, trace `loop @0`, path 1002), p9.c (the preheader ends in a JUMP, the definition at index 6 before `JMP to 11`), p11.c (the ordinary case), p12.c (a goto into the body, refused at 987), p15.c (a label on the preheader branch: no LAH line at all, so the loop was refused; I did not determine which of 987, 993 and 1012 refused it).

**Open.** Whether 1012 can fire in valid C, that is, whether an edge can land exactly on the preheader branch; if it cannot, the refusal is dead code. And the INLINE_ASM case named under `lah_is_terminator`.

## `lah_body_has_call`

- hash: 220727cba2
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Returns 1 when a block of the loop contains a FUNCCALLVAL, a FUNCCALLVOID or a BLOCK_COPY.

**Needs.**
1. It must be a superset of the ops that force a parked temp into a callee-saved register; the caller uses it only to cap the number of hoists (1188).
2. It must scan every instruction of every block of the loop.

**Checked by.**
1. 1031 for the three ops. The FP ops are missing: NOTHING (see Tried).
2. 1026-1035.

**Tried.** p14.c: a loop whose only calls come from soft float shows `FMUL` and `FADD` as plain FP ops, with no `IR_HZ_CALL`, next to a real helper `CALL` for the conversions, and the trace shows `call=1`, so the gap does not hide a call the pass could see. p1.c and p8.c (real calls in the body) judged `same`. A loop with FP arithmetic and no conversion at all would report `call=0` (not tested); that only widens the budget, and the allocator models the FP ops as calls itself (`regalloc.c: ir_op_is_implicit_call_ra`), so it costs hoists and not values.

**Open.** nothing.

## `osk_value_use`

- hash: c9533c91f8
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** Returns 1 with the value when src1 of a STORE, a STORE_INDEXED, a FUNCPARAMVAL or an ASSIGN is an INT32 immediate outside 0..255 that needs no literal pool: the operands the backend materialises into a scratch or the destination register.

**Needs.**
1. Only an operand the backend materialises as a value may be shared; a symbol, a local, an lvalue or a complex operand must be refused.
2. The immediate must be exactly an INT32 immediate.
3. A constant that is cheaper in place (0..255) or that already lives in the literal pool must be refused.
4. The rewritten operand must keep the type and the signedness of the old one.

**Checked by.**
1. 1350.
2. 1352.
3. 1357.
4. caller: 1412-1415 rebuild the operand with `s.btype` and `s.is_unsigned`; the class key is the value itself (1376, 1408), so every member of a class has the same value.

**Tried.** p3.c (three stores of 1000 and three call arguments of 1000: `T0 <-- #1000`, then the STOREs) and p7.c (300 shared; `(unsigned char)300` and 100 not shared, by the refusals at 1350-1357): both judged `same`.

**Open.** nothing.

## `gah_operand_hoistable_const`

- hash: e2dbc5871e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the value when op is a plain non-lval INT32 immediate of magnitude >= 65536 that needs a literal-pool load and, in src2, that the ALU op cannot encode itself.

**Needs.**  1. op is an IMM32-tagged INT32 rvalue (not sym/local/lval)
2. the value really costs a pool load (so hoisting wins)
3. slot SRC2 of an op that encodes it: not hoisted

**Checked by.**  1: lines 81-86. 2: lines 88-90. 3: line 94-95 (SRC1 not tested, only a size matter, not correctness).

**Tried.**  a1-a4 (hash multipliers, 64-bit pair add/sub/xor, CMP both sides, DIV/MOD, shifts, MUL, stores): same at all levels; line 86, 95 not reached by them.

**Open.**  Line 86 never reached (82 ran in a2-a4 only); 64-bit (IMM32 with vreg field set) not examined.

## `gah_const_slot_ok`

- hash: f8f255549d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whitelist of (op, slot) value slots where a pool constant may become a vreg.

**Needs.**  1. every listed slot is a value read the backend takes from a register
2. STORE slot SRC1 is the stored value, not the address

**Checked by.**  1: switch lines 107-123. 2: STORE only SRC1 (line 120-123).

**Tried.**  a1-a4 exercised ADD/SUB/MUL/DIV/MOD/AND/OR/XOR/CMP/SHL/STORE/FUNCPARAMVAL; passed. MLA lines 116-117 unreached by a3 (a4 reached them).

**Open.**  SHR/ROR/ADC/SUBC variants only reached indirectly.

## `gah_slot_classify`

- hash: 83a258cdf0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies an operand as an address class or (when enabled) a pool-constant class.

**Needs.**  1. address check first so a symref never becomes a const
2. const only in whitelisted slots

**Checked by.**  1: line 137. 2: line 139-140.

**Tried.**  none needed

**Open.**  nothing

## `gah_make_def_dst`

- hash: fc23297997
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Makes the vreg destination of the hoisting ASSIGN: PTR for address classes, INT32 for const classes.

**Needs.**  1. PTR vreg marked 64-bit on LP64

**Checked by.**  1: line 152-153.

**Tried.**  not run on x86_64

**Open.**  x86_64 not exercised

## `gah_make_def_src`

- hash: 083a59300b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Makes the source of the hoisting ASSIGN: a fresh non-local symref or the immediate.

**Needs.**  1. symref carries original sym and addend
2. imm keeps full 32-bit value

**Checked by.**  1: line 160-161. 2: line 163.

**Tried.**  a1-a4 same.

**Open.**  nothing

## `gah_note_hoisted`

- hash: a4d30e3a5d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends (vreg,sym,addend) to the ir->hoisted_addr growth array.

**Needs.**  1. capacity doubling is correct

**Checked by.**  1: lines 170-173.

**Tried.**  none needed

**Open.**  For const classes (sym NULL) ra_unhoist_spilled_intervals must rebuild an immediate; not read.

## `gah_use_btype`

- hash: 30144350dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Chooses btype of the rewritten use: PTR for address rvalues, original for lval or narrow STORE_INDEXED/POSTINC values.

**Needs.**  1. narrow value keeps width in indexed stores
2. const classes keep INT32

**Checked by.**  1: lines 190-192. 2: sym == NULL falls to line 194.

**Tried.**  a4 tried a narrow store of a hoisted symbol-derived value; line 192 not reached (the store value was a constant folded away).

**Open.**  Narrow address store through STORE_INDEXED not reached.

## `gah_make_use`

- hash: 28b38e60f2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the replacement vreg operand copying is_lval, sign, complex and UNDERALIGN.

**Needs.**  1. UNDERALIGN kept
2. other aux bits intentionally dropped (conservative)

**Checked by.**  1-2: line 215.

**Tried.**  none needed

**Open.**  nothing

## `gah_op_hoistable`

- hash: 0c75baafc4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: ops whose symref value operand may become a vreg.

**Needs.**  1. whitelist excludes ops needing literal symrefs

**Checked by.**  1: switch 240-257 (whitelist).

**Tried.**  none

**Open.**  nothing

## `lah_op_hoistable`

- hash: 82afd1f8a5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loop variant: gah_op_hoistable plus ASSIGN.

**Needs.**  1. ASSIGN source symref may become a vreg

**Checked by.**  1: line 269.

**Tried.**  none

**Open.**  nothing

## `gah_operand_hoistable`

- hash: 541b7ee99d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the global symbol and addend of a non-local, non-struct symref operand.

**Needs.**  1. sym is not local/static-inline-private
2. STRUCT operands excluded
3. alias symbols treated as separate classes (merging only when identical sym)

**Checked by.**  1: lines 279, 294. 2: line 289. 3: NOTHING (separate classes, which is safe: each class gets its own register).

**Tried.**  a1-a4 same; lines 293-295 unreached (290 ran only in a4).

**Open.**  Alias symbols not tested.

## `gah_find_or_add`

- hash: d977efd7ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds or creates the class for (sym, addend).

**Needs.**  1. const (sym NULL, addend) and address keys never collide

**Checked by.**  1: line 304 compares sym too.

**Tried.**  none

**Open.**  nothing

## `gah_class_add_use`

- hash: 8f3d4c614f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a use to a class, doubling the array.

**Needs.**  1. size arithmetic no overflow

**Checked by.**  1: lines 321-323.

**Tried.**  none

**Open.**  nothing

## `gah_try_slot`

- hash: 00c27c88f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a slot and records it.

**Needs.**  1. slot arg matches the operand

**Checked by.**  1: callers at 371-375.

**Tried.**  none

**Open.**  nothing

## `lah_vreg_bit`

- hash: 4555b3639d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the dataflow bit of an operand's vreg, or -1 for sym/imm/none.

**Needs.**  1. IMM/none/sym return -1

**Checked by.**  1: line 521.

**Tried.**  none

**Open.**  Callers in the loop variant not read.

## `lah_popcount`

- hash: b2aa690d07
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Counts the set bits of a words-long bitset of du indexes, weighting each bit by 1 + wide[bit] (a register pair counts 2). The register-pressure estimate in lah_loop_pressure uses it.

**Needs.**
1. `set` holds `words` uint32 entries, so `set[w]` stays in bounds.
2. `wide` holds at least `words*32` bytes, so `wide[w*32+bit]` stays in bounds for bit 0..31.
3. `__builtin_ctz(x)` is only called with x != 0 (the while condition) and returns 0..31 (tcc.h's self-compile fallback does too).
4. `x &= x-1` clears the lowest set bit, so the loop ends in at most 32 steps per word.
5. wide[] holds only 0 or 1, so the weights are right.
6. Bits above du.total are never set, so no phantom values are counted.

**Checked by.**
1. global_addr_hoist.c:651, 568-571: live is malloc'd as L->words uint32; live_out is nb*words.
2. global_addr_hoist.c:572: wide is mallocz'd as words*32.
3. global_addr_hoist.c:555 (while (x)); tcc.h:42-53 returns 0..31 for x != 0.
4. global_addr_hoist.c:557.
5. global_addr_hoist.c:592 sets only 1 (mallocz gives 0).
6. NOTHING in this function. lah_insn_du / lah_vreg_bit (not reviewed) must return indexes below du.total. A stray bit would at worst give an index within words*32, so it is still in bounds.

**Tried.**
- Opus 12-11: out/p1.c (a loop over global arrays with a `long long` accumulator, a register pair, and globals updated in the body): same, 9 of 9 lines of lah_popcount ran.
- 6: I ran no program. The result is only a spill-pressure estimate for the hoisting heuristic. A wrong count changes the profitability decision, not correctness, so I found no valid program where it miscompiles.

**Open.**
- Weak: one program judged (p1.c, added at verification); the rest is from the source alone. The function is 13 lines and leaf-like.
- I did not review the producers of the bits (lah_insn_du, lah_vreg_bit).
- I did not check that the wide marking at 580-594 covers every wide def.

## `lah_insn_du`

- hash: 68fef57edd
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Extracts the defined `du` bit index (or -1) and up to 4 used `du` bit indices of instruction `q` for `global_addr_hoist` register-pressure liveness.

**Needs.**
1. All register-valued inputs (`src1`, `src2`, MAC `accum`) are recorded in `uses`, and `uses` never overflows caller's `uses[4]` buffer.
2. `dest` is recorded in `uses` (not `def`) when `d.is_lval || ir_op_has(q->op, IR_HZ_MEM_WRITE)` (such as `*T = x` or `STORE_INDEXED` base), and as `def` otherwise.

**Checked by.**
1. `global_addr_hoist.c:531-537` (at most 1 + 1 + 1 + 1 = 4 entries fit in `uses[4]`).
2. `global_addr_hoist.c:538-546` (`d.is_lval || ir_op_has(q->op, IR_HZ_MEM_WRITE)`). Note `LOAD_POSTINC` updates `src1` too, though `global_addr_hoist` runs in SSA before `postinc` and liveness is only a budget heuristic.

**Tried.**  `out/lac_cover.c` (`same`, 16/16 lines); `out/iload_cover.c` (`same`, 15/16 lines).

**Open.**  nothing

## `lah_live_build`

- hash: 5cd89bd8cd
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes per-block `live_out` bitsets and `wide` (64-bit register-pair) flags over the CFG for `global_addr_hoist`'s loop pressure budget.

**Needs.**
1. `L->words` and `L->wide` / `L->live_out` allocations cover all `L->du.total` vregs (`words * 32 >= du.total`) and all `nb` blocks.
2. `wide[b]` is set for 64-bit / soft-double register-pair vregs.
3. Backward dataflow (`live_out(b) = U live_in(s)`) guards `sc` bounds (`0 <= sc < nb`) and terminates even on cyclic CFGs.

**Checked by.**
1. `global_addr_hoist.c:568-575` (`L->words = (L->du.total + 31) / 32`, `words >= 1`).
2. `global_addr_hoist.c:578-595` (checks `iv->is_llong`, `iv->is_double && !iv->use_vfp`, `IROP_BTYPE_INT64`).
3. `global_addr_hoist.c:613-632` (`sc < 0 || sc >= nb` check, `round < 64` cap; any early stop on deep CFGs only underestimates register pressure in a hoist budget heuristic).

**Tried.**  `out/iload_cover.c` (`same`, 56/58 lines); `out/lac_cover.c` (`same`, 55/58 lines).

**Open.**  Lines 570 (`du.total == 0`) and 621 (`sc` out of range) are defensive guards not triggered on valid CFGs.
