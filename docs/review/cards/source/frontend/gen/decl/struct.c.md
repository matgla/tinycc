# source/frontend/gen/decl/struct.c

## `struct_layout`

- hash: 3641d62a67
- status: draft
- report: member-aligned-attribute-lowers-alignment.md, struct-alignment-65536-truncated-to-zero.md, union-long-long-bitfield-not-promoted-to-int.md, full-width-bitfield-ignores-pragma-pack-and-trailing-packed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Sets each member's offset (`f->c`), bit position and access type (`auxtype`), and the record's size
(`ref->c`) and alignment (`ref->r`). Under big-endian storage order it also rewrites bit positions.

**Needs.**
1. Member offsets follow the ARM GCC rules for plain, packed, pragma pack and aligned members.
2. A member's `aligned` attribute without packing never lowers its alignment.
3. The stored record alignment equals the computed one.
4. Unnamed and zero-width bit-fields affect record alignment as the ARM ABI says.
5. A `long long` bit-field of at most 32 bits promotes to int, in structs and in unions.
6. Every bit-field, including a full-width one, is placed at the bit GCC uses.
7. Bit position (0..63) and width fit their 6-bit fields.
8. The chosen access covers all the field's bits and stays inside the record.
9. A widened access is legal for the real address (a packed record inside an array).
10. Big-endian groups get a unit covering every member, inside the record.
11. VLA members, and the members after them, honour packed and aligned.
12. MS layout matches MSVC.

**Checked by.**
1. 235-251, 265-266, 285-300 (only tried for the cases below).
2. NOTHING: 250-251 sets `align = a` even when `a` is smaller than the natural alignment.
3. NOTHING: 370 stores `a` into `unsigned short r`; 65536 and above become 0.
4. NOTHING: 314-317 forces align 1 for every unnamed bit-field.
5. 304-305 for structs; NOTHING for unions (253-259).
6. NOTHING here: `struct.c: struct_member` (1076) drops the bit-field flag on a full-width field unless packed is
   already known; it ignores pragma pack and a packed attribute written after `}`.
7. 307-308; `struct.c: struct_member` (1072-1083) rejects widths it cannot hold.
8. 497, 535 (else byte-wise, 556).
9. NOTHING: 499 and 537 test the offset within the record, not the record's address.
10. 433-461, and `sso_flush_group` 103-155.
11. NOTHING: 200-217 reads neither `packed` nor `f->a.aligned`.
12. 321-341, 371-378 (not run).

**Tried.**
- 2: out/b.c, `char; int aligned(2)`: o0. Hosts and ARM GCC give size 8, offset 4; tcc gives 6, 2. member-aligned-attribute-lowers-alignment.md.
- 3: out/a.c, `aligned(65536)` struct as a member: o0. tcc gives `_Alignof` 0, member offset 0 (overlaps the first
  member), size 65537; hosts and ARM GCC give 196608, 65536, 131072. struct-alignment-65536-truncated-to-zero.md.
- 4: out/z.c, compile only against arm-none-eabi-gcc (not judged: x86 hosts agree with tcc). `char; int :0; char`
  is 8/align 4 in GCC, 5/1 in tcc; `char; int :3; char` is 4/4 against 3/1. ABI mismatch; the comment at 315 hints it.
- 5: out/b.c, `union { unsigned long long x:20; }`, `u->x - 21 < 0`: o0; the program's host output is 1, tcc -O0
  gives 0. The struct form is right. union-long-long-bitfield-not-promoted-to-int.md.
- 6: out/i.c, pack(1) `int:4; char:8; int:4` and trailing-packed `int:4; int:32; int:4`: o0. Hosts give 2 and 5 bytes
  (`aff5`, `8f674523f1`), tcc 3 and 6. ARM GCC sizes confirmed (out/m.c). full-width-bitfield-ignores-pragma-pack-and-trailing-packed.md.
- 9: out/c.c, out/h.c, packed 64-bit bit-fields in array elements: same. Attacked, not guarded.
- 10: out/dx.c, out/ex.c, out/jx.c (expected output taken from gcc; clang ignores the attribute): same.
- 1, 8: out/g.c, out/l.c: same.

**Open.**
- No miscompile that differs between -O levels was found; the four "o0" layout bugs were reported at verification.
  The z.c finding (ARM unnamed/zero-width bit-field alignment) is compile-only and not reported.
- 11: not run (clang rejects VLA members). `vpush_vla_struct_offset` (size.c) also ignores packed, and by reading it
  adds up union members.
- 12: lines 321-341 and 375-377 never ran. VLA lines 201-217 never ran.
- `f->type.ref = f` (489) replaces an enum bit-field's enum type reference; effects on type checks not examined.
- The h.c first draft used `long long y:64` in a packed struct: tcc says "field width 64 not implemented".

## `struct_member`

- hash: 7d05a375e0
- status: draft
- report: member-declarator-attribute-leaks-to-later-declarators.md, vector-size-after-declarator-ignored-on-member.md, mode-attribute-ignored-on-member-and-parameter.md, full-width-bitfield-ignores-pragma-pack-and-trailing-packed.md, packed-64-bit-full-width-bitfield-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Parses one member declaration of a struct or union and appends a field Sym (type, bit-field bits, attributes)
for each declarator, rejecting invalid members.

**Needs.**
1. Each declarator gets the specifiers' attributes plus its own, never another declarator's.
2. A post-declarator attribute that changes the type (`mode`, `vector_size`) is applied.
3. No member follows a flexible array member.
4. A flexible array member is only in a struct that already has a named or anonymous-struct member.
5. A member has a complete object type with no storage class.
6. A bit-field has an integer type and a width of 0..type width; width 0 only when unnamed.
7. Dropping the bit-field flag for a full-width field changes neither layout nor type.
8. A declaration without a declarator adds a member only if it is an anonymous struct or union.
9. Unnamed bit-fields and anonymous structs are laid out (get a Sym); only the latter count for 4.
10. Every valid width can be represented.
11. yasc: every member of a tagged union says `when`.
12. yasc: a union (not tagged) holds no owned member.

**Checked by.**
1. NOTHING for `ad1->a` and `vector_size` (999-1001 restore only deprecated and yasc_ptr): report.
2. NOTHING: reports.
3. 1002
4. 1034 (`sb->c`, set at 1090-1094)
5. 1032-1040
6. 1052, 1054, 1069, 1072 (for `_Bool` the limit is size*8, not 1: accepts invalid code)
7. 1076, only for `packed` before the body or on the member: open report for pragma pack and trailing packed.
8. 1020-1028, only with ms_extensions off; it is on by default.
9. 1090-1101
10. 1081: width 64 under `packed` is rejected with "not implemented".
11. 1059, only when `v != 0`: an anonymous struct member is not asked.
12. 1043

**Tried.**
- 1: out/leak_aligned.c, out/leak_packed.c, out/leak_bf.c: o0, member-declarator-attribute-leaks-to-later-declarators.md;
  out/leak_union.c: same.
- 2: out/vec_member.c, out/leak_vec.c: o0, vector-size-after-declarator-ignored-on-member.md.
- 4, 5, 9: out/anon_flex.c (typedef'd flexible array, anonymous members, static assert): same.
- 6, 7, 9: out/fullwidth.c (full-width, enum, `_Bool`, unnamed and zero-width): same.
- 8: out/typedef_anon.c (`struct O { struct I; int b; };`): o0, 8 vs 4. This is tcc's default ms-extensions dialect
  (gcc -fms-extensions also prints 8, checked at verification), so no report.
- 10: out/packed64.c (judge: error): valid GNU C rejected ("field width 64 not implemented"); gcc and clang accept it:
  packed-64-bit-full-width-bitfield-rejected.md.
- const anonymous struct: out/anon_const.c: the hosts disagree, no verdict.

**Open.**
- 11 was not run: whether fields of an anonymous struct in a tagged union escape the tag check.
- The yasc paths (973-980, 1043-1045, 1059-1063, 1111-1121) were not run.
- After the packed64 error, recovery printed a yasc "C cast" diagnostic in a plain C file; not looked into.
- `vector_size` and `mode` on parameters were not run here.

## `find_field`

- hash: 4721b87717
- status: draft
- report: ovr-find-field-anonymous-member-override-init.md, anon-union-designator-store-not-marked-union.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Looks up member `v` in struct/union `type` (descending into anonymous struct/union members), storing its cumulative byte offset in `*cumofs` and setting `*via_anon_union = 1` when an anonymous union was traversed.

**Needs.**
1. Top-level calls (`!(v & SYM_FIELD)`) reject non-struct/union types, non-identifier field tokens (`v < TOK_UIDENT`), and incomplete types after calling `yasc_tag_complete(type)`.
2. Calls that already pass `v | SYM_FIELD` (`method.c:418`, `module.c:1882`, and recursive calls) guarantee `type` is `VT_STRUCT`, `type->ref` is non-NULL, and `v` is a valid field token.
3. Member iteration starts with `sym_first(s)` and sets `*cumofs = s->c` on match, adding `s->c` on return from each enclosing anonymous member.
4. `*via_anon_union` is set to `1` whenever the path passes through an anonymous union member (`IS_UNION(s->type.t)`), and callers that need union alias/override tracking initialize it and pass non-NULL (and handle multi-level union paths).
5. Top-level calls error with `"field not found: %s"` if absent; `SYM_FIELD`-tagged calls return `NULL`.

**Checked by.**
1. Lines 34-45.
2. Lines 34, 46-48; callers `method.c:415-418` (`t.ref = tag`), `module.c:1882` (checks `(t->t & VT_BTYPE) != VT_STRUCT || !t->ref || tok < TOK_UIDENT`), and recursive line 59.
3. Lines 48-67.
4. Lines 63-64; `unary.c:883-884` initializes `via_anon_union = 0` and passes `&via_anon_union`. NOTHING for `ovr_find_field` (`initializer.c:732` passes `NULL` and uses `*cumofs ? NULL : type` — known open bugs `ovr-find-field-anonymous-member-override-init.md` and `anon-union-designator-store-not-marked-union.md`).
5. Lines 69-71.

**Tried.**
- `out/t_field.c` (`same`, 22/27 lines): nested anonymous structs and anonymous unions inside a struct/union, member offsets, and union type-punning access.
- `out/t_field_notfound.c` (`same`, 17/27 lines): missing field error (line 70).
- `out/t_field_inc.c` (`same`, 8/27 lines): incomplete struct dereference (lines 41-44).
- `out/t_field_err1.c` (`missed`, 4/27 lines) and `out/t_field_err2.c` (`missed`, 5/27 lines): non-struct base (line 38) and non-identifier field (line 40). Together, 27/27 lines ran.

**Open.**
- Nothing.

## `check_fields`

- hash: efe9237100
- status: draft
- report: duplicate-member-flag-left-set-after-error.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Walks a struct's members (recursing into anonymous ones), toggling SYM_FIELD on each member's TokenSym; with check set it errors on a name already marked.

**Needs.**
1. every toggle of pass 1 is undone by pass 0, so no token keeps SYM_FIELD afterwards, also after an error (recovery continues parsing).
2. the same member set is visited in both passes.
3. member list loaded via sym_first.
4. anonymous members are recursed into.

**Checked by.**
1. NOTHING: the error at line 78 skips the toggle at line 79, pass 0 (struct.c:1488) then toggles that token once more than pass 1 did. 2. same Sym lists. 3. line 69. 4. lines 81-82.

**Tried.**  out/v1.c (nested anonymous members, verifier): same, 12 of 13 lines. Reproduced: out/dup1.c (judge o0): struct A {int a; int b; int a;} then valid struct B {int a; int b;} gets a bogus 'duplicate member'. Report: duplicate-member-flag-left-set-after-error.md.

**Open.**  A duplicate inside an anonymous member gives the same false error (verifier, direct tcc run; noted in the report).

## `yasc_field_borrows`

- hash: 64ae5dcc41
- status: draft
- report: tccgen-finish-keeps-yasc-borrow-tables.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns entry i of the field-borrow table, or NULL when i is out of range.

**Needs.**  none beyond the types.

**Checked by.**  nothing needed (trivial).

**Tried.**  out/y2.c (verifier: borrowing struct, `// diag: -Wlifetime`, member reads): same, 2 of 2 lines.

**Open.**  Same stale-table issue (per-unit table).

## `yasc_struct_params`

- hash: 205f88aa55
- status: draft
- report: tccgen-finish-keeps-yasc-borrow-tables.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the number of borrow parameters recorded for struct Sym s, 0 if none.

**Needs.**  none beyond the types.

**Checked by.**  nothing needed (trivial).

**Tried.**  out/y1.c, y2.c (verifier: `struct tokenizer borrows(text)`): same, 4 of 5 lines (not 604).

**Open.**  Stale entries from an earlier unit are the open report's issue; the scan itself is plain.

## `yasc_borrowing_struct`

- hash: 3801c9b953
- status: draft
- report: tccgen-finish-keeps-yasc-borrow-tables.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True when type is a non-array struct whose tag has borrow parameters.

**Needs.**  none beyond the types.

**Checked by.**  nothing needed (trivial).

**Tried.**  out/y1.c, y2.c (verifier): same, 2 of 2 lines.

**Open.**  Same stale-table issue via yasc_struct_params.

## `yasc_tagged_free`

- hash: 8f11d6d225
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Frees the tagged-union registry and its per-union arrays and resets the counters.

**Needs.**  none beyond the types.

**Checked by.**  nothing needed (trivial).

**Tried.**  out/v1.c, y1.c, y2.c (verifier; runs at every unit's end): same, 9 of 12 lines (not 672-674: no tagged union registered).

**Open.**  Does not free struct_params/field_borrows (the open report); state.c frees the other tables.

## `sso_flush_group`

- hash: 7bcf0e372b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Rewrites a group of bit-fields in a big-endian-storage struct to be anchored in one unit with their big-endian bit positions, widening the unit if needed or re-anchoring it so it does not pass the end of the struct.

**Needs.**
1. The group `g0..stop` consists of fields laid out in little-endian bit positions inside a `unit_bits` unit starting at `start_off`.
2. `unit_bits` is a power-of-two multiple of 8 and doubling stops at 64.
3. `content_end` is the struct's real content size so the unit can be moved back (packed, no tail padding).
4. If the struct is smaller than any unit covering the group, each field gets its own smallest unit.
5. The `type.ref = g`/`r`/`auxtype`/`a.sso_be` encoding is what the load/store code expects.

**Checked by.**
1. L10-19 compute `need`, widen to 16/32/64 (but stops at 64: need > 64 is not diagnosed here).
2. L23-36 anchor shift; L37-65 per-field fallback with `if (anchor < 0) anchor = first` (L51-52, comment: overflow to be diagnosed elsewhere).
3. NOTHING checks `content_end - ubytes` alignment of the new anchor: an unaligned 32/64 bit unit is produced; ARM v8-M tolerates it.
4. L67-85.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. Also `eval`: `probe_eval.c` (`review_pipeline.py eval` same): 43 of 60 lines of sso_flush_group ran; not: 106, 113-115, 124-132, 141, 149, 153, 167, 172, 179.

**Open.**  I did not verify the generated bit positions against gcc's layout at runtime (no way to run ARM code here); did not look at the bug_sso_be_* tests' expected values. A group whose fields cross an 8-byte boundary (need > 64) is not covered by any guard I could see.

## `yasc_note_field_sources`

- hash: 5b43b4cd06
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  For each recorded field-borrow entry of `st` naming member token `mtok` as a pointer source (src_off >= 0), notes the vreg as a field source in the IR and stops scanning that entry.

**Needs.**
1. `tcc_state->ir` is non-NULL.
2. `field_borrows[i].nsrc` and `src_tok/src_off` arrays are valid up to nsrc.
3. `vreg` is the vreg that holds the value loaded from the source member.
4. Array sources (stored as ~offset, negative) are not source loads.

**Checked by.**
1. NOTHING for 1: no NULL check on `tcc_state->ir`; callers are yasc code in the frontend (not read here).
2. L91-95 loops by nsrc, all written by yasc_resolve_field_borrows.
3. Caller.
4. L94 `src_off[k] >= 0`.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured.

**Open.**  The `break` at L97 leaves only the inner loop; the outer loop continues to other entries of the same `st` (probably intended). The call site was not read.

## `yasc_struct_param`

- hash: 6338085fd9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the index of `tok` among the `borrows(...)` names declared on struct `s`, or -1.

**Needs.**
1. `struct_params[i].nb <= 4` (names[] size).
2. Struct `s` recorded at most once matters not: the first matching entry wins.

**Checked by.**
1. L113 in struct_decl_head sets bnb<4 (`bnames` limit at L437-438); recorded at L512-516.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured.

**Open.**  A struct redefined in another scope with the same Sym* cannot happen; not probed.

## `struct_body_now`

- hash: 0098303ac7
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the innermost struct-body record, or NULL outside a body or when nesting is >= STRUCT_BODY_AT_MAX (32).

**Needs.**
1. `struct_body_depth` is incremented before and decremented after each body (struct_decl L643/L693, enum body L590).
2. `struct_body_at[depth]` is set for depth < 32 (struct_decl L686-687).

**Checked by.**
1. L115 bounds check on both sides; the setter L686.
2. Nothing resets `struct_body_at[...]` entries after a body ends, so stale pointers sit above the current depth; they are never read because depth gates it.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 2 of 2 lines of struct_body_now ran.

**Open.**  A union(k) nested more than 31 bodies deep would get the 'a tagged union is a member of the struct...' message; I did not generate such nesting. If a body is aborted with tcc_error and recovery restores `struct_body_depth` elsewhere, not read.

## `yasc_tagged_of`

- hash: ed95bbffbf
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the YascTagged record for union Sym `u`, or NULL.

**Needs.**
1. `yasc_tagged[0..yasc_ntagged)` valid; `u` identifies a tagged union Sym.

**Checked by.**
1. Loop bound L121; the table is appended only at struct_decl L664-670.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. probe.yc defines one tagged union. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of yasc_tagged_of ran; not: 652.

**Open.**  The pointer into the realloc'd array is invalidated by the next tagged union definition: callers must not hold it across a struct_decl; not checked.

## `yasc_tagged_member`

- hash: a1757ccda5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the index of member token `tok` in the tagged union's `when` list, or -1.

**Needs.**
1. `t` valid with `nmem` entries.

**Checked by.**
1. Loop bound L130; entries pushed by yasc_tagged_when.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of yasc_tagged_member ran; not: 661.

**Open.**  none

## `yasc_reg_access`

- hash: d31654ad76
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the access qualifier (ro/wo/w1c) recorded for member token `tok` of struct `st`, or 0.

**Needs.**
1. `yasc_regs[0..yasc_nreg)` valid.

**Checked by.**
1. L139-141; entries appended by yasc_reg_qualifier.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. probe.yc has ro/wo/w1c members. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of yasc_reg_access ran.

**Open.**  Same token in two structs distinct by `st`; the same member name qualified twice returns the first entry (not checked whether duplicates are diagnosed).

## `yasc_reg_mask_of`

- hash: 38aadf4d07
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Recursively accumulates into a 32-bit window the bits of w1c members (scalar or bit-field) that overlap bytes 0..3 relative to the base, recording up to 8 per-field masks and token names.

**Needs.**
1. `off + f->c` is the member's byte offset relative to the window; members at `o >= 4` or ending at or before 0 are skipped.
2. `fbits`/`ftok` have room for 8 entries (`*nf < 8` guard).
3. Nested struct depth <= 4; arrays and unions' arrays are not entered.
4. A member starting below the window (o<0) has its bits shifted right by `-8*o` < 64.
5. The qualifier belongs to the struct that directly holds the member.

**Checked by.**
1. L154 skip; L173 for the cap (the mask is still ORed at L172 even when the list is full).
2. L148 depth and VT_ARRAY; note L156 recurses into every struct member including a union-typed one without the array check being applied to members.
3. L152-169: with fsz > 8 (a large w1c scalar array member?) and `o <= -8` the shift `wide >> (-8*o)` is >= 64, undefined; NOTHING rules it out, but `o + fsz > 0` and `o >= -fsz+1` leave o ≥ -(fsz-1), so it requires a w1c member of 9+ bytes.
4. L161.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. Only a 32-bit w1c status word and a bit-field w1c were probed. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 20 of 22 lines of yasc_reg_mask_of ran; not: 720, 726.

**Open.**  The >= 64 shift case needs a w1c member larger than 8 bytes before the window: I did not try to declare one and did not check whether the qualifier rejects arrays.

## `yasc_reg_w1c_mask`

- hash: dc2b7c1acb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the combined w1c bit mask for the 32-bit window at byte `base` of type `t`, filling per-field masks and tokens and `*nf`.

**Needs.**
1. `fbits[8]` and `ftok[8]` are writable.
2. `t` is a struct type or the result is 0.
3. `base` is a byte offset >= 0 (negated into the window).

**Checked by.**
1. L182 zeros `*nf`; L183 skips when no register qualifier exists; capacity enforced in yasc_reg_mask_of.
2. Non-struct: L148 of the helper returns.
3. Caller.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 6 of 6 lines of yasc_reg_w1c_mask ran.

**Open.**  The per-field list is silently truncated at 8 entries while the mask keeps all bits; only the mask is trustworthy for a struct with more than 8 w1c fields.

## `yasc_reg_qualifier`

- hash: f835db3e90
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses `ro`, `wo` or `w1c` after a member declarator, records it for struct member token `v`, and rejects a second qualifier.

**Needs.**
1. Current token is one of ro/wo/w1c.
2. The member has a name (`v != 0`).
3. `yasc_regs` grows by realloc and the record is complete before any later error.
4. A repeated qualifier on one member is an error.

**Checked by.**
1. L191 chooses by token, NOTHING at the call site (L1071) beyond the caller's `tok == ...` test.
2. L192-193 errors for unnamed.
3. L195-197.
4. L198-199.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. probe.yc exercises `ro`, `wo`, `w1c` on members and a `w1c` bit-field. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 9 of 11 lines of yasc_reg_qualifier ran; not: 747, 753.

**Open.**  The same member qualified in two declarations of the same struct (redeclaration) is not detected here; not tried. Combining with `const`/`volatile` placement not probed.

## `yasc_tagged_when`

- hash: 29b3bac218
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses `when(c1, c2, ...)` for tagged-union member `v`, interning each constant into the union's value table and recording the member's bit mask and first value name.

**Needs.**
1. Current token is `when` (else error L207-208).
2. Constants are integer constant expressions; at most YASC_TAG_MAXVALS (31) distinct values so `1u << k` stays in 32 bits.
3. `t->mtok/mmask/mname` arrays are extended by exactly one for member `v`.
4. Duplicate values are shared via the lookup loop (same k).
5. `first` is nonzero only after the first value, so `mname = first-1` is valid.

**Checked by.**
1. L207-208.
2. L219-220 error at k == 31; mask bit k <= 30.
3. L233-239.
4. L215-217.
5. L226-227.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. probe.yc has `when(V_INT)` and `when(V_D, V_E)`. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 30 of 32 lines of yasc_tagged_when ran; not: 762, 774.

**Open.**  I did not probe more than 31 values, a negative or duplicate value, or an empty `when()` (`expr_const64` would report).

## `yasc_tagged_owned`

- hash: 9563a8112c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Records, for a tagged-union member, the offset, selecting-mask and dotted path of every owned (non-unchecked) pointer reachable through it, descending into struct members up to depth 4.

**Needs.**
1. `type_yasc(t)` reports OWNED/UNCHECKED flags.
2. At most YASC_TAG_MAXOWN (8) owned slots; more is an error.
3. Arrays are skipped; nested unions are skipped (`!IS_UNION`).
4. `name` fits in own_name via pstrcpy truncation; the path buffer is 48 bytes.

**Checked by.**
1. L246 array and depth; L248 test.
2. L250-251.
3. L246, L258.
4. L254 pstrcpy truncates; L262 snprintf truncates safely.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. No owned pointer fields were declared in probe.yc, so the recording path is not exercised. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 8 of 16 lines of yasc_tagged_owned ran; not: 802, 805-811.

**Open.**  Existing report docs/bugs/lifetime-tagged-union-same-offset-owned-variants.md concerns same-offset owned variants; I did not check that it is this recording logic, so report stays none. Owned pointers in arrays/nested unions are silently ignored.

## `yasc_tagged_resolve`

- hash: d78162f232
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  After a struct is laid out, finds each tagged union whose outer struct is `s` and checks its tag: named member holding the union, integer non-bitfield tag declared before it, filling tag_rel, name_tok and owned list.

**Needs.**
1. Called after struct_layout so `f->c` offsets are final (struct_decl L703-705).
2. The union member is a named (non-anonymous) member of exactly that struct type, not an array of it.
3. The tag member exists, is integer/enum, not bit-field or array, and precedes the union.
4. Each member in `when(...)` list that is owned is recorded.
5. Each tagged union is resolved once (`resolved`).

**Checked by.**
1. struct_decl L703-705 `if (yasc_ntagged && u == VT_STRUCT)`.
2. L278-289 (errors at L282, L287-289).
3. L290-295.
4. L299-307.
5. L274, L298.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. Valid tagged union in probe.yc; the error branches are exercised by the repo's test_yasc_tagged_unions.py, which I did not run. Also `eval`: `probe.yc` (`review_pipeline.py eval` same): 25 of 32 lines of yasc_tagged_resolve ran; not: 837-838, 844, 847-851, 860.

**Open.**  `km->c > um->c` rejects only a tag after the union, a tag at equal offset is impossible. A tagged union inside a nested struct inside a union: not probed.

## `yasc_struct_result_bind`

- hash: d728bdfcb0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Binds an error-result name token to a code, overwriting an existing binding of the same name.

**Needs.**
1. `result_binds` grows by realloc; one record per name.

**Checked by.**
1. L314-322 update-or-append.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured.

**Open.**  Never freed (compiler-lifetime table); callers not read.

## `yasc_struct_result_code`

- hash: eddae6bdd3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the code bound to `name` or -1.

**Needs.**
1. A binding for `name` was added by yasc_struct_result_bind; -1 is not a valid code.

**Checked by.**
1. L328-331.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured.

**Open.**  If a real code can be -1 it is indistinguishable from unbound; not checked.

## `yasc_resolve_field_borrows`

- hash: a306468a1d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  For each pending member borrows(...) clause, resolves the named source members of `ref`, records offsets and sizes in `field_borrows`, and retargets the member's pointer type to a node carrying the borrow index.

**Needs.**
1. Every named source exists in the struct (or is one of its own borrows names), is not the member itself, and is a pointer or array.
2. At most YASC_FIELD_SRC_MAX sources.
3. The member `m` has a pointer type with `type.ref` valid.
4. An array member is encoded as `~offset`, a pointer as `offset`.
5. Entries with only the struct's own names and no `static` are dropped.

**Checked by.**
1. L349-358 errors, L353 own-name skip.
2. L359-361, L362-363.
3. NOTHING: `m->type.ref->type` is dereferenced at L377 without checking that m is a pointer; the parser that records pendings (not in this pack) is the only guarantee.
4. L371.
5. L373-374.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. probe.yc declares no borrows(...), so this function did not run in my probes.

**Open.**  The `static` flag alone (no sources) creates an entry; I did not probe it.

## `struct_decl_enum_base`

- hash: 740be10c39
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses the C2x `: <type>` enum base and returns its type bits, or errors if it is not an integer type.

**Needs.**
1. Current token is the `:`.
2. `parse_btype` yields an integer base type.

**Checked by.**
1. L387 consumes the colon; L388-389 check and error.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. `enum E3 : unsigned char` is in probe.c. Also `eval`: `probe_eval.c` (`review_pipeline.py eval` same): 4 of 5 lines of struct_decl_enum_base ran; not: 1152.

**Open.**  The returned mask keeps VT_LONG, VT_UNSIGNED and DEFSIGN but drops VT_ATOMIC/qualifiers; an enum with a `bool` base: not probed.

## `struct_decl_head`

- hash: ecf87e9344
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses `struct|union|enum` attributes, optional tagged-union `(tag)`, tag name, `borrows(...)` clause and enum base, finds or pushes the tag Sym, and returns a heap StructDef when a body follows (NULL otherwise).

**Needs.**
1. `tcc_state->yasc` is set for `union(k)` and `borrows`.
2. A tagged union appears directly inside a struct body, with a name and a body.
3. At most 4 borrows names.
4. A redeclaration in the same scope has the same kind; enum redeclaration only enum.
5. The returned StructDef is on the cleanup stack until struct_decl ends it.

**Checked by.**
1. L408-419 (errors at L411-412, L416-417), L423-424.
2. L437-440 `bnb < 4`, else expect(...).
3. L477-483.
4. L479-483.
5. L524-527 stk_push.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. Plain struct/union/enum and a tagged union passed in probes. Also `eval`: `probe_eval.c` (`review_pipeline.py eval` same): 53 of 99 lines of struct_decl_head ran; not: 1202-1210, 1216, 1222-1224, 1227-1248, 1266-1268, 1275, 1280-1282, 1291-1292, 1295, 1300, 1304-1308; `probe.yc` (`review_pipeline.py eval` same): 61 of 99 lines of struct_decl_head ran; not: 1204, 1209, 1216, 1222-1224, 1227-1248, 1256, 1266-1268, 1275, 1281, 1291-1292, 1295, 1300, 1304-1308.

**Open.**  borrows(...) was not exercised; the case `union(k)` with tag token < TOK_UIDENT only errors. The 'redeclaration' paths and `struct __yasc_src` branch were not tried.

## `struct_decl_enum_body`

- hash: 2ee65c73c1
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses enumerators, assigns values, computes the enum's integer type (int, unsigned, or long long) and re-types enumerators that do not fit.

**Needs.**
1. Each name is an identifier and not redefined at file scope.
2. Values are constants (expr_const64); auto-increment from the previous.
3. With a fixed base type the enum has that type (`bt`).
4. Otherwise: all non-negative -> unsigned, else int, widening to long long when out of 32-bit range.
5. The body's closing `}` is consumed and `struct_body_depth` decremented once.

**Checked by.**
1. L553-557.
2. L567-571 and L585.
3. L593-598.
4. L600-624.
5. L590-591.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. probe.c has negative, 0x80000000u, 4294967295 and INT_MIN enumerators and a typed enum. Also `eval`: `probe_eval.c` (`review_pipeline.py eval` same): 58 of 64 lines of struct_decl_enum_body ran; not: 1348, 1351, 1358-1359, 1369, 1399; `probe.yc` (`review_pipeline.py eval` same): 43 of 64 lines of struct_decl_enum_body ran; not: 1342, 1348, 1351, 1358-1359, 1363-1364, 1369, 1373, 1382, 1389-1391, 1399, 1402-1403, 1411-1417.

**Open.**  Mixed INT_MIN with 4294967295 (`E4`) takes the long long branch: I did not read the resulting type. The existing report docs/bugs/yasc-enum-cast-check-unsigned-matches-negative-enumerator.md concerns a cast check, not this function; not matched. A `tcc_error` midway leaves `struct_body_depth` incremented unless recovery handles it (not read).

## `struct_decl`

- hash: b6a37c9f46
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Declares a struct/union/enum: after struct_decl_head it parses the body (enum body or member loop), lays the struct out, resolves tagged-union and field-borrow tables, and registers the definition.

**Needs.**
1. `struct_decl_head` returned non-NULL only when a `{` follows.
2. The tag is not already defined (`s->c == -1`, or an untyped enum).
3. `struct_body_depth` is incremented before parsing and decremented exactly once on each path.
4. Layout (`struct_layout`) runs before yasc_tagged_resolve and the borrows resolver.
5. The StructDef and `fb` buffers are freed once.

**Checked by.**
1. L644-645 error 'already defined'.
2. L643, L693 (struct) / L590 (enum body); errors rely on struct_body_recovering.
3. L703-707 ordering.
4. L708-709, L721-722 (stk_pop); an error path frees via the cleanup stack.

**Tried.**  Wrote /tmp/pack_reviews2/struct/probe.c (enums incl. negative/unsigned/>32-bit-range/`: unsigned char`, big-endian scalar_storage_order bitfield structs incl. packed 3-byte ones, forward struct, union) and probe.yc (tagged union, w1c/ro/wo register fields); both compile with armv8m-tcc -c without diagnostics (probe.c also passes gcc -fsyntax-only). I only checked that compilation succeeds, did not run the code or inspect the layouts, and ran no eval, so which branches executed is unmeasured. Several struct/union/enum definitions and one tagged union with register-field structs compile cleanly. Also `eval`: `probe_eval.c` (`review_pipeline.py eval` same): 58 of 77 lines of struct_decl ran; not: 1436, 1440, 1444-1446, 1459-1465, 1469, 1487, 1493, 1500-1502, 1508-1510; `probe.yc` (`review_pipeline.py eval` same): 69 of 77 lines of struct_decl ran; not: 1440, 1444-1446, 1493, 1502, 1508-1510.

**Open.**  Error-recovery behaviour of struct_body_recovering was not read or exercised; I did not test nested definitions at depth >= 32.

