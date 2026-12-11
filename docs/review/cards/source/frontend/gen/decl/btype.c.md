# source/frontend/gen/decl/btype.c

## `parse_btype_body`

- hash: 9d7b4eadeb
- status: draft
- report: mode-qi-int-takes-plain-char-unsignedness.md, alignas-last-specifier-wins-not-strictest.md, alignof-of-local-ignores-declared-alignment.md, typeof-array-qualifier-written-before-stays-on-array.md, vector-size-qualifier-goes-to-element.md, packed-enum-attribute-ignored.md, vla-address-of-gives-slot-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.**  Reads the declaration specifiers into `type` and `ad`, and returns non-zero if it consumed any.

**Needs.**
1. Specifiers give the same type in any order.
2. signed/unsigned conflicts are rejected, and only real conflicts.
3. Only plain `char` takes the target's unsignedness.
4. `mode()` sets the width and keeps the signedness, wherever it is written.
5. Of several alignment specifiers the strictest wins, and `_Alignas(0)` does nothing.
6. Qualifiers on an array type (typedef, typeof) reach the element, without altering the shared typedef.
7. Qualifiers on a `vector_size` type qualify the vector, and storage class is kept.
8. A typedef name is a type only if no type specifier came before it, and a label is not a type.
9. Storage classes do not leak from typeof/_Atomic(T), and conflicting ones are rejected.
10. A `_BitInt` container follows the final signedness.

**Checked by.**
1. 212-224, 242-254, 321 (valid orders tried); `_BitInt` before `unsigned` is broken, see 2.
2. 437, 465. Wrong for `_BitInt(N) unsigned`: bitint_type() puts VT_DEFSIGN in t (291), so 465 sees "signed".
3. 901 tests only the absence of VT_DEFSIGN. Wrong for `int __attribute__((mode(QI)))`.
4. 504-508, broken together with 901.
5. NOTHING (239 overwrites).
6. 871-875 for typedef, 39-43 for a qualifier written after. NOTHING for a qualifier written before typeof(array) (356-358, 225-226).
7. 938-941 keeps storage only. NOTHING for qualifiers: 939 passes them to the element.
8. 818, 851, 855.
9. 387, 533, 485.
10. 908-913.

**Tried.**  One line per judged program (out/). "o0" means tcc -O0 already differs from the hosts: not a "hit", so no report file. "same" does not prove a condition.
- bitu.c (2): error, not judged further: `_BitInt(7) unsigned c` gives "signed and unsigned modifier"; gcc -std=c2x prints 100.
- b.c (3, 4): o0. The only differing line is `int __attribute__((mode(QI))) q = -1` (255, host -1); its enum and `mode` before typedef lines match. Report mode-qi-int-takes-plain-char-unsignedness.md.
- al.c (5): o0. Globals with `_Alignas(16) _Alignas(4)` or `_Alignas(16) _Alignas(0)` are not all 16-aligned (&15 = 0, 4, 5, 6; host all 0). Report alignas-last-specifier-wins-not-strictest.md.
- c.c (5, 6, 7): o0. `__alignof__` of the `_Alignas` locals is 1 (host 16); `&x[0]` of `const __typeof__(int[3])` picks `int *`; the volatile vector `_Generic` picks default. Reports: alignas-last-specifier-wins-not-strictest.md and alignof-of-local-ignores-declared-alignment.md (lines 1-2: even a single `_Alignas(16)` local gives 1), typeof-array-qualifier-written-before-stays-on-array.md (line 3), vector-size-qualifier-goes-to-element.md (line 4).
- vec.c (7): o0. `volatile`/`const int __attribute__((vector_size(16)))` do not match `volatile v4 *`/`const v4 *`; a volatile typedef `v4` does. Report vector-size-qualifier-goes-to-element.md.
- pe.c (3): o0. A packed enum has sizeof 4 (host 1) with right values, so it never made a byte type and says nothing about line 901. `packed` on an enum is ignored: report packed-enum-attribute-ignored.md.
- fe.c (3): same. `enum E : signed char` holding -1, direct, through a typedef and through typeof.
- a.c (1, 6, 10): o0. Two causes seen: the host's wider `long double` in a sizeof (my program's fault), and a wrong sum in f, cut down in v2.c. The sum: report vla-address-of-gives-slot-address.md.
- v2.c (6): o0. f of a.c printing parts separately: the sizeofs match, the two sums are wrong or differ. Report vla-address-of-gives-slot-address.md (`(*pc)[i]` reads the base pointer's slot).
- v3.c (6): o0. v2.c without `volatile` on the objects (`const V *` kept): same output, so those qualifiers are not the cause. Report vla-address-of-gives-slot-address.md.
- v6.c (6): o0. Reading through `V *pc = &a` (VLA typedef, no qualifier) gives garbage. Report vla-address-of-gives-slot-address.md.
- v7.c: o0. The same with `int (*pc)[n]` and no typedef: the fault is outside this function: `&a` of a VLA gives its slot address (unary_take_address). Report vla-address-of-gives-slot-address.md.
- v1.c, v4.c, v5.c (6): same. VLA typedefs, qualified and plain, 1-D and 2-D, without a pointer to the VLA.
- d.c (1, 4, 6, 9): same.
- e.c (1, 9, 10): same.
- lb.c (8): same. A typedef name reused as a variable after `unsigned` and after itself, and as a label.

**Open.**  Weak on the yasc paths: slices, error unions, takes, handles, alias, '@' words and parameter words (most of 539-815) never ran, nor did btype_yasc_slice/errunion. Whether the lost vector or typeof-array `volatile` removes accesses at -O1+ was not shown. No miscompile between levels was found. All o0 programs confirmed at -O0 and -O1 on QEMU; seven reports filed in the pack (see Tried).

## `sym_to_attr`

- hash: e37e7d4c18
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Merges a typedef's symbol and function attributes into the declaration's AttributeDef.

**Needs.**  
1. merge_symattr/merge_funcattr keep what the declaration already has where it is stricter (aligned)
2. s is non-NULL

**Checked by.**  
1. merge_symattr keeps the first aligned value, not the strictest (attr_merge.c:29): NOTHING for `_Alignas(4) T` with a typedef aligned 16, but clang rejects that program as invalid and the _Alignas-last-wins report covers the class.
2. caller btype.c:402 tests type1.ref.

**Tried.**  Not run: weaker _Alignas before a stronger typedef (invalid on the hosts, no verdict possible).

**Open.**  yasc paths and the typedef-vs-_Alignas strength merge got no verdict.

## `parse_btype_qualify`

- hash: 6d77457379
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds qualifier bits to a type, for arrays to the innermost element type on fresh sym copies.

**Needs.**  
1. typedef/member array syms are not modified
2. every dimension is copied, c (count) carried over

**Checked by.**  
1. sym_push copy at line 41 per level.
2. line 41 passes type->ref->c.

**Tried.**  p2/p4: const/volatile on typedef'd 2-D arrays, VLA typedef, later non-qualified use of the typedef: same at all levels. Atomic on arrays is invalid on clang, not tried.

**Open.**  yasc paths and the typedef-vs-_Alignas strength merge got no verdict.

## `btype_no_auto`

- hash: c349a7f427
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Errors on an `auto` specifier where no initializer follows, except yasc alias parameters.

**Needs.**  
1. auto_tok cleared on the alias path

**Checked by.**  
1. line 56.

**Tried.**  p2 ran lines 54,60 only; the yasc path was not run.

**Open.**  yasc paths and the typedef-vs-_Alignas strength merge got no verdict.

## `btype_alignas`

- hash: a01b416f86
- status: draft
- report: alignas-last-specifier-wins-not-strictest.md, overaligned-local-slot-not-aligned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `_Alignas(type|const)` and returns log2+1 of the alignment.

**Needs.**  
1. n power of two and positive for the expression form
2. result fits the 5-bit aligned field
3. multiple _Alignas take the strictest

**Checked by.**  
1. line 91.
2. expr_const limits n to 32 bits, n<0 rejected, max 1<<30 gives 31: fits.
3. NOTHING in this function (caller btype.c:239 assigns), that is the open report.

**Tried.**  p3 attempt invalid on the hosts (attribute placement / uninitialised const arg). out/q1.c
(`_Alignas(16) int`, `_Alignas(D8) char`, `_Alignas(int[4]) char`): the parsed alignments are right, but the
`_Alignas(16)` local is not 16-aligned at any level (o0, reduced to out/al16.c): overaligned-local-slot-not-aligned.md
(the fault is in frame layout, not here).

**Open.**  yasc paths and the typedef-vs-_Alignas strength merge got no verdict.

## `btype_yasc_slice`

- hash: 891d1a086b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reads yasc `[]T` / `[:0]T` as a slice type before the declarator, or pushes '[' back.

**Needs.**  
1. ad1 attributes of the element (aligned etc.) are not lost
2. sentinel needs an integer element

**Checked by.**  
1. NOTHING for ad1.a (only yslice is propagated).
2. yasc_slice_wrap line 92.

**Tried.**  out/q2.c (yasc, stated output: `[]const int` and `[:0]const char` parameters): 'same', 22 of 29 lines.

**Open.**  yasc paths and the typedef-vs-_Alignas strength merge got no verdict.

## `btype_yasc_errunion`

- hash: 86770ba027
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reads yasc `!T` as an error union before the declarator, or pushes '!' back.

**Needs.**  
1. payload's attributes (aligned, packed) carried to ad
2. no storage class in T

**Checked by.**  
1. NOTHING for ad1.a / ad1.f (only ytakes copied).
2. line 154.

**Tried.**  out/q2.c (`!int` function, `catch -1`): 'same', 12 of 16 lines.

**Open.**  yasc paths and the typedef-vs-_Alignas strength merge got no verdict.

## `parse_btype`

- hash: bb4338d3a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wraps parse_btype_body with the deprecation bookkeeping begin/end.

**Needs.**  
1. begin/end balanced on every return of the body (tcc_error longjmps, so fine)

**Checked by.**  
1. single return path line 966-968.

**Tried.**  Trivial wrapper.

**Open.**  nothing
