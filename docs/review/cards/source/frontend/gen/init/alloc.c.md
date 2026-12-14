# source/frontend/gen/init/alloc.c

## `decl_initializer_alloc`

- hash: c12eb59aaa
- status: draft
- report: const-init-buffer-survives-array-decay-escape.md, cleanup-runs-on-variable-whose-initializer-jumped-out.md, packed-attribute-lowers-variable-alignment.md, typedef-flex-array-size-leaks-into-compound-literal.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.**  Allocates a declared object (frame slot, vreg, VLA or section bytes), declares its symbol or pushes a reference,
and parses its initializer into it.

**Needs.**
1. Static-storage objects are emitted even in dead code; dead anonymous objects take no data.
2. A flexible or unsized array's size set for this declaration is visible to this object only.
3. The object's alignment is never below its type's; a variable's `packed` does not lower it.
4. A local without a vreg has a slot of `size` bytes that is its own.
5. A cleanup runs only for an object whose initialization was reached and finished.
6. The const_init buffer (arrays and vectors up to 256 bytes) is read only while it equals the object's bytes.
7. The rodata-template probe drops no side effect of the initializer.
8. NRVO: the callee cannot see the destination object while writing its result.
9. A tentative definition's bytes are reused only if section, size and alignment fit.
10. A VLA gets the requested alignment, and `= {}` zeroes it.

**Checked by.**
1. 660-661, 781-784.
2. 680 (top-level array only). Struct member 693/699 and union member 718/1344: NOTHING (the member's array Sym, possibly
   a typedef's, holds this object's size while the initializer is parsed).
3. With `aligned`: 770-775, which only ever raise `align` (773), so it stays at least the type's. With `packed` and no
   `aligned`: NOTHING; 776-779 set `align` to 1, below the type's alignment.
4. 812-846.
5. NOTHING: 912-919 registers the cleanup before 1321 parses the initializer.
6. 1309-1310 (expression initializer); later writes: vstore.c, load.c (address of the base), const_init_forget_all.
   Array decay to a pointer: NOTHING.
7. NOTHING: no line tests side effects as such. decl_init_template keeps the template only if `const_probe_failed` is
   clear (555, 561), and initializer.c sets it for an element that is not a load-time constant (1095, 1102), which
   covers calls and `++` indirectly; an effect inside an element that still folds to a constant (`f(1)*0`) is not
   checked. Attacked (out/a.c, out/l.c same), not proved.
8. 1276-1277 (nrvo_rhs_is_direct_call); an argument naming the destination: NOTHING.
9. tentative_storage_reuse 467.
10. NOTHING: 1144 overwrites the alignment with the type's; the VLA branch (1110) never reaches 1258.

**Tried.**
No program was judged "hit"; the failures below are judged "o0" (tcc -O0 already differs from the hosts) and were
confirmed at -O0 and -O1 on QEMU; each is filed in this pack (report named per line). e.c and f.c got the verdict
"error" (tcc -O0 failed to compile them).
- 6, out/k.c: `w((int*)arr, x)` or `w(a, x)` on a local array, then a vector add: o0, stale "2 4" (hosts "2 100", "2 18"). Wrong: const-init-buffer-survives-array-decay-escape.md.
- 6, out/j.c: `memcpy(arr, src, 16)` then `arr[0]*arr[0]`: o0, "1 4" (hosts "81 81"). Wrong: const-init-buffer-survives-array-decay-escape.md. A write via `v4 *p = arr` was right.
- 6, out/n.c, out/o.c: inline vector parameter written via &, address in a switch, asm "+m": same.
- 5, out/b.c (`return` in initializer), out/q.c (`continue`): o0, cleanup runs on the unfinished object. Wrong: cleanup-runs-on-variable-whose-initializer-jumped-out.md.
- 2, out/m.c: `{ sizeof((A){1}), {5,6,7,8} }` with `typedef int A[]` member: o0, 16, hosts 4. Wrong: typedef-flex-array-size-leaks-into-compound-literal.md.
- 2, out/e.c: `{ (A){1,2,3,4}, {5} }`: verdict "error", tcc -O0 says "e.c:4: error: too many initializers" (judged twice). Wrong; likely the same shared Sym, noted in typedef-flex-array-size-leaks-into-compound-literal.md.
- 3, out/i.c: `long long v __attribute__((packed))` o0: `&v & 7` is 1 (hosts 0), then tcc -O0 exits 1 before the
  third line (hosts print 8); QEMU prints HardFault CFSR=0x01000000 (UNALIGNED). Wrong: packed-attribute-lowers-variable-alignment.md.
- 7, out/a.c, out/l.c: call, `h++`, `f(1)*0`, `0 && f()` in a >256-byte initializer: same. out/h.c (first form of l.c) was
  "rejected" (clang: unsequenced modifications of `h`) and proves nothing; l.c replaces it.
- 8, out/c.c: `struct S s = f(&s);`: hosts disagree, no verdict.
- 10, out/f.c: `int a[n] = {};`: verdict "error", "variable length array cannot be initialized" (C23 form not supported). out/p.c: `aligned(8)` VLA: same
  (not guarded; SP alignment may hide it).

**Open.**
- out/d.c (nested compound literal of the same FAM struct) is rejected by clang; not judged.
- Union with a second FAM struct member (only the first gets flex_array_ref, 722) not run.
- Not run: 706-722 (union FAM), 781-783, bcheck paths, yasc diagnostics (865-897), asm register variables,
  struct with VLA member (1188-1256), check_only, share_rodata.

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
