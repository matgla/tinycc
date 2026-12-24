# source/frontend/gen/decl/btype.c

## `parse_btype_body`

- hash: 24606dc72f
- status: draft
- report: typedef-packed-attribute-packs-members.md, long-double-int-accepted.md, yasc-inout-name-read-as-qualifier.md, bitint-width-then-unsigned-rejected.md, mode-before-long-or-typedef-name-lost.md, mode-qi-int-takes-plain-char-unsignedness.md, plain-complex-is-complex-int.md, typeof-array-qualifier-written-before-stays-on-array.md, typeof-typedef-loses-alignment.md, vector-size-qualifier-goes-to-element.md, yasc-errunion-slice-prefixes-drop-each-other.md, typedef-aligned-applies-to-pointer.md, vla-empty-initializer-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-sonnet-5-5, 2026-12-16
- kind: reports

**Says.**  Reads a declaration-specifier run into `type` and `ad`, returns whether a type was there, and stops at the first token that is not part of it.

**Needs.**
1. Every order of basic type words gives the C type; conflicting words are refused.
2. `signed`/`unsigned` apply in any order; only plain `char` takes the target's signedness.
3. Qualifiers reach the element of an array typedef without changing the shared typedef.
4. Only the typedef attributes that C/GCC carry to a use reach `ad`.
5. Alignment: the strictest of `_Alignas`, `aligned` and the typedef's.
6. A typedef name after a type specifier is the declarator; before `:` (ignore_label) it is a label.
7. A contextual word (yasc) that names a variable stays a name.
8. `mode`, `vector_size`, `_Complex`, `_BitInt`, `typeof`, `_Atomic(T)` give the right type in any position.

**Checked by.**
1. btype.c:212-224, 248-260, 327-330 (rejection is partial: long-double-int-accepted.md).
2. btype.c:457, 485, 919-923; mode(QI) and `_BitInt ... unsigned` are reports.
3. btype.c:890-896 and btype.c:37 `parse_btype_qualify`.
4. NOTHING (btype.c:898 merges all; `packed` is a bug).
5. btype.c:243 and attr_merge.c `merge_symattr` (max).
6. btype.c:838-839, 875-880.
7. btype.c:662, 710, 828, 843 for `takes`/`maybe`/`alias`/`error`, 803/817 for `literal`/`unused` (typedef only); `inout` at 780 NOTHING (bug).
8. reports above; NOTHING for the rest.

**Tried.**
4. typedef `packed` member: broke (new report). `__typeof__`/`_Atomic` of a packed+aligned struct as a member: same.
7. `inout` broke; `out drop in literal unused takes` as variables: same.
8. 1-D and 2-D array typedefs with const/volatile, `_BitInt(12/40)`, vector typedef: same. VLA typedef with volatile/const: same.
1/5/6. long/int/signed permutations, typedef name as label, unnamed bit-field, `_Alignas` with typedef and struct alignment: same or host-width-only differences (`out/j.c` o0 is only `sizeof(long double _Complex)`, 24 on the i386 host, 16 on ARM: no bug).
1. `long double int` (`out/o.c`): accepted (report).
7. `owned`, `view` as variables (`out/f.c`): refused with `'view' is a yasc keyword` by design.

**Open.**  Little of the yasc code ran: slices, `!T`, `takes`, handles, `const?`, `@` words, `alias` (most yasc-only branches between lines 540 and 857 did not run). `_Float*`, `_Decimal*`, `__bf16`, `auto`/`__auto_type` were not attacked. `owned`/`view` are reserved by design (`yasc_keyword_as_name`).
The VLA `= {}` report (vla-empty-initializer-rejected.md) is in `decl`, not this function.
Volatile/const written before `!T` seems dropped at line 161 (not tested; from the earlier review). Whether the lost `vector_size` or typeof-array `volatile` removes accesses at -O1 and up was not shown.
Lines no `same` program ran: 195-197, 215-216, 222, 283, 287, 290-292, 306, 311-325, 338, 342-344, 347-353, 357-358, 364-374, 384-390, 412-413, 421-424, 434, 439-443, 458, 463-464, 470, 474-477, 486, 506, 516-519, 526-527, 530-535, 538-542, 545, 555, 559, 564, 567-573, 576-582, 586-597, 600-610, 613-619, 625-631, 640, 643-644, 648-649, 658-689, 699-707, 712-715, 719-740, 743-761, 764-773, 782-784, 791-795, 802-807, 816-821, 828-835, 845-852, 857-859, 866-867, 884-887, 900, 903, 912, 915-917, 932, 946-948, 958-961.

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
- report: typedef-aligned-applies-to-pointer.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Parses `_Alignas(type-name)` or `_Alignas(constant-expression)` and returns the alignment encoded as `exact_log2p1(n)`.

**Needs.**
1. `_Alignas(0)` returns `0` (no effect per C11 6.7.5p6) and negative or non-power-of-two constant expressions are rejected.
2. `_Alignas(type-name)` uses the type's alignment (or `ad1.a.aligned` when specified on the type-name), without applying a typedef's `aligned(N)` to a derived pointer or function type.
3. Alignment values returned fit `AttributeDef.a.aligned` (5 bits, up to `1 << 30`) and `Sym.r` where stored.

**Checked by.**
1. `btype.c:90-95` (`n < 0 || (n & (n - 1)) != 0` errors; `exact_log2p1(0)` returns `0`).
2. `btype.c:83-86`; `ad1.a.aligned` is NOT cleared when `type_decl` derives `*` or `()` (open report `typedef-aligned-applies-to-pointer.md`). Also `ad1.a.aligned` overrides `type_size` even if `aligned(N)` is smaller than the type's natural alignment (GCC/clang disagree on this extension, see `t03_alignas.c`).
3. NOTHING — `exact_log2p1` handles up to `0x80000000u` (32), though `n < 0` rejects `0x80000000u` and `Sym.r` truncates `>= 65536` (`struct-alignment-65536-truncated-to-zero.md`).

**Tried.**
- `t03c_alignas.c` (`same`, 13/14 lines): `_Alignas(0)`, `_Alignas(16)`, `_Alignas(double)`, `_Alignas(A16)`, `_Alignas(struct S16)` on globals and struct members.

**Open.**  `btype.c:92` error path for invalid integer alignment not exercised in a valid-code test; `_Alignas(int __attribute__((aligned(2))))` and `_Alignas(char __attribute__((aligned(8))))` differ between host GCC and Clang.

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
