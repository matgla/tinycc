# source/opt/flat/scalar/inline_param_copy.c

## `tcc_ir_opt_inline_param_copy_elim`

- hash: 653455a1b1
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For `V = T [STORE]` where V is a plain single-def local and T a single-def temp, rewrites every later read of V to
name T (computed value) or, if T is `LOAD Vsrc`, Vsrc, then NOPs the store when no use was left behind.

**Needs.**
1. V has exactly one def function-wide (the store), is not addrtaken / volatile / lvalue.
2. T has exactly one def (the one found), so `V = T` means "V holds what that def produced".
3. Every read of V is visible to the scan (src1/src2 only), so no read of V is left unrewritten when the store is NOPed.
4. No read of V executes before the store in execution order (backedge: use at lower index).
5. The store dominates every read of V (no entry into the window from outside) -- for the temp-forwarding case.
6. Case (a): Vsrc is single-def, defined at or before the LOAD, and still holds the same value at each rewritten use
   (Vsrc not re-executed between the LOAD and the use).
7. Width, signedness, pair-ness of V, source and every rewritten use agree; address operands / llocal uses are not retyped.
8. T stays valid (not redefined) over the extended live range; a def of V or Vsrc inside the window stops the rewrite.
9. A read of V in a third operand (MLA/FMA/SMLA accum, STORE_INDEXED value, SELECT) is not missed.

**Checked by.**
1. 310 (var_def[dpos] == i), 312 ipc_var_ok (131); ipc_collect_var_defs counts lval-dest writes as defs (52).
2. 331 (tmp_def census), ipc_collect_tmp_defs.
3. 363/402 span from src1/src2 reads; 440-465 counts non-rewritten reads as left_behind. Reads outside src1/src2: see 9.
4. 376-379 (temp case only); case (a) has no such check, but see 6.
5. 380 ipc_store_dominates_window (js->unknown for IJUMP/SWITCH_TABLE at 183); asm goto is not looked at.
6. 354 only requires var_def[cpos] <= t_def; no loop reasoning. Comment at 334 claims single assignment suffices.
7. 389-391, 440-441, 455-457, 428-440 (address-operand skip + left_behind).
8. 411-418 defensive stop; var_def single-def guarantees it.
9. NOTHING (ipc_reads, 267, looks at has_src1/has_src2 only). Pass sits in propagation_passes before fusion creates
   MLA/STORE_INDEXED, which is the only guard I could find; not checked that propagation never re-runs after fusion.

**Tried.**  
- 6 (case a, Vsrc defined in a loop, V stored conditionally): out/a1.c, a2.c "missed": the `V = T(LOAD Vsrc)` shape never
  reaches the pass (lines 349-358 never ran in 14 programs; the front end emits `V <-- V [STORE]`, which line 320 skips,
  or `T <-- V [ASSIGN]`). Case (a) looks unreachable, so its missing loop reasoning is unattacked.
- 4/5 (use before store, conditional store, goto into loop middle): e1.c "missed", plain locals are written as direct ops,
  not STORE; only inline param binding and inline return slots produce the shape, where the window is structured.
- 7 (narrow chars/shorts, pairs, double, 64-bit through inline): d1.c, g1.c, f1.c same; line 391 never ran, front end
  already makes dest and src types equal.
- deref of pointer params, p[i] loops, struct members, ternary/early-return callees: c1, c2, h1, h2, f2 same
  (reads of a VAR come through `T <-- V [ASSIGN]`, so `V***DEREF***` never reaches the pass).
- 2, multi-def T via ternary: h2.c same (line 332 ran).
- asm goto into the window, 9 (MLA accumulator): not tried.

**Open.**  Case (a) (lines 349-358, 368, 377-381, 391, 416-417, 449, 464 never ran) is dead or unreachable from C I could write.
Windows from `asm goto` (func_has_asm_goto not consulted) and a third-operand read of V were reasoned about, not run.
Weak: most programs only exercise the inline-return-slot and param-binding shapes.

## `ipc_collect_var_defs`

- hash: 6746a5ee9e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts explicit dest defs per VAR position; returns 0 if no VAR above position 0 is defined (line 59: a function whose only defined VAR is V0 also gets 0, and the pass skips it, a missed rewrite only), else a table with the def index, -1 (none) or -2 (several).

**Needs.**
1. every VAR def is an instruction with has_dest (a parameter's entry value is an implicit def and is not counted)
2. the table covers the largest defined position

**Checked by.**
1. line 50/68: NOP and dest-less ops skipped, others read via tcc_ir_op_dest_vreg; the implicit parameter def is NOTHING here (the caller only reads var_def[cpos] <= t_def, so a later single explicit def is still single for the forward window)
2. line 56-57 (max_pos).

**Tried.**  a2.c (single-def local assigned in a loop, read before the store at lower index): the pass never reached ipc_var_ok because user assignments do not make the STORE-of-temp shape, so nothing was learned; a1.c likewise (v had two defs).

**Open.**  A loop-carried use before the store on the matched-var (a) path: the used_before check at the caller runs only for !matched_var. Needs an inline expansion shape I could not build with the programs budget; not shown to be a bug.

## `ipc_collect_tmp_defs`

- hash: b263e0d0b7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills a table of def index per TEMP position (-1 none, -2 several), returning it and the max position through out parameters.

**Needs.**
1. every TEMP def has_dest and is counted
2. the table is allocated even when no TEMP is defined (max_pos 0, size 1)

**Checked by.**
1. lines 96/112 (same filter as var_defs; the comment documents why a census instead of a backward scan)
2. line 106 allocates max_pos+1 always.

**Tried.**  a1.c/a2.c ran 27 of 27 lines; no wrong result seen.

**Open.**  Does not free the table (caller concern, memory only); temps defined by ops whose dest is written under another has_dest flag (e.g. call results) not examined.

## `ipc_var_ok`

- hash: c2e8dfc52c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether a VAR's live interval exists and is neither addrtaken, volatile nor lvalue.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  nothing

**Open.**  nothing

## `ipc_jump_cmp`

- hash: b3950a2fa9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  qsort comparator ordering jumps by target, then source index.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  nothing

**Open.**  nothing

## `ipc_collect_jumps`

- hash: 7201dd9de5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Collects (target, from) of every JUMP/JUMPIF sorted by target, and sets unknown if an IJUMP or SWITCH_TABLE exists.

**Needs.**
1. every way into the middle of the window is a JUMP/JUMPIF target, or `unknown` is set
2. jump dest imm32 is an instruction index in the same numbering as compact_instructions

**Checked by.**
1. line 183 for IJUMP and SWITCH_TABLE; asm goto, setjmp re-entry and exception/landing entries are NOTHING in this function
2. line 187 tcc_ir_op_dest_u_imm32 (by construction of the IR).

**Tried.**  Only a1/a2 ran this function (14 of 15 lines); no hidden-entry program was built because the pass only matters for inline-expansion shapes and the open report covers the dominance gap on the known entries.

**Open.**  Whether asm goto / setjmp emit JUMP ops that carry their targets, or an op the list misses; not looked at. Sizing n+1 is enough for n jumps.

## `ipc_store_dominates_window`

- hash: 0a6b2ec5e9
- status: draft
- report: inline-param-copy-forwards-conditional-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 iff no JUMP/JUMPIF from outside [store_idx, last_use] targets an index in (store_idx, last_use] and no unknown jump exists.

**Needs.**
1. no entry into (store_idx, last_use] from outside the window
2. jumps sorted by target (binary search)
3. the window covers every execution path from the store to the uses

**Checked by.**
1. lines 196, 207-209
2. ipc_collect_jumps line 191 via ipc_jump_cmp
3. NOTHING: it covers jump entries only, so the open report inline-param-copy-forwards-conditional-store.md (a conditional store, i.e. a jump over the store from before it landing after the window start is caught only when the target is inside the window; a skip whose target is beyond last_use but uses reached via another path) applies; a backedge from after last_use returns 0 (conservative).

**Tried.**  a1.c ran 11 of 13 lines (not the unknown and the rejecting return); no miscompile.

**Open.**  Hidden entries (asm goto, setjmp, landing pads) beyond IJUMP/SWITCH_TABLE; fall-through into the window from a label whose jump is NOPed.

## `ipc_var_pos`

- hash: e3755d28b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a plain VAR vreg (no flags, position <= max_var) to its position, else -1.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  nothing

**Open.**  nothing

## `ipc_span_note`

- hash: ac0248c47b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Widens the [lo, hi] read span of a VAR position to include idx.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  nothing

**Open.**  nothing

## `ipc_collect_spans`

- hash: b03d14f8fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds per-VAR-position [first, last] read index over src1/src2, lo=n hi=-1 when never read.

**Needs.**
1. every read of a VAR appears in src1 or src2 of a live op
2. a read through a vreg with extra flag bits is not counted (ipc_var_pos requires an exact encode)

**Checked by.**
1. lines 257-260
2. NOTHING (ipc_var_pos 228 drops flagged vregs): a read that carries a flag bit would fall outside the span and the rewrite window j_end would stop early; left_behind is not set for it.

**Tried.**  a1.c/a2.c ran all 14 lines; no program with a flagged VAR vreg was found.

**Open.**  Whether any pass leaves flag bits (lval/param) in a VAR vreg encoding at this point; not checked.

## `ipc_reads`

- hash: 8ef98f1cb4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether q is a live op whose src1 or src2 vreg equals vr.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  nothing

**Open.**  nothing

## `ipc_last_use`

- hash: 011a22994e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Last index in [lo, hi] reading vr, or -1.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  nothing

**Open.**  nothing
