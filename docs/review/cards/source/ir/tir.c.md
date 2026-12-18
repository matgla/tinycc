# source/ir/tir.c

## `tcc_ir_tir_save`

- hash: 0895ed655c
- status: draft
- report: tir-save-merges-same-named-statics.md, tir-save-truncates-long-symbol-names.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  With TCC_IR_SAVE set, writes the function's frontend IR and the declarations it names to DIR/<function>.c, meant to compile back to the same code, and leaves the compiler's state as it was.

**Needs.**
1. Saving does not change the code of the unit being compiled (tags renamed for the file are restored).
2. Each distinct symbol gets a distinct name in the file.
3. Every name, type and declaration is written whole (no fixed-buffer truncation).
4. Names the writer invents or reuses (p0.., __tir_sN, __tir_anonN, __tir_mN) do not capture a user's symbol.
5. The definition carries what codegen reads from it (static, asm label, weak, section, other attributes).
6. All IR state the passes read is written, or counted as unsupported.
7. Every operand round-trips or is counted as unsupported.
8. Entries the writer cannot express (label addresses, asm goto, value tables) are flagged.
9. The file is whole or not there.
10. Two functions of the same name (statics of different units) do not overwrite each other's file.

**Checked by.**
1. 892-893 rename, 1198-1200 restore.
2. NOTHING (report).
3. NOTHING (report for symbol names; the 1024/256-byte type buffers at 302, 448, 1053 are unchecked too).
4. NOTHING.
5. 783-797 and 946-947 cover only part; 1057 writes noreturn/pure/const only: NOTHING for the rest.
6. 1080-1138; completeness against TCCIRState was not audited.
7. 350-357 (raw or unsupported); unknown op names 1144-1145.
8. 1071-1076.
9. NOTHING: fwrite and fclose results at 1194-1195 are ignored; open_memstream at 1046 is not checked.
10. NOTHING (1008 in tir_open uses the function name only).

**Tried.**
1. a.c, b.c: the judge does not set TCC_IR_SAVE, so its verdict is `missed` for every out/*.c (a.c-e.c); the function ran only by hand (TCC_IR_SAVE, scripts/tir_roundtrip.py; s_dupstatic/, s_longname/, keep*/ hold its files). No difference in the code of the unit was seen in those runs, but no judged run checks condition 1.
2. dupstatic.c: o0 (the saved file of the original, loaded back). 3. longname.c: o0 (same way).
4. global `p0` read by a function with a parameter: round trip rejected ("`.init p0`: define it with an initializer"), loud, no report.
5. asm-labelled definition: the file defines `ren`, not `other_name` (round trip "dropped"), no warning, no report; weak, section and static callee in a.c: round trip same.
6. tir_roundtrip.py on packed, bitfields, flexible array, varargs, struct return, switch, float (b.c, -O0,1,2,s): same.
9, 10. not run.

**Open.**  Long type or parameter lists past the buffers, user names `__tir_*`, duplicate struct tags from different scopes, inline asm / `&&l` / nested functions (1074-1075 never ran) were not tried. Addresses in initializers are noted in the file but not counted in `unsupported`, so there is no stderr warning (documented limit of .init).

## `tir_op_name`

- hash: 8e6396f16b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the text name of an IR op for the save file (CALLVAL/CALLVOID, PARAM, PARAMVOID, JUMP* named apart), or NULL when the op has no name.

**Needs.**
1. Distinct ops give distinct names (the loader inverts it).
2. An op without a name gives NULL (written as `?`, counted unsupported).

**Checked by.**
1. the switch separates CALLVAL/CALLVOID (dump.c names both CALL) and every other name in dump.c:tcc_ir_get_op_name is unique (read all 100 cases; comm of enum against table: no op unnamed).
2. line 66 (`UNKNOWN_OP` -> NULL).

**Tried.**  Compared the enum with dump.c's table: no duplicate, no missing op. a1/a2 (MLA, SELECT, LOAD_INDEXED, switch, calls, PARAM) round-trip: same.

**Open.**  Ops that exist only after later passes were not each written.

## `tir_op_lookup`

- hash: 388ee378ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the op whose tir_op_name equals s, or -1.

**Needs.**
1. It is the inverse of tir_op_name over 0..TCCIR_OP_COUNT-1.
2. First match is the right one when two ops share a name.

**Checked by.**
1. line 71-76 uses tir_op_name itself.
2. no two ops share a name (see tir_op_name 1).

**Tried.**  Line 77 (-1) not reached by the judge; the caller tir_ident+tcc_error at 1936 handles it.

**Open.**  nothing

## `tir_slot3`

- hash: badab1d83f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for the ops that keep a fourth operand at pool[operand_base+3].

**Needs.**
1. Equals the set with IROP_A_SLOT3 in op_props.c (MLA, UMAAL, SMLA**, SELECT, FMA, FMS, FNMS, LOAD_INDEXED, STORE_INDEXED).
2. SMLABB..SMLATT are contiguous in the enum.

**Checked by.**
1. compared by hand with op_props.c lines 30-116: same ten groups.
2. tccir.h 280-283.

**Tried.**  a1 (MLA/SELECT) and a2 (LOAD_INDEXED/STORE_INDEXED, FMA at -O2) saved and reloaded: same.

**Open.**  A second list (tir_slot3) is not tied to the property flag; a new SLOT3 op needs both edited.

## `tir_build`

- hash: 3c5702c170
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rebuilds an IROperand from its decoded fields and pool indices.

**Needs.**
1. Every field of IROperand that tir_decode reads is set again.
2. The payload is the right one for the tag.

**Checked by.**
1. NOTHING in this function; tir_write_op:350 compares the rebuild with the original with tir_same_op and marks the operand unsupported when they differ.
2. lines 143-155, the same check at 350.

**Tried.**  a1, a2, b2 (I64, F32, struct, stack, symref operands): operands reload, no tirdiff. Lines 158-159 (struct payload) ran in a1.

**Open.**  Fields that decode and build both ignore would pass the check; not searched.

## `tir_is_anon`

- hash: 0d840413a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the symbol's token number is an anonymous one. (trivial)

**Needs.**  none beyond the types

**Checked by.**  line 251

**Tried.**  none

**Open.**  nothing

## `tir_sym_name`

- hash: a46a987bf9
- status: draft
- report: tir-save-truncates-long-symbol-names.md, tir-save-merges-same-named-statics.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes the name of a symbol, or __tir_anonN for an anonymous one, into buf.

**Needs.**
1. The buffer holds the whole name.
2. Two different symbols get different names.
3. An anonymous symbol is in w->syms.

**Checked by.**
1. NOTHING (known: tir-save-truncates-long-symbol-names.md).
2. NOTHING (known: tir-save-merges-same-named-statics.md).
3. tir_note_sym at 1039 before the writing; line 267 is the fallback.

**Tried.**  Not reproduced: both are open reports.

**Open.**  nothing

## `tir_note_sym`

- hash: 3c8394defe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a symbol to w->syms when it is not there yet.

**Needs.**
1. No duplicates (index = anon number).
2. Every symbol an operand names is noted before the writing.

**Checked by.**
1. loop 274-276.
2. tcc_ir_tir_save 1027-1041 notes every SYMREF operand of the slots counted by has_dest+src1+src2+tir_slot3.

**Tried.**  a1, a2: all symbols are declared. Nothing for a symref in a slot beyond those four.

**Open.**  nothing

## `tir_vname`

- hash: edc36615d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Spells a vreg as V/T/P plus its position, or vneg(n) for a negative one. (trivial)

**Needs.**  none beyond the types (a negative index above 15 is clamped by irop_set_vreg, so the file would carry vneg(15); not tried)

**Checked by.**  lines 283-289

**Tried.**  none

**Open.**  vreg below -16 does not occur from the front end.

## `tir_decl_str`

- hash: 2f0f7d8245
- status: draft
- report: tir-save-enum-typedef-in-function-pointer-type.md, tir-save-c23-ellipsis-funcptr.md, tir-save-complex-int-drops-base-type.md, tir-save-truncates-long-decl-params.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Formats a C type and optional declarator name into `buf` as C declaration syntax without storage-class or `inline` specifiers, replacing enums with integers and `[-1]` array bounds with `[]`.

**Needs.**
1. Top-level storage (`VT_STORAGE`) and `VT_INLINE` must be stripped and `type_to_str_c_only` saved/restored.
2. Every enum type anywhere in `t` (top-level, function parameter/return, pointer/array target) must be spelled as an integer rather than an undeclared tag or typedef name.
3. Function types (`VT_FUNC`) with `FUNC_ELLIPSIS` and zero fixed parameters (`(...)`) must spell `"..."` without a leading comma, both directly and behind pointers/arrays.
4. `_Complex` integer types (`_Complex char`, `_Complex short`, `_Complex int`, `_Complex long long`) must preserve their base integer type instead of printing bare `"_Complex"`.
5. Internal and output buffers (`d[1024]`, `pb[512]`, `buf[size]`) must hold the full declarator without silent truncation into invalid C syntax.
6. Flexible/unsized array bounds `[-1]` must become `[]` without corrupting identifiers.

**Checked by.**
1. Lines 297-299, 325.
2. Lines 300-318, 321-322 check outermost enums (not bitfields) and `VT_FUNC` params/return when `name != NULL` (closed `tir-decl-str-nested-enum-typedef-name.md` fix holds for these); NOTHING for enums inside `VT_PTR` or `VT_ARRAY` (`type_to_str` at line 323 keeps typedef/`<anonymous>`/`enum` tags — `tir-save-enum-typedef-in-function-pointer-type.md`).
3. Lines 312-313 handle `VT_FUNC && name`; NOTHING when delegated to `type_to_str` at line 323 (`source/frontend/gen/type/compare.c:211-212` emits `(, ...)` — `tir-save-c23-ellipsis-funcptr.md`).
4. NOTHING (`type_to_str` at `source/frontend/gen/type/compare.c:114-124` emits bare `"_Complex"` for integer complex types — `tir-save-complex-int-drops-base-type.md`).
5. NOTHING (`pstrcpy`/`pstrcat` silently truncate `d[1024]`/`pb[512]` at lines 302-317 — `tir-save-truncates-long-decl-params.md`).
6. Lines 328-329 (C identifiers cannot contain `[`).

**Tried.**  `b_enum_nested_verify.c` verified top-level `color_t` parameters/return and scalar struct members compile back cleanly (closed `tir-decl-str-nested-enum-typedef-name.md` fix holds), while `color_t arr[2]` hits `tir-save-enum-typedef-in-function-pointer-type.md`. `b_c23_ellipsis_fp.c`, `b_cpx_llong_struct.c`, `b_long_param_list.c` hit conditions 3, 4, 5. `b_cov_all.c` and `b_cov_final.c` exercised `FUNC_NEW` `void`, `FUNC_OLD`, `[-1]` -> `[]`, and enum params (`26/27` lines ran in `b_cov_all.c`, `25/27` in `b_cov_final.c`).

**Open.**  Check `b_anon_enum_ptr.c` (why `enum { A } *p;` inside a function body passed `same`: local pointer types are not re-declared in the TIR header). Also check qualifiers/attributes not preserved by `type_to_str` (e.g. `VT_SELF_REL` or variable-level `aligned(N)`).

## `tir_type_str`

- hash: 9ca8e7cabf
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial forwarding wrapper that formats a C type `t` with no declarator name via `tir_decl_str(t, NULL, buf, size)`.

**Needs.**  None beyond the types (callers pass non-`VT_FUNC` types: `f.ctype` for `IROP_BTYPE_STRUCT` or `tir_struct_type(s)`).

**Checked by.**  Line 334 (`tir_decl_str(t, NULL, buf, size)`); callers at lines 449, 594, 900.

**Tried.**  `b_cov_final.c` (`3/3` lines ran).

**Open.**  Nothing.

## `tir_same_op`

- hash: 8c9a6f01c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Compares two IROperand by their bytes. (trivial)

**Needs.**  none beyond the types (padding is zeroed by tir_build's memset; the original could carry other padding and only cause a spurious `unsupported`, which is safe)

**Checked by.**  line 339

**Tried.**  none

**Open.**  nothing

## `tir_note_type`

- hash: d3e59e4592
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Notes the structs a type reaches, through pointers, arrays, function types.

**Needs.**
1. Every struct the written text names is noted.
2. It ends on a cyclic type.

**Checked by.**
1. recursion 487-501; a struct reached only through an enum or typedef of the same is a struct anyway.
2. tir_note_struct adds the struct before its members (509-515).

**Tried.**  a1: struct node with a self pointer, nested anonymous struct/union, flexible array: written, loaded.

**Open.**  A function type that has no ref (495) is not run.

## `tir_note_struct`

- hash: fab8a28a08
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds a struct to w->structs, then the types of its members.

**Needs.**
1. No duplicates, and a struct is added before its members so a cycle ends.
2. The members come after (by value first).

**Checked by.**
1. 509-513.
2. 514-515; the order of by-value is made in tir_emit_struct (587).

**Tried.**  a1: ordering of node/__tir_s1/__tir_s2/flex/__tir_s3 correct, loaded.

**Open.**  Line 508 (no ref) not run.

## `tir_struct_index`

- hash: 3c5f3b3a4e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Index of a struct in w->structs or -1. (trivial)

**Needs.**  none beyond the types

**Checked by.**  lines 520-523

**Tried.**  c1.c (`// judge: tir`, struct out holding struct in by value and in an array): lines 520-522 ran, same; 523 (-1, not found) not reached (verification, claude-opus-5-5).

**Open.**  nothing

## `tir_struct_type`

- hash: f3b4f9c50d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a CType of the struct or union (kind from s) for printing. (trivial)

**Needs.**  none beyond the types (s with a non-struct type falls back to VT_STRUCT)

**Checked by.**  line 529

**Tried.**  none

**Open.**  nothing

## `tir_opt_vreg`

- hash: 26c7d7b3d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parses an optional `, vreg` and the closing `)` into f->vreg.

**Needs.**
none beyond the types

**Checked by.**
none (trivial)

**Tried.**  trivial; ran in the tir round-trip program (6 of 6 lines).

**Open.**  nothing. Without `, vreg` f->vreg keeps the caller's default.

## `tir_put`

- hash: ed206b4f27
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Appends one instruction to the compact array (growing it) and its operands to the pool.

**Needs.**
1. compact_instructions_size is nonzero so doubling makes room
2. the pool operand_base matches nops operands
3. nops equals the op's operand count

**Checked by.**
1. NOTHING (initialised by tcc_ir_alloc, not shown)
2. tcc_ir_pool_add returns consecutive slots; operand_base taken before the adds
3. tir.c: tir_read_body line 1985 checks the count before calling

**Tried.**  Round-trip program with several functions at all levels: 13 of 17 lines ran; growth path (1563-1565) not reached.

**Open.**  Growth by one doubling is enough only because pos grows by 1 per call. Only handwritten/IR-file input reaches it.

## `tir_read_anon`

- hash: 57388eb868
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reads an `.anon` directive: creates bytes in a named section and registers an anonymous symbol for them.

**Needs.**
1. section name and ident fit the 256-byte buffers or are truncated consistently
2. align is a power of two (section_add masks with -align)
3. NOBITS sections get no memcpy
4. the symbol size n matches the bytes

**Checked by.**
1. snprintf truncates silently (names of 255+ chars)
2. NOTHING (align<1 only clamped; a non-power-of-two align from a handwritten file gives a wrong offset)
3. line 1607
4. get_sym_ref(..., n)

**Tried.**  Program with string literals in the tir round trip: 30 of 33 lines ran. The compiler's writer only emits power-of-two aligns, so no valid program reaches 2.

**Open.**  Handwritten non-power-of-two align and the n==0 path are unrun.

## `tir_given`

- hash: a6e01ecfd5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if vreg v is negative or an .iv line described it.

**Needs.**
none beyond the types (type index < 8 and position bounded by iv_given_n)

**Checked by.**
none

**Tried.**  out/b.c (hand-written tcc_ir bodies, `.iv V0` given in w, none in f/d/v): same at every level, 4 of 5 lines ran.

**Open.**  nothing

## `tir_infer_ivs`

- hash: 822ff3f46f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  For handwritten bodies, derives float/64-bit/complex vreg types, address-taken, leaffunc and possibly_written, as tcc_ir_put would.

**Needs.**
1. every vreg without an .iv line gets the type facts from its dest operand
2. LEA's source vreg is marked addrtaken
3. calls clear leaffunc
4. symrefs that are stored to or have their address taken get possibly_written
5. only runs when no body was written by the compiler

**Checked by.**
1. lines 1864-1875
2. 1877-1881
3. 1883
4. 1887-1897 (not a lval or dest)
5. tir.c: line 2003 `!r.written`

**Tried.**  out/b.c (hand-written bodies: an i64 temp, an f64 call result, LEA of a stack VAR through a temp, a call, a store to g): same at every level, 31 of 32 lines ran. out/c.c (the same LEA but into VAR V1, then `STORE *V1`): hit at -O1 up, irexec names dead_var_store; TCC_DISABLE_PASS=dead_var_store gives the right `11 11`: the known docs/bugs/dead-var-store-drops-assignment-used-as-store-address.md (a STORE through a VAR's value is not a read of it), not a missing fact here (`.iv V1 lvalue=1` given by hand fails the same way).

**Open.**  Whether a handwritten body that takes the address through other ops (e.g. a STACKOFF/ADDR use rather than LEA) misses addrtaken; not checked.

## `tir_struct_complete`

- hash: d506ee46df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the struct has a laid-out size (s->c >= 0), 0 for a forward declaration (c -1/-2).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial; a struct with a flexible array or empty struct has c >= 0 and is complete.

**Open.**  nothing

## `tir_struct_natural`

- hash: c439ab963c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if members at their written offsets with C natural alignment give size s->c and alignment s->r, 0 if not, -1 if a bitfield exists.

**Needs.**  1. Every member offset equals the natural offset.
2. The size rounded to the largest alignment equals s->c, and the largest alignment equals s->r (this catches aligned/packed attributes).
3. Union members are all at 0.

**Checked by.**  1. tir.c:566. 2. tir.c:570. 3. tir.c:559.

**Tried.**  a1.c (aligned(8) member, packed long long member, union with aligned(2) member, flexible array, empty struct): the _Static_assert layout round-tripped; the builds ran and ran again. No layout mismatch.

**Open.**  A member aligned() attribute smaller than natural on the last member of a struct whose r is already smaller was not built.

## `tir_iv_get`

- hash: 647e33219c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the k-th live-interval fact of TIR_IV_FIELDS as int.

**Needs.**  none beyond the types (k < number of fields is tested by the caller loop on tir_iv_name; fields are bit-fields/int8/uint32 that fit int)

**Checked by.**  none

**Tried.**  trivial table lookup

**Open.**  nothing

## `tir_iv_set`

- hash: 409f168cff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores v in the live-interval field named name; 0 if no such name.

**Needs.**  The name is one of the fields; v fits the field (a bit-field takes the low bit(s) silently).

**Checked by.**  tir.c:1681 rejects unknown names; v comes from tir_iv_get of the writer, so it fits.

**Tried.**  trivial; a hand-written file with remat=2 would be truncated to 0 (not written by the writer).

**Open.**  nothing

## `tir_iv_name`

- hash: 7a7af6bc39
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the name of the k-th live-interval fact, NULL past the end.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial

**Open.**  nothing

## `tir_ir_get`

- hash: a4bec671e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the k-th function-level fact of TIR_IR_FIELDS as int64.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial

**Open.**  nothing

## `tir_ir_set`

- hash: 48468076f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores v in the function-level fact named name; 0 if unknown.

**Needs.**  The name is a field of the table.

**Checked by.**  tir.c:1640 passes names from tir_ir_name; the parser rejects unknown names.

**Tried.**  trivial

**Open.**  nothing

## `tir_ir_name`

- hash: d821feb8af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the name of the k-th function-level fact, NULL past the end.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial

**Open.**  nothing

## `tir_write_ivs`

- hash: dae0bf8560
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes one `.iv` line per vreg listing every fact that differs from the default interval.

**Needs.**  1. Every field the loader needs to restore is in TIR_IV_FIELDS.
2. A fact equal to the default is restored by the default the loader sets (tir.c:1641-1646).

**Checked by.**  1. TIR_IV_FIELDS table (tir.c:669-671; start/end/allocation included). 2. tir.c:1642-1646 loader.

**Tried.**  ran on a1, a2, b*, c*, d*, e1 at all levels (16 of 16 lines): no .iv fact lost in a diff.

**Open.**  The default interval is fixed by tcc_ir_vreg_interval_default; a field not in the table (is_cx_ldouble on x86_64) was not checked.

## `tir_fn_attrs`

- hash: f7b999f66c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the noreturn/pure/const attribute text of a function type.

**Needs.**  1. The type is a function with ref.
2. The three attributes are the only declaration facts the optimiser reads.

**Checked by.**  1. tir.c:787. 2. NOTHING.

**Tried.**  8 of 12 lines ran (a2.c, c2.c; not 788, 791-795: no noreturn/pure/const callee); no program aimed at other FuncAttr facts (nothrow, naked) that call optimisation may read.

**Open.**  Whether other FuncAttr bits (malloc, returns_twice) affect the call IR is not checked.

## `tir_data_section`

- hash: 632e69d9f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the section of a data symbol this unit defines, NULL for a function, an undefined or a common symbol.

**Needs.**  1. The symbol has an ELF symbol.
2. st_shndx names a real section (not UNDEF, ABS, COMMON).

**Checked by.**  1. tir.c:805-806 (elfsym NULL test). 2. tir.c:806 (UNDEF and >= nb_sections; SHN_ABS 0xfff1 and COMMON are above nb_sections).

**Tried.**  Ran in a1/a2/e1; no common or abs symbol program.

**Open.**  A tentative definition under -fcommon gives NULL: the symbol is treated as extern, its zero value is not known (loss of folding only).

## `tir_deferred`

- hash: e0ffc98917
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the deferred-data record of a symbol, or NULL.

**Needs.**  The symbol identity is the key (an alias symbol of the same object is not matched).

**Checked by.**  tir.c:814 compares Sym pointers.

**Tried.**  Not tried with aliases.

**Open.**  alias-symbol class: an alias of a deferred static is another Sym; not tried.

## `tir_write_bytes`

- hash: d66df0ae08
- status: draft
- report: tir-init-address-table-written-as-zero.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Prints n bytes of a section from offset at as 0x.. values, 0 past data_offset or in NOBITS.

**Needs.**  1. at+n within the section data (otherwise zeros).
2. A relocated byte is written as its raw value (the addend/zero), not as an address.

**Checked by.**  1. tir.c:824 (data_offset). 2. NOTHING (callers: tir_write_inits only comments).

**Tried.**  a1/a2 run all 7 lines; the address-table program shows the zeros (new bug tir-init-address-table-written-as-zero.md).

**Open.**  nothing

## `tir_write_written`

- hash: 5c13ea6fba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Lists the data symbols that may have been written (possibly_written) as `.written` lines.

**Needs.**  1. The flag is complete for what the unit does after the initializer, up to now.
2. Symbols in w->syms are the only ones the function reads.

**Checked by.**  1. s->a.possibly_written (set by the frontend, not by this function). 2. w->syms collected by the writer.

**Tried.**  a2.c ran all 8 lines; d1.c (a never-written non-const static) was not folded by the loader, which loses an optimisation, not correctness.

**Open.**  Whether possibly_written is set on every path the frontend writes through (pointer to the symbol) is outside this function.

## `tir_write_inits`

- hash: da616aa7c2
- status: draft
- report: tir-init-address-table-written-as-zero.md, tir-save-merges-same-named-statics.md, tir-save-truncates-long-symbol-names.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes `.init NAME {bytes}` for every defined initialised data symbol, with a comment when relocations lie inside it.

**Needs.**  1. The bytes written are the object value (for the loader to fold).
2. Names written are the symbol names the references use.
3. An object with relocations must not be given as known bytes.

**Checked by.**  1. tir.c:857. 2. NOTHING (get_tok_str(s->v), not tir_sym_name; known: tir-save-merges-same-named-statics.md, tir-save-truncates-long-symbol-names.md). 3. NOTHING.

**Tried.**  out/tir-init-address-table-written-as-zero.c, e1.c: a const pointer table is written as zero bytes and loads fold to 0 (new bug). The other tirdiff verdicts (a1, b1-b3, c1, d1, d2: main or f) are the documented differences: a callee body inlined in the C unit (main calls f in the file) and the value of a never-written non-const static (ga) that the file does not give; not bugs.

**Open.**  Relocations in a non-const static that is later written are fine (.written covers them); the const/unwritten case is the bug.

## `tir_write_anon`

- hash: 300ab48e28
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes each anonymous symbol (string literal, compound-literal data) of the function as a `.anon` block with its section name, alignment and raw bytes.

**Needs.**  1. Index i matches the name the operand writer uses (`__tir_anon<i>`).
2. The symbol's bytes are fully in the section (NOBITS reads as zero, bytes past data_offset as zero).
3. Relocations inside the data are not needed (no pointers in anon data).
4. Undefined or sizeless symbols are reported, not silently dropped.

**Checked by.**  1. both loops iterate `w->syms`, same index (line 985, 993, 998).
2. tir_write_bytes line 824.
3. NOTHING (raw bytes only, relocations are not written).
4. line 991-995 writes a comment and counts `unsupported`.

**Tried.**  3: a1.c (string literals) and a2.c (local arrays/structs of 8 addresses of globals), judge tir: same; the anon data reached line 998-1000 but tcc evidently keeps address tables outside anon syms.

**Open.**  Whether any anon section object with relocations can reach w->syms; none found in two programs. Lines 993-995 not run.

## `tir_open`

- hash: c01a983c40
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Creates dir and opens dir/func.c for writing, returns NULL after a message on failure.

**Needs.**  1. mkdir failure other than EEXIST is not checked (fopen reports it).
2. path fits 4096 (snprintf truncates silently).

**Checked by.**  1. line 1010-1011.
2. NOTHING (truncation harmless: wrong file name only for absurd lengths).

**Tried.**  2: not tried; needs a >4000 char directory.

**Open.**  nothing

## `tir_tokstr`

- hash: 246d1ff4f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the current token's text.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial; reached only when the tcc_ir loader refuses a body (tir_err's callers: tir_skip 1243, tir_num 1265, tir_ident 1274, the section name 1585, '{' / '}' 1909/1918, too many operands 1980, all parsing an `__attribute__((tcc_ir))` body). No judged program ran it: the writer's files load (a1/a2 same); rework 2026-12-10, `// judge: tir` round trips: out/a3.c (complex double/float, long double, packed and bit-field structs, struct by value and returned, a static string table, compound literals, volatile, u64 shifts) same, and out/a4.c (switch table, VLA, varargs, __atomic builtins) same, tir_tokstr/tir_err did not run. An earlier a4 with ARM inline asm was judged hit ({"tir": "rejected"}), but the loader's error there is "IR: invalid inline asm id" from another function, on a feature the writer says it does not write (tir.c:1071-1075, "inline asm, label addresses, nested functions and value tables are not written"); removed, not a report. A hand-written tcc_ir body with a syntax error is `rejected` by the judge (tried at verification).

**Open.**  unreachable: only a loader refusal of a tcc_ir body runs it: a hand-written body (refused by the judge by design) or a syntax fault in the writer's own file (none found: a1-a4 load at -O0..-Os; such a file would itself be a writer bug).

## `tir_is`

- hash: 197df8aaa2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the current token is the identifier s.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial; ran in a1.c/a2.c (judge tir: same), no program of its own.

**Open.**  nothing

## `tir_err`

- hash: 0909315855
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: reports

**Says.**  Raises a tcc_error about the current token.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial; reached only when the tcc_ir loader refuses a body (tir_err's callers: tir_skip 1243, tir_num 1265, tir_ident 1274, the section name 1585, '{' / '}' 1909/1918, too many operands 1980, all parsing an `__attribute__((tcc_ir))` body). No judged program ran it: the writer's files load (a1/a2 same); rework 2026-12-10, `// judge: tir` round trips: out/a3.c (complex double/float, long double, packed and bit-field structs, struct by value and returned, a static string table, compound literals, volatile, u64 shifts) same, and out/a4.c (switch table, VLA, varargs, __atomic builtins) same, tir_tokstr/tir_err did not run. An earlier a4 with ARM inline asm was judged hit ({"tir": "rejected"}), but the loader's error there is "IR: invalid inline asm id" from another function, on a feature the writer says it does not write (tir.c:1071-1075, "inline asm, label addresses, nested functions and value tables are not written"); removed, not a report. A hand-written tcc_ir body with a syntax error is `rejected` by the judge (tried at verification).

**Open.**  unreachable: only a loader refusal of a tcc_ir body runs it: a hand-written body (refused by the judge by design) or a syntax fault in the writer's own file (none found: a1-a4 load at -O0..-Os; such a file would itself be a writer bug).

## `tir_skip`

- hash: 45e6f0ef9a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Consumes token c or raises an error.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial; ran in a1.c/a2.c (judge tir: same), no program of its own.

**Open.**  nothing

## `tir_is_num`

- hash: 0a3fb894cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the token is an integer constant.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial; ran in a1.c/a2.c (judge tir: same), no program of its own.

**Open.**  nothing

## `tir_num`

- hash: b917453a78
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reads an optionally signed integer constant.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial; ran in a1.c/a2.c (judge tir: same), no program of its own.

**Open.**  nothing

## `tir_ident`

- hash: fe76c012bc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies the identifier token into buf (truncating) and advances.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  trivial; ran in a1.c/a2.c (judge tir: same), no program of its own.

**Open.**  nothing

## `tir_try_vreg`

- hash: aef332e13d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parses T<n>, V<n>, P<n> into an encoded vreg, returns 0 otherwise.

**Needs.**  1. Only digits after the letter (line 1286-1288).
2. Number fits the position field (atoi of a long digit string overflows).

**Checked by.**  1. lines 1284-1288.
2. NOTHING (the reader's own writer never produces such a number).

**Tried.**  2: not tried; only hand-written input.

**Open.**  atoi overflow on hand-written files.

## `tir_vreg`

- hash: 5127a668c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Reads a vreg operand: `vneg(k)` as -k-1, or a T/V/P name; errors otherwise.

**Needs.**  1. vneg's k is non-negative and fits int.
2. The name is a vreg.

**Checked by.**  1. NOTHING.
2. line 1306-1307.

**Tried.**  1: only a hand-written file can break it; writer emits vneg(k) with k>=0.

**Open.**  vneg lines 1299-1303 not run by my programs.

## `tir_need_vreg`

- hash: bc40b536e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows the IR state's temp/var/param counters so the vreg exists.

**Needs.**  1. Negative (vneg) vregs need nothing.
2. The loop terminates: pos is bounded.
3. Type bits 0 (none) or other do nothing.

**Checked by.**  1. line 1314.
2. NOTHING (position comes from tir_try_vreg's atoi; writer values are small).
3. switch has no default, harmless.

**Tried.**  2: not tried; huge T number only in hand-made file.

**Open.**  VAR and PARAM loops (1324-1330) ran in no program of mine, but a1/a2 cover TEMP.

## `tir_find_sym`

- hash: 94cf3490a5
- status: draft
- report: tir-save-merges-same-named-statics.md, tir-save-truncates-long-symbol-names.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Finds the Sym for a name: reader's anon table first, then the global symbol table, then an untyped helper symbol.

**Needs.**  1. The name is the symbol's whole name (reports tir-save-truncates-long-symbol-names).
2. Two symbols with the same name are distinguished (reports tir-save-merges-same-named-statics).
3. An unknown name becomes an external helper, never NULL.

**Checked by.**  1. NOTHING.
2. NOTHING.
3. line 1341-1342.

**Tried.**  1, 2 are open reports.

**Open.**  nothing beyond the reports

## `tir_read_type`

- hash: 9056bc23a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Reads a base type name or ctype(...) into the TirOp.

**Needs.**  none beyond the types (error on unknown name)

**Checked by.**  none

**Tried.**  trivial; ran in a1.c/a2.c (judge tir: same), no program of its own.

**Open.**  nothing

## `tir_read_flags`

- hash: 8b4c9c6af6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Reads `!flag` suffixes of an operand into the TirOp (unsigned, param, aux bits, z/ld/sf/pin).

**Needs.**  1. Every flag the writer emits has a branch here.
2. Flag name fits b[32].
3. `z` clears vreg after any vreg set.
4. Values of ld/sf/pin fit their fields.

**Checked by.**  1. line 1412 errors on an unknown flag (so a writer flag without a branch is refused, not dropped).
2. snprintf truncates silently at line 1376 (tir_ident).
3. line 1397.
4. casts at 1405-1409.

**Tried.**  1: a1, a2 run with common flags only; no mismatch.

**Open.**  flags a4/ua/ap/nv/ld/sf/pin not run.

## `tcc_ir_tir_load`

- hash: 18e3fe6398
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Reads the `{ ... }` body of a `tcc_ir` function (instructions, flags, `.` directives) into `ir` in place of the frontend's, infers the vreg facts for a hand-written body, and leaves the `}`.

**Needs.**
1. The body ends at the matching `}`; EOF or a bad token is an error, not a loop or a read past the buffer.
2. Instruction numbers are consecutive from 0, so jump targets (instruction numbers) match positions.
3. Every operand count matches irop_config plus the fourth slot, and the pool layout (dest, src1, src2, slot 3) matches what the accessors read.
4. Every jump target is an in-range instruction that carries the `target` flag (hidden entry: computed goto, switch table).
5. Every vreg the body names exists in next_temporary_variable / next_local_variable / next_parameter before it is used.
6. The ir state the frontend's parameter setup left (pool counts, frame objects, switch tables, sret, fp_contract, pads) is reset or replaced, with nothing stale kept.
7. A written file (`.counts`) starts from defaults and gets every fact back from directives, so no field the writer does not spell keeps a value from the C unit.
8. A hand-written body gets the facts the frontend would have: float/double/64-bit/complex vregs, address-taken vregs, leaffunc, possibly_written for every symbol whose address escapes or that is stored to.
9. Data directives (`.init`, `.anon`, `.fobj`, `.fpad`, `.swtab`) never write or read out of bounds.
10. Per-instruction flags (target, unreachable, nounroll, align, line, orig) land on the right instruction, and max_orig_index covers orig.
11. Memory the reader allocated (anon names, iv_given) is freed on the normal path.

**Checked by.**
1. 1917-1918 (EOF), tir_skip/tir_num error out on any other token; the swtab and init loops (1779, 1829) have no EOF test: NOTHING
2. 1929-1930
3. 1984-1987 (want + slot3); tir_put 1574-1575 lays the pool out in operand order
4. NOTHING: nothing checks that a JUMP/JUMPIF number is < the instruction count or that its target has the `target` flag; the flag is taken on trust from the text
5. tir_need_vreg 1545 (and 1464, 1666, 1632-1636)
6. 1911-1914 reset instruction and pool counts, frame_obj_count; switch_tables, switch_heads_n, sret_calls, fp_contract_bits, frame_pad_* are reset only by `.counts` (1640-1649): NOTHING for a hand-written body
7. 1638-1649 (`.counts` zeroes every TIR_IR_FIELDS field and all intervals); fields outside that list: not looked at
8. tir_infer_ivs 1858-1898, with gaps: the fourth operand (slot 3) is never looked at for possibly_written (1887 counts three); only LEA src1 marks addrtaken; `*sym` source of LEA is not "written"
9. 1834 (.init size), 1743-1747 (.fpad: bounds only by the realloc at 1733), .swtab/.anon unchecked against anything
10. 1990-2000
11. 2004-2009; the error paths longjmp past it (compile aborts, so only a leak)

**Tried.**
- a1, b3, c1: computed-goto table, switch tables with holes and negative cases, string and struct static data, 64-bit and double constant tables: same at every level (`tirdiff` in b3 is the callee body sw2 inlined in C, not a bug)
- a2, b1, b2, a4: struct by value and sret, varargs, VLA, alloca, bitfields, unions, setjmp, asm goto, 64-bit div/shift: same
- c2: 8/16-bit arithmetic, compare chains, clz/popcount, MLA candidate, pointer walk: same
- h1-h4: hand-written bodies (no `.counts`): store through global and through pointer, f64 and i64 inference, flags target/nounroll/line/orig/unreachable, call with PARAM/CALLVAL: same (the judge ran lines 2003 and the flag branches)
- b4 (hard-float, complex, FMA): rejected at -O0 by tcc itself, not run through tir (verifier: "'I' undeclared": b4 lacks <complex.h>, the program is invalid; no defect)
- Verifier: t0-t2 have no main (inputs for the IR files in out/s/, which are TCC_IR_SAVE output, not programs): "rejected" by the judge, no defect; a3 uses a forbidden header. b3's tirdiff is the documented "callee body the file does not say" case (sw2 calls folded in the C unit only).

**Open.**  The hand-written path got only 4 programs, none for items 4 and 6 above (jump out of range, switch tables or fp_contract left from the setup, slot-3 operand symbol writes). Error paths (1909, 1918, 1937, 1980, 1985-1987) never ran. Only the writer-then-loader round trip was exercised hard, and it found nothing beyond the four open reports. Weak: the code hardly ran for hand-written input.

## `tir_read_op`

- hash: 9b38819355
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Parses one IR-file operand (number, `*`lval, vreg, vneg, pin, imm/i64/f32/f64/stack, sym, cond, arg/call, raw, none, then `:type` and `!flags`) into an IROperand, adding I64/F64/SYMREF/ctype pool entries.

**Needs.**
1. A bare number in INT32_MIN..UINT32_MAX is IMM32, outside it I64 with the 64-bit value kept.
2. Each operand form sets the tag and btype that tir_build and the compiler expect (imm/i64/f32/f64/stack).
3. A vreg name or vneg(k) gives the same vreg, and every vreg it names exists (tir_need_vreg).
4. f64 bits and i64 values survive intact (signed/unsigned token reads).
5. `sym(name+off)` resolves to the symbol the writer meant, with addend and flags.
6. Struct-typed operands keep payload and ctype index (split 16/16 encoding).
7. Flags (!u !p !c !nv !a4 !ua !ap !z() !ld !sf !pin) are all restored.
8. Anything malformed is a clean error, not a crash or a silent wrong operand.

**Checked by.**
1. 1435-1442 (bare numbers; the branch 1440-1441 never ran)
2. 1486-1500
3. 1470, 1545 (tir_need_vreg); vneg 1472-1478 never ran
4. 1437, 1490, 1549-1550 (tir_num reads tokc.i; token kinds in tir_is_num)
5. NOTHING for symbols with the same name (open reports tir-save-merges-same-named-statics.md, tir-save-truncates-long-symbol-names.md); 1507, 1552 otherwise
6. 1553-1555 and tir_build 156-160: the same 16-bit limits as the in-memory operand, so no loss seen
7. 1544, tir_read_flags 1370-1413
8. 1524, 1537, tir_err; 1457-1461 (raw) sizeof op bytes, no check on the values; atoi in tir_try_vreg has no overflow guard

**Tried.**
- 3 programs with i64/u64 constants, f32/f64 constants (-0.0, denormals, 1e300), globals with addends, structs with large locals, long double, complex, switch, function pointers (a1, a2, a3): same.
- Bitfields, VLA, statics, const tables, 40000/70000-byte frames with struct copies, register/inline asm operands (f1, f2, g1, h1): same.
- Compares, float/double conditions, 64-bit comparisons, builtins (g2): same.
- tirdiff in a3/c1/h1/e1/d2 (c1 added at verification, the same register-choice diff in main at -O2/-Os): only main with a callee's body inlined in the C path (a callee body the file cannot know), not a bug.

**Open.**  Lines never run: 1440-1441 (bare number outside 32 bits), 1454-1465 (raw), 1474-1477 (vneg), 1481-1484 (top-level pin), 1524 and 1537 (errors). No real program produced them, so they are not attacked here. Corrupt IR files not written (the judge only round-trips the writer's output). Weak: the happy paths ran a lot, the rare operand forms hardly ran.

## `tir_decode`

- hash: 9b9758b08d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Splits an IROperand into a TirOp (tag, type flags, vreg, payload value, pool-resolved I64/F64/symref/ctype) plus the pool indices, so the writer can print it and check that tir_build gives the same operand back.

**Needs.**
1. Every operand bit that matters is copied to a TirOp field (tag, btype, flags, aux, vreg, vreg_type 0 / position, payload).
2. The payload is read from the union member that matches the btype: u.s.aux_data for STRUCT, u.imm32 otherwise.
3. Pool indices (I64, F64, SYMREF, ctype) are in range before use; the pool accessors return NULL otherwise.
4. A payload narrowed to 16 bits (STRUCT aux_data, ctype_idx) is not silently wrong.
5. Tags not handled in the switch (anything past SYMREF) lose nothing.
6. A decode that cannot be rebuilt is caught by the caller.

**Checked by.**
1. tir.c:170-183 (copies); 184-188 handles vreg_type 0.
2. tir.c:190-197.
3. NOTHING in this function. Lines 212 and 216 dereference the accessor result with no NULL test (the SYMREF and ctype cases at 222 and 195 do test). Only a corrupt in-memory pool could reach this.
4. tir.c: tir_write_op 350-356: the tir_same_op(tir_build(...)) round trip turns a mismatch into "unsupported operand".
5. tir.c: tir_write_op 350: the same round trip, falling back to raw(...) bytes.
6. tir.c: tir_write_op 350.

**Tried.**
- 3: not triggered; the IR pools are written by the compiler itself, so there is no valid program with an out-of-range index.
- out/a1.c, a2.c, b1.c, b2.c, c2.c: structs by value and returned, a 1200-byte struct, 64-bit constants, double and float constants, const double and long long tables, unsigned constants. 43 to 48 of 51 lines ran. Lines 207-217 (F32, I64, F64 cases) ran only partly. All "same" except a1.c and c1.c (below).

**Open.**
- a1.c and c1.c are `tirdiff` at O1, O2 and Os, in `main` only. The frame is 8 bytes larger in the IR copy (sub sp 1320 vs 1328), and the locals sit 8 bytes higher. The program has a `struct S` (contains a double, size 56) and a 1200-byte `struct B` local, with calls f1(g, 4) and f2(b, 5). It is layout only: the code is not wrong, and I did not isolate which field is lost. It may be local alignment, which is not in tir_decode. I did not make a bug file because I could not name the missing condition; b1, b2 and c2 each show only half of the program and are "same".
- Lines 207-217 had weak coverage; I did not find a program that drives I64/F64 operands to the unsupported path.

## `tir_read_directive`

- hash: 4ca3c72afe
- status: draft
- report: tir-read-directive-name-buffer-256.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Reads one `.directive;` line of a saved IR file into the TCCIRState being rebuilt (counts, ir facts, intervals, param forms, frame objects/pads, sret calls, switch tables, fp-contract bits, anon data, written flags, initial bytes of statics).

**Needs.**
1. A directive name or symbol name longer than its buffer (d[32], nb[256]) is refused, not cut.
2. `.counts` leaves every vreg count, interval and fact at the writer's value (defaults reset, then `.ir`/`.iv` set).
3. `.pform` index is in range and every field fits its type (kind uint8, reg_base int8).
4. `.fobj`/`.fpad`/`.swtab`/`.swhead` records are appended whole with capacity grown; widths (int64 case values, int targets) survive.
5. `.fpad` byte count and the bit words match what the writer wrote (words = (n+7)/8).
6. `.sret` call ids and empty/size round-trip.
7. `.init` target exists, is defined in a data section, and the bytes fit st_size.
8. `.written` names the real symbol.
9. `.anon` bytes/alignment/section are reproduced and the names are found later.
10. A repeated or unknown directive is an error, not silently skipped.

**Checked by.**
1. NOTHING (tir_ident snprintf cuts silently, 1275)
2. 1638-1649
3. 1688 (index); the int8/uint8 casts at 1692/1694 are unchecked but the writer writes in range
4. 1715-1720, 1763-1786, 1790-1799 (capacity grown; swtab order checked at 1763)
5. 1727, 1733-1749
6. 1753-1758 (tcc_ir_frame_note_sret_call)
7. 1820-1826, 1834
8. NOTHING (cut name, see 1)
9. 1584, 1604-1615
10. 1841 (an unknown directive only; a repeated directive is not refused: NOTHING for the repeat)

**Tried.**
- 1: `out/c1.c` a 284-character name: loader refuses `.init` (new report tir-read-directive-name-buffer-256.md)
- 8: same buffer, but the writer already cuts `.written` names to 63 (open tir-save-truncates-long-symbol-names.md, seen in c1.c's saved file), so the reader's 255 cut is not reachable from a written file today
- 4: `out/a1.c`, `out/b2.c`: switches over long long, unsigned, INT_MIN, case ranges, 13 switches in one function; same
- fpc: `out/b1.c` hard-float FMA with FP_CONTRACT ON/OFF; same
- 5/6/3: `out/a1.c`, `out/b3.c` struct returns, large struct params, padded locals; same
- 7/9: `out/a2.c`, `out/c2.c` const/writable statics, strings with NUL, sparse 300-byte table; same

**Open.**  Not run in any program: the error lines 1659, 1682, 1689, 1764, 1824, 1835, 1841 (invalid files only). `.init` of a table with relocations is open report tir-init-address-table-written-as-zero.md. `.iv` fact values (tir_iv_set, field widths) not examined; wide-char strings not tried (header forbidden).

## `tir_write_op`

- hash: 56f21247c4
- status: draft
- report: tir-save-truncates-long-symbol-names.md, tir-save-truncates-long-struct-tag.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Writes one `IROperand` in textual IR syntax (or `raw(...)` / `unsupported` if `tir_decode`/`tir_build` does not round-trip) so `tir_read_op` reconstructs an identical `IROperand`.

**Needs.**
1. An operand whose decoded fields do not rebuild bit-identically via `tir_build` must fall back to `raw(...)` (if pool-free) or increment `w->unsupported`.
2. Plain `IMM32` operands with `kind` 1/2/3 (`cond`, `arg`, `call`) must preserve their condition/call encoding without colliding with non-plain immediates.
3. All vreg encodings (`V`/`T`/`P`, negative vregs `vneg`, `zvreg` `!z(pos)`, `pin`) and flags (`lval`, `uns`, `param`, `cplx`, `ldbl`, `aux`, `symflags`) must survive formatting and re-parsing.
4. Symbol names in `sym(...)` must be written in full without truncation (`tir_sym_name` into `nb`).
5. `:ctype(...)` struct types must be written in full without truncating long struct tags in `tb[256]`.
6. Integer, float, stack offset, and symref addend values (`INT64_MIN`, `INT32_MIN`, `-0.0`, hex bits, negative addends) must parse back to the exact bit pattern.

**Checked by.**
1. Lines 349-364 (`tir_same_op(tir_build(&f, pidx, cidx), op)`).
2. Lines 370-395 (`plain_imm` checks all modifiers are zero; matches `tir_read_op` at 1513-1535).
3. Lines 396-431, 462-479 (matches `tir_read_op` at 1370-1512); defensive `!f.sym` at 433-438.
4. NOTHING (`char nb[64]` at line 348 truncates names >= 64 chars via `tir_sym_name` — `tir-save-truncates-long-symbol-names.md`).
5. NOTHING (`char tb[256]` at line 448 truncates struct tags > 248 chars — `tir-save-truncates-long-struct-tag.md`).
6. Lines 418-444 (matches `tir_num` in `tir_read_op`).

**Tried.**  `b_op_edge.c` (`78/101` lines ran) and `b_cov_all.c` (`81/101` lines ran) verified `INT64_MIN`, `INT32_MIN`, `-0.0f`/`-0.0`, negative symref addends, `cond`, `arg`, `call`, `f32`, `f64`, `stackoff`, `:ctype`, and flags `!p`, `!c`, `!nv`, `!a4`, `!ua`, `!ap`, `!sf`, `!z` all round-trip as `same`. `b_pin.c` did not trigger `pin` (register variable stayed normal).

**Open.**  Defensive fallback paths (`raw(...)`, `!tir_same_op` with pool/struct, `!f.sym`, `:ctype!u`, `!ld(N)`, `pin(u)`) were not triggered by normal C inputs; `tir_vname` writes `?N` if a vreg type outside `V`/`T`/`P` ever occurred.

## `tir_emit_struct`

- hash: b4b16d6d0f
- status: draft
- report: tir-emit-struct-zero-width-bitfield.md, tir-emit-struct-bitfield-drops-alignment.md, tir-emit-struct-pad-after-flex-array.md, tir-write-decls-duplicate-struct-tag.md, tir-save-truncates-long-struct-tag.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Emits a C `struct`/`union` definition (after any value-embedded member structs) with layout attributes, explicit padding, and a `_Static_assert` on `sizeof` matching `s->c`.

**Needs.**
1. Embedded value struct/array-of-struct members must be emitted first without infinite recursion.
2. Incomplete structs (`s->c < 0`) must stop after forward declaration without emitting `{ ... }`.
3. Struct tag names (`tb[256]`) and member declarations (`mb[512]`) must not be truncated or collide with another struct's tag.
4. Zero-width bitfields (`VT_BITFIELD` with `BIT_SIZE == 0`) must be emitted as `: 0`, not as full named members.
5. Structs with bitfields (`natural < 0`) must preserve both smaller `#pragma pack(N)` and larger `__attribute__((aligned(N)))` as well as non-bitfield member alignment/padding.
6. Non-natural structs (`natural == 0`) ending in a flexible array member must not emit explicit `__tir_padN` fields after the flexible array member.

**Checked by.**
1. Lines 575-591 (`w->emitted[i]`, recursive `tir_emit_struct` on value/array-of-struct members).
2. Lines 595-596 (`if (!tir_struct_complete(s)) return;`).
3. NOTHING for tag collisions (`tir-write-decls-duplicate-struct-tag.md`) or tag/member truncation in `tb[256]`/`mb[512]` (lines 593, 622 — `tir-save-truncates-long-struct-tag.md`).
4. NOTHING (line 638 checks `if (bits)` instead of `if (m->type.t & VT_BITFIELD)` — `tir-emit-struct-zero-width-bitfield.md`).
5. Lines 599-618, 658 preserve `s->r < maxa` (`#pragma pack`) and `s->a.packed`; NOTHING for `s->r > maxa` (`aligned(N)`) or member alignment/padding (`tir-emit-struct-bitfield-drops-alignment.md`).
6. NOTHING (lines 653-654 emit `char __tir_padN[...];` after `flex[]` when `(int)s->c > cur` — `tir-emit-struct-pad-after-flex-array.md`).

**Tried.**  `b_zero_bf.c` hit condition 4; `b_bf_aligned.c` and `b_bf_member_aligned.c` hit condition 5; `b_flex_pad.c` hit condition 6; `b_dup_struct_tag.c` and `b_two_long_structs.c` hit condition 3. `b_cov_all.c` (`57/65` lines ran) and `b_cov_final.c` (`44/65` lines ran) verified incomplete structs, nested value structs, `#pragma pack` bitfields, packed/aligned structs, and aligned unions.

**Open.**  Line 624 (`VT_VOID` member skip) did not run; HFA/float-abi classification when `natural == 0` inserts `char __tir_padN` into an aligned floating struct under `// float-abi: hard` was not tested.

## `tir_write_decls`

- hash: 9f2eab57fe
- status: draft
- report: tir-save-merges-same-named-statics.md, tir-write-decls-duplicate-struct-tag.md, tir-save-truncates-long-struct-tag.md, tir-save-truncates-long-decl-params.md, tir-write-decls-truncates-long-asm-label.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Collects all struct types needed by `fsym`, `w->syms`, and `pool_ctype`, emits struct forward declarations and definitions, and declares every non-anonymous symbol referenced by the IR function.

**Needs.**
1. All structs referenced in `fsym->type`, `w->syms`, and `pool_ctype` must be collected, anonymous structs temporarily named `__tir_sN`, and distinct structs given distinct tag names without tag truncation.
2. Distinct non-anonymous symbols in `w->syms` must be emitted with distinct names (not merged).
3. Symbol declarations (`db[1024]`) and `__asm__("...")` labels (`lb[300]`) must not be truncated.
4. Deferred static initializers (`dd->init`) replayed as tokens must remain valid C in the saved file.
5. Defined objects must carry accurate linkage, section, flexible-array sizing, and variable alignment.

**Checked by.**
1. Lines 877-904 collect all struct types and rename anonymous structs; NOTHING for duplicate block-scope struct tags (`tir-write-decls-duplicate-struct-tag.md`) or `tb[256]` truncation at line 899 (`tir-save-truncates-long-struct-tag.md`).
2. NOTHING (lines 913-955 emit `get_tok_str(s->v, NULL)` without deduplicating block-scope statics — `tir-save-merges-same-named-statics.md`).
3. NOTHING (`db[1024]` at line 908 — `tir-save-truncates-long-decl-params.md`; `lb[300]` at line 940 — `tir-write-decls-truncates-long-asm-label.md`).
4. Lines 916-939 replay `dd->init` tokens via `get_tok_str` (untested for undeclared enum/static references because variadic `f` in `b_deferred_enum.c` still had `.init` at `tcc_ir_tir_save`).
5. Lines 943-979 handle `static`/`extern` functions, `asm_label`, custom sections, `.bss`, and initialized flexible array lengths; NOTHING for variable-level `__attribute__((aligned(N)))` or `__attribute__((weak))` / `__attribute__((alias))`.

**Tried.**  `b_dup_struct_tag.c`, `b_two_long_structs.c`, `b_long_param_list.c`, and `b_long_asm_label.c` hit conditions 1 and 3. `b_cov_all.c` (`53/71` lines ran) and `b_cov_final.c` (`50/71` lines ran) verified `pool_ctype`, anonymous structs, `static` functions, `.bss`, custom sections, `asm_label`, and initialized flexible array globals (`= {.data = {[1] = 0}}`).

**Open.**  Line 912 (`IS_ASM_SYM`) did not run (`__aeabi_idiv` is `VT_FUNC`, not `VT_ASM`). Also open: whether a deferred static initializer (`dd->init`) referencing an enum constant or another unreferenced static can be reached when `tcc_ir_tir_save` runs before `prune_unused_statics`, and whether dropping variable-level `aligned(N)`/`weak`/`alias` on globals causes `tirdiff`.
