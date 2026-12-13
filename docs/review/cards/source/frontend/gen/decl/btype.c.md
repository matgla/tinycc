# source/frontend/gen/decl/btype.c

## `parse_btype_body`

- hash: adb308a012
- status: draft
- report: bitint-width-then-unsigned-rejected.md, plain-complex-is-complex-int.md, typedef-aligned-applies-to-pointer.md, typeof-typedef-loses-alignment.md, mode-before-long-or-typedef-name-lost.md, yasc-errunion-slice-prefixes-drop-each-other.md, overaligned-local-slot-not-aligned.md, mode-qi-int-takes-plain-char-unsignedness.md, alignas-last-specifier-wins-not-strictest.md, alignof-of-local-ignores-declared-alignment.md, typeof-array-qualifier-written-before-stays-on-array.md, vector-size-qualifier-goes-to-element.md, packed-enum-attribute-ignored.md, vla-address-of-gives-slot-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: reports

**Says.**  Reads a run of declaration specifiers into `type` and `ad` and returns whether there was any.

**Needs.**
1. Base type words give the same type in any order.
2. `signed` with `unsigned` is refused, and nothing else is refused as that.
3. `_Complex` takes the written base type, or double when none is written.
4. Qualifiers written before or after an array typedef or `typeof` go to the element, on a copy.
5. A typedef name is read as a type only when no type specifier came before it.
6. The typedef's attributes reach the declaration only as far as they belong to the declared type.
7. A type name inside `typeof` / `_Atomic()` keeps everything the type had.
8. `mode` decides the final basic type wherever it stands.
9. Plain `char` gets the target's signedness; `signed char` and `_BitInt` do not.
10. Storage classes written before or after the type survive; two different ones are refused.
11. `vector_size` wraps the finished base type once and keeps the storage flags.
12. yasc words are keywords only in yasc files and only in their positions.
13. yasc prefixes (`[]`, `!`) keep what the inner type said.

**Checked by.**
1. 214, 221, 242-253, 321-323, 358-366
2. 451, 479 (479 also refuses `_BitInt(N) unsigned`: report)
3. 299, 226 for a written base; NOTHING for none (report)
4. 423, 444 via `parse_btype_qualify` 39-44, 888-889; qualifiers before `typeof`: typeof-array-qualifier-written-before-stays-on-array.md
5. 832-833, 865-866
6. NOTHING (892: report)
7. NOTHING (551: report)
8. NOTHING (226, 884: report; variables repaired by `decl.c: decl`)
9. 915 (`signed` sets VT_DEFSIGN at 453); wrong for a `mode(QI)` int: mode-qi-int-takes-plain-char-unsignedness.md
10. 499, 885-886, 547, 401
11. 950-955 (qualifiers: vector-size-qualifier-goes-to-element.md)
12. 650, 691, 711, 783, 821 (by reading; hardly run)
13. NOTHING (149-159, 124-129: report)

**Tried.**
2. `bitint_after.c` (`_BitInt(12) unsigned a`): error at every level, gcc and clang accept it.
3. `plain_complex.c` (`_Complex x`, `__complex__ y`): 8 bytes, not 16.
6. `td_ptr_align.c`, `x.c` (`A *p`, `A (*f)(void)` members): 16-aligned.
7. `typeof_align.c` (`__typeof__(A)` member): alignment lost.
8. `mode_other.c` (`mode` before a typedef name / `long` on members and parameters): ignored; `mode_pre.c` (variables): same.
13. `y_es_diag.c` (`![]int`, o0), `y_se.c` (`[]!int`, compiled only): accepted, a prefix dropped.
1. `long unsigned long`, `int long unsigned`, `double long`, `_Complex long double`, `int short signed`: same.
4. `const` array typedef, `volatile` after `typeof(int[3])`, `_Atomic(int *) const`, `const` VLA typedef: same.
5. `unsigned T`, label `T:` with `T` a typedef: same.
`misc2.c`: hit (-O1 only), the `_Alignas(16)` local is not aligned: overaligned-local-slot-not-aligned.md, not this function.
Invalid programs, prove nothing: `bi_s.c`, `bi_u.c` (no main), `mode_fn.c`, `mode_ptr.c` (clang refuses `mode` there), `yasc1.c`, `y_in.c`
(`in` on a parameter that is no view is refused), `y_es.c`, `y_es_ctl.c` (an error union cannot hold a slice).

**Open.**  Lines 406-459 (`constexpr`, `const?`), 553-635 (`@` words) and 646-855 (yasc words, `error`) were read only
in part and hardly run. `_Alignas` of typedefs not attacked. Volatile/const written before `!T` seems dropped at line
161 (not tested). 
Lines no `same` program ran: 195-197, 215-216, 222, 238-240 (`_Alignas`; `misc2.c` ran it), 305-319 (decimal), 332-384 (half and `_FloatN`
types, enum, struct in part), 407-437, 457-458, 476-477, 510-513, 527-539, 553-643 (`@` words), 652-846 (yasc words, `error`), 872-881,
906-911, 940-942 (handles), 952-955 (vector_size; `misc2.c` ran it).
From the first review: several alignment specifiers keep the last, not the strictest (line 239,
alignas-last-specifier-wins-not-strictest.md); whether the lost vector or typeof-array `volatile` removes accesses at -O1 up was not shown.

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
