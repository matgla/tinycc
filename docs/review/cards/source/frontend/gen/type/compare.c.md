# source/frontend/gen/type/compare.c

## `type_to_str`

- hash: d17d7f88fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: fact

**Says.**  Writes the spelling of a CType (with an optional declarator `varstr`) into `buf`, truncating at `buf_size`; used
for diagnostics, runtime-check messages, TIR text and, with `type_to_str_c_only`, casts in C-header macros.

**Needs.**
1. The output stays inside `buf`, also after `buf_size` is reduced on recursion.
2. Writes to the local `buf1` are bounded by its own size.
3. For C-header use, the whole spelling fits, or truncation is reported.
4. For C-header use, the text is valid C: no `<anonymous>`, no `[-1]`.
5. For C-header use, the text names the same type: element type of `_Complex`, `(void)` prototypes, qualifiers, every basic type.
6. A named struct/union/enum or a typedef name used for an anonymous one denotes exactly this type.
7. Diagnostics keep qualifiers and the declared name.

**Checked by.**
1. compare.c:110 and pstrcat/pstrcpy for the plain paths. NOTHING for line 61 and yasc_slices.c:111, where `buf_size - n` can go to 0 or below (negative becomes a huge size_t), and line 52 writes before any size test.
2. NOTHING at lines 200, 229, 231, 233: they pass `buf_size`, not `sizeof(buf1)`.
3. NOTHING (decl.c:313 `ctype[256]`, decl.c:393 ignores truncation).
4. NOTHING (line 187; line 223; line 176 only covers anonymous types that have a global typedef of the struct itself). tir.c strips `[-1]` itself; decl.c does not.
5. NOTHING (line 123; lines 200-213; no case for other basic types such as VT_QLONG/VT_QFLOAT; lines 64-72 return before the qualifiers at 85-88).
6. Lines 36-39 (typedef search). A qualified typedef (`typedef const struct {...} CT`) is not excluded: NOTHING for its qualifier.
7. NOTHING for error sets (64-72) and error unions (58-63) qualifiers; line 194 drops a function's name unless it starts with `*`.

**Tried.**  Judged (a "same" shows only that the compiled program did not change; the judge does not read the spellings):
- 1, 2, 7: out/j3.c, discarded-const and narrowing warnings on struct/union/enum/typedef, scalar, function-pointer and array pointers: same, 98 of 192 lines.
- 5, 7: out/j4.c, `_BitInt`, the three `_Complex` floats, `_Bool`, `void`, const/volatile pointers: same, 75 lines.
- 1, 2: out/j5.c, 18-parameter function pointer and nested function/array declarator: same, 77 lines.
- 1: out/j6.c, UBSan type names: missed, 47 lines; proves nothing. out/j1.c, out/j2.c: missed, 0 lines.

Compiled directly with armv8m-tcc, not judged (`-fmodule-header` output of .yc modules; the judge only takes C run against hosts):
- 1: out/d_slices.yc, 40-deep slice, 256-byte buffer: no crash. A 64-byte caller was not reached.
- 3: out/t_long.yc, 16 `unsigned long long` parameters: macro `L` is cut to `..., unsign)4096)`, rc 0, no diagnostic.
- 4: out/t_long.yc: `#define M ((struct <anonymous> *)8192)`.
- 4: out/e_cfn.yc: `((int (*)[-1])12288)`; gcc on out/use.c says "size of unnamed array is negative".
- 5: out/e_cfn.yc: `_Complex int *` gives `((_Complex *)12288)`; `void (*)(void)` gives `void (*)()`.
- 6: not attacked.

**Open.**  No "hit", so no bug report. The faults under 3-5 are visible in the generated headers but are not judged
miscompiles. No judged program ran the error-union, error-set or storage-class paths (58-82), the `_Complex` integer
fallback (123), the anonymous-typedef path (178-182) or the yasc pointer words (238-293). Condition 2 was not driven to
an overflow: that needs a `*` declarator of 253+ characters and a caller buffer over 256. TIR text was not attacked.

## `combine_types`

- hash: 3c6ef9ddc8
- status: draft
- report: bitint-bitfield-promoted-to-int.md, cond-null-constant-and-void-null-gives-int.md, cond-complex-double-loses-imaginary-part.md, bitint-unsigned-narrower-than-int-outranks-int.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Returns whether the two operands' types may be combined under `op`, and writes the result type of the
operation (arithmetic conversions, conditional composite, SIZE_T for pointer compare) to `dest`.

**Needs.**
1. A shift takes its type from the left operand only.
2. A bit-field operand is promoted by its width and declared type (including long long bases).
3. A `_BitInt` bit-field stays bit-precise.
4. A void arm is accepted only for `?:`.
5. Pointer `+` takes an integer; `-` and compare reject non-pointer, non-integer partners.
6. A null pointer constant arm yields the other arm's pointer type.
7. A `?:` of two pointers has the union of the pointee qualifiers, `void *` preferred.
8. A `?:` of two pointers has the composite type (array bound, prototype), at every depth.
9. Syms made for a composite type outlive every use of the type.
10. Struct operands are only valid for `?:` with compatible types.
11. Floating result: widest real type, complex if either operand is complex.
12. Standard integers follow C 6.3.1.8 (rank, signedness, long).
13. Bit-precise integers rank by width; ties go to the standard type.
14. The result type carries no stray qualifier or storage bits.

**Checked by.**
1. 722-723
2. 728-731, 641-657
3. NOTHING (bitint-bitfield-promoted-to-int.md)
4. 738-742
5. 746-749, 757-764
6. 753-756, wrong when both arms are null constants (cond-null-constant-and-void-null-gives-int.md)
7. 786-797
8. 800-808 for a top-level array bound only; otherwise NOTHING
9. NOTHING in this function (sym_push at 794, 804, 806)
10. 816-817
11. 827-845
12. 875, 684-712
13. 857-870 (known: bitint-unsigned-narrower-than-int-outranks-int.md)
14. NOTHING (865, 867, 754, 756, 818 copy the operand's bits)

**Tried.**
- 8: `(c ? proto : unprototyped)(int)` (out/a_oldproto.c): rejected by gcc, which reads `()` as C23 `(void)`; not judged.
- 9: statement expression yielding a composite pointer, then more locals (out/f_stmtexpr.c): same.
- 14: `__typeof__(const _BitInt(40) + int)` then assigned (out/d_constbitint.c): same.
- 2, 12: long long and int-width bit-fields, narrow with unsigned (out/c_llbf.c, out/g_conv.c): same.
- 7: pointer to const array, volatile with const (out/h_arrq.c): same.
- 13: mixed widths (out/i_bitint.c): o0. Lines 2, 3 are bitint-reduce-result-loses-bit-precise-type.md (`_Generic(c + b)` matches neither _BitInt(48) type: the reduced sum is unsigned long long); line 5 (`ll + b`, b `unsigned _BitInt(40)`) is unsigned long long through the container at 869-870, the cause of bitint-unsigned-narrower-than-int-outranks-int.md (verifier probe).
- 3: out/p_bfbitint.c and out/b_bitintbf.c (lines 2, 4): o0, bitint-bitfield-promoted-to-int.md. 6: out/n_nullmin.c, out/e_nullgen.c (line 1): o0, cond-null-constant-and-void-null-gives-int.md. out/m_bfmin.c, out/o_bfbitint.c: unclean (gcc and clang differ on a bit-field narrower than its _BitInt type).
- 11: float/complex mixes (out/j_float.c, out/k_cplx.c): the failures are in `?:` lowering (cond-complex-double-loses-imaginary-part.md).

**Open.**
- 8: composite of unprototyped and prototyped function pointers, and of nested incomplete arrays, looks missing by
  reading (788 takes one side); no judged program.
- 12: `long` mixed with `unsigned` / `long long` could not be judged (host long is 64-bit); read only.
- Lines 740, 762-764, 777 diagnostics, `_Float16` / `__bf16` / `long double` results and yasc types were hardly or not exercised.

## `anon_typedef_name`

- hash: fbc6ce90a5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Name of a typedef naming the anonymous tag REF, else NULL (used only for message text).
**Needs.**  none beyond the types
**Checked by.**  n/a (diagnostic text only)
**Tried.**  out/p7.c (verifier, yasc, stated output): `constexpr anon_t *?NONE = nullptr;` for an anonymous struct typedef: same, 5 of 6 lines ran (not 40).
**Open.**  nothing

## `type_incompatibility_error`

- hash: d62c24ff2f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Formats both types and raises tcc_error with them.
**Needs.**  none beyond the types (256-byte buffers; type_to_str/pstrcat truncate).
**Checked by.**  n/a
**Tried.**  out/p4.c (verifier, diag): `int *p = s;` for a struct gives "cannot convert" at every level: same, 4 of 4 lines.
**Open.**  nothing

## `type_incompatibility_warning`

- hash: 0b9b1ba2c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Same as the error one, as a warning.
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  out/p5.c (verifier, diag): `k ? int* : long*` warns "pointer type mismatch" at every level: same, 5 of 5 lines.
**Open.**  nothing

## `pointed_size`

- hash: 8eb232b8f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Size of the pointee of a pointer/array type.
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  out/p3.c (verifier): static struct with a flexible short array initializer: same, 2 of 2 lines.
**Open.**  nothing

## `is_null_pointer`

- hash: a6a6d4df5f
- status: draft
- report: cond-null-constant-and-void-null-gives-int.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when SValue is a plain constant 0 of int/long long type, or an unqualified `void *` constant 0.
**Needs.**
1. the value is a constant with no lvalue, symbol or non-const flag
2. low 32 bits (int) / all 64 bits (llong, ptr) are zero
3. a pointer one points to unqualified void
**Checked by.**  1: line 332; 2: lines 334-336; 3: lines 337-338.
**Tried.**  Answer "no" is the safe side (`(short)0`, `(_Bool)0` not accepted: only a missed pointer conversion warning). Not run through the judge separately; the known ternary report covers the deciding use.
**Open.**  Callers in string.c fold memcmp on it; not studied.

## `yasc_null_spelling`

- hash: 991da3cd28
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  In yasc, warns when a non-pointer constant 0 is used as a null pointer.
**Needs.**  none beyond the types (warning only)
**Checked by.**  n/a
**Tried.**  out/p3.c (`(int *)0` in C), p6.c/p7.c (yasc): ran, the warning line (349-350) not reached.
**Open.**  false-positive/negative cases of the warning not tried.

## `yasc_null_pair`

- hash: d42b18cf16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies yasc_null_spelling to the operand beside a pointer operand.
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  out/p6.c (verifier, yasc `p == 0`): same, 5 of 6 lines.
**Open.**  nothing

## `is_compatible_func`

- hash: aa8718f1b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compares two function types: calling convention, prototype-ness, then parameter and return types pairwise; old-style matches any.
**Needs.**
1. both refs are function type Syms, parameter lists loaded (sym_first)
2. same calling convention and (unless one is K&R) the same func_type (ellipsis)
3. parameters pairwise compatible, lists of equal length
4. return type compared (the first loop iteration compares s1->type, the return type)
**Checked by.**  1: lines 371-372; 2: 373-376; 3: 383-392; 4: first loop pass at 383.
**Tried.**  out/p3.c (verifier): function pointer ternary/compare of `add1`/`add2`: same, 16 of 23 lines (not the K&R/transparent-union lines 374-376, 380-386).
**Open.**  Mutation of `type.ref->a.transparent_union` (380/382) in a compare; K&R with differing parameter counts accepted by design.

## `is_transparent_union_type`

- hash: 0478642f22
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a union type marked transparent_union.
**Needs.**  none beyond the types
**Checked by.**  lines 399-400
**Tried.**  nothing
**Open.**  nothing

## `find_transparent_union_compatible_member`

- hash: 06d9aad482
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the first member of a transparent union compatible with OTHER, or NULL.
**Needs.**
1. TYPE is a transparent union
2. the member comparison honours UNQUALIFIED
**Checked by.**  1: line 407; 2: lines 412-413.
**Tried.**  p2.c (judge) ran its start lines; "same".
**Open.**  compare_types uses it symmetrically, so `T == union` is "compatible" with any member type in either direction, also for non-argument contexts (not judged).

## `is_assign_compatible_pointer_types`

- hash: 7f6863e40c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a source pointer (or function) may be assigned to a destination pointer: compatible pointees, void* at the top level, or integer pointees differing only in sign/enum-ness.
**Needs.**
1. DT is a pointer, ST pointer or function
2. pointees compatible (qualifiers kept at first level, ignored deeper)
3. void accepted only at level 0
**Checked by.**  1: 427-436; 2: 438, 451; 3: 453.
**Tried.**  out/p3.c (verifier): transparent union {int *, const char *, void *} given unsigned *, char *, void *: same, 20 of 27 lines.
**Open.**  Only used for transparent-union member choice; no wrong code path found.

## `find_assignable_transparent_union_member`

- hash: 845466f853
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  First member of a transparent union that vtop can be assigned to, or NULL.
**Needs.**
1. TYPE is a transparent union (468)
2. vtop is the argument value
3. first match wins: exact compat, null pointer, or pointer assignable
**Checked by.**  1: 468; 2: callers indir.c:247, assign_check.c:1244; 3: lines 475-478.
**Tried.**  out/p3.c (verifier): the same calls: same, 8 of 10 lines.
**Open.**  Member order effects (e.g. {void*, char*}) pick the same ABI class, so no miscompile seen.

## `compare_types_structural`

- hash: 3c87075668
- status: draft
- report: typedef-redef-structural-ignores-tag-and-names.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compares two types by layout (size, offsets, field types) instead of Sym identity, for typedef redefinition.
**Needs.**
1. struct tags equal / field names equal (what "the same type" means)
2. qualifiers and signedness equal
3. array sizes, pointers, function types recursively equal
**Checked by.**  1: NOTHING; 2: lines 493-503; 3: 505-534.
**Tried.**  p1.c: `typedef struct A T; typedef struct B T;` with equal layouts is accepted: judge `o0` (missing error). New bug. Verifier: also accepted are two anonymous structs with different field names and a struct vs a union of the same layout (TYPE_ID masks the union bit, l.493-494); added to the report.
**Open.**  Bit-field widths/positions in fields (only f->c and type bits compared); enum field identity; self-referential structs recursion (pointer to own struct: s1==s2 stops it, differing replicas could recurse deeply).

## `get_int_type_bits`

- hash: 1751ab111b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bit width of int on the target.
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  ran under p2.c
**Open.**  nothing

## `promote_bitfield_expr_type`

- hash: 6fe463aa3b
- status: draft
- report: bitint-bitfield-promoted-to-int.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Type of a bit-field operand after the integer promotions: long long kept, others int, or unsigned int when unsigned and full int width.
**Needs.**
1. long long bit-fields keep their type (as gcc/clang do)
2. narrower unsigned bit-field promotes to int, int-width unsigned to unsigned
3. _BitInt bit-fields stay bit-precise
**Checked by.**  1: 647-651; 2: 654-656; 3: NOTHING (open report).
**Tried.**  p2.c: `unsigned long long :5` and `long long :3` arithmetic and sizeof: tcc and hosts agree ("same").
**Open.**  `unsigned long :32` (long = int size) promotion not tried.

## `std_int_rank_bits`

- hash: 97ac3e43df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 64 for long long (and long where long is 8 bytes), else 32: the value bits of the promoted standard type.

**Needs.**  none beyond the types (trivial; callers pass only non-bit-precise integers).

**Checked by.**  none needed

**Tried.**  nothing (long long vs _BitInt(40/64) compared in a.c/b.c: same on all levels).

**Open.**  nothing; the sole use is the bit-precise rank comparison.

## `combine_std_integer_type`

- hash: 27cee54627
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Usual arithmetic conversions of two standard integer types: long long wins (unsigned if either is unsigned long long), else int/long (unsigned if either is unsigned int), VT_COMPLEX propagated.

**Needs.**  1. Operands are standard integers (not bit-precise, no float).
2. Narrower-than-int operands are already promoted to int by the caller, so bt in {INT, LLONG}.
3. Unsigned long vs int (same-size long): result carries VT_LONG and unsigned.

**Checked by.**  1. compare.c: combine_types dispatches floats and IS_BITINT earlier and passes `bitint_container_bits` otherwise; 2. caller/front-end promotion (not rechecked); 3. line 703-707 (VT_LONG kept from either operand; unsigned set only when an operand is exactly unsigned int — an unsigned long operand has bt INT|UNSIGNED so also matches).

**Tried.**  a.c, b.c: _BitInt(33/40/64) signed/unsigned against int, long long, unsigned long long, unsigned int; sizes and comparison results same on hosts and all levels. Line 711 (complex) not reached.

**Open.**  integer-complex combinations and unsigned-char/short operands not run; open reports on _BitInt promotion exist (not retried).

## `compare_types`

- hash: 15cdbb8045
- status: draft
- report: vla-bound-param-vs-fixed-bound-incompatible.md, compare-types-enum-errunion-slice-ignores-qualifiers.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `type1` and `type2` are compatible C/yasc types, ignoring top-level `const`/`volatile` when `unqualified` is non-zero.

**Needs.**
1. Top-level `const`/`volatile` qualifiers on yasc error unions (`!T`), yasc slices (`[]T`), and `enum` types must be compared when `unqualified == 0`, and preserved when decaying an `enum` to its underlying integer type.
2. Array compatibility must accept a VLA bound compared against a fixed/unsized array (`VT_VLA` vs `VT_ARRAY`).
3. Transparent union compatibility must be checked symmetrically, `VT_DEFSIGN` ignored except on `VT_BYTE`, and pointer/struct/vector/func types compared recursively (with qualifiers on pointees via `is_compatible_types`, and structural comparison for `VT_VECTOR` and `yasc_tags_one_type`).

**Checked by.**
1. NOTHING: `compare.c:547-557` returns `type1->ref == type2->ref` for error unions, slices, and pairs of enums without checking `VT_CONSTANT | VT_VOLATILE` when `!unqualified`, and lines 557/560 drop qualifiers when replacing an enum with `&type->ref->type` (`compare-types-enum-errunion-slice-ignores-qualifiers.md`).
2. NOTHING: `compare.c:582` rejects `VT_VLA` vs `VT_ARRAY` (`vla-bound-param-vs-fixed-bound-incompatible.md`).
3. `compare.c:559-615`.

**Tried.**  `out/t_compare_generic.c` (`error`), `out/t_compare_enum_diag.c` (`o0`), `out/t_compare_yasc_generic.c` (`error`); `out/t_compare_types_all.c` and `out/t_yasc_cast_cov2.c` (`31 of 42` lines of `compare_types` ran).

**Open.**  `yasc_tags_one_type` at line 600 has open bug `yasc-import-star-merges-struct-and-union-tags.md` (in `module.c`).
