# source/frontend/gen/type/cast.c

## `gen_cast`

- hash: bff9e5e0d7
- status: draft
- report: complex-to-bool-cast-tests-real-part-only.md, complex-const-cast-to-integer-type-wrong.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites+reports

**Says.**  Converts the value on top of the vstack to `type`: folds constants, emits CVT_ITOF/FTOI/FTOF, extension/truncation
shifts and complex component-wise conversions, then retags the vtop.

**Needs.**
1. A narrow/wide integer conversion yields the value mod 2^n with the destination's signedness (extension of char/short,
   high word of 64-bit, truncation of 64-bit).
2. A pointer widened to 64 bits is zero-extended.
3. Float to integer converts in range exactly, truncating toward zero; float to narrow int goes through int then narrows.
4. Anything to _Bool is `!= 0` (floats: NaN true, 0.5 true; 64-bit: high word counts; complex: either part).
5. Constant folding gives the same value as the runtime path (int to float rounds once, signedness of the source honoured).
6. Constant complex casts convert both parts into the destination's class (float, int, _Bool, int-complex) and set the field the consumer reads.
7. Runtime complex casts are component-wise (complex to complex, to real, from real).
8. The 64-bit source of a narrowing keeps its own vreg for other users.
9. Volatile access survives the retag.

**Checked by.**
1. cast.c 1117-1125 (SHL/SAR/SHR), 908 and 1108 (same-size / widening rely on the invariant that a char/short register is already extended).
2. NOTHING (line 961 uses `sbt & VT_UNSIGNED`, absent for VT_PTR).
3. cast.c 886-897 (FTOI to int then `goto again`).
4. cast.c 836 (gen_test_zero) for real values; complex: NOTHING (250-255 tests the real element only); complex const to _Bool: NOTHING.
5. cast.c 739-760, 802-818.
6. NOTHING (641-727 sets c.f/c.d/c.ld only; cplx_const_set packs doubles).
7. cast.c 250-297 for conversion; 388 selects it.
8. cast.c 985-1003 (fresh low32 temp, prevent_coalescing).
9. cast.c 1132.

**Tried.**
2. out/a1.c: `(unsigned long long)p`, `(long long)p` with p = 0x80000000, 0x90000000: tcc sign-extends, hosts do not. Reported.
4. out/c1.c (runtime complex to _Bool and `z ? :`), c2/c3/c4.c (constants): wrong. Reported. Real floats, long long, int 256, NaN, 0.5, pointer to _Bool: all same (a1.c).
6. out/c2.c, c3.c, c4.c: wrong, reported.
3, 5. out/a1.c, b1.c: float/double/long double to uchar/schar/ushort/short/uint/ull/ll in range, int/ll/ull/bitfield to float/double/long double: same.
1, 8. out/b1.c: char, short, bitfield, ll chains and narrowings: same. (b1 differs only in long double precision of the host, not a bug.)

**Open.**  Not reviewed: x86_64 paths (lines 1014-1070, 1072-1106), gen_cast_vector and vector casts, the transparent-union and error-union/slice
entry (306-338), the complex float to complex float constant and runtime copies (396-474) beyond one runtime program, the int complex to
int complex constant branches (571-624), long double on a target where long double is wider than double, the `ALLOW_SUBTYPE_ACCESS`
non-IR branch (925-953). The judge reports "o0" for all three bugs, since tcc -O0 itself is wrong: they were checked against the hosts only.

## `gen_cvt_itof1`

- hash: a0727421ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Generic itof for unsigned long long; on this target (ARM) it is #defined to gen_cvt_itof and the body is not compiled.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `gen_bitint_reduce`

- hash: 795c877dcc
- status: draft
- report: bitint-container-width-result-not-truncated.md, bitint-reduce-result-loses-bit-precise-type.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reduces a non-lvalue _BitInt(N<container) value by masking to N bits and for signed folding via ^sign - sign in the container's unsigned type.

**Needs.**  1. type is a bit-precise int narrower than its container, value not an lvalue
2. result carries the _BitInt type so later ops wrap again
3. constants folded with bitint_value
4. mask/sign pushed in the container's unsigned type

**Checked by.**  1. line 77-80 return early.
2. NOTHING here: result stays the container unsigned type (known: bitint-reduce-result-loses-bit-precise-type.md, bitint-container-width-result-not-truncated.md).
3. line 81-84.
4. line 87, 92, 94.

**Tried.**  Programs bi1/bi2/bi3 (casts from int, char, short, long long, bit-fields, _BitInt lvalues to _BitInt 5..63) agree with hosts; lines 80, 83-84 never ran (constant path), not looked at further.

**Open.**  nothing

## `bitint_values_fit`

- hash: 20bba55d4c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether every value of src is already a value of the _BitInt dst.

**Needs.**  1. m>n gives 0
2. same signedness and m<=n gives 1
3. unsigned src into signed dst fits only if m<n; signed into unsigned never

**Checked by.**  1. line 107.
2. line 109.
3. line 111.

**Tried.**  none

**Open.**  nothing

## `gen_bitint_convert`

- hash: 3e3a8943af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Ends a conversion into a _BitInt: loads an lvalue source that might not fit, then reduces.

**Needs.**  1. src describes the value really held
2. an lvalue not fitting is loaded before the reduce skips lvalues
3. DATA_ONLY mode does no code

**Checked by.**  1. callers in gen_cast (not read further).
2. line 128-129.
3. line 128.

**Tried.**  bi1-3 same; lines 109-111 of bitint_values_fit never ran in 4 programs (fitting lvalue sources apparently never reach it); that branch is untested.

**Open.**  nothing

## `force_charshort_cast`

- hash: 7e73c52939
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resolves a delayed char/short cast by casting from int or long long to the narrow type.

**Needs.**  1. the MUSTCAST bits say the true source width
2. bool goes through unsigned byte
3. type restored to dbt

**Checked by.**  1. line 140-141.
2. line 145.
3. line 146.

**Tried.**  bi1 and bi2 ran all 9 lines, same.

**Open.**  nothing

## `gen_cast_s`

- hash: e169902edd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Casts vtop to the basic type t.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `gen_cast_vector`

- hash: 9d3a734b90
- status: draft
- report: vector-cast-of-register-scalar-relabels-vreg-as-memory.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reinterpret-casts between a vector and a scalar or vector of the same size.

**Needs.**  1. sizes equal
2. vec source is in memory
3. a scalar lvalue relabelled as vector has a memory image
4. temp slot used otherwise

**Checked by.**  1. line 171.
2. NOTHING checked; vec values are memory lvalues by construction.
3. NOTHING: line 196 tests only VT_LVAL.
4. line 202-221.

**Tried.**  3: out/vec_g.c, vec_h.c, vec_ret.c: a vreg-held long long (parameter or computed local) cast to a vector reads the wrong half: NEW, see vector-cast-of-register-scalar-relabels-vreg-as-memory.md.

**Open.**  nothing

## `complex_cast_result_slot`

- hash: ab14574ad3
- status: draft
- report: complex-int-with-floating-operand-not-converted.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates a frame slot for a runtime complex conversion result.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  cplx_g.c ran it (same). cplx_dtof.c and vc1.c k8 (`o0`, imaginary part lost) are not this cast: `b*1i` multiplies a double by a `_Complex int` (GNU `1i`), known bug complex-int-with-floating-operand-not-converted.md; `__imag__ (a + b*1i)` without any cast is already 0, while the same cast of `__real__ c = a; __imag__ c = b;` or of `a + b*1.0i` agrees with the hosts at -O0/-O1 (verification, 2026-12-09).

**Open.**  nothing

## `complex_element_size`

- hash: 32b9a96e44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Element size of a complex of base type bt.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `half_const_as_float`

- hash: 154bbfe830
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Constant of source type sbt as the float a half conversion goes through.

**Needs.**  1. every source bt handled with its signedness
2. int64 via float rounds once

**Checked by.**  1. lines 393-406 cover float, bf16, double, ldouble, llong, 32-bit.
2. line 403 casts the 64-bit directly to float (single rounding).

**Tried.**  h1.c: int/unsigned/llong/ullong/double to _Float16 constants and runtime agree; lines 397-403 (bf16/double/long double/llong) only run at runtime paths, not as constants.

**Open.**  nothing

## `gen_cvt_half_runtime`

- hash: 35f7c7d2f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits helper calls for a conversion to or from _Float16.

**Needs.**  1. int source goes through float
2. double through __truncdfhf2
3. from half: float then the rest

**Checked by.**  1. line 426.
2. line 422-423.
3. lines 433-434.

**Tried.**  h1.c runtime conversions agree with hosts (13 of 13 lines).

**Open.**  nothing

## `bf16_const_bits`

- hash: 0740368ffa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Constant as its bf16 image, via double for ints.

**Needs.**  1. int32/uint32 exact in double, single rounding
2. 64-bit via double rounds twice only in double step

**Checked by.**  1. line 462-464.
2. line 461 (double rounding int64->double->bf16 as gcc does; unchecked against gcc beyond b1.c).

**Tried.**  b1.c same (10 of 13 lines; float/double/ldouble const paths not run).

**Open.**  nothing

## `gen_cvt_bf16_runtime`

- hash: 5dea919932
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits helper calls for a conversion to or from __bf16.

**Needs.**  1. int goes via double
2. float via __truncsfbf2

**Checked by.**  1. line 484.
2. line 479.

**Tried.**  b1.c agrees (12 of 13; float source line 479 not run; bf16->int not testable: host UBSan aborts on __bf16).

**Open.**  nothing

## `gen_cast_complex_runtime`

- hash: 00ea953794
- status: draft
- report: complex-to-bool-cast-tests-real-part-only.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Lowers a non-constant cast involving a complex value element by element: real->complex stores the converted value and 0 into a fresh frame slot; complex->real casts the real element in place; complex->complex converts each element into a fresh slot; returns it as a VT_LOCAL|VT_LVAL vstack entry.

**Needs.**
1. The source of complex->X is addressable, and a complex rvalue is spilled before its elements are read.
2. The imaginary element is at src_elem_size and is read at the source element type (incr_offset on an lvalue).
3. The result slot is never reused or overwritten while the result is on the vstack (own frame slot, aligned).
4. Each half is stored at its own offset (vr -1) with the destination element type, including int widths, unsigned and float/int mixes.
5. real->complex stores imag = 0 and converts the source only once (side effects, vreg/bit-field/volatile sources).
6. complex->bool/_Bool tests both elements.
7. complex->real is the cast of the real element only.
8. A frame slot taken per cast does not break loops (a slot per cast site, not per iteration).
9. A source temp slot (spill, line 316) is not reused under the result.

**Checked by.**
1. 313: spills when not LVAL; 316-327 ran in v4.c (`(float)(c ? f : g)` on `_Complex float`, a register value): same.
2. 355: incr_offset(src_elem_size) with the element type.
3. 234: tcc_ir_frame_alloc, never handed out again.
4. 363, 374: offset per part, dst_elem_type.
5. 269-283, 293-299: one vpushv of source, one gen_cast.
6. NOTHING (the report names it: complex-to-bool-cast-tests-real-part-only.md).
7. 333-334: strips VT_COMPLEX, gen_cast.
8. 234: alloc in a frame is per compile site; loops ran in g2.c, h2.c.
9. 316 get_temp_local_var gives source_vr and 321 keeps it on the pushed slot, so the slot stays busy while it is on the vstack; ran in v4.c (complex->real only, same at every level).

**Tried.**
- 6: only the known report; not repeated.
- 1/9: calls, comma, assignment, unary -/~, statement expression, va_arg, struct member of call, short/int/llong complex: all lvalues, 316-327 never ran (a1,e1,f2,h1).
- 3/4: int/llong/short/uchar/float/double complex in all pairs, nested casts, args of calls holding two casts (a1,a4,g2,h1).
- 5: bit-field, volatile, side-effect (i++, call), register, 64-bit sources (g1).
- 8: loops with casts (g2,h2).
- Casts inside ?: give wrong code / a runtime fault at -O0 (a2, b1, c1-c3, d1-d3; d1 has no cast at all): a complex `?:` result carried as one scalar, cond-complex-double-loses-imaginary-part.md (its Second way is the `_Complex int` fault); not this function.
- 1/9 (opus): call results of `_Complex float`/`_Complex int`, `__builtin_complex`, `__builtin_conjf` are lvalues too (v1, v3: same, 316-327 not run). Only a `_Complex float` `?:` result reaches 316: v4.c (real part only) is same with 316-327 run; v2.c (whole value) is a hit at -O1 and up, the `?:` merge copies one register of the pair with no cast at all (complex-select-stores-dropped.md: the same `mov r2, r0` / `strd r2, r3` code).

**Open.**  316-327 reached only by complex->real (v4); complex->complex from a non-lvalue is masked by the `?:` bugs. Long double complex not tried (8 bytes on ARM). x86 not looked at. Only the soft ABI; the only -O1+ difference (v2) is the known `?:` merge bug.
