# source/frontend/gen/init/alloc.c

## `decl_initializer_alloc`

- hash: 7eb8e130f4
- status: draft
- report: initializer-statement-expr-label-duplicate.md, const-init-buffer-survives-nested-function-write.md, const-init-buffer-survives-asm-output.md, const-init-buffer-survives-array-decay-escape.md, const-init-buffer-survives-interior-address-escape.md, template-probe-drops-statement-expr-side-effect.md, local-array-template-misses-range-and-override.md, typedef-flex-array-size-leaks-into-compound-literal.md, packed-attribute-lowers-variable-alignment.md, overaligned-local-slot-not-aligned.md, vla-aligned-attribute-ignored.md, tentative-redecl-section-attr-ignored.md, const-array-named-section-made-writable.md, cleanup-runs-on-variable-whose-initializer-jumped-out.md, entry-store-ignores-asm-output-in-entry-block.md
- by: Sonnet 5.5 (Claude Code), verified by claude-sonnet-5-5, 2026-12-16
- kind: reports

**Says.**  Gives a declared object or compound literal its storage (frame slot, section, COMMON or VLA) and symbol, then parses its initializer into it.

**Needs.**
1. A throw-away parse of the initializer (size pass, template probe) leaves no compile state behind.
2. A const_init buffer is valid only while it equals the object's bytes, whoever writes them.
3. The template is used only if every byte the per-element pass would write is in the probe buffer.
4. The probe succeeds only if every element is a constant without side effects.
5. A size taken from the initializer is private to this declaration (flexible arrays, typedef'd arrays).
6. A flexible array's `c` is put back to -1 after the initializer.
7. The storage is aligned as declared.
8. A local that gets no vreg gets a frame slot of its own.
9. An NRVO destination is not read or written through another path while the callee fills it, and has the callee's return type.
10. A redeclared or tentative global keeps one object with the merged size and alignment.
11. A read-only section holds only objects nothing writes at run or load time.
12. A VLA scope saves the SP before its first VLA and restores it on exit.
13. `nocode_wanted`, the macro stack and the NRVO state are restored.

**Checked by.**
1. NOTHING (alloc.c:542-544, 750-756) -> broken, new report
2. vstore.c:275-297, load.c:119-135, alloc.c:1329-1330; NOTHING for nested-function and asm-output writes -> broken, two new reports
3. alloc.c:537-541, NOSTATIC_WANTED sends strings element by element (initializer.c); ranges and overrides: known report
4. initializer.c:1056-1104 (values); side effects: known report
5. alloc.c:680; flexible members: known report
6. alloc.c:1359, 1364
7. alloc.c:770-778, 844, 992-996, 1005-1006; packed, over-aligned local, VLA: known reports
8. alloc.c:812-813 matches the vreg test in symtab.c `sym_push`
9. infix.c `nrvo_rhs_is_direct_call`, call.c:1686-1688 (size, align); aliasing: tcc_ir_sret_dealias (not read); return type: NOTHING
10. alloc.c:974-1008, 1062
11. alloc.c:1019-1045; relocation from an integer-typed initializer under -share-rodata: NOTHING
12. alloc.c:1141-1162, 1194, 1204-1205
13. alloc.c:1349-1354, 1368-1372

**Tried.**
- 2: out/asmctl.c (control, no initializer, asm output to `a[0]`): hit at -O1/-O2/-Os, right with entry_store off; known entry-store-ignores-asm-output-in-entry-block.md.
- 2: out/nestadd.c, out/nestvec.c, out/nestvec3.c (nested function write): o0, const-init-buffer-survives-nested-function-write.md. out/asmout.c: o0, const-init-buffer-survives-asm-output.md.
- 4 (size pass and probe): out/label.c, out/label2.c: verdict "error", initializer-statement-expr-label-duplicate.md.
- 4: `&&`, `||`, `?:`, comparisons, `x++`, inline call, `__builtin_abs` as elements of an 80-int array: same.
- 9: `_Complex int` call into `_Complex float` and the reverse: same. Callee reading the destination's old value through a pointer across a backward goto (struct, `_Complex double`): same.
- 10: extern array then definition, `static int t;` twice, const tentative, aligned redeclaration, static locals with -fcommon: same.
- 11: not run: the judge links statically, so -share-rodata shows nothing. `type_contains_pointer` says no for `const int x = (int)&y;`.
- 12: VLAs in a loop with switch, nested blocks, goto and statement expression: same.

**Open.**  Not run: union-with-FAM branch (703-726, clang refuses such initializers, so the judge rejects), struct with VLA member (1207-1277), -b, yasc lifetime lines (867-897), x86 huge local, warn_vla. tcc_ir_sret_dealias and decl_initializer's designator handling were not reviewed.
Lines no program of this review ran: 674, 706-722, 734, 761, 778 (packed), 783, 790, 795, 825 (asm register variable), 843, 854, 863, 866, 869-870, 875, 880-887, 890, 896-897, 907-909 and 914-918 (cleanup), 946-956 (compound literal const_init), 1020-1021, 1038 (share_rodata), 1054, 1059 (check_only), 1067, 1111-1115, 1124-1127, 1135, 1158, 1170-1171, 1184, 1198, 1202, 1208, 1214-1276, 1322-1323, 1330, 1364 (union_flex reset).
From the earlier card, still open: a union with a second FAM struct member (only the first gets flex_array_ref, 722); a nested compound literal of the same FAM struct (clang rejects it, not judged).

## `decl_initializer`

- hash: d6c3937f60
- status: draft
- report: static-init-override-keeps-earlier-bytes.md, local-array-template-misses-range-and-override.md, empty-brace-unsized-array-has-one-element.md, positional-after-nested-designator-skips-subobject.md, wide-concat-narrow-piece-widened-bytewise.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Parses one initializer for an object of `type` at offset `c`, writing it to section data, to local stores, to a probe buffer, or only sizing an unsized array.

**Needs.**
1. A re-initialized subobject loses all its earlier contents, in every destination (section, stack, probe).
2. The probe destination receives every byte the real pass would write.
3. An unsized array gets exactly the number of elements the initializer implies, including zero.
4. Positional elements go to the next subobject in C's current-object order.
5. A string literal's pieces are converted to the element encoding.
6. A string copy never reads past `initstr` or writes past the array.
7. The bytes after a short string are zero.
8. A zero store is skipped only if the destination is already zero and the value converts to all-zero bits.
9. Elided braces end a struct after its last initializable member.
10. Bytes written without `init_putv` do not leave the tracked const_init buffer valid.
11. A literal that starts a larger expression is parsed as an expression.
12. The size-only pass emits no code and no data that matters.

**Checked by.**
1. Stack: initializer.c: decl_designator (drops DIF_CLEAR). Section: NOTHING (report). Probe: NOTHING (report).
2. NOTHING (report).
3. Strings: line 142. Empty list: line 248 is wrong (report).
4. Lines 249-274 only for one-level designators; nested: NOTHING (report).
5. Lines 112-130 for width only; multibyte decoding: NOTHING (report).
6. Lines 124-127, 147, 156, 164.
7. Stack: lines 176-200, 206-217. Section: relies on zeroed data (see 1).
8. Lines 371-373, with the DIF_CLEAR removal in decl_designator.
9. Lines 268-269 test `f == NULL`; trailing unnamed bit-field: NOTHING.
10. Lines 195-196 (string bulk copy); init_putz on override: NOTHING.
11. Lines 133-139.
12. Lines 58-59, 143, 350-353.

**Tried.**
- 9: `struct {int a; int:4;} x[] = {1, 2};` (out/i.c): tcc says "too many initializers" (gcc/clang: 2 elements). A valid program rejected, not a miscompile; judge gives `error`, so no report. Cause (verifier, from reading): after `a` the list loop (alloc.c:267-269) steps `f` to the unnamed bit-field, which is not NULL, so the brace-elided element is not closed; `decl_designator` then skips the padding (initializer.c:913-915), finds no field and errors.
- 10: const local struct and char arrays with overrides, and a range (out/g.c): same. Attacked, not guarded.
- 5: hex escapes `L"a" "\xc3\xa9"` (out/e.c): same.

**Open.**  Not attacked: 6, 8, 11, 12 (read only); vectors (lines 291-313); yasc paths (368-396); debug and tcov lines; scalar_storage_order; PE branch. Item 9 (rejects valid code) is left to the filer: not a miscompile.

## `type_contains_pointer`

- hash: 8e8e5e10b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the type, after stripping arrays, is a pointer (not __rodata_relative), a slice, or a struct/union with such a member.

**Needs.**  1. Every type that can receive a relocation reports 1.
2. Recursion terminates.

**Checked by.**  1. Pointer, slice, struct recursion lines 421-447. Integer-typed objects initialised with an address cast (`const unsigned x = (unsigned)&y;`) are not covered: NOTHING for that case (the 'sound' comment relies on the front end rejecting or never emitting it).
2. A struct cannot contain itself except through a pointer, which returns 1 first.

**Tried.**  -share-rodata placement is not visible in program output. opus_c1.c (`#pragma comment(option, "-share-rodata")`; const structs with and without pointers, a const pointer array, nested struct of structs with pointers, const int array, const char *const names[]): 15 of 17 lines ran (not 427 rodata_relative, 434 slice), same; pointer-bearing objects went to .data, the rest to .rodata (opus verification).

**Open.**  Integer-with-address-constant in a const object under -share-rodata not examined.

## `tentative_storage_reuse`

- hash: 5f8476f8d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the old address when a tentative definition's earlier bytes in the same section have equal size and suitable alignment.

**Needs.**  1. Same section, same size, value aligned (line 467).
2. The section's sh_addralign covers the new alignment.
3. The old bytes hold no initialized data.

**Checked by.**  1. Line 467.
2. NOTHING: reuse does not raise sec->sh_addralign when the definition's align is larger than the tentative's.
3. Tentatives wait in COMMON unless a section attribute names one.

**Tried.**  Programs out/t6.c (tentative `.data.foo` then `aligned(16)` definition, address printed): verdict same, line 468 never ran, so the reuse path was not reached. out/t1-t3 (custom `.foo` section) print 0 instead of 5 at -O0 (judge `o0`); that is the judge's linker script and startup, not this function: tcc places the writable orphan `.foo` after `.data` (VMA 0x800002f0, LMA in FLASH) but boot.S copies only `__data_start__..__data_end__`; arm-none-eabi-ld with the same script places `.foo` the same way, outside that range (t4/t5 with .data.* and .data agree).

**Open.**  Condition 2 (section alignment) and a path that reaches line 468 not found.

## `finalize_tentative_definitions`

- hash: 2ada86776a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  At end of TU moves still-COMMON tentative definitions into .bss (static, or any with -fno-common) and frees the list.

**Needs.**  1. Only symbols still in COMMON and not tu_unused are placed.
2. Non-static ones stay common unless nocommon.
3. nocode_wanted restored.

**Checked by.**  1. Lines 489. 2. Line 491. 3. Lines 482/497.

**Tried.**  Plain tentative/definition programs (out/t2.c y) agree with hosts; lines 491-495 never ran in the programs tried.

**Open.**  Lines 491-495 not reached by any program.

## `free_tentative_definitions`

- hash: 97d7f1de7a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the tentative symbol array and resets the count.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing

**Open.**  nothing

## `huge_local_to_vla`

- hash: 2805e072dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Turns a >1 GB local array without initializer into a constant-size VLA with a runtime size slot (x86_64 only).

**Needs.**  1. Size slot is aligned and in the frame.
2. The new array Sym keeps the element type.
3. Alignment of the data is at least the element's.

**Checked by.**  1. Lines 620-622. 2. Lines 619, 627. 3. NOTHING (alloca path; see vla-aligned-attribute-ignored).

**Tried.**  rw_huge1.c (rework 2026-12-10, judged in x86_64 mode: x86_64-tcc against the hosts): a 3 GB typedef'd char array and a 2 GB long long array, locals without initializer in functions that are compiled but never called (hosts allocate such frames at entry), then `sizeof(Huge)` and `sizeof *(Huge *)0` after them: same, 11 of 11 lines ran; the typedef keeps its array type (Need 2: the new Sym is not the typedef's).

**Open.**  The rewritten functions never run (a >1 GB frame faults on the hosts too), so the runtime size slot and the data alignment (Need 3) are unchecked by a program.

## `type_is_va_list_array`

- hash: 6a3e53ed0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the type is an array of struct named __va_list_tag.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types; a user struct of that name is also accepted, which only suppresses an uninitialised-array diagnostic.

**Tried.**  opus_v1.c (`// diag: -Wlifetime`, yasc: a va_list local and an uninitialized struct local): 3 of 6 lines ran (the non-array early return; ARM's va_list is not an array), the struct error reported and none for va_list at every level (opus verification).

**Open.**  User struct named __va_list_tag not tried; the array path (638-640) is x86_64 only.

## `decl_init_template`

- hash: 2bea102877
- status: draft
- report: local-array-template-misses-range-and-override.md, template-probe-drops-statement-expr-side-effect.md, vla-bound-evaluated-in-unevaluated-operand.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a local array over 256 bytes with a brace initializer, probes the list into a host buffer and, if it is all plain constants and dense, emits a memcpy from a .rodata copy (returns 1); otherwise rewinds the token stream (returns 0).

**Needs.**
1. The probe emits no code and drops no side effect: a successful probe must mean the per-element pass would have done nothing but store the constants.
2. A failed probe leaves no emitted code and no state behind, and the stream is rewound exactly to the initializer.
3. The buffer holds the final value of every byte: range designators, overrides, bitfields, padding zero.
4. Elements are converted to the element type (float, _Bool, wide) as the real store does.
5. Template size, alignment and symbol are right; memmove4 only if the local is word-aligned and size is a multiple of 4.
6. The initializer tokens are consumed exactly once (init_str pop by caller) on both paths.
7. Unknown-size arrays: size and addr are final when called.

**Checked by.**
1. NOTHING
2. NOTHING (line 603-606 rewinds the stream; no code discard)
3. NOTHING (known bug local-array-template-misses-range-and-override.md)
4. initializer.c: init_putv probe branch (gen_assign_cast, non-const fails)
5. 564-567, 594 (align>=4 && !(size&3)); overaligned locals are a known report
6. 521-527, 603-604
7. caller alloc.c:1303

**Tried.**
- 1: t2.c statement expression `({ g = k; 5; })` as element: side effect lost (new bug, template-probe-drops-statement-expr-side-effect.md).
- 2: t5.c, t3.c `sizeof(int[n++])` in an element: evaluated twice (template-probe-runs-vla-sizeof-side-effect.md, a second way of docs/bugs vla-bound-evaluated-in-unevaluated-operand.md; the probe fails there, so the template lines do not run).
- 1: t1.c, t4.c, t7.c comma expressions `(g = k, 5)`: probe fails (not const), same.

**Open.**  Weak: only about 10 programs, 31 of 62 lines ran in the passing ones; the template-taken lines 557-598 ran only in t2 (verdict o0, line counts not shown). Not tried: unknown-size path with failed probe, pointer elements, 64-bit/bool/wide elements, dead-code blocks, float-to-int elements, -O1+ levels beyond the judge's default. Condition 7 and 5 rest on the caller.
