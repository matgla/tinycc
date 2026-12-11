# source/ir/dead_def.c

## `tcc_ir_dead_def`

- hash: c691b2a923
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  NOPs side-effect-free definitions of a TEMP that nothing else names, or that every path redefines before reading it; returns how many.

**Needs.**
1. A removed op has no effect but its destination (no store, call, control transfer, flags consumed elsewhere, side annotation).
2. A removed op performs no volatile read.
3. The destination is a register TEMP, not a write through a pointer.
4. Every read of a TEMP is visible as its vreg in operand slots 0..3.
5. No earlier pass has made a TEMP's value be read under another name.
6. The successor walk covers every control path on which the value can be read.
7. A redefinition that ends a path replaces every byte of the old value.
8. Occurrence counts stay exact as instructions are removed.
9. Giving up (visit limit, unknown successor) keeps the instruction.

**Checked by.**
1. dead_def.c:261 (dd_pure_op 62, dd_annotated 117; ADC/SUBC forms are not in the list).
2. dead_def.c:271-277, relying on func_has_volatile_access and the operand's access mark (tccir.h:1392).
3. dead_def.c:263 (dd_plain_temp_dest 104).
4. dead_def.c:48-55, 212-219 (slot 3 by IROP_A_SLOT3, op_props.c; a dest that is read, as STORE through it or post-increment, is not a plain full def).
5. regalloc_entry.c: caller order only (comment at 3495). NOTHING in the function.
6. dead_def.c:141-165, 199-202, 240. IJUMP, asm goto, setjmp, longjmp, SWITCH_TABLE end in -1 through IROP_ENDS_BLOCK; RETURNVALUE really leaves (codegen.c:6738 falls into the epilogue jump). A longjmp out of a call back to an earlier setjmp is not an edge; the TEMP would hold a non-volatile local changed after setjmp, which C leaves indeterminate.
7. dead_def.c:217-218 for 4 against 8 bytes. dd_width (110) ignores is_complex: NOTHING for a TEMP redefined with a smaller complex-ness.
8. dead_def.c:248, 282.
9. dead_def.c:200, 211, 225.

**Tried.**
- 2: v.c (volatile global, array element, member, cast, local, all results dead): same, nothing removed by this pass.
- 5: g8, g61, g76, g81, g102, g114, g131, g162, g173, g241, g286 (random loops, switches, swaps; each has overwrite removals at -O2): same.
- 6: b.c (setjmp, asm goto, switch): same, no removal. d.c (loops with break, continue, goto): same, no removal.
- 7: e.c (complex float, double rotating in a loop): same, no removal.
- 1, 4: a.c (compound literal arguments, atomic CAS, 64-bit loop), c.c (struct returns, rotation): same, no removal.

**Open.**
The hand-written programs aimed at 2, 6, 7 never made the pass delete anything, so those are attacked weakly. Only the random programs reached deletion (overwrite path, 32/64-bit integers); no asm output was checked for lost volatile reads beyond the pass reporting no removal. Lines 241 and 268 did not run. Whether every pass before the three call sites leaves TEMPs read by name (5) was not audited. The open report local-only-body-elide-coalesced-phi.md concerns another pass.

## `dd_has_slot3`

- hash: fe317054d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether the op has a fourth operand at pool[base+3].
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  n/a
**Open.**  nothing

## `dd_slot`

- hash: 6eed11d17b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns operand slot s (0 dest, 1 src1, 2 src2, 3 extra) of q, or IROP_NONE if the op lacks it.
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  n/a
**Open.**  nothing

## `dd_pure_op`

- hash: 61d7849bd8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whitelist of ops that only compute a TEMP dest, so a dead def by them may be turned into NOP.
**Needs.**
1. No op in the list writes memory, transfers control, sets flags a later op reads, or writes a second register.
2. LOAD / memory-reading sources are not volatile (caller's job).
**Checked by.**
1. The list: ADC_GEN/SUBC_GEN/ADC_USE, STORE, calls, BFI, post-increment forms, DIV are absent; a switch default of 0 makes unknown ops safe.
2. dead_def.c: tcc_ir_dead_def lines 270-277 (dd_may_read_memory + tcc_ir_access_is_volatile on slots 1-3).
**Tried.**  p1.c, p2.c (CAS loops, 64-bit shifts, switch): same, no miscompile.
**Open.**  Whether plain ADD/SUB can feed a following ADC_USE through flags was not tried.

## `dd_full_def_op`

- hash: ee90de568f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Ops that fully overwrite a plain TEMP dest and do not read it (pure ops, STORE to a TEMP, LOAD_INDEXED, FUNCCALLVAL); used to accept a redefinition in dd_overwritten.
**Needs.**
1. Such an op defines all of the dest register (width checked by caller).
2. It does not read the old dest value implicitly.
**Checked by.**
1. dead_def.c: dd_overwritten line 217-218 (plain TEMP dest, not annotated, width >=).
2. The list excludes BFI/post-increment forms.
**Tried.**  p1.c, p2.c, p3.c (CAS with `expected = 0`, a compound literal with a zero-filled field) never reached it. p4.c (Opus, verification: an `int e = 3` / `long long e = 3` overwritten on both sides of an if, on every switch arm; read on one path only; around a loop) ran both lines: same.
**Open.**  FUNCCALLVAL and STORE with a plain TEMP dest were not exercised; whether a call defines only a 32-bit dest for a 64-bit result (dd_width uses dest btype) is unverified.

## `dd_plain_temp_dest`

- hash: 0eca739dc9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the TEMP vreg of a plain register dest (not lval/llocal/non-VREG tag), else -1.
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  n/a
**Open.**  nothing

## `dd_width`

- hash: f14b57b737
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 8 for 64-bit int/float dest types, else 4.
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  n/a
**Open.**  nothing

## `dd_annotated`

- hash: 999cf4ed60
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if a side table gives the instruction a hidden read/write (barrel shift, shift64 dead half, zero half, BFI).
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  n/a
**Open.**  nothing

## `dd_may_read_memory`

- hash: c6bec1f373
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 0 for none/immediate/plain-TEMP operands, 1 for lval/llocal or other tags (used to gate the volatile check).
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  n/a
**Open.**  nothing

## `dd_succs`

- hash: 359232a70e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills the CFG successors of instruction i; 0 for return/trap, -1 for computed/asm-goto/returns-twice/switch-load.
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  n/a
**Open.**  nothing

## `dd_count`

- hash: 75665a3c9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds delta to occ[pos] for every TEMP named in slots 0-3 of q.
**Needs.**
1. Every TEMP read or written by q is in slots 0-3 (occ==1 is used as "only the dest names it").
2. TEMPs with pos >= nt are skipped consistently.
**Checked by.**
1. NOTHING in this file: relies on the op operand layout having at most 4 slots and no implicit TEMP uses (the header notes coalescing creates unnamed uses, handled by running before it).
2. dead_def.c: tcc_ir_dead_def line 273 skips pos >= nt for the dest too.
**Tried.**  p1.c, p2.c: dd_count ran fully, no miscompile.
**Open.**  Ops with more than four pool operands (inline asm markers, calls) were not enumerated.

## `dd_overwritten`

- hash: e290e33f06
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if every path from def i reaches a full plain redefinition of vr before any read, with the walk giving up (0) on unknown flow, reads or >256 nodes.
**Needs.**
1. Every path from i is followed: successors complete, hidden entries irrelevant (forward walk).
2. Any read of vr, including a dest that also reads it, stops the walk with 0.
3. The redefining op overwrites at least the old width and the whole register.
4. Termination/revisits: a revisited node was already covered.
**Checked by.**
1. dd_succs (computed jumps, asm goto, returns-twice, switch-load give -1); lines 199-200 reject bad indexes.
2. lines 212-214 (src slots 1-3) and 215-219 (any other dest use returns 0 unless full-def).
3. lines 217-218 (dd_width, dd_full_def_op, not annotated).
4. line 201 (seen stamp).
**Tried.**  p1.c, p2.c (CAS in a loop, 64-bit values, switch): walk ran but never reached lines 217-220. p4.c (if/else and switch redefinitions, 32- and 64-bit) ran the redefinition branch (217-218, 220; 30 of 35 lines): same.
**Open.**  The refusal of a redefinition (219: narrower, annotated or not a full-def op) and ns==0 (225-227) were not reached by any program; JUMP with a negative or out-of-range target returns 0.
