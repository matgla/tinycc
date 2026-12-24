# source/frontend/gen/inline/emit.c

## `erase_section_range`

- hash: 74513bd62b
- status: draft
- report: alias-of-static-inline-never-emitted.md
- by: MiniMax-M4, 2026-12-03
- kind: fact

**Says.**  It removes `[start, start+size)` from one section: the tail moves down by the largest multiple of `unit` that is not above `size`, the section shrinks by that shift, the vacated bytes are zeroed, the section's symbols and relocations move with the tail, the relocations inside the range are dropped, `$t`/`$d` markers inside it become `SHN_ABS`, and under `-g` the in-place addends of non-alloc sections and the buffered line program are rewritten.

**Needs.**
1. `unit` is a power of two.
2. The range lies inside the section: `start + size <= data_offset`.
3. The tail keeps the alignment `unit` promises: the shift is a multiple of `unit`.
4. Nothing live lies inside the erased range.
5. The range begins at the first byte of the dead thing and ends at its last byte.
6. Every symbol of the section past the range moves down by `shift`, compared at its true address.
7. A symbol inside the range that nothing re-emits does not stay pointing into the section, and a `$t`/`$d` marker inside it does not stay in the section.
8. The section's own relocations past the range move down by `shift`; those inside the range are dead.
9. A relocation in another alloc section against a named symbol of this section needs no change.
10. A relocation in a non-alloc section against this section's section symbol (in-place addend) moves with the tail, and one inside the range points at a tombstone.
11. The buffered DWARF line program is patched the same way.
12. The bytes vacated at the end are zero.
13. What ICF recorded about the section, and the pads a text split would leave out, are adjusted before the bytes move.
14. A text window that has spilled part of the section is read back before the bytes move.
15. A NOBITS section has no bytes to move and none to zero.

**Checked by.**
1. NOTHING in the function; the callers: `emit.c:1402-1404` (gc: `sh_addralign`, or 4 for an executable section) and `emit.c:242` (late reopt: 4).
2. `emit.c:58`.
3. `emit.c:70` — holds only because of 1.
4. The caller `emit.c:1376-1405` (gc erases only nodes nothing reaches, highest address first) and `emit.c:1323` (a relocation into a node keeps it alive).
5. NOTHING; the caller computes `start` with `sym_section_addr` (`emit.c:34-41`), which masks bit 0 for every symbol of an executable section — see the report.
6. `emit.c:106-110`, with the masked address of 5.
7. `emit.c:126-132` for the markers, and only when `shift != 0`; the caller `emit.c:1385-1401` tombstones the dead node's own symbols. NOTHING for the `shift == 0` return at `emit.c:71-72`.
8. `emit.c:147-162`.
9. `emit.c:106-110` — the named symbols themselves move, and the addend is symbol-relative.
10. `emit.c:184-226`.
11. `emit.c:231-236` (`tcc_debug_line_erase_range`, tccdbg.c:2064).
12. `emit.c:93-94`.
13. `emit.c:76-78`.
14. `emit.c:79-80`.
15. `emit.c:55`, `85`, `93`.

**Tried.**
1. No program can make `unit` a non-power of two: it needs inline asm or an object file, and ARM asm makes a program "rejected" on the x86-64 hosts. Not run.
7. `b1_filler`, `b4_filler8`: a dead body of 6 bytes with unit 8 returns at `emit.c:71-72`, so its `$t`/`$d` markers stay in `.text` and `.text` has the same size with and without gc; the disassembly desyncs, nothing runs wrong.
12. Not run: an append after the erase needs a second file compiled after gc, and a one-file program cannot produce it (late reopt appends code, not a string literal, to the section it erased).
14. Not run: it needs a translation unit larger than the text window.
3, 8, 13. In `.text` under `-ffunction-sections`: `b1_filler`, `b1_reopt`, `b3_reopt_ptr`, `b3_reopt_switch`, `b4_filler8`, `b5_many_dead`, `b5_reopt_gc`, `b6_big_dead`, `b6_no_reclaim`, `b6_tail_end`, `b6_deep_tail`, `b7_two_sec`, `b7_icf_gc` — same; the objects show the dead symbols at `SHN_ABS` and the live ones shifted by the same amount.
4, 5, 6, 15. In data sections and in a custom executable section: `b1_data`, `b1_tail_ptr`, `b2_rodata_ptr`, `b2_data_ptr`, `b2_bss`, `b2_two_dead`, `b4_data_align`, `b5_dead_pool`, `b5_dead_relocs`, `b7_rodata_mix`, `b8_mytext` — same.
5, 6. Objects in `.text` at odd offsets: `b8_odd_glob` (dead size 9, `shift` 8 < size) is correct; `b8_odd_text` (dead size 8, `shift == size`) is the hit in the report.

**Open.**
- Coverage cannot be measured: the coverage compiler instruments only `source/opt`, `source/ir`, `source/backend` and `source/machine`, so the judge answers "coverage: unknown" for every program. Which paths ran was read from the objects (tombstoned `SHN_ABS` symbols, shifted values, section sizes).
- The DWARF half (lines 181-236) was not judged: the judge never passes `-g`, and `#pragma comment(option, "-g")` segfaults armv8m-tcc at every level (`out/g1.c`, `out/g3.c`-`out/g6.c`; `out/g2.c`, with `-g` on the command line, compiles). Compiling every erase program with `-g` by hand at -O0/-O1/-O2/-Os gave no error, but the rewritten addends were not checked against addr2line.
- A relocation in an alloc section against a section symbol of the erased section (in-place addend) is not adjusted: line 192 skips alloc targets. Section symbols exist only under `-g`, so the judge cannot reach it.
- An object in an executable section can only be judged in `.text`: gcc rejects a custom section that holds both a function and an object ("section type conflict"), and tcc makes a data-only custom section writable, which the test runtime does not initialise (`b7_custom_sec`: verdict o0, zeros).
- Internal errors met: `'gen_fill_nops' bytes are not aligned to: 2-bytes` when the data objects in `.text` add up to an odd size (the first version of `out/b8_odd_text.c`, since edited), and the `-g` pragma segfault above.
- `b4_rodata_filler.c` was judged "unclean" (index out of bounds under the sanitizer) and was not re-judged; it is not evidence.
- Lines 1-29 and 238-242 of emit.c were not reviewed; the function itself (43-237) was read in full.

**Fix reviewed** (Claude Opus 5.5, 2026-12-04; 2136024325): the fix is in the caller's helper `sym_section_addr`, which no longer masks bit 0 of an STT_OBJECT symbol in an executable section, so the gc node and the erase range start at the object's own first byte; this body is unchanged and its contract (start is the object's true offset) now holds. Side effect noted in the commit: dead `&&label` symbols are tombstoned to SHN_ABS, section bytes unchanged. Correct.

## `gen_late_reopt_functions`

- hash: 449b3a98d0
- status: draft
- report: deferred-body-ignores-option-pragma.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: fact

**Says.**  At the end of the unit, for every kept function flagged `func_late_reopt`, it cuts the function's first code out of its section (symbols, relocations and debug addends moved), compiles the saved tokens again with the static-fold gate open, lets ICF aliases follow the new body, and detaches the saved body.

**Needs.**
1. Only a function that is flagged, not ICF-folded, still has its tokens and is not a nested function is replayed.
2. [st_value, st_value + st_size) of the symbol is exactly the first body (literal pool included) and nothing else that is live.
3. After the cut everything behind it keeps its meaning: symbols and relocations of the section move by the shift, the markers inside the range go, the tail keeps the alignment its code and data need (not only 4 bytes: `aligned(N)` functions).
4. Every other function symbol that pointed at the cut body (ICF aliases, `alias` attribute) follows the new body.
5. The new body goes into the section of the old one, and the saved tokens are the function's, not a copy shared with another.
6. The replay compiles under the same environment as the first compile: dialect, `#pragma pack`, `-f` options, diagnostics anchor, inline budget.
7. The facts the replay folds on (`possibly_written`, `addrtaken`, `tu_no_readers`) are final when it runs: every body that can write or read the static has been parsed.
8. What other code assumed of the first body (return class `func_ret_zext`, ICF records, text-window state) holds again or is forgotten.
9. Once replayed the function is not emitted a second time (`fn->sym`, `func_late_reopt`, tokens).
10. A function in a unit with coverage counters is not compacted (their offsets are not rewritten).

**Checked by.**
1. emit.c l.284-299 (sym, `func_late_reopt`, `func_icf_folded`, `func_str`, `nested_func`).
2. emit.c l.316-319 + 340 use `st_size` as set by gen_function (function.c `elfsym(sym)->st_size = ind - func_ind`); `erase_section_range` returns without cutting when the range runs past the section (l.63) or the shift is 0 (l.76). No line checks that nothing else is inside the range: it rests on gen_function.
3. emit.c l.75 (shift is a multiple of `unit` = 4 only), l.109-139 (symbols), l.144-168 (relocs), l.186-231 (DWARF addends), l.81-85 (ICF, split pads, text window). Alignment above 4: NOTHING (an `aligned(16)` function behind the cut moves by a multiple of 4: `out/h4.c`, symbol `h1` at 0x08 in a 16-aligned `.text`; the judge cannot confirm it, see Open).
4. emit.c l.327-339 (collect STT_FUNC symbols at exactly `old_start` in that section) and l.377-388 (give them the new value, size, section). A symbol of another type, or one inside the range but not at its start: NOTHING.
5. emit.c l.306-314, 361 (section from the symbol's own `st_shndx`, EXECINSTR only). The token copy: l.344-354.
6. emit.c l.358 (yasc), l.366 (pack), l.367 (diag anchor), l.364 (budget), l.365 (file). Options set by `#pragma comment(option)`: NOTHING (new bug, `out/k8.c`).
7. state.c l.301-323 (owed inline bodies are emitted before the dead-static analysis and the first call; `gen_deferred_function_bodies` too); the second call at state.c l.357 follows `gen_inline_functions`. The fold itself is global_init_prop.c l.74-92, not this function.
8. icf.c l.76 (`tcc_icf_section_changed` via emit.c l.81, forgets recorded bodies), function.c l.1810 + ret.c l.26-37 (a recompile keeps the zero-extension promise), outline tables are keyed by code.
9. emit.c l.398-407.
10. emit.c l.277 (`do_compact = !s->test_coverage`).

**Tried.**
- 3: `out/c1.c`, `out/e1.c`, `out/d3.c`: six functions re-emitted in a row with sizes 10 and 14 bytes (shift 8, 12) between functions with literal pools, a table of function pointers, calls both ways: same at all levels.
- 3: `out/c2.c` computed goto table in a static local, 7-case switch, static locals with string tables in re-emitted functions: same.
- 3: `out/c4.c` variadic function, struct return, double and long long arithmetic in re-emitted functions: same.
- 4: `out/e1.c` (-O1: three identical static functions, two folded onto the first, the first re-emitted: calls through the aliases reach the new body, checked in the symbol table); `out/d1.c`, `out/d2.c` with an `alias` attribute before and after the definition: same.
- 7: `out/a1.c`-`a4.c` static written by a `static inline` writer that is noinline, called through a pointer, or emitted at the end: same. `out/j1.c` seven statics written by array index, member, bit-field, union member, `memcpy`, `^=` and pointer arithmetic, read by seven functions: same. `out/g1.c`, `out/g2.c` the only reader of a written static reachable through an `alias` or a pointer table: same (the store stays).
- 8: `out/f1.c`-style `__typeof__` function declaration (flags on a shared function type): the second function is not re-emitted; no sharing seen. `out/i1.c`, `out/i2.c` static local in a function inlined into two callers and re-emitted: same.
- 6: `#pragma comment(option, "-fsigned-char")` before and `-funsigned-char` after a function: hit (`k8.c`, new bug); `k9.c` without the static read and `TCC_DISABLE_PASS=global_init` on `k8.c` are "same", so the replay is the cause. The same state is lost by deferred bodies and by the look-ahead token (`k10.c`, `k5.c`: second file).
- 6: `#pragma STDC FP_CONTRACT OFF` then ON after (`out/l1.c`): same (no fused result seen; weak, the program may not reach the fusion).

**Open.**
- Alignment above 4 (need 3): `out/h4.c` shows `h1` (`aligned(16)`) at 0x20 without the replay and at 0x08 with it, in a `.text` of alignment 16, but plain `aligned` on functions is not honoured by clang with ASan at -O0 (`h1.c`, `h3.c`, `h4.c`, `h5.c` all "unclean"), so there is no judged program and no report. Needs a way to see the address that the hosts agree on.
- `-g` (DWARF addends, l.186-241), `-ffunction-sections` (l.306-314), `text_split_pending`, `data_bias` and the coverage gate are not reachable through the judge: read, not run. Debug line tombstones were not checked.
- Which symbol types sit inside an erased range besides ICF aliases (need 4) was not enumerated: only STT_FUNC aliases are followed.
- `#pragma comment(option)` is the one environment difference found; other global state a body reads while compiling (`#pragma GCC`-style states other than pack and FP_CONTRACT, visibility) was not looked at.
- The fold itself (`global_init_prop`, `dead_static_store`, `tu_dead_statics`) was only attacked through the driver; those passes belong to other cards.
- Weak: the judge does not say which lines of the function ran; re-emission was checked with `armv8m-tcc` and objdump on `c1.c`, `e1.c`, `d4.c`, `h4.c`, not on every program.

## `gc_unreferenced_statics`

- hash: 924c946d72
- status: draft
- report: global-init-ignores-alias-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  At the end of a TU, erases this TU's local sized functions and objects that no root reaches (global/weak symbols, `used` statics, pinned sections, relocations from outside any candidate) through the relocation graph, then downgrades undefined globals no relocation names any more to weak.

**Needs.**
1. Every reference to a candidate is a relocation (or a global symbol, or a `used` flag); a reference with none (PC-relative branch inside the section) would be missed.
2. A relocation's target symbol maps to the node that holds the target byte, and its source offset to the node that holds the code (so the edge is followed only from live code).
3. Every local declared `used` (function, file or block scope) is a root.
4. A section referenced through a STT_SECTION symbol is entirely live; sections with deferred (merged) bytes are entirely live.
5. Candidate ranges are disjoint after the merge; an alias or a symbol inside another keeps the enclosing range live.
6. The erase keeps the tail's alignment (unit = section alignment, 4 for code) and moves every symbol and relocation after it by the same shift; symbols inside the dead range are retargeted so none points at moved bytes.
7. Nothing erased is a symbol another file/object (global alias, weak alias) still names.
8. Only symbols no relocation names any more become weak; nothing created after this call (pending aliases, yasc error names) needs the strong undefined binding.
9. Debug info (-g) and the DWARF line program stay consistent after erasing.
10. Marking terminates and covers every reachable node (work array size, edge CSR counts).

**Checked by.**
1. NOTHING for branches resolved with no relocation (tests below: none produced one; the TU's own calls all carry relocations, so the claim is only checked by running); 1298/1312 only look at relocation tables.
2. 1328-1331 (gc_node_at on target; source by r_offset, -1 = root at 1355)
3. 1370-1372 for file scope and block scope via global_stack: NOTHING for block-scope local statics (an open report names it; my b2 used a block-scope used static that survived only because it was also read, so not confirmed)
4. 1323-1326 (section symbol pins; never ran), 1303-1304 (deferred_head; never ran)
5. 1272-1285 (sort + merge; the extension branch 1280 never ran)
6. 1407-1410 (unit), erase_section_range symbol/reloc shifts, 1389-1405 retargets symbols
7. 1367-1368 (global/weak roots)
8. NOTHING (1428-1430 never ran in any program)
9. NOTHING beyond erase_section_range's own handling (two -g programs ran the erase, `same`)
10. 1345 (work sized nn, each node pushed once), 1340-1343

**Tried.**
- a1/a2/a3: dead statics between live ones, dead function chain, function-pointer tables, odd-size char arrays, .bss dead and live, section(".foo") with aligned 8/16/4: same, erase ran
- b1/c1/c2: the same under -g (erase ran in c1, c2): same
- b2: function-scope statics, one `used`: same
- b3/b4/d4/e3/e4: tables of pointers dead and live, struct tables, one-past-end pointers, chained dead functions: same (erase often did not run: those were dropped earlier)
- c3: custom-section functions, one dead among live: same
- d1: -ffunction-sections -fdata-sections: same (erase did not run)
- d2: `used` file statics, constructor/destructor: same
- d3: label-address tables, big struct: same
- e1: extern libc function used by live and dead code: same
- e2: aliases of statics (global, weak, static alias, object alias): same. The earlier card's report global-init-ignores-alias-symbol.md (static object written through an `alias`) still reproduces (verifier: tcc -O0 `3 8`, -O1 `3 3`); its defect is in global_init, kept on the report line because the earlier section named it
- f2/f3: -fsanitize=undefined, hard float: same
- a4: static function named only in inline asm: O1+ compile error, but GCC drops it as well unless `used`; with `used` it is same. Not a bug.
- f1: extern called only in `if(flag)` with flag 0: same, but line 1430 still never ran, so the weak downgrade is untested.

**Open.**  Weak: lines 1260, 1269-1270, 1304, 1319, 1325-1326, 1363, 1430 never ran in any program (section symbols, pinned sections, no candidates, weak downgrade). Condition 8 (weakening an undefined global that a later file of `tcc a.c b.c` or a later alias resolution still needs) and condition 1 (no-reloc branches from an earlier loaded object) need multi-file inputs the judge cannot take. Not read: the earlier card.

## `gen_deferred_function_bodies`

- hash: be101fcba0
- status: draft
- report: called-once-drops-used-static.md, called-once-loses-section.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Counts calls and other mentions of each deferred function in the saved bodies, turns called-once statics into
deferred inline bodies, marks few-callers ones with `call_sites`, and generates the rest callees first.

**Needs.**
1. A function that becomes an inline body is static.
2. A reference the scan does not see (non-deferred bodies, static inline bodies, data) still gets a definition.
3. A function named by a pending alias keeps a body of its own.
4. A weak, ctor, dtor or noinline function is not made once-inline.
5. A function marked `used` is emitted.
6. Attributes of the definition that decide placement (section) survive the move to InlineFunc.
7. A body whose meaning depends on its own frame or name is not replayed in a caller (asm, `&&label`, static local,
   `__func__`, alloca, frame address, apply_args, setjmp, return address).
8. Names in a replayed body bind as at the definition, not to the caller's locals, tags or typedefs.
9. Recursion, direct or mutual, does not expand without end.
10. A saved body is compiled in the state of its definition (pack, file, diagnostics, options, prototypes).
11. Every deferred function that is not once-inline is generated exactly once.

**Checked by.**
1. 1685, 1688.
2. 1685/1688 (`!sym->c`, `!addrtaken`) for earlier references; later ones by the emit-on-reference of inline_fns (1732).
3. 1686, 1689 (`is_pending_alias_target`). The open alias report concerns `static inline`, which is not deferred.
4. emit.c: called_once_body_ok, 799.
5. NOTHING -> called-once-drops-used-static.md.
6. NOTHING -> called-once-loses-section.md.
7. emit.c: called_once_body_ok, 801-815. Library `setjmp()` and `__builtin_return_address`: NOTHING.
8. NOTHING in this function (left to the inline expansion).
9. 1689 (`caller[j] != j`) and 1685 (`!self_calls`) for direct recursion; mutual recursion NOTHING here.
10. 1721-1725 (filename, anchor, pack); unprototyped calls by decl.c: defer_function_body; options: open report
    deferred-body-ignores-option-pragma.md.
11. 1768-1796 (post-order), 1808.

**Tried.**
- 5: out/used.c (`static used` function, one call, referenced by an asm `.set`): hit at -O1/-O2/-Os ->
  called-once-drops-used-static.md. used1.c/used2.c (two-unit forms) rejected by the host link.
- 6: out/secthit2.c (section shared with an anchor function, address taken in a `static inline` body): hit at
  -O1/-O2/-Os -> called-once-loses-section.md; sectn.c/sect2n.c (object-only forms) rejected, sect.c error (tcc -O0 link: "branch out of range" to the orphan section `mysec`, placed far from .text by the QEMU link script; an environment limit).
- 2: address and call of a once or few-callers static from a `static inline` body, and from a static table: same.
- 7: setjmp in a called-once callee, caller with live locals in a loop: same. Return address not tried (no portable
  output).
- 8: caller locals, typedef, enum constant and tag shadowing the callee's globals: same.
- 9: ping/pong and a two-function recursion with two call sites: same.

**Open.**  The yasc method mention lists (1582-1596, 1626-1628), edge array growth (1650-1653) and
check_every_static (1810-1813) never ran. `__PRETTY_FUNCTION__` does not exist in this tcc. Attributes other than
`used` and `section` that InlineFunc may lose (aligned, optimize) were not tried.

## `prune_unused_statics`

- hash: 114bcc21c7
- status: draft
- report: prune-drops-static-named-only-in-vla-param-bound.md, static-inline-ctor-dtor-never-registered.md, late-reopt-replay-drops-vla-param-bound-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Removes from the deferred lists (and tombstones) the static functions and objects that no root reaches by
name or relocation, then defines the surviving deferred objects.

**Needs.**
1. Every token string that is replayed for a live node is scanned for mentions.
2. A reference from code or data already emitted keeps its target.
3. A function that runs or is emitted without being named (external, used, weak, section, ctor, dtor) is a root.
4. The same for static inline bodies.
5. An alias target is a root, however the alias spells it.
6. A name after `.` / `->` is not a reference, except a yasc method.
7. All nodes of one symbol live or die together, and each live node's tokens are scanned.
8. A dropped symbol is never referenced by anything generated later.
9. Skipped tokens (TOK_LINENUM) do not break the `.`/`->` context; spilled strings are reloaded and released.

**Checked by.**
1. NOTHING (fails for a static inline function's VLA parameter bound: report 1)
2. 1038-1050
3. 975-976 (functions); data with such attributes is not deferred (`decl.c: defer_static_data`, comment only, not read)
4. 997 for external, used, emitted; NOTHING for ctor/dtor (report 2)
5. 1051-1054, by target token; open report alias-of-static-inline-never-emitted.md is nearby
6. 1093, 1097
7. 1094, 1109-1116; NOTHING scans the tokens of a node that 1115 makes live after the walk
8. NOTHING beyond 1 and 2
9. 1101-1102, 1133, 1104-1105

**Tried.**
- 1: static inline f with bound `tab[0]` (vlainl.c): hit, fixed by -fno-drop-unused-statics (report 1). Bound `bound`,
  `bound + 0`, non-static f (vladata.c, vlaexpr.c, vlaext.c): hit, but NOT this function: they still fail with
  -fno-drop-unused-statics; the late-reopt replay loses the bound's entry store (late-reopt-replay-drops-vla-param-bound-store.md, verifier). Bound `h()`, noinline h, recursive h, tentative
  `bound + 3`: same (nothing was dropped).
- 5: alias to a function's asm label: same. Alias of a static variable with a cleanup and a same-named member: same.
- 7: static with a tentative and an initialized definition, reached from a static initializer: same.
- 8: file-scope asm naming a static: rejected (ARM asm does not build on the host), so untested.

**Open.**
- Weak: lines 1128-1129 (dropping a deferred function) never ran in any program, nor did the yasc method lines
  1063-1071 and 1098-1100 or the TCC_CHECK_ALL_STATICS path 1176-1177.
- yasc module-qualified names after `.` were not examined (the judge takes C).
- `out/vlasz.c` (pointer-to-VLA parameter, bound `dims[n]`) fails at tcc -O0: known, docs/bugs/vla-pointer-param-bound-never-evaluated.md
  (also vla-pointer-parameter-row-size-never-computed.md).

## `called_once_body_ok`

- hash: 61ec1741f4
- status: draft
- report: called-once-drops-used-static.md, called-once-loses-section.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the token body of a called-once static function may be replayed into its only caller, 0 otherwise.

**Needs.**  1. no noinline/ctor/dtor/weak, no complex/vector return or parameter, no VLA parameter.
2. Body has no label address, inline asm, static local, __func__, __builtin_apply_args/setjmp/longjmp.
3. No big local array, and a non-void function has a return statement.
4. Body does not use alloca or read its own frame address (alloca, frame_address).
5. `used` attribute and explicit `section` attribute are honoured (the body is not dropped).

**Checked by.**  1. line 799-804.
2. line 806-808 (analysis.c scans).
3. lines 810-813.
4. line 814 body_uses_frame_builtins (783): alloca and frame_address. __builtin_return_address is not tested, and need not be: gcc documents that an inlined function's __builtin_return_address gives the address its enclosing function returns to, and gcc inlines such functions too.
5. NOTHING (known reports).

**Tried.**  out/ra2.c, judged hit (tcc -O1/-O2/-Os 1, hosts and -O0 0): not a miscompile, the hosts are kept from inlining by an `#ifndef __TINYC__ noinline`, and inlined `callee` returning `outer`'s return address is gcc's documented behaviour (report called-once-return-address.md rejected by the verifier). out/ra1.c: unclean (hosts disagree). out/v_em1.c (verifier: called-once static, unused static function and data, unused static inline): same, 13 of 19 lines ran. 5: not tried, open reports.

**Open.**  Token scans do not see names reached through macros expanded after saving or yasc aliases; nested functions and __builtin_unwind_init not examined.

## `called_once_budget_begin`

- hash: f10decc6b7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the inline-caller length and returns the old budget; the new budget is max(own_len*growth, large) - own_len (growth and large from env, cached).

**Needs.**  Caller pairs it with called_once_budget_end using the returned value.

**Checked by.**  none beyond the types

**Tried.**  nothing (trivial); out/v_em1.c (verifier) ran it: same.

**Open.**  nothing

## `called_once_budget_end`

- hash: 5fd5788710
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Restores the saved called-once budget.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing (trivial); out/v_em1.c (verifier) ran it: same.

**Open.**  nothing

## `deferred_alloc`

- hash: 0ad3631d0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Zeroed allocation (at least 1 byte) registered in the scratch list.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing (trivial); out/v_em1.c (verifier) ran it: same.

**Open.**  nothing

## `deferred_release`

- hash: fd020cc118
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees a scratch block and removes it from the list by swap-with-last; no-op if absent.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing (trivial); out/v_em1.c (verifier) ran it: same.

**Open.**  nothing

## `free_deferred_functions`

- hash: f2aecef7e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees all deferred bodies, data inits and scratch at unit end.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing (trivial); out/v_em1.c (verifier) ran it: same.

**Open.**  nothing

## `tombstone_unused_static`

- hash: 0e0d80904d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the sym unused and turns an undefined/common ELF symbol into an absolute zero-size one.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing (trivial); out/v_em1.c (verifier) ran it: same.

**Open.**  nothing

## `tcc_check_scratch_begin`

- hash: 1963675c3c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Creates the check-only scratch section once.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing (trivial); out/v_em1.c (verifier) ran it: same.

**Open.**  nothing

## `gc_node_cmp`

- hash: 3f6ea4ae35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  qsort comparator ordering nodes by section, start, end.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing (trivial); out/v_em1.c (verifier) ran it: same.

**Open.**  nothing

## `gc_node_at`

- hash: 5f083bad58
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Binary search for the node of a section that contains an address, or -1.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing (trivial); out/v_em1.c (verifier) ran it: same.

**Open.**  nothing

## `check_uncompiled_inline_functions`

- hash: d33026d6f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses once, check-only, the static bodies nothing generated, for flow diagnostics.

**Needs.**  1. Only bodies not compiled and not nested/va_arg_pack are parsed.
2. Parser state (pack, anchor, debug, file) is restored after each body.

**Checked by.**  1. line 1474-1482.
2. lines 1489-1505 save and restore; an error longjmps out and tccgen_finish cleans up.

**Tried.**  nothing found: only diagnostics, no code output; out/v_em1.c (verifier, unused static inline) ran 38 of 39 lines: same.

**Open.**  Error paths inside gen_function_check_only not examined.

## `check_dropped_statics`

- hash: b583498399
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses dropped static functions and data for diagnostics, then frees the lists.

**Needs.**  1. Debug output off while parsing.
2. Bodies/inits detached before parse so the free does not double free.

**Checked by.**  1. lines 1520-1521, 1538.
2. lines 1526-1527, 1533-1534.

**Tried.**  nothing: diagnostics only; out/v_em1.c (verifier, unused static function and data) ran 19 of 20 lines: same.

**Open.**  nothing

## `free_dropped_statics`

- hash: d3e45af988
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees dropped function/data entries and the scratch section; clears check_only.

**Needs.**  1. Callable twice (end of check_dropped_statics, then tccgen_finish) without double free.

**Checked by.**  1. dynarray_reset NULLs and zeroes counts; check_scratch set to NULL.

**Tried.**  out/v_em1.c (verifier) ran 14 of 16 lines: same.

**Open.**  nothing

## `sym_section_addr`

- hash: 3580cd8187
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a symbol's offset in its section, masking the Thumb bit only for STT_FUNC or non-object symbols in an executable section.

**Needs.**  1. An odd-offset STT_OBJECT is never masked.
2. A code symbol's bit 0 is only the Thumb tag.
3. shndx indexes a live section before sh_flags is read.

**Checked by.**  1. line 41 (type != STT_OBJECT).
2. lines 42-44: STT_FUNC, or any non-object in a SHF_EXECINSTR section.
3. line 43 (bounds and NULL checks).

**Tried.**  Verifier runs e1-e4 (inline bodies, statics, a table, -ffunction-sections pragma, alloca, a guard head, a late noreturn callee) ran it, 8 of 8 lines: same. A non-object NOTYPE data label at an odd offset inside an executable section would be masked one byte early, but the compiler gives such data STT_OBJECT.

**Open.**  STT_NOTYPE data labels in .text were not constructed.

## `erase_text_range`

- hash: ca9f2965f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Erases a text range with a 4-byte shift unit.

**Needs.**  none beyond the types

**Checked by.**  line 247 passes unit 4 (the callee keeps the tail 4-aligned)

**Tried.**  e4.c (a static noreturn callee defined later) did not take the late-reopt compaction path. Rework 2026-12-10: out/r2.c (reads of non-const statics never written: global_init_prop.c:89-93 defers the fold and flags func_late_reopt, so gen_late_reopt_functions erases the first body at emit.c:340) ran 3 of 3 lines; out/r4.c (r2.c with `// flags: -g -ffunction-sections`: the erase in a per-function section with DWARF line fixups) ran 3 of 3 lines; both judge same at every level. out/r1.c (a writer of a static nothing reads) and out/r3.c (static callers of a later static noreturn callee) did not reach it.

**Open.**  nothing

## `function_text_section`

- hash: 5653f2590e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns text_section, or under -ffunction-sections a per-function .text.<name> section with text flags and 4-byte alignment.

**Needs.**  1. Names of different functions give different sections, or sharing one is harmless.
2. Section flags and alignment suit code.

**Checked by.**  1. NOTHING: snprintf truncates at 279 chars, so two functions whose names share a 273-char prefix get one section. Placing both in it looks harmless (symbols are section offsets), but gc_sections then keeps or drops both together.
2. lines 438-441.

**Tried.**  1. Not run: no program shows a wrong result, only coarser gc. e1-e4 ran 9 of 12 lines (not 426, 432, 441: the per-function section branch): same.

**Open.**  A long-name collision under gc_sections was not run.

## `gen_inline_functions`

- hash: 5adb3ac8a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits every owed saved inline body at end of TU.

**Needs.**  none beyond the types

**Checked by.**  emit_inline_functions does the work

**Tried.**  nothing (trivial)

**Open.**  nothing

## `gen_owed_inline_functions`

- hash: e2358b2a53
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits only the referenced, undefined `static inline` bodies early.

**Needs.**  none beyond the types

**Checked by.**  emit_inline_functions (owed_only=1)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `free_inline_functions`

- hash: 54ae9dfe57
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the inline and guard-head tables, token strings and index tables.

**Needs.**  1. Each token string is freed once.
2. Pointers are cleared so a later TU starts empty.

**Checked by.**  1. line 557 frees only entries still holding tokens (emit sets func_str NULL after compiling); guard heads always carry a head (register line 738).
2. lines 562-577.

**Tried.**  nothing (trivial)

**Open.**  Called once at state teardown; no double free was found in reading.

## `inline_fn_slot`

- hash: cefce44999
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear-probe lookup: the slot for key k, or the first empty slot.

**Needs.**  The table is never full and size is a power of two.

**Checked by.**  inline_fn_lookup line 612 (load at most 3/4) and guard_head_index line 676 (at most 1/2); sizes start at 64 and 32 and double.

**Tried.**  nothing (trivial)

**Open.**  nothing

## `inline_fn_lookup`

- hash: dc5876fcbc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the inline_fns entry whose sym is `sym`, through a token-keyed hash with a linear-scan fallback.

**Needs.**  1. Every entry is indexed before a lookup.
2. A stale or consumed slot still finds the right entry.
3. The table never fills.

**Checked by.**  1. loop at 604-635 runs first.
2. lines 642-648 scan on mismatch.
3. line 612.

**Tried.**  nothing (trivial)

**Open.**  A consumed first entry (sym NULL) with a live duplicate falls to the scan; looks right by reading.

## `guard_head_find`

- hash: fbdec081cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the guard_heads entry of sym, active or not.

**Needs.**  The slot is not held by a different symbol of the same name.

**Checked by.**  lines 661-662 and the scan at 665-668

**Tried.**  e3.c (a static void guard-head body with calls, -O2) ran it: same.

**Open.**  nothing

## `guard_head_index`

- hash: ade45478e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds a guard head to the token-keyed table unless the slot is taken.

**Needs.**  1. The table never fills.
2. A taken slot is found again by the scan in guard_head_find.

**Checked by.**  1. line 676 (at most 1/2).
2. guard_head_find lines 664-668.

**Tried.**  e3.c (a static void guard-head body with calls, -O2) ran it: same.

**Open.**  nothing

## `inline_func_rare`

- hash: e40dcf41a0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the InlineFunc's rare block, allocating it if needed.

**Needs.**  none beyond the types

**Checked by.**  

**Tried.**  e3.c (a static void guard-head body with calls, -O2) ran it: same.

**Open.**  nothing

## `inline_func_free_rare`

- hash: 4bd599f75a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the rare block's three arrays and the block.

**Needs.**  none beyond the types

**Checked by.**  

**Tried.**  nothing (trivial)

**Open.**  nothing

## `guard_head_register`

- hash: 303fa23a3e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records or replaces a function's guard head, or deactivates it when head is NULL.

**Needs.**  1. The old head, pack and guard_free are freed once and not used afterwards.
2. The new head and pack are owned by the entry.

**Checked by.**  1. lines 732-736.
2. lines 738-746.

**Tried.**  e3.c (a static void guard-head body with calls, -O2) ran it: same.

**Open.**  Callers still holding the old head when a recompile replaces it were not traced.

## `guard_head_lookup`

- hash: b513e7ee4f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the active guard head of sym, or NULL.

**Needs.**  guard_head is set only when an entry exists

**Checked by.**  line 752 tests the flag; register sets it only after the entry exists

**Tried.**  e3.c (a static void guard-head body with calls, -O2) ran it: same.

**Open.**  nothing

## `body_uses_frame_builtins`

- hash: 0f4d68d021
- status: draft
- report: inline-alloca-body-in-caller-frame.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the token string names alloca, __builtin_alloca or __builtin_frame_address.

**Needs.**  1. No body that must keep its own frame passes as 0.
2. Every name of that kind is tested.

**Checked by.**  1. NOTHING for __builtin_return_address (not tested at line 783); inline-alloca-body-in-caller-frame.md covers alloca and frame_address.
2. line 783.

**Tried.**  1. ra1.c (noinline caller calling a once-called static that returns __builtin_return_address(0)): judged unclean, because clang -O2 and gcc -O2 inline it and disagree with -O0, so it proves nothing.

**Open.**  __builtin_return_address through a called-once body is not shown wrong. The name set is a different hole from the report only if an inlined body names the caller's address, which tcc was not run to confirm.

## `emit_inline_functions`

- hash: 8303c39322
- status: draft
- report: alias-of-static-inline-never-emitted.md, static-inline-ctor-dtor-never-registered.md, static-inline-used-never-emitted.md, static-inline-loses-section.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Emits standalone machine code for saved `inline_fns` bodies still owed by the TU (`owed_only`: only referenced `static inline` bodies not yet compiled), iterating until transitive references settle.

**Needs.**
1. Skips bodies already compiled at definition (`func_auto_inline`/`func_eval_only_inline` without `func_deferred_inline`), GNU nested functions (`nested_func`), `func_keep_tokens_for_noreturn && !func_late_reopt`, and `func_va_arg_pack` originals.
2. When `owed_only` is set (`gen_owed_inline_functions`), emits only `VT_INLINE` bodies with `sym->c` and `SHN_UNDEF` so end-of-TU analyses see them before `gen_late_reopt_functions`.
3. Emits transitive `inline_fns` callees referenced during emission (`do ... while (inline_generated)`), detaching `fn->sym = NULL` and freeing `fn->func_str`.
4. Restores `#pragma pack`, `diag_anchor`, replay filename/dialect, and `called_once_budget` around each emitted body.
5. Emits `VT_INLINE` bodies named by pending `__attribute__((alias))`.
6. Emits `static inline` bodies marked `constructor` or `destructor`.
7. Emits `VT_INLINE` (including `always_inline`) bodies marked `sym->a.used` even when `sym->c == 0`.
8. Places emitted `VT_INLINE` bodies in their explicit `__attribute__((section(...)))` instead of `function_text_section(s, sym)`.

**Checked by.**
1. `emit.c:466-490`, `502-503`.
2. `emit.c:496-497`.
3. `emit.c:456-527`.
4. `emit.c:507-522`.
5. NOTHING -> `alias-of-static-inline-never-emitted.md`.
6. NOTHING -> `static-inline-ctor-dtor-never-registered.md`.
7. NOTHING (`emit.c:463`, `499` do not check `sym->a.used`) -> `static-inline-used-never-emitted.md`.
8. NOTHING (`decl.c:1137` drops `ad_section` and `emit.c:514` calls `function_text_section(s, sym)`) -> `static-inline-loses-section.md`.

**Tried.**  `out/emit_chain_inline.c` (transitive `static inline` and `always_inline` + `addrtaken` in both declaration orders), `out/emit_pack_inline.c` (`#pragma pack(push, 1)` saved body replayed after `pop`), `out/emit_misc.c` (nested function skipped at `487`), `out/emit_va_pack.c` (`__builtin_va_arg_pack`) — all `same`. New hits: `out/emit_used_inline.c` -> `hit`, `out/emit_used_alwinl.c` -> `error` (`-O0` link failure on `used_nocall`), `out/emit_section_inline.c` -> `o0` (`helper_sec` in `.text` instead of `.text.zz`).

**Open.**  `emit_inline_functions` lines `479-480`, `492-495` (`s->verbose >= 2`) and `503` (`func_va_arg_pack` with `sym->c` set) were not reached.
