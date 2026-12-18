# source/frontend/gen/type/yasc_cast.c

## `yc_apply`

- hash: d59f6011c8
- status: draft
- report: bits-of-bitfield.md, enum-check-signedness.md, flag-enum-cast-traps.md, yasc-bits-cast-of-bitfield-reads-stale-bytes.md, yasc-enum-cast-check-unsigned-matches-negative-enumerator.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  It validates the permissions of a yasc `cast<>`/`unsafe_cast<>` against what the conversion needs, then rewrites vtop to the target type with its run-time checks.

**Needs.**
1. Value and pointer permissions are not mixed; at most one value permission.
2. The value permission matches the conversion needed.
3. Every needed ptr/fn/addr/align/qual permission is given.
4. `const` excuses only the dropping of const, at every pointer level.
5. align(N) is a power of two, not below the need; a check is emitted unless the operand is known aligned.
6. unsafe_cast is used exactly for unsafe permissions.
7. int(T)/enum(T) trap (or diagnose) exactly the values that are not a T.
8. bits(T) yields the operand's bytes: a plain value type, equal size.
9. bits(T) of an lvalue respects its alignment and volatility.

**Checked by.**
1. 589; yasc_cast.c: yasc_cast_expr (one typed permission)
2. 640-695
3. 626, 696-717
4. NOTHING (633-636 see only the first level that drops, from yc_qual_change)
5. 610, 623, 774-779 (yc_known_align trusts the place)
6. 746-756
7. 768-773; NOTHING for unsigned sources against negative enumerators, and for flag_enum
8. 649 (size only); NOTHING for a bit-field
9. NOTHING

**Tried.**
- 4: out/qv.c, `unsafe_cast<const(int **)>` from `volatile int * const *` compiles (direct armv8m-tcc -c, exit 0): volatile is dropped silently. No run-time program can show it without UB, so no report.
- 7: out/tr.c, tr3.c o0; flag.c o0; ctl.c control traps (rc 1; its o0 is only my wrong expected rc 134). en.c, tr2.c, misc.c same (tr2.c expected the faulty -1, so its "same" is the bug too).
- 7: misc.c, int checks on bit-field, assignment result, comparison and float operands: same.
- 5: out/ag.c, `align` on &buf[i] of an _Alignas(8) array, i = 4 passes and i = 1 traps: same.
- 8: out/bf.c, fl.c o0.
- 9: out/al.c, al2.c, bits(unsigned long long) of a byte struct at an odd offset: same.

**Open.**
- 4 also covers a const added below a non-const level after a first-level const drop (read, not run).
- 9: yc_bit_cast:560 replaces the type of a volatile struct lvalue with dt (read, not run).
- bits(E) gives an enum without the enumerator check; unclear whether intended.
- Error paths, yasc qualifier warnings (759-760) were hardly or not run; the align check (776-779) ran in one program only.

## `yc_known_align`

- hash: 193cddff3e
- status: draft
- report: yasc-cast-align-member-needs-wcast-align.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  The alignment the cast's operand is known to have: the pointee's, raised by a packed-member address or by the array place.

**Needs.**
1. The array place guarantee (array_member_last) is recorded for every array member access.
2. packed_addr / packed_member_addr belong to vtop.
3. The pointee's alignment is a lower bound.

**Checked by.**
1. NOTHING: unary.c only records it under -Wcast-align (line ~1099).
2. caller yc_need / yc_apply read vtop right after the operand.
3. line 207.

**Tried.**  1: out/yc_align_member.c: valid `cast<ptr(uint64_t*)>(gs.buf)` of an _Alignas(8) member is an error without -Wcast-align (judge `error`, new bug); with `// flags: -Wcast-align` (yc_align_member_w.c) it builds and prints 7 (`same`). a2.c (local/global _Alignas arrays, plus the same member cast in t3) is `error` at line 25 for the same bug.

**Open.**  array_member_last staleness against a different operand with equal sv was not tried.

## `yc_object_quals`

- hash: 303780d33d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  The const/volatile of the object an array or `&x` operand designates directly, else 0.

**Needs.**
1. An array operand's element quals describe the object.
2. `&x` is recognised only when vtop is exactly the address of sym.

**Checked by.**
1. line 223.
2. lines 224-229.

**Tried.**  out/v_quals.c (q1: unsafe_cast<qual(char *view)> of a const view parameter, lvalue operand: returns 0 at line 224): same.

**Open.**  The `&x` path (226-231) and an array operand (223) not run by a valid program.

## `yc_const_operand`

- hash: 5d6561229b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when vtop is a plain constant (no lvalue, no symbol).

**Needs.**  none beyond the types

**Checked by.**  line 236.

**Tried.**  out/v_quals.c (k: cast<int(uint8_t)>(200), a constant that fits): same, 2 of 2 lines.

**Open.**  nothing

## `yc_spell`

- hash: 2651e9bee9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Formats the name of the cast needed, for a message.

**Needs.**  none beyond the types (a 240-byte buffer receives at most ~2x160 chars; snprintf truncates)

**Checked by.**  snprintf bounds.

**Tried.**  out/v_oldcast.c (`// diag: -Wno-error=old-style-cast`, int to unsigned short and to long long): the expected spellings, same.

**Open.**  Message only.

## `yasc_old_style_cast`

- hash: c4ca728a5e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Warns that a C cast should be a cast<> in yasc; never changes the value.

**Needs.**  none beyond the types

**Checked by.**  line 414-424.

**Tried.**  out/v_oldcast.c: both warnings as expected at every level (same).

**Open.**  The nullptr and n.bad paths (416-417, 422-423) not run.

## `yc_inherit_yasc`

- hash: ac15626036
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Gives a target pointer type with no yasc qualifier the source's qualifiers.

**Needs.**
1. The pointer node is not written in place (shared).

**Checked by.**
1. line 448 builds a new node with sym_pointer_node_b.

**Tried.**  Ran in a1/a2 (partly).

**Open.**  nothing

## `yc_yasc_quals`

- hash: 9c29fcffdb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Warns when a cast spells owned/view that the source did not have.

**Needs.**  none beyond the types

**Checked by.**  lines 458-468.

**Tried.**  out/v_quals.c (`// flags: -Wunchecked`, cast<as(const char *view)> of a view): no warning, same.

**Open.**  The four warning branches (462-468) not run by a program.

## `yc_bit_cast`

- hash: 4ec34f260e
- status: draft
- report: yasc-bits-cast-of-bitfield-reads-stale-bytes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reads the operand's bytes as a T: retypes a struct lvalue, else copies through a union-marked stack slot.

**Needs.**
1. The slot is at least max(size S, size T) and aligned to both.
2. The copy is not const/volatile.
3. The operand's type is its plain value type (bit-field: open report).

**Checked by.**
1. line 564.
2. line 568.
3. NOTHING (open report).

**Tried.**  a1.c: float/double/struct (rvalue, lvalue, param) at all levels: same.

**Open.**  Struct lvalue retype path (558) with a volatile source not tried.

## `yc_name`

- hash: 9fbe97a33a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Name of a permission bit, `?` if none.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a; ran in the verifier's out/qc1.c / out/qc2.c (same).

**Open.**  nothing

## `yc_bit_of`

- hash: a910ba9bd8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Permission bit for a token's spelling, 0 if not a permission.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a; ran in the verifier's out/qc1.c / out/qc2.c (same).

**Open.**  nothing

## `yc_bt`

- hash: ba8f4c772d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Basic type bits of t.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a; ran in the verifier's out/qc1.c / out/qc2.c (same).

**Open.**  nothing

## `yc_is_int`

- hash: 97781abfd0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a plain (non-vector, non-complex) integer, bool included.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a; ran in the verifier's out/qc1.c / out/qc2.c (same).

**Open.**  nothing

## `yc_is_flt`

- hash: 1205dd5e80
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a plain (non-vector, non-complex) float.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a; ran in the verifier's out/qc1.c / out/qc2.c (same).

**Open.**  nothing

## `yc_is_ptr`

- hash: 79fb0b385e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the base type is VT_PTR (arrays also carry VT_PTR).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a; ran in the verifier's out/qc1.c / out/qc2.c (same).

**Open.**  nothing

## `yc_is_fnptr`

- hash: bcdcf10083
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a pointer whose pointee is a function.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a; ran in the verifier's out/qc1.c / out/qc2.c (same).

**Open.**  nothing

## `yc_is_voidptr`

- hash: 61d9713849
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a pointer whose pointee is void.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a; ran in the verifier's out/qc1.c / out/qc2.c (same).

**Open.**  nothing

## `yc_int_bits`

- hash: fac93f7e73
- status: draft
- report: yasc-bits-cast-of-bitfield-reads-stale-bytes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Width in bits and signedness of an integer type (bool: 1, unsigned).

**Needs.**
1. t is an integer type (callers test yc_is_int)
2. type_size gives the true width (an enum or bit-field type reports its container)

**Checked by.**
1. callers: yc_need (line 356, 373), yc_int_fits, yc_int_range, all guarded by yc_is_int.
2. size.c: type_size; the bit-field case is the open report yasc-bits-cast-of-bitfield-reads-stale-bytes.md.

**Tried.**  Not attacked beyond reading.

**Open.**  none

## `yc_int_range`

- hash: 44acdd3be8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  The [lo,hi] range of integer type t.

**Needs.**
1. n in 1..64; no shift by >=64 (guarded by n>=64)
2. for signed, n>=2 (n-1 shift)

**Checked by.**
1. lines 117, 121 handle n>=64. 2. only bool has 1 bit and it is unsigned.

**Tried.**  Read only. Enum range check is the open report yasc-enum-cast-check-unsigned-matches-negative-enumerator.md.

**Open.**  The `perm == YC_ENUM ? dt : dt` call at line 480 is redundant, no effect.

## `yc_int_fits`

- hash: 4a56ba47a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when every value of S is representable in T.

**Needs.**
1. unsigned S into signed T needs strictly more bits
2. signed S into unsigned T never fits
3. bool counts as 1 unsigned bit

**Checked by.**
1. line 131 (bs < bt). 2. line 132 (!ut). 3. yc_int_bits line 101.

**Tried.**  Checked by hand for bool, 8/16/32/64 mixes: correct.

**Open.**  none

## `yc_mant`

- hash: 1822f32389
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Mantissa bits of a float type.

**Needs.**
1. float 24, double 53, long double per LDOUBLE_SIZE
2. no 128-bit QFLOAT on this target

**Checked by.**
1. lines 140-145. 2. NOTHING (QFLOAT would report 64; not producible on ARM).

**Tried.**  QFLOAT not reachable on armv8m.

**Open.**  VT_QFLOAT would wrongly get 64 bits.

## `yc_decayed`

- hash: de2bba42e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  The converted type of the source: array to pointer to its element, function to function pointer, storage bits cleared.

**Needs.**
1. array's ref is the element type so clearing VT_ARRAY|VT_VLA gives a pointer to the element
2. function pointer made without writing the shared Sym

**Checked by.**
1. TCC array layout (ref->type is the element). 2. line 160 mk_pointer uses sym_pointer_node.

**Tried.**  Read only.

**Open.**  Qualifiers of the array type itself (const array) are carried onto the pointer value; unchecked.

## `yc_same_unqualified`

- hash: 8fafca636e
- status: draft
- report: yasc-cast-as-accepts-array-length-change.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  True when a and b are the same type at every pointer level, qualifiers ignored.

**Needs.**
1. levels compared are real pointers, not arrays
2. unequal pointer depth is different
3. non-pointer leaf compared unqualified

**Checked by.**
1. NOTHING: yc_is_ptr is true for arrays too, so `int (*)[3]` vs `int (*)[4]` is walked as pointer levels; the leaves then compare as int, so the array length is ignored (verified: out/qb1.c, `cast<as(int (*view)[4])>` of an `int (*view)[3]` local compiles with no diagnostic; judge o0; report yasc-cast-as-accepts-array-length-change.md). 2. lines 170-171. 3. line 172.

**Tried.**  qa4.c: `int (*view)[3]` to `int (*view)[4]` from a `view` PARAMETER is refused with a qual demand: that is the parameter's read-only pointee (the identity cast `int (*view)[3]` of the same parameter gets the same demand; `cast<ptr>` says "drops 'const'"), not the length. Verifier: out/qb1.c (the same cast from a local) is accepted silently: the length change is never seen (yasc-cast-as-accepts-array-length-change.md). qc1.c/qc2.c: same.

**Open.**  nothing

## `yc_qual_change`

- hash: 1f94cdda28
- status: draft
- report: yasc-cast-qual-change-array-level-demands-qual.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Classifies the qualifier change of a pointer conversion: 0 none, 1 drops const/volatile, 2 adds const under a non-const level.

**Needs.**
1. a level counted as a pointer level is a real pointer, not an array
2. dropped qualifiers reported at the first level where they are lost
3. adding const at level 0 is always safe

**Checked by.**
1. NOTHING: yc_is_ptr (line 195) is true for VT_PTR|VT_ARRAY, so an array is a pointer level and level 1 sees const added on the element type with all_const==0.
2. line 185.
3. line 191 (lvl && ...).

**Tried.**  qa3.c: `char (*)[4]` to `const char (*view)[4]` rejected with unsafe_cast<qual(...)> demanded; control `char *` to `const char *` passes. Verifier: out/qb2.c (`// diag:`, a local `char (*view)[4]`) gives the same error: o0.

**Open.**  none

## `yasc_cast_expr`

- hash: a230b0ce34
- status: draft
- report: yasc-bits-cast-lvalue-struct-misaligned-load.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Parses `cast<perms...>(x)` / `unsafe_cast<...>(x)`, checks the permissions against the conversion the operand needs (yc_apply) and emits the conversion with its runtime checks.

**Needs.**
1. `cast`/`unsafe_cast` followed by something other than `<`, or a name in scope, is left to the caller with the token stream restored.
2. Every permission named is known and appears once; the ones that need a type get it, only one carries the type.
3. The permissions given cover exactly what the conversion needs (ptr, align, qual, addr, fn, value ones); no more (modifiers that allow nothing are refused).
4. unsafe_cast exactly for qual, const, fn and integer-to-pointer addr.
5. cast<int(T)> / enum(E): constant operands are range-checked at compile time, others at run time, with the operand's own signedness and width.
6. align(N) is a power of two, and the operand is checked at run time unless its known alignment already reaches N.
7. bits(T): same size, and the value is the operand's bytes read as T at a legal alignment.
8. The cast result has the destination type, yasc qualifiers inherited, and no stale packed_addr.

**Checked by.**
1. lines 792-799.
2. lines 805-811, 835-838, 855-856.
3. yc_need (255-386), lines 623-732.
4. lines 747-755.
5. lines 768-773, yc_value_checks 479-548 (enum const compare: known report).
6. lines 610-614, 774-780.
7. NOTHING for alignment of the lvalue-struct path (yc_bit_cast 558-562); size: line 649.
8. lines 598, 781-782.

**Tried.**
- 7: struct b8 {uchar[8]} at a packed odd offset, cast<bits(double)> and cast<bits(uint64_t)> of `*p`: faults at -O0 (out/g4.c, g5.c; report yasc-bits-cast-lvalue-struct-misaligned-load.md).
- 5: int(T) edge values 32/64 bit signed/unsigned, float to int64/u32 edges (out/c1.c): same. enum with 0x80000000u, negative and 300-valued enumerators (c2.c, c6.c): fine, except the known unsigned/negative report.
- 3/6: ptr+align on globals, _Alignas arrays (c7, e3, e4): same. c3 (and c4, c5, c8, d2, d3, e1, e2, f1, f3, f4) are refused by tcc (`error`): `cast<ptr...>` of a buffer reached through a read-only (view) parameter or a string literal drops const and needs qual (unsafe_cast); c9, d1: `align is not needed: the operand is already 8-aligned`. Both are yasc rules (condition 3), not bugs (verifier, 2026-12-11).
- verifier, 2026-12-11: c2.c `o0` is the program's fault: it prints a sixth line (`1`) for which it states no `// expect:`; its five stated lines match. d4.c `o0`: `cast<ptr(int *), align(4)>` of `g.buf` (offset 1) traps by design in the run-time align check (udf after `and #3; cmp`), the stated `0` is wrong; not a bug. g1.c `o0` is the bug of yasc-bits-cast-lvalue-struct-misaligned-load.md (ldrd/vldr at an odd address). A const-looking `p->buf` through a yasc parameter was by design (parameters are read-only).
- 7: bits of a returned struct, of a struct with bit-fields, trunc/float (g2, g3, c3): same.

**Open.**  Run-time trap paths (ubsan checks) not exercised: a trapping program cannot be judged. volatile source of bits() on the lvalue path drops volatile (not tested). unsafe_cast<fn>, addr and yc_yasc_quals warnings not tried. About 25 of 40 programs used.

## `yc_value_checks`

- hash: df2b673836
- status: draft
- report: yasc-enum-cast-check-unsigned-matches-negative-enumerator.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  For cast<int(T)> and cast<enum(E)> it rejects at compile time a constant that is not a T (or an enumerator), and otherwise emits a run-time range/enumerator trap for a non-constant operand.

**Needs.**
1. int to int: skip the check only when every source value fits T (yc_int_fits); signedness and width both considered.
2. A constant integer operand is compared by its mathematical value (signed vs unsigned source, 64-bit, bool).
3. The run-time int range handed to yasc_cast_check_int is T's true range.
4. float to int: the accepted interval is exactly the values whose truncation is in T; the bounds are exact for float and double sources, NaN fails.
5. Constant float operand read from the right union member for the source type.
6. enum: the operand's value must equal an enumerator as a mathematical value, not modulo the source width.
7. enum: constant and run-time paths agree.
8. Checks are not emitted when cast_checks_off, but constants are still checked.
9. The operand is a plain value (lvalue loaded) before the checks (caller yc_apply:770).

**Checked by.**
1. 482 (yc_int_fits, 126-133)
2. 487-492 (us masks to the width, sign-aware compare)
3. 480 / yc_int_range 111-124
4. 506-511 (lo-1 / hi+1, falls back to non-strict when lo-1 is not representable in the source type), 515, 519
5. 514
6. NOTHING (known report: enumerators are compared modulo the source width at run time and by c.i at compile time)
7. NOTHING (same report; const path 538 compares vals[i]==c.i, run-time path in ubsan.c compares modulo source width)
8. 474, 501, 518, 545 (const branches do not test `checks`)
9. yasc_cast.c:770-771

**Tried.**
- 6, 7: out/c1.c (int -1 with enumerator 0xFFFFFFFFu) accepted at run time, o0 verdict, same fault as the open report; out/d2.c line 8: const ~0ull accepted for enumerator -1 (const path, same report).
- 4: out/f1.c, d3.c, d4.c, u1-u3.c: boundary values for int, unsigned, signed char, unsigned char, long long, unsigned long long, float and double sources, constants and run time, NaN: all match. (-128.0000001 to signed char is accepted by design: it truncates to -128.)
- 2: out/d1.c: 64-bit and mixed-sign constants (0xFFFF...ull to long long, -1 to unsigned, 128u to signed char, -1ll to ull): all diagnosed; tcc stops after about 8 errors per file so later lines of the same file are not reached (use separate files).
- 3: out/i1-i4.c (run-time traps, mixed signed/unsigned 32/64/8): judge verdict missed (too few lines in total), no difference seen; out/i6.c boundary values accepted correctly.
- verification (opus): the other o0 verdicts are not bugs: d1.c stops at `-fmax-errors=8` (default) before lines 16-20; d2.c line 8 (`~0ull` accepted for enumerator -1) is the known report, line 10 is the yasc C-cast rule (`(signed char)-1`), line 12 `_Bool(1)` is not valid syntax; d3.c line 8 expects an error for `-2147483649.0f`, but that float rounds to -2147483648.0f, which fits int; d4.c and d5.c only add correct -Wall conversion warnings on the `int` initialisers (no expect-warning); u4.c's expected trap is wrong by design (-128.0000001 truncates to -128); c2.c `error` is the by-design refusal below.
- 6 with float source: refused by design ("only an integer becomes an enum", out/c2.c).

**Open.**  Lines 495-498 (compile-time error print), 536-542 never judged under a verdict other than diag output, 529 (enum with no enumerators) not reachable. Traps i1-i4 only judged "missed", so run-time trap emission rests on the t1-t3/u1-u3 "same" results. The ubsan.c helpers were not reviewed. Weak on the enum paths: only the known report was found.

## `yc_need`

- hash: 87a61d14ef
- status: draft
- report: yasc-cast-as-accepts-array-length-change.md, yasc-cast-qual-change-array-level-demands-qual.md, yasc-cast-align-member-needs-wcast-align.md, yasc-cast-bitint-uses-container-width.md, yasc-cast-as-fnptr-same-type-rejected.md, yasc-cast-packed-member-align-needs-flag.md, yasc-cast-handle-forges-owned-without-unsafe.md, yasc-cast-float16-rejected-no-such-conversion.md, yasc-cast-complex-conversion-classified-as-bits.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Classifies a yasc conversion from operand `vtop` (of type `st`) to `dt`, populating `YcNeed` with required permissions (`YC_AS`, `YC_INT`, `YC_TRUNC`, `YC_BITS`, `YC_FLOAT`, `YC_ENUM`, `YC_PTR`, `YC_ALIGN`, `YC_ADDR`, `YC_QUAL`, `YC_FN`), alignment/qualifier details, `unsafe` flag, or `bad` diagnostic.

**Needs.**
1. Pointer-to-pointer casts must compare function pointers (setting `YC_AS` when identical, `YC_FN`+`unsafe` otherwise), detect pointee changes (`YC_PTR`), check array bounds (`yc_same_unqualified`) and qualifier changes (`yc_qual_change`), and detect alignment increases via `yc_known_align` and `vtop->packed_addr` regardless of warning flags.
2. Pointer-to-integer (`YC_ADDR`) must reject `_Bool` and integers narrower than `PTR_SIZE * 8` bits; integer-to-pointer must set `YC_ADDR` or `YC_FN` with `unsafe`.
3. `_BitInt(N)` width checks (`yc_int_fits`, `yc_int_bits`, `yc_need:312`) must use `BITINT_WIDTH(t)` rather than storage container size.
4. `_Float16`/`__bf16` must be recognized by `yc_is_flt` and `yc_mant`, and `_Complex` conversions must not be forced into `YC_BITS` when sizes differ.
5. `int` handles converted to `int owned(...)` must require `unsafe` / `yc_yasc_quals` enforcement rather than silently accepting forged ownership.

**Checked by.**
1. `yasc_cast.c:272-302`, EXCEPT: line 279 leaves `n->perms == 0` for identical fnptrs (`yasc-cast-as-fnptr-same-type-rejected.md`); `yc_same_unqualified` walks arrays (`yasc-cast-as-accepts-array-length-change.md`); `yc_qual_change` walks arrays (`yasc-cast-qual-change-array-level-demands-qual.md`); `yc_known_align` misses array notes without `-Wcast-align` (`yasc-cast-align-member-needs-wcast-align.md`); `vtop->packed_addr` is not set without `-Waddress-of-packed-member` (`yasc-cast-packed-member-align-needs-flag.md`).
2. `yasc_cast.c:304-328`, EXCEPT line 312 checks `type_size` bytes rather than `_BitInt` width (`yasc-cast-bitint-uses-container-width.md`).
3. NOTHING: `yc_int_bits` (`yasc_cast.c:98-108`) uses `type_size * 8` (`yasc-cast-bitint-uses-container-width.md`).
4. NOTHING: `yc_is_flt` (`yasc_cast.c:76-79`) uses `is_float` omitting `VT_HALF`/`VT_BF16` (`yasc-cast-float16-rejected-no-such-conversion.md`); `yc_need:331` classifies all differing `VT_COMPLEX` casts as `YC_BITS` (`yasc-cast-complex-conversion-classified-as-bits.md`).
5. NOTHING: `yc_apply:759` and `yc_yasc_quals:458` skip handles (`yasc-cast-handle-forges-owned-without-unsafe.md`).

**Tried.**  `out/t_yasc_cast_cov.c` (`57 of 79` lines, `same`), `out/t_yasc_cast_cov2.c` (`38 of 79` lines, `same`), `out/t_yasc_cast_bad.c` (`o0`), and individual bug reproducers (`t_yasc_cast_bitint_diag.c`, `t_yasc_cast_fn_as.c`, `t_yasc_cast_packed_align.c`, `t_yasc_cast_handle_rval.c`, `t_yasc_cast_float16.c`, `t_yasc_cast_complex.c`, `t_yasc_cast_complex2.c`).

**Open.**  `__bf16` and `VT_VECTOR` casts were not runtime-tested under `yc_need`.
