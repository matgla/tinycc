# source/opt/flat/memory/dead_static_store.c

## `tcc_ir_opt_dead_static_store_elim`

- hash: 5497bb0db3
- status: draft
- report: static-read-through-poisoned-vreg.md, weakref-attribute-ignored.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  In the late re-optimization it NOPs stores, and result-unused block-copy/fill calls, whose destination is a static marked `tu_no_readers`.

**Needs.**
1. `tu_no_readers` means no code or data reads the object, by any name or pointer.
2. The resolved symbol is the object really written on every path reaching the store.
3. The removed access is not observable by itself: no volatile in the destination type (array element, member) or in the access (cast).
4. A removed store or call reads nothing observable (volatile source of a struct copy).
5. A removed instruction has no other effect (post-increment of its base).
6. A removed call's result is unused and it writes only through argument 0.
7. A store through a vreg resolves only if every definition of the vreg, including a parameter's incoming value, derives that static.

**Checked by.**
1. `tu_dead_statics.c: tcc_ir_tu_analyze_dead_statics`, `tu_func_summary.c: tcc_ir_collect_tu_static_reads_preopt`. Broken for a pointer with two definitions (the report above).
2. 152-157, 167-198, 205-206; `dss_vreg_map_def` 65-68.
3. 240, 260 test only `sym->type.t & VT_VOLATILE`: NOTHING for volatile array elements or members. Cast access: NOTHING.
4. NOTHING.
5. 98 (a STORE_POSTINC definition poisons its base, so the lookup at 206 gives NULL).
6. 232 (FUNCCALLVOID only), 236 (library helper only), 240.
7. Explicit definitions: 65-68, 184-185. Incoming parameter value: NOTHING in this file. It relies on 1: assigning `&s` to a parameter is a STORE, which the pre-opt walk should count as a read (inferred from the code and from misses, not proven).

**Tried.**
- 3: `out/vol.c`, armv8m-tcc -O2 asm. `va[1] = v` (static volatile array) and `vm.r = v` (volatile member) are removed; with TCC_DISABLE_PASS=dead_static_store they remain. Wrong code, but the hosts cannot observe it, so no judged program and no report.
- 3: cast access `*(volatile int *)&c = v`: not run (armv8m-tcc rejected the cast on the command line used).
- 4: `out/vol.c` f5, `s = *hw` with `volatile struct S *hw`: the whole copy, volatile reads included, is removed; kept with the pass off. Same limit on judging. A scalar `fromv = *hw` keeps its load (f4).
- 7: par1.c, par2.c, par3.c, cpy.c (`p = c ? s : p`): missed; the ternary arm is a LOAD before optimization, so it counts as a read.
- 1: alias.c, early.c (alias declared after its use), alias2.c (alias address in data), asmm.c (asm inputs), opt0.c (optimize("O0") reader): missed, rewrite not entered.
- 1: sect.c (`__start_` section walk): rejected, the host link failed.
- 1: wref.c (weakref): o0, a front-end bug, `weakref-attribute-ignored.md`.
- 2, 5, 6: ctl.c (plain, indexed, post-increment, struct-copy stores): same, 33 of 37 lines ran.

**Open.**
- Weak evidence: only ctl.c reached the rewrite.
- Conditions 3 and 4 are confirmed broken in asm only. Likely fix: refuse when the type contains volatile anywhere, or when the access or copy source is volatile.
- Not reviewed: `memloc_of_pointer`'s `memref_resolve_ptr`, `ir_opt_nop_call_params`, and the late-reopt replay in `emit.c` beyond a skim.

## `dss_symref_sym`

- hash: 2de1a363c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the Sym of a SYMREF operand, or NULL when it is not a symref.

**Needs.**  none beyond the types (a NULL result is the safe answer; callers treat it as "no sym").

**Checked by.**  irop_get_symref_ex tests the tag and ir.

**Tried.**  Trivial. p2.c ran all 3 lines.

**Open.**  Alias symbols (two Syms for one object) are not resolved here; the file never compares objects, and tu_no_readers is per Sym. Not tested.

## `dss_vreg_map_lookup`

- hash: 1f8535407b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the sym recorded for vreg vr, or NULL when absent, poisoned or the map overflowed.

**Needs.**  none beyond the types. NULL means "unknown", and the only caller that acts on a sym (dss_resolve_store_dest_sym) skips the store on NULL.

**Checked by.**  Lines 50-55: overflow gives NULL, unknown gives NULL.

**Tried.**  Trivial. p2.c ran 6 of 7 lines (the overflow return, line 51, did not run).

**Open.**  nothing

## `dss_vreg_map_def`

- hash: a04f47ef28
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records a definition of vr deriving sym; a second definition with a different sym poisons the entry to NULL; a full table sets the overflow marker.

**Needs.**
1. Every definition of a vreg in the function reaches this call (including LOAD_POSTINC/STORE_POSTINC base updates).
2. A differing definition poisons the entry, and a poisoned entry stays poisoned.
3. Overflow makes all later lookups NULL.

**Checked by.**
1. dss_build_vreg_map: lines 92-99 handle the postinc forms and the generic dest at lines 104-141. NOTHING checks the flow order: the map is flow-insensitive, and a copy `q = p` takes the sym p has at that point in linear order, not at runtime in a loop (V:q keeps sym A though p = B later in the loop body reaches q on the next iteration).
2. Lines 67-69: sym != entry sym gives NULL. A NULL entry compared with a non-NULL sym stays NULL; NULL with NULL stays NULL.
3. Lines 61 and 79, with lookup line 50.

**Tried.**  For the loop-order gap in 1: p1.c and p3.c (pointer variable reassigned in a loop, then stored through a copy or an index). The judge reports "missed": the pass does not run on them, because the TU analysis (tu_func_summary.c) already leaves such a static with readers. p2.c (plain static array store) is "same", with lines 62, 68 and 79 not run. I found no program where the stale entry is used.

**Open.**  The stale-copy-in-loop case is not shown to be reachable. It depends on tu_no_readers analysis rejecting every pointer-variable use of the static. I did not check the postinc-only paths further.
