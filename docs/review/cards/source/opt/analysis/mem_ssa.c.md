# source/opt/analysis/mem_ssa.c

## `tcc_ir_mem_ssa_build`

- hash: e975b20c87
- status: draft
- report: mem-ssa-entry-block-phi-misses-entry.md
- by: Claude Opus 5.5, 2026-12-03
- kind: fact

**Says.**  For every read in a reachable block: the one memory version (entry, write, phi) that is current there, on every path.

The only caller is `ir/regalloc_entry.c:2975`, behind `TCC_MEM_SSA_FWD`, `TCC_MEM_SSA` or `TCC_MEM_SSA_DUMP`: off by default.

**Needs.**

1. Every way control can go is an edge of the CFG.
2. Dominators, dominator children and frontiers are those of this IR, and the instruction indices are those of the CFG.
3. Every instruction that may write memory makes a version; its location is right or UNKNOWN.
4. A phi stands wherever two versions meet.
5. A phi has one operand for each way in, the function's entry included.
6. A phi operand left open by the walk belongs to a path that never runs, or makes the answer unknown.
7. The version current before a subtree is restored after it.
8. The versions hold at the second return of `setjmp` and at the landing of a non-local goto.

**Checked by.**

1. 100: none with an IJUMP. `asm goto` and the switch tables are edges (`cfg.c: cfg_build_edges`); the default target of a table fills the
   holes of `targets` (`switch.c:162`), and the range check jumps to it (207).
2. `regalloc_entry.c:2933` computes them. `tcc_ir_ssa_construct` and `tcc_ir_ssa_rename` run in between; that they insert nothing was not read.
3. `msa_is_clobber` (27) by hazard bits; `msa_def_loc` (57) resolves a plain STORE only. MEMLOC_NONE for a STORE into a register VAR or PARAM:
   it has no memory. For one that has a slot: see Open.
4. The frontiers of `cfg_df_walk`. A block 0 with one back edge has none (663, cfg-entry-loop-header-misses-phi.md); its reads then have `entry`,
   which the forwarder takes as unknown. Right by that accident.
5. NOTHING: 156 takes `num_preds`. See the report.
6. 240-248: `entry`, which the forwarder takes as unknown. A block that is several times in `preds` (two cases of a switch) fills the first
   slot only (214-219): the other ones are `entry` too, a missed rewrite.
7. 190, 230.
8. `setjmp` is a clobber by its hazard bits, of kind CALL, so nothing is taken from before it.

**Tried.**

With `TCC_MEM_SSA_FWD=1`, against the host's result:

- 20 programs of an earlier session (`mb_1` to `mb_20`): they were not judged again here.
- 8: `g = x; if (setjmp(jb)) return g; g = x + 1; clob();` with a `longjmp` in `clob`: right.
- 3: a byte store through `char *`, a struct assignment, `memcpy`, a union member, a static function that stores through a pointer: right.
- 3: frame arrays written by a callee, through `p = c ? &a[1] : &a[2]`, by `a[y] = 3`, half of a `long long` through `int *`: right.
- 1, 6: a switch with fall-through, shared cases and a default: right.
- 5: one store and two back edges into block 0: wrong, the report. One back edge: right, see 4.
- The verifier (`TCC_MEM_SSA=1`) on tests/ir_tests and gcc.c-torture/execute at -O1, 2962 files: silent. The forwarder changed 32 objects; those 32
  programs print the same with and without it.

**Open.**  3: a STORE whose dest is a VAR or PARAM with a frame slot has location NONE, and `mem_may_alias` (memref.c) says no to NONE; whether a read of
the same slot as FRAME can meet it was not attacked. `msa_value_forwardable` takes any TEMP, with several definitions too; it is
the forwarder's, not this function's.

## `tcc_ir_mem_ssa_load_fwd`

- hash: 9cfca15e56
- status: draft
- report: mem-ssa-fwd-ignores-alias-symbol.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Turns a standalone LOAD of a global or own-frame word (4 or 8 bytes) into an ASSIGN of the value of the one store that exactly covers it
along every path (memory-SSA reaching definitions, phis resolved when all incomings give the same store). Opt-in: runs only with `TCC_MEM_SSA_FWD`
(regalloc_entry.c:2971), so the default compiler never executes it.

**Needs.**
1. The load is a plain LOAD of a location that memloc_of names exactly (GLOBAL sym+off or FRAME off), not volatile.
2. No write between the store and the load, on any path, can touch those bytes (calls, asm, setjmp edges, indexed/postinc stores, block copies, writes through pointers).
3. Two locations judged disjoint are really disjoint: different symbols are different objects; frame ranges do not overlap.
4. The store covers exactly the same bytes (same base, offset, size); a phi gives the same store on every incoming path, so it dominates the load.
5. No width or sign change: store value, store access, load access and load result have one btype, size 4 or 8.
6. The stored value is still available at the load: an immediate or a single-definition TEMP.
7. The memory graph is complete: no computed goto; every CFG edge (switch table, asm goto) is present.

**Checked by.**
1. mem_ssa.c:335-341 (op, is_lval, kind); volatile: NOTHING.
2. mem_ssa.c:26-35 msa_is_clobber (hazard mask: calls, asm, nonlocal, DEST_LVAL/STACKOFF, all stores); unknown pointers: memref.c mem_may_alias UNKNOWN -> 1; use_reaching walk mem_ssa.c:292-322.
3. memref.c mem_may_alias; different symbols disjoint: NOTHING for alias/asm-label names (report).
4. mem_ssa.c:260-267 msa_exact_cover, 289-323 msa_resolve_cover (cycle -> NULL, mismatch -> NULL).
5. mem_ssa.c:351, 371-375.
6. mem_ssa.c:272-280 msa_value_forwardable; the TEMP being single-definition: caller, ssa_rename gives multi-def temps a phi (observed: e1.c, the ternary pointer got a PHI and the store became UNKNOWN).
7. mem_ssa.c:~108 returns NULL on IJUMP; CFG: the asm goto and the switch table are clobber or visible as edges (g1/g2/b3.c).

**Tried.**
- Phi cover with disjoint stores in arms, loops (store before loop, store in loop, break), 64-bit and double, frame arrays, pointer into array: f1.c same (forwarding ran, 34 of 40 lines).
- Switch table with fallthrough into a case: b3.c same (CFG edges right; phi differs, no forward).
- `asm goto` jumping over a store (unconditional and conditional): g1.c, g2.c same (the asm is a clobber, the load never reaches cover).
- Ternary-selected pointer stores with side effects (two defs of the pointer TEMP): e1.c-e3.c same (phi made, store UNKNOWN).
- Union/partial overlaps (byte, half, float over int, 64-bit halves, char write into int slot): i1.c same, no forward (size or overlap test works).
- Block-scope `extern` of the same variable: c1.c same (one Sym).
- asm-label alias (`extern int g2 __asm__("g1")`): c2.c rejected, hosts disagree.

**Open.**  Volatile loads are forwarded (no volatile test in the function or in msa_is_clobber/msa_resolve_cover); not observable in single-threaded code,
so no program judged. Sub-word stores are excluded by line 351, so the bitfield idiom was not exercised. The pass is opt-in; every verdict needed
`TCC_MEM_SSA_FWD=1` and a list of disabled passes (so other passes with the alias defect do not mask it). Alias via `-O0` direct form changes
output at -O0 too while the flag is on, so only the pointer form (`h1.c`) is a judged hit.

## `msa_is_clobber`

- hash: 9352139dc9
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when the instruction may write memory, that is, when it must start a new memory version.

**Needs.**
1. Every opcode that writes memory carries a bit the mask keeps: `IR_HZ_MEM_WRITE`, `IR_HZ_CALL`, `IR_HZ_CALL_SEQ`, `IR_HZ_ASM`, `IR_HZ_VLA`, `IR_HZ_NONLOCAL`, `IR_HZ_CHAIN` or `IR_HZ_UPDATES_SRC`.
2. An op whose destination names memory (an lvalue dest, or a STACKOFF dest) is a clobber whatever its opcode.
3. No op that writes memory sits in a class the mask removes (`MEM_READ`, `FLAGS_SET`, `FLAGS_READ`, `BRANCH`, `RETURN`, `TRAP`, `HINT`, `CALL_PARAM`).
4. The instruction-level hazards are computed at all, which needs a bit of `IR_HZ_FROM_INSTR` in the mask.

**Checked by.**
1. `source/ir/op_props.c: ir_op_props` gives every STORE*/BLOCK_COPY/CALLARG_STACK/INIT_CHAIN_SLOT row `IR_HZ_MEM_WRITE`,
   INLINE_ASM/ASM_INPUT/ASM_OUTPUT `IR_HZ_ASM`, SETJMP/LONGJMP/BUILTIN_APPLY* `IR_HZ_NONLOCAL`, VLA_* `IR_HZ_VLA`,
   SET_CHAIN `IR_HZ_CHAIN`, LOAD_POSTINC/STORE_POSTINC `IR_HZ_UPDATES_SRC`; lines 34-35 keep exactly those bits.
2. Lines 35-36 add `IR_HZ_DEST_LVAL | IR_HZ_DEST_STACKOFF`; `source/opt/util/range.c: ir_q_instr_hazards` (29-36) sets them
   from the dest operand.
3. `source/ir/op_props.c: ir_op_props` — no row that writes memory has only removed bits; the two `IR_HZ_CALL_PARAM` rows
   are FUNCPARAMVOID/FUNCPARAMVAL, which bind an argument.
4. Lines 35-36: both added bits lie inside `IR_HZ_FROM_INSTR` (0x3F0000), so `range.c: ir_q_hazards` (52-53) does call
   `ir_q_instr_hazards`.

**Tried.**  `out/haz1.c` (an inline asm with a `"memory"` clobber, a call that writes the global through a pointer, a
struct-returning call) and `out/haz2.c` (a call between the store and the load): the `[mem-ssa]` dump of `haz2.c` shows
`i=1 DEF m1(store)`, `i=5 DEF m2(call)`, `i=6 USE reaches m2(call)`, so the load is not forwarded; judge `same` at every
level.

**Open.**  `IR_HZ_VOLATILE` is not in the mask, so a volatile access is a clobber only through its opcode's `MEM_WRITE`; whether
a volatile access can write memory without one was not looked at. The judge's coverage compiler in the shared work dir is a
zero-filled file, so `same` verdicts carry no per-function line counts here; the `[mem-ssa]` dumps were read instead.

## `msa_is_read`

- hash: fc7a88d825
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when the instruction observes the current memory version: a LOAD/LOAD_INDEXED/LOAD_POSTINC, or any op with an
lvalue src1 or src2, or an MLA with an lvalue accumulator.

**Needs.**  None beyond the types: both answers are safe.  A "no" leaves `use_reaching[i]` NULL and
`tcc_ir_mem_ssa_load_fwd` skips a load with no reaching def (line 361); a "yes" where nothing is read only records a use.

**Checked by.**  n/a.

**Tried.**  No program needed.

**Open.**  It does not test `irop_is_llocal` (only `IROP_NONE` answers yes today) nor the slot-3 accumulator of the MAC ops other
than MLA (UMAAL, SMLAB*, FMA/FMS/FNMS); both are false negatives, the safe direction.  With `do_validate` on, verify() prints a
FAIL for a reachable read it misses.

## `msa_def_loc`

- hash: 0c10020a1d
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns the location a clobber writes: `memloc_of` of the destination for a plain STORE, `MEMLOC_UNKNOWN` for every
other clobber.

**Needs.**
1. For a plain STORE, `memloc_of` answers the location written or `MEMLOC_UNKNOWN` — never `MEMLOC_NONE` for a store that
   reaches memory, because `mem_may_alias` answers 0 for NONE and the store would be stepped over as disjoint.
2. A store through a pointer TEMP is resolved only when that TEMP's definition chain really gives the address at this store.
3. Every other clobber answers UNKNOWN, so it blocks every location.
4. `idx` is the store's own index, so the pointer chain looks at definitions before the store.

**Checked by.**
1. NOTHING.  `source/opt/analysis/memref.c: memloc_of` answers GLOBAL for a symref lvalue, FRAME for a direct own-frame
   StackLoc, UNKNOWN for any other lvalue, and leaves NONE only for a dest that is neither an lvalue nor a direct frame slot.
2. `memref.c: memref_resolve_ptr` (25-69) accepts only ADD/SUB/ASSIGN/LEA definitions and a symref or own-frame terminal and
   answers 0 otherwise, which the caller turns into UNKNOWN.  It uses `tcc_ir_find_defining_instruction`, a textual search.
3. Lines 64-65.
4. `mem_ssa.c:204` passes `i`.

**Tried.**  No plain STORE with a memory destination that `memloc_of` answers NONE was found: `out/cx1.c` (a `_Complex int` store
becomes a CALL), `out/mdt1.c` and `out/mdt2.c` (a `?:` of two global addresses reaches mem_ssa as one SELECT definition,
which `memref_resolve_ptr` refuses); judge `same`.  `out/sanity.c` and `out/haz2.c` show a global store answered GLOBAL and
a frame-slot store answered FRAME.

**Open.**  A STORE whose dest is `IROP_NONE` (`source/ir/frame_dfe.c:1687` tests for one) would answer NONE; whether such a store
can reach memory was not established.  `memref_resolve_ptr` takes the textually nearest definition of the pointer TEMP, which
need not dominate the store; no shape that keeps two textual definitions of one pointer TEMP at `ssa_rename` was found.

## `msa_new_def`

- hash: cbee89deb6
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Allocates a `MemoryDef` with the next version number and appends it to `m->all_defs`, growing the array.

**Needs.**  None beyond the types.

**Checked by.**  n/a.

**Tried.**  No program needed.

**Open.**  Nothing.  `d->version` stays below `m->num_versions`, which sizes load_fwd's `state`/`result` tables, and
`all_defs` holds every def `tcc_ir_mem_ssa_free` releases.

## `msa_exact_cover`

- hash: 43f2ed472e
- status: draft
- report: mem-ssa-fwd-ignores-alias-symbol.md, mem-ssa-fwd-ignores-block-extern.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when a store's location covers a load's location exactly: same kind, same symbol for a global, same offset,
same size, and a size above 0.

**Needs.**
1. Two locations of one kind with the same offset and size are the same bytes.
2. Two GLOBAL locations with different `sym` pointers are different objects.
3. A location of size 0 covers nothing.

**Checked by.**
1. Lines 262 and 266.
2. Line 264 compares `Sym *`.  NOTHING for one object that has two `Sym`s.
3. Line 266 (`s.size > 0`); the caller only asks with `L.size` 4 or 8 (`mem_ssa.c:355`).

**Tried.**  `out/bext1.c` — two block-scope `extern` declarations of one variable: the load of the outer symbol is forwarded
over the inner symbol's store.  Judge `hit` with every other `Sym *`-comparing store->load pass switched off, and `same` with
memory-SSA off as well.  See `mem-ssa-fwd-ignores-block-extern.md`.

**Open.**  The `alias` attribute and asm-label names were not re-run: they are an open report.  FRAME locations have no symbol, so
two frame slots at one offset are taken for the same bytes; whether the frame layout can give two live objects one offset was
not checked here.

## `msa_value_forwardable`

- hash: c698c87de2
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when a store's value operand can be read at a later load: an immediate, or a vreg of type TEMP that is not an
lvalue.

**Needs.**
1. The TEMP holds at the load the value it held at the store, so it has no second definition between them.
2. An immediate is the same value at both points.

**Checked by.**
1. Lines 274-279 reject lvalues and non-TEMP vregs.  The one-definition part is guaranteed only by
   `source/ir/regalloc_entry.c: ra_promote_multidef_temps_to_vars` (called at 2935), and that pass returns early for a function
   with one block (line 101), one that takes a label address (line 111) and one with IJUMP/SETJMP/NL_SETJMP (line 121).
   NOTHING in those three cases.
2. Line 276.

**Tried.**  `out/mdt1.c` and `out/mdt2.c` — a `?:` of two global addresses in a function that takes a label address, so the
promotion is skipped: the `?:` reaches memory-SSA as one SELECT definition, no TEMP with two definitions exists at
`ssa_rename`, and nothing is forwarded wrongly.  Judge `same`.

**Open.**  Whether any shape keeps two textual definitions of one TEMP past the flat pipeline into `ssa_rename` is not
established; the ternary arms that produce them earlier are folded into a SELECT first.  At -O0 the promotion does not run at
all (`regalloc_entry.c:2931`), but memory-SSA then renames only the entry block.

## `msa_resolve_cover`

- hash: 3ca93c0bcb
- status: draft
- report: mem-ssa-fwd-ignores-alias-symbol.md, mem-ssa-fwd-ignores-block-extern.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Walks back from a memory version to the one store that provides location L's value there, or NULL when there is none or
more than one.

**Needs.**
1. Every store between the load and the store found either does not touch L or is the store found.
2. The store found dominates the load, so its value vreg is available there.
3. A phi has one operand per way into its block, and each operand is the exit version of that predecessor.
4. A block's reaching version is the version at the end of its dominator-tree parent.
5. The memo tables are per L and sized for every version.
6. A loop resolves to NULL.

**Checked by.**
1. Lines 293-297: a store that may alias but does not exactly cover answers NULL.  Whether "may alias" is right is
   `memref.c: mem_may_alias` (line 205) — NOTHING for two `Sym`s of one object.
2. Lines 310-318 (every incoming must give the same store) plus the dominator-tree rename (176-227); an operand never filled is
   set to the entry def (line 247), which resolves to NULL.
3. `mem_ssa.c:156` takes `num_preds` from the CFG.  `source/ir/cfg.c: cfg_build_edges` adds the asm goto targets (88-90) and
   the switch table's `targets[]` (104-117) but not `table->default_target`; `mem_ssa.c:98-101` bails on IJUMP.  NOTHING for the
   switch default — the frontend's bounds check always jumps to the default, so the edge exists from another block.
4. Lines 176-227; `cur` is restored on leaving a subtree (line 226).
5. `mem_ssa.c:331-332` clears the tables per load; phis are counted into `num_versions` (line 161).
6. Line 302.

**Tried.**  `out/bext1.c` — hit, see `mem-ssa-fwd-ignores-block-extern.md`.  `out/swdef1.c` and `out/swdef2.c` — a switch whose
default enters a block that also has a real predecessor: the phi at that block keeps an entry operand from the bounds check,
so nothing is forwarded; judge `same`.  `out/sanity.c` — a join where every incoming resolves to one store forwards
correctly, and a load after a call is not forwarded; judge `same`.

**Open.**  `mem_may_alias` treats a size-0 location as one byte (`memref.c: ranges_overlap`), so a store of unknown width could
be stepped over by a load further on; no plain STORE with a STRUCT or FUNC btype was found.  `mem_ssa.c:98-101` bails on IJUMP
but not on a label address that no computed goto uses, and the CFG's missing switch-default edge is only covered by the
bounds check the frontend always emits.

## `tcc_ir_mem_ssa_verify`

- hash: e3e7b7e88f
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 0 and prints a message when a read in a reachable block has no reaching def, or when a phi has the wrong arity
or an unfilled operand; 1 otherwise.

**Needs.**  None beyond the types: both answers are safe.  `source/ir/regalloc_entry.c:2977-2979` only prints what it returns.

**Checked by.**  n/a.

**Tried.**  No program needed.

**Open.**  It checks neither that a reaching def is the right one nor that a phi operand is the right version.  With the build's
default fill (line 247) an unreachable predecessor's operand is the entry def, which passes.  It would report a FAIL for a read
that `msa_is_read` misses.

## `msa_ver`

- hash: 2193ddf400
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Formats a memory version as `m<N>(entry|phi|store|call)`, or `<null>`, into a buffer.

**Needs.**  None beyond the types.

**Checked by.**  n/a.

**Tried.**  No program needed.

**Open.**  Nothing; only `tcc_ir_mem_ssa_dump` calls it.

## `tcc_ir_mem_ssa_free`

- hash: df7c1c8e79
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Frees the defs, the phi array with each phi's `incoming` array, the three per-instruction arrays, the reachable bitmap
and the state itself.

**Needs.**  None beyond the types.

**Checked by.**  n/a.

**Tried.**  No program needed.

**Open.**  It reads `m->cfg->num_blocks`, so the CFG must outlive the state; `regalloc_entry.c:2984` frees the state while the CFG
lives on.
