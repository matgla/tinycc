# source/opt/flat/ipa/tu_func_summary.c

## `tcc_ir_collect_tu_func_summary`

- hash: 82bb301253
- status: draft
- report: static-read-through-poisoned-vreg.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Builds, once per function Sym after register allocation, the TU summary: callees, static reads/writes, the mod-ref set (global_writes, writes_unknown) and a body_elide_blocker flag; marks `tu_static_writer`.

**Needs.**
1. Every write the body can make is a global_writes entry, a frame write, or sets writes_unknown (mod-ref soundness).
2. A global_writes/static_writes entry names the object actually written (alias symbols, split block-scope externs).
3. static_reads contains every static read or whose address may be read through (tu_no_readers soundness, together with tu_source_reads).
4. A vreg with several definitions never hides a static address from the read/escape tests.
5. Every escape route of a static address (store value, call arg, return, asm, compare to pointer) leads to a read.
6. Every opcode that writes memory outside STORE* is in the opaque list (writes_unknown).
7. Calls: direct call adds callee, indirect call sets writes_unknown; block-copy helper destination resolved exactly.
8. The 128-entry map overflow is treated as "everything escaped".
9. A summary stays valid when the function is recompiled (late reopt) - collected only once.

**Checked by.**
1. 631-653, 699-735 (stores via memloc_of; unnamed -> writes_unknown), 655-665 (calls)
2. NOTHING (not examined beyond b1.c, see Tried)
3. 595-833 plus pre-opt tu_source_reads; partly - see 4
4. NOTHING (hit: report)
5. 539-591 handle STORE value, LOAD src1, FUNCPARAMVAL only; return is caught only by the pre-opt walk (tu_func_summary.c: tcc_ir_collect_tu_static_reads_preopt)
6. 631-653 list (not audited against the full opcode table)
7. 655-696
8. 851
9. 460, regalloc.c: run_post_alloc_passes (skips ir_late_reopt_phase)

**Tried.**
- 2: b1.c / a4.c, callee writes through `alias` of a global, caller reads the global at -O1: same (a4 differs at -O0, known alias-of-tentative-variable bug).
- 5: b4.c, `return &g` read by main: same (pre-opt walk catches it).
- 3: a1.c (`c ? &g : &h`) same, the shape is folded; a2.c, b3.c hit (poisoned vreg).
- b2.c (loop pointer reassigned to param): hit, but irexec names ssa:licm_field_ptr (known bug licm-field-ptr-hoists-over-pointer-change), not this function.

**Open.**  Items 6, 8, 9 not attacked; 2 only one alias shape and no split extern; summary for post-alloc IR operands not checked; nested functions and static-chain writes not tried.
- 2026-12-04 (Claude Opus 5.5): body changed (081941fb76 -> 82bb301253) by cece2109f6: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); conditions above unaffected.

## `tu_symset_add`

- hash: 975151b8f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends sym to the set unless NULL or already present, growing the array 4, 8, 16, ...

**Needs.**  1. the array holds capacity 4 at count 0 and doubles at each power of two from 4
2. items is NULL or valid for count entries

**Checked by.**  1. line 31-32: count 0 -> 4 slots; count 4, 8, 16 -> 2*count; counts 1-3 and 5-7 never hit the test, so each is full exactly at the power of two. 2. tu_symset_free resets items and count together.

**Tried.**  nothing needed: no NOTHING.

**Open.**  nothing

## `tu_symset_contains`

- hash: 2f2d93e1c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Linear membership test.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  n/a

**Open.**  nothing

## `tu_symset_free`

- hash: dda5cef36e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the array and resets the set to empty.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  n/a

**Open.**  nothing

## `tu_summary_lookup`

- hash: e945afc402
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Finds the summary of func_sym in the list, else NULL.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  n/a

**Open.**  NULL answers are treated as unknown by tu_modref_walk (safe).

## `tcc_ir_tu_func_summary_clear_all`

- hash: 4a641fe7fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees every summary with its five sets and the source-read set.

**Needs.**  every set of a summary is freed before the summary; head reset

**Checked by.**  lines 70-76 free all five sets, then the node, then advance; line 78 frees tu_source_reads.

**Tried.**  n/a

**Open.**  Caller state.c clears per file; stale Sym pointers in tu_source_reads are dropped here.

## `tu_extract_sym`

- hash: 2cc06ad699
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the Sym of a symbol operand or NULL.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  n/a

**Open.**  nothing

## `tu_is_static_global_candidate`

- hash: 31b070c114
- status: draft
- report: tu-is-static-global-candidate-accepts-alias.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `1` iff `sym` is a non-function, non-weak, non-dllimport, non-`used`, `VT_STATIC`, non-`const`, non-`volatile` symbol eligible for dead-static-store elimination.

**Needs.**
1. `sym` is non-null, not a function (`VT_FUNC`), and defines internal TU storage (`VT_STATIC`, not `weak` or `dllimport`).
2. `sym` is not `__attribute__((used))`, not `const`, and neither `sym` nor any array element / struct member of `sym` is `volatile`.
3. `sym` is not an `__attribute__((alias(...)))` of another object and does not share its storage with any alias symbol.

**Checked by.**
1. Lines 91-96 (`!sym`, `VT_FUNC`, `weak`, `dllimport`), lines 101-102 (`!(sym->type.t & VT_STATIC)`).
2. Lines 98-99 (`sym->a.used`), lines 104-105 (`VT_CONSTANT`), lines 107-108 (`sym->type.t & VT_VOLATILE`); NOTHING checks element `VT_VOLATILE` on arrays or volatile struct members (`parse_btype_qualify` pushes qualifiers down onto `type.ref`).
3. NOTHING — `alias` is not checked (`tu-is-static-global-candidate-accepts-alias.md`, `out/a5_alias_static_of_extern.c`, `out/a10_alias_static_of_static.c`).

**Tried.**  `out/a15_dead_statics_cover.c` (`const`, `volatile`, `used`, `weak` globals, `same`; 12 of 16 lines covered).

**Open.**  Deleting a write to a `static volatile int arr[4]` or a `volatile` member of a `static` struct is not checked in `tu_is_static_global_candidate` (or `dead_static_store.c:260`), though not directly observable by stdout in `judge` without MMIO.

## `tu_vreg_map_lookup`

- hash: 6c1fc931b7
- status: draft
- report: static-read-through-poisoned-vreg.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the static a vreg is derived from, NULL when none, poisoned or the map overflowed.

**Needs.**  NULL must only be answered when no read through the vreg can touch a static

**Checked by.**  1. NOTHING for the poisoned case (open report). Overflow: tcc_ir_collect_tu_static_reads_preopt lines 306-333 re-scan every symbol operand.

**Tried.**  The poisoned case is the open report; not repeated.

**Open.**  Overflow fallback only covers sym operands, which is enough because every address is born from one.

## `tu_vreg_map_def`

- hash: 13ff5db09f
- status: draft
- report: static-read-through-poisoned-vreg.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records a definition of vr deriving sym; a differing definition sets the entry to NULL for good; a full map becomes OVERFLOW.

**Needs.**  1. a NULL entry must be read as 'unknown static', not 'no static'
2. more than 128 vregs must degrade safely
3. vr < 0 ignored

**Checked by.**  1. NOTHING (open report). 2. caller fallback lines 306-333. 3. line 138.

**Tried.**  Only the report's shape; overflow was read, not run (needs >128 defining vregs).

**Open.**  A 129-vreg program was not written.

## `tu_dest_def`

- hash: c668111ac7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the vreg an instruction defines through its destination, or -1; indexed and post-inc stores excluded.

**Needs.**  1. every op that redefines a vreg is either reported here or by tu_note_postinc_def
2. stores through a pointer are not a def

**Checked by.**  1. line 165 plus tu_note_postinc_def lines 174-177; has_dest ops return the dest vreg via irop_dest_defines_vreg. 2. line 165, and irop_dest_defines_vreg.

**Tried.**  Tests d3/d4 (pointer tables, loops, asm barrier): same.

**Open.**  Ops with a second destination (long multiply, 64-bit call results) not examined.

## `tu_note_postinc_def`

- hash: a97569adee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records the moved base pointer of a post-increment as a definition deriving nothing.

**Needs.**  the moved base is src1 for LOAD_POSTINC and dest for STORE_POSTINC

**Checked by.**  lines 174-177 pick exactly those.

**Tried.**  d4.c style loops: same.

**Open.**  Entry NULL = poisoned: see the open report.

## `tu_block_copy_call_ids`

- hash: 69d742c7b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks per call id the VOID calls of memcpy/memmove/memset and the __aeabi forms, whose arg 0 is a pure write target.

**Needs.**  1. only VOID calls are marked (a used result is a pointer to the static)
2. the callee is the library helper, not a user function of that name
3. ids[] covers every cid

**Checked by.**  1. line 209. 2. ir_opt_helper_table_name. 3. lines 187-199 size by the maximum id.

**Tried.**  d1.c (result of memset used: same), d2.c (memcpy into static, read later: same).

**Open.**  nothing

## `tu_is_block_copy_dest_param`

- hash: 268012face
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when q is parameter 0 of a marked block-copy call.

**Needs.**  param index 0 is the destination of every listed helper

**Checked by.**  line 222; all listed helpers take dest first.

**Tried.**  d2.c: same.

**Open.**  nothing

## `tu_is_block_copy_helper`

- hash: dd805991c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Name predicate for the memcpy/memmove/memset family.

**Needs.**  every listed name writes only through arg 0 and reads nothing else of a static dest

**Checked by.**  list at lines 337-339.

**Tried.**  n/a

**Open.**  Names missing from the list only make the answer 'no', the safe side.

## `tu_modref_walk`

- hash: f0605f4482
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Says whether any function reachable from callee may write L, answering yes on any uncertainty.

**Needs.**  1. weak, missing and writes_unknown summaries answer yes
2. the visit bound answers yes
3. a skipped block-copy helper reached through a callee was already folded into that callee

**Checked by.**  1. lines 379-395. 2. lines 374, 402. 3. lines 385-391 (comment states the argument; not checked by program).

**Tried.**  Did not run in Sonnet's programs. Verifier: out/e1.c (struct copy of a global, then a call that writes another global / a call whose callee writes the global's field, then a read of the copy; reached through copy_source_load_fwd's tcc_ir_call_may_write): `same`, 23 of 33 lines ran (the transitive walk included).

**Open.**  Only global_writes is consulted for MEMLOC_GLOBAL; other kinds rely on writes_unknown. Not exercised.

## `tcc_ir_collect_tu_static_reads_preopt`

- hash: 398cf1a507
- status: draft
- report: static-read-through-poisoned-vreg.md, tu-static-reads-linear-order-misses-backward-use.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Scans pre-optimization IR to add any static global candidate read, dereferenced, or escaping through an address other than pure address derivation or a void block-copy destination argument into `tu_source_reads`.

**Needs.**
1. Every read, non-derivation address use, and non-`FUNCCALLVOID`-block-copy-dest-param escape of a static candidate is inspected in `rops[]`.
2. Pointer vregs derived from a static (`ASSIGN`, `ADD`, `SUB`, `LEA`, `MLA` accum) remain mapped to every static they may hold even across multiple definitions (no silent clearing on poison).
3. Pointer uses/escapes at lower IR indices than their `&g` definitions (reached via `goto` or backward loop edges) see those definitions.
4. Map overflow (`TU_VREG_MAP_OVERFLOW`) and `POSTINC` base updates conservatively record every static address use.

**Checked by.**
1. Lines 186-214 and 262-270 inspect `src1`, `src2`, and `MLA` accum; `tu_block_copy_call_ids` (lines 209-211) restricts dest-param skipping to `TCCIR_OP_FUNCCALLVOID`.
2. NOTHING — `tu_vreg_map_def` (line 144-145) poisons `map[i].sym` to `NULL` on a second different definition (known bug `static-read-through-poisoned-vreg.md`).
3. NOTHING — lines 231-298 build and query `map` in a single `0..n-1` pass (`tu-static-reads-linear-order-misses-backward-use.md`, `out/a9c_goto_escape_before_def.c`, `out/a9d_goto_indexed_before_def.c`).
4. Lines 216 (`tu_note_postinc_def`) and 301-326 (overflow fallback scan).

**Tried.**  `out/a14_preopt_overflow_and_postinc.c` (>128 vregs triggering `TU_VREG_MAP_OVERFLOW`, `memcpy` dest vs src, `LOAD_POSTINC`, `same`; 63 of 73 lines covered). `out/a9b_loop_read_before_def.c` (`same` because post-opt LICM hoisted `&g`, though `tu_source_reads` missed it).

**Open.**  Nothing beyond the two reports (`static-read-through-poisoned-vreg.md` and `tu-static-reads-linear-order-misses-backward-use.md`).

## `tcc_ir_call_may_write`

- hash: 6b6ccc6cfb
- status: draft
- report: csfwd-ignores-alias-write-in-call.md, call-may-write-treats-user-block-copy-name-as-helper.md, call-may-write-memref-resolves-only-last-temp-def.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `1` if call instruction `call_idx` may write `MemLoc L`, resolving direct block-copy/fill library helpers at the call site via `memloc_of_pointer` and falling back to `tu_modref_walk(callee, L)` otherwise.

**Needs.**
1. Non-call indices, unknown `L.kind`, indirect calls (`!callee`), weak callees, missing summaries, and `writes_unknown` return `1`.
2. A callee is only treated as a library block-copy/fill helper (`tu_is_block_copy_helper`) when it is actually an external library helper (`ir_opt_helper_table_name`), not a user function of the same name.
3. For a block-copy helper, `memloc_of_pointer(ir, dst, call_idx)` soundly resolves `dst` (or returns `MEMLOC_UNKNOWN` if multi-defined/ambiguous) and uses the right length parameter index (`1` for `__aeabi_memset`/`__aeabi_memclr`, `2` otherwise) with conservative fallback `1 << 30`.
4. `mem_may_alias(D, L)` and `tu_modref_walk(callee, L)` account for symbol aliases sharing the same storage as `L.sym`.

**Checked by.**
1. Lines 412-422 (`call_idx`, `L.kind`, `!callee`), and `tu_modref_walk` lines 379-395 (`weak`, `!s`, `writes_unknown`).
2. NOTHING — line 430 calls `get_tok_str(callee->v, NULL)` instead of `ir_opt_helper_table_name(callee)` (`call-may-write-treats-user-block-copy-name-as-helper.md`, `out/a7b_user_memset_may_write.c`).
3. Line 441 selects `len_idx`; lines 442-448 guard immediate length `(0, 1<<30)`. NOTHING in `memloc_of_pointer` / `memref_resolve_ptr` (`memref.c:31`) rejects a multi-def `TEMP` (`call-may-write-memref-resolves-only-last-temp-def.md`, `out/a8e_call_may_write_diamond.c`).
4. NOTHING — `mem_may_alias` and `tu_modref_walk` compare `Sym *` pointers without alias resolution (known bug `csfwd-ignores-alias-write-in-call.md`).

**Tried.**  `out/a16_tcc_ir_call_may_write_cover.c` (helper call + indirect call, `same`), `out/a8c_call_may_write_diamond.c` (`same` when `&G` load was last), `out/a8d_call_may_write_diamond.c` (`same`).

**Open.**  Nothing beyond the three reports above.
