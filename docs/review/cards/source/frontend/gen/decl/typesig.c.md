# source/frontend/gen/decl/typesig.c

## `ts_anon`

- hash: 6352d69a59
- status: draft
- report: typesig-shape-truncated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends an anonymous struct/union's members as "{int a; char b:3}" to buf ("<anonymous>" if incomplete, "{...}" past depth 8).

**Needs.**  1. the result fits buf (it is a type identity)
2. ts_anon_depth is balanced on every path
3. member layout (packing, alignment) is not part of identity or is recorded elsewhere

**Checked by.**  1. NOTHING: pstrcat truncates (m[256] per member, caller's buf); a long member list is cut silently
2. lines 51-56 / 73: the only return between ++ and -- is none, balanced
3. NOTHING: an anonymous struct's offsets are never recorded (ts_layout is for named ones only)

**Tried.**  1: out/shape_trunc.c shows the same truncation in ts_type (typesig-shape-truncated.md); it has no anonymous struct, so it does not run ts_anon: the m[256] variant here is by reading only. Verifier (claude-opus-5-5): out/xtu.c (-Wcross-tu, one unit, anonymous struct members) ran 13 of 17 lines, same.
3: packed vs unpacked anonymous struct across units: needs a link, the judge cannot run one.

**Open.**  Cross-TU comparison of packed/aligned anonymous structs not run.

## `ts_int_name`

- hash: 94f6dcfb9d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Spells an integer type (_Bool, char/signed/unsigned char, short, int, long, long long) or NULL.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `ts_loc`

- hash: bf65c9925a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Open-addressing hash lookup (add=0) or insert (add=1) of the TsLoc for token v, growing at half load.

**Needs.**  1. v != 0 (0 marks a free slot)
2. ts_cap a power of two and the table never full (load <= 1/2)
3. after rehash, the returned slot is for the new table

**Checked by.**  1. callers: tcc_typesig_note filters v>=SYM_FIRST_ANOM; ts_structs passes ref->v with SYM_STRUCT set, non-zero
2. line 271 grows before ts_nlocs exceeds cap/2; cap doubles from 64
3. line 286 recurses after rehash, returns the fresh slot

**Tried.**  none (all met)

**Open.**  Hash for tokens negative (SYM_STRUCT high bit) is unsigned-cast: fine. Not run beyond a small unit: the table is only reached with -Wcross-tu and a link.

## `tcc_typesig_reset`

- hash: 4c2907740c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the TsLoc table and clears counters.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `tcc_typesig_note`

- hash: c6a730c3c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the first declaration / first definition file and line of v (global or struct tag) in the TsLoc table.

**Needs.**  1. the file read is the real file, not a ":"-pseudo file
2. v is a named symbol
3. only the first decl / def is kept

**Checked by.**  1. lines 309-310 skip ':' files while a prev exists; if f is the outermost ':' file it is used as is
2. line 311
3. lines 315-318 (note: a decl after a def when decl_file is empty still records decl)

**Tried.**  none by Sonnet. Verifier (claude-opus-5-5): out/xtu.c (// diag: -Wcross-tu, one unit compiled and linked) runs it, same (see fsec/r1.verdicts for its lines).

**Open.**  Run only for one unit (out/xtu.c); a cross-unit mismatch needs two units and was not judged. (Moved from the report line, no report: Unknown: behavior with #line directives (file name from the buffered file, not the #line name).)

## `ts_kind`

- hash: 2748ab9009
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes "D|U|S" plus "file:line" for the symbol's definition (D/S) or first declaration (U), falling back to the other.

**Needs.**  1. buf large enough
2. line selection matches the file picked

**Checked by.**  1. snprintf bounds it (filename can be truncated, harmless)
2. line 332 picks def_line only if f==def_file; if decl_file and def_file are the same interned pointer and kind=='U' it uses decl_line, correct; if def_file==decl_file and def kind, def_line, correct

**Tried.**  none by Sonnet. Verifier (claude-opus-5-5): out/xtu.c (// diag: -Wcross-tu, one unit compiled and linked) runs it, same (see fsec/r1.verdicts for its lines).

**Open.**  Run for one unit (out/xtu.c); cross-unit behaviour not judged.

## `tcc_typesig_type`

- hash: 392bb2d0f8
- status: draft
- report: typesig-shape-truncated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Spells a type the way cross-TU records do (the shape key of taint.c).

**Needs.**  1. the spelling is injective on types the caller treats as distinct
2. fits size

**Checked by.**  1. NOTHING: buf1[256]/buf2[256] truncate; see typesig-shape-truncated.md
2. pstrcat truncates (not checked)

**Tried.**  1: out/shape_trunc.c, o0 false warning (judge); control out/shape_short.c clean.

**Open.**  Anonymous-struct member offsets and enum identity not in the key.

## `ts_abs_path`

- hash: 203f169567
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes an absolute path of name (cwd + / in front of a relative one).

**Needs.**  1. buf has room
2. getcwd failure leaves buf empty and name is appended unprefixed

**Checked by.**  1. size-2 passed to getcwd, pstrcat truncates
2. getcwd failure: buf[0]=0 stays, name relative (harmless)

**Tried.**  none by Sonnet. Verifier (claude-opus-5-5): out/xtu.c (// diag: -Wcross-tu, one unit compiled and linked) runs it, same (see fsec/r1.verdicts for its lines).

**Open.**  Run for one unit (out/xtu.c); a mismatch between link records was not judged.

## `ts_record`

- hash: fc165c974e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes one four-string record to .tcc.typesig (-c) or hands it to the linker table.

**Needs.**  1. the strings have no embedded NULs
2. section exists for one unit

**Checked by.**  1. names come from the symbol table / ts_type
2. line 364 creates it once; tcc_typesig_unit resets ts_sec

**Tried.**  none by Sonnet. Verifier (claude-opus-5-5): out/xtu.c (// diag: -Wcross-tu, one unit compiled and linked) runs it, same (see fsec/r1.verdicts for its lines).

**Open.**  Run for one unit (out/xtu.c); cross-unit behaviour not judged.

## `ts_layout`

- hash: c2313acf01
- status: draft
- report: typesig-shape-truncated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes a named struct's layout record: size/align then per member name, type, offset (and bit position).

**Needs.**  1. member type strings are complete (m[512], and ts_type's own limits)
2. the record carries every layout fact (size, alignment, offsets, bit positions)
3. cs freed on all paths

**Checked by.**  1. NOTHING: ts_type truncates; two members' long function-pointer types compare equal (typesig-shape-truncated.md)
2. line 386-400; packed/aligned attribute shows up only through size/ref->r and offsets
3. line 407

**Tried.**  1: same missing condition as typesig-shape-truncated.md, not demonstrated in a layout record (needs a link).

**Open.**  Name buffer name[256] with a long tag truncates.

## `ts_structs`

- hash: d75b7ed5c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Walks a type for named structs and gives each a layout record once.

**Needs.**  1. depth limit does not drop a struct reachable only deeply
2. seen flag keyed by ref->v is unique per struct (tag token)

**Checked by.**  1. line 415 stops at 32, silently: a struct behind > 32 levels gets no record, only a missed comparison
2. NOTHING: a tag redefined in an inner scope has the same token (ref->v) as the outer one, so the second is treated as seen

**Tried.**  2: not run (needs two units at link); not judged.

**Open.**  Shadowed struct tags in block scope: global types usually cannot reach them.

## `ts_unit_id`

- hash: 76a7003424
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds "name\x1dabs-path\x1did" identifying the unit.

**Needs.**  1. src[1024] and buf hold it
2. -c id is path hash, link id a counter

**Checked by.**  1. pstrcat/snprintf truncate; two long paths with the same first 1023 chars collide
2. lines 451-457

**Tried.**  none by Sonnet. Verifier (claude-opus-5-5): out/xtu.c (// diag: -Wcross-tu, one unit compiled and linked) runs it, same (see fsec/r1.verdicts for its lines).

**Open.**  Run for one unit (out/xtu.c); cross-unit behaviour not judged. (Moved from the report line, no report: Truncation collision for >1000-char paths.)

## `tcc_typesig_unit`

- hash: 14ff69ffa1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  At end of unit, emits a record for each external global and the structs they reach, then resets state.

**Needs.**  1. only non-static, non-typedef, non-void globals with symbols
2. sig/kind/unit buffers hold the strings
3. state reset on every path

**Checked by.**  1. line 477-485
2. NOTHING: sig[512] truncates; see typesig-shape-truncated.md
3. lines 468, 491-492

**Tried.**  none by Sonnet. Verifier (claude-opus-5-5): out/xtu.c (// diag: -Wcross-tu, one unit compiled and linked) runs it, same (see fsec/r1.verdicts for its lines).

**Open.**  Run for one unit (out/xtu.c); cross-unit behaviour not judged.

## `ts_type`

- hash: 91661fac0a
- status: draft
- report: taint-shape-shadowed-struct-tag-false-warning.md, taint-shape-array-dimension-missed-warning.md, vla-bound-param-vs-fixed-bound-incompatible.md, typesig-shape-truncated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Writes a C type (qualifiers, base, pointer/array/function declarators, params decayed) as a string that the
-Wtainted-format shape check and -Wcross-tu use as type identity.

**Needs.**
1. Distinct types give distinct strings (struct identity, qualifiers, signedness, sizes).
2. Compatible types give the same string (array dims, decayed params, dropped param qualifiers, enum vs integer).
3. Declarator nesting is parenthesised correctly (pointer to function/array, function returning pointer).
4. The output is not truncated (buf1/buf2/m are 256 bytes).
5. Recursion terminates (anonymous structs, depth 8).

**Checked by.**
1. 153-163: tag token only: NOTHING for same-tag structs in different scopes; _Atomic/restrict not printed (atomic is volatile, seen to work)
2. NOTHING for array dimension: 198-199 prints "[]" for unknown, "[3]" for known (incompatible spelling of compatible types)
3. 167, 200, 212-217
4. NOTHING (known: typesig-shape-truncated.md)
5. 51 (ts_anon depth)

**Tried.**
- 1: out/tag_shadow.c: false warning, new bug typesig-struct-tag-shadow.md
- 2: out/vla_inc.c: missed warning, new bug typesig-vla-dim-shape.md (vla_n.c: the same missed warning, and a false "assignment from incompatible pointer type" at line 7: front-end bug, not in ts_type, vla-bound-param-vs-fixed-bound-incompatible.md, verifier)
- typedef const array / const A param, enum vs unsigned, mixed complex/struct/union/anon/func-param/long double/nested declarator params (ca_td, ca_ctd, ca_ctl, atom_fp, enum_u, mix_ctl): same
- 4: not run (report exists)

**Open.**  Lines 110-115/119-122 (array/function param decay) ran only in mix_ctl; 129, 144-146, 150-152, 188 never under a differing pair; bitfield-in-anon widths and depth-8 limit untried; whether the host honours -Wtainted-format at all is by the judge's comment.
