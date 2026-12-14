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

- hash: 1babb43cd7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Returns the member Sym named v (descending into anonymous struct/union members) and its cumulative offset in *cumofs; a top-level call errors if the type is not a complete struct/union or the name is absent.

**Needs.**
1. top-level type is a struct/union before type->ref is read.
2. v is an identifier token.
3. the struct is complete (c >= 0) before members are walked.
4. member list is loaded (sym_first), not the spilled sentinel.
5. *cumofs is the sum of offsets along the anonymous-member chain.
6. recursion only into anonymous members.
7. the recursive call (SYM_FIELD set) skips the top-level checks and returns NULL on a miss.

**Checked by.**
1. line 31. 2. line 33. 3. lines 35-38 (yasc_tag_complete may substitute the complete type). 4. line 42. 5. lines 47, 56. 6. line 50. 7. lines 28, 61, 63 (s is NULL at loop end).

**Tried.**  Anonymous nesting, a miss in one anonymous member then a hit later, incomplete type: by reading. out/v1.c (verifier: nested anonymous struct/union members, a member struct, offsetof): same, 20 of 25 lines (not 32-38, 62: the error paths). No NOTHING.

**Open.**  Callers' use of *cumofs after a NULL return (value then unspecified) not examined.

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
