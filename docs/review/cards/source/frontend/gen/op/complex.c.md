# source/frontend/gen/op/complex.c

## `gen_complex_float_mul`

- hash: a85fa99707
- status: draft
- report: complex-mul-result-overwrites-operand.md, complex-int-with-floating-operand-not-converted.md, complex-mul-result-slot-not-held.md, complex-mul-pending-compare-scalar.md, complex-select-value-used-as-address.md, complex-mul-result-temp-not-held-across-widening.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Rewrites `lhs * rhs` (at least one floating `_Complex`) into scalar multiplies and adds on the parts, leaving a complex lvalue in a temp local.

**Needs.**
1. The result slot is not an operand's slot while the operand is still read.
2. The result slot stays reserved while the result is live.
3. A complex operand that is not a constant is addressable memory.
4. An operand can be pushed and read twice (no pending compare or jump).
5. A complex operand has the floating element type `bt`.
6. Both complex operands have the same element size.
7. A constant complex operand's parts are decoded by its element type.
8. A volatile operand is read once.
9. A reverse-storage-order operand is swapped correctly.

**Checked by.**
1. NOTHING (complex-mul-result-overwrites-operand.md)
2. NOTHING (line 1327; complex-mul-result-slot-not-held.md)
3. NOTHING (line 1246; complex-select-value-used-as-address.md, and complex-div-result-used-as-address.md for `/`)
4. Left operand: `vstack.c: vsetc` (vcheck_cmp when the right one is pushed). Right operand: NOTHING (complex-mul-pending-compare-scalar.md)
5. NOTHING (complex-int-with-floating-operand-not-converted.md)
6. `op.c: gen_op_impl` widening branch, only when both base types are floating
7. lines 1228-1243, only if the constant's type is `bt` (see 5)
8. NOTHING
9. NOTHING

**Tried.**
- 8: IR of `r = z * vs` (`volatile double vs`, `out/vol.c`) loads `vs` twice. Real by the IR, but the judge cannot see it, so no report.
- 9: `out/sso.c` (big-endian `_Complex float` member times float): same.
- 3, other sources: call results, assignment value, cast of a cast (`out/asg.c`): same. Attacked, not guarded. `out/rval.c` is o0 (verifier): its call-result lines are right, `g`'s `(c?a:b)*(t=a)` faults, complex-select-value-used-as-address.md.
- o0 programs by report: cmp.c complex-mul-pending-compare-scalar.md; two.c, twoadd.c complex-mul-result-slot-not-held.md; cond.c, condadd.c, rval.c complex-select-value-used-as-address.md; intadd.c, intc.c complex-int-with-floating-operand-not-converted.md. cmpadd.c missed, vol.c rejected (clang link).
- 2, as call arguments: `u(a*b, b*b)` (`out/argm.c`): same. Attacked, not guarded.

**Open.**  Volatile complex operands (each part is read twice in complex x complex) were not dumped. x87 long double constants (1234-1239) are not reachable on ARM. At -O1 (verifier) cmp.c, two.c, twoadd.c, cond.c are wrong too.

## `gen_complex_int_arith`

- hash: f21d600748
- status: draft
- report: complex-int-arith-result-takes-unsigned-from-either-operand.md, complex-int-arith-narrow-const-part-zero-extended.md, complex-mul-result-overwrites-operand.md, complex-narrow-int-arith-wrong.md, complex-llong-const-cast-temp-slot-not-held.md, complex-int-conditional-result-used-as-address.md, cond-complex-double-loses-imaginary-part.md, complex-int-arith-pending-compare-corrupted.md, complex-long-int-arith-drops-long.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Replaces the two operands on the vstack (at least one complex integer) with a complex integer temporary holding `lhs op rhs`, computed part by part.

**Needs.**
1. The result element type is the usual arithmetic conversion of the operands' element types (width and signedness).
2. A constant complex part is extracted with the value it has in its own element type.
3. A constant complex operand fits the 64-bit CValue (no `_Complex long long` constant reaches 400-413).
4. A non-constant complex operand is an addressable lvalue, imaginary part at +own width.
5. The result slot overlaps no operand part that is still to be read.
6. A real operand has imaginary part 0 and its value survives repeated pushes, also if it is a pending compare or jump.
7. Operand temporaries are not reused while they are still read.

**Checked by.**
1. NOTHING for signedness (360 is wrong); 354-357 for width.
2. NOTHING (409-410 zero-extends).
3. cast.c: gen_cast materialises such constants in a temporary (per complex-llong-const-cast-temp-slot-not-held.md; not re-read).
4. NOTHING in the function (419-423 assume it); cond.c does not guarantee it.
5. NOTHING (381 allocates after the operands were popped).
6. 387-398; for pending compares NOTHING seen here.
7. NOTHING (operands are off the vstack from 376-377).

**Tried.**
1. `z + unsigned char`, `unsigned :3`, `unsigned short`: wrong (out/a.c, out/l.c).
2. constant `short`/`signed char` complex: wrong (out/c.c).
4. call results (out/h.c) and an assignment value (out/g.c): same; out/d.c is o0, not same (verifier): its call-result lines 1-4 and 9-10 are right, the wrong ones are the `?:` operands (lines 5, 6, 8), the bug below; `?:` operand: wrong, also without arithmetic (out/i2.c, complex-int-conditional-result-used-as-address.md).
5. Open report; out/j.c matches it through an unheld constant slot (complex-llong-const-cast-temp-slot-not-held.md; inferred from the numbers, not from IR).
6. `a>b`, `a&&b`, `a||b`, `!a` as real operand (out/b.c): same.
7. sums of narrow casts (out/k4.c, out/k2.c): hit only at -O1+, which is the open load-cse-slot-write-keeps-indexed-loads.md, not this function (verifier: right at -O1 with TCC_DISABLE_PASS=ssa:load_cse,ssa:guard_collapse; ssa:load_cse alone is not enough, guard_collapse calls load_cse).

**Open.**  `/` with run-time operands was only in out/a.c (constant divisor); out/m.c was unclean (hosts disagree on complex integer division). Volatile and packed operands not tried. `_Complex long` result loses VT_LONG (not tried). out/k.c passed a `_Complex short` parameter, which is the open complex-narrow-int-argument-size-differs-caller-callee.md (o0), so its output says nothing here.

## `gen_complex_negate_parts`

- hash: 079d9a54d4
- status: draft
- report: complex-llong-const-cast-temp-slot-not-held.md, creal-cimag-conj-builtin-argument-not-converted.md
- by: Sonnet 5.5 (Claude Code), verified by claude-sonnet-5-5, 2026-12-16
- kind: fact

**Says.**  Replaces the complex value on vtop by its conjugate (`neg_real` 0) or negation (`neg_real` 1): a new constant, or a temp local holding both parts.

**Needs.**
1. The operand is converted to the type the operator or builtin works on.
2. `neg_real` 1 only for floating complex (908-912 is the int path).
3. The element size and type match the base type (char, short, int, long, llong, float, double, long double).
4. A constant int operand's `c.i` packs real and imaginary at the element width, and fits in 64 bits.
5. A floating constant is read and written in the layout of its type; signs of zero are kept.
6. A non-constant, non-lvalue operand is stored whole before it is split.
7. An lvalue of each kind (local, vreg local, param, global, pointer, spilled pointer, captured) can be retyped to its element and offset by one element.
8. The second-part access of a packed (underaligned) object stays marked underaligned.
9. The result slot is distinct from the operand's, or both are seen as one object.
10. The result slot stays held while the result is on the vstack and until it is consumed.
11. Int negation of a narrow or unsigned part is stored truncated to the element type.

**Checked by.**
1. NOTHING for `__builtin_conj*` (primary.c:1109; known report). `~` and `-` take the operand as is (unary.c).
2. unary.c:1400 (`is_float && VT_COMPLEX`).
3. complex.c:703-706, 755-762.
4. complex.c:714-721 for widths up to 32 bits. For llong, `imag_part = 0` (717) relies on a VT_CONST llong complex having no imaginary part: NOTHING.
5. complex.c:724-745, `cplx_const_get`/`cplx_const_set`.
6. complex.c:766-887.
7. complex.c:896-904, 933-942; `incr_offset`.
8. NOTHING seen in `incr_offset` (load.c:249).
9. NOTHING: `get_temp_local_var` at 750 sees an operand only if it carries a temp vreg.
10. `get_temp_local_var` scanning the vstack (load.c), result pushed with `res_vr` (967).
11. `vstore` to `elem_type` (928, 960).

**Tried.**
- 4: `~(long long _Complex)(-3+4i)` gives the new hit (9). `~(long long _Complex)5` was same. Whether a llong complex constant with a nonzero imaginary part can reach 717 as VT_CONST was not settled.
- 8: packed `_Complex double`/`float`/`long long`/`int`/`short` through a pointer, and a packed global: same (`out/lv2.c`).
- 6: results of functions returning each complex type, assignment values, statement expressions, comma, casts, va_arg: no difference from this function, but lines 769-887 never ran.
- 7: locals, params, globals, pointers, array items, `*b++`, captured variables of a nested function: same (`out/lv2.c`, `out/nest.c`).

**Open.**
- Lines no `same` program ran: 720, 769-779, 784-800, 805-821, 824-832, 837-847, 852-862, 869-877, 882-887, 910-912: 6 is untested. 774-864 look dead (`is_const` at 772 repeats the test at 710, which returns). 908-912 are dead for the current callers.
- The x87 `long double` paths (x86_64) were not run.
- Met, known reports: conj builtin argument, static `_Complex long long` initializer, complex conversion through a pointer, a complex product written over its negated first operand (`out/mm.c`, `out/rv.c` print `-4 -13.75`: complex-mul-result-overwrites-operand.md), `1.0 - 0.0i` losing -0 (`out/rv.c`: complex-real-operand-add-loses-negative-zero-imag.md).
- `out/sa.c` (`_Complex unsigned char` as 7th argument reads `0 0`, no negation involved): complex-narrow-int-argument-size-differs-caller-callee.md (the `_Complex short` before it; right without that parameter). `out/lv.c` shows the same, the static `_Complex long long` and the through-pointer conversion (`-3 -3`, also `out/bz.c`).

## `gen_complex_float_arith`

- hash: d1c26fd682
- status: draft
- report: complex-real-operand-add-loses-negative-zero-imag.md, complex-const-integer-operand-double-rounds-to-float.md, complex-add-result-drops-long-double-type.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Replaces the two top operands of a floating complex `+`/`-` with the component-wise result (a folded constant, or a temp local lvalue).

**Needs.**
1. `bt` is the element type of the usual arithmetic conversions, and the result type is the common type.
2. A constant operand is converted to `bt` as C converts it.
3. A real operand contributes no arithmetic to the imaginary part (signed zero).
4. A non-constant complex operand is an lvalue, so `incr_offset` can reach its imaginary part.
5. A runtime complex operand's elements already have type `bt`.
6. The result slot does not overwrite an operand part that is still to be read.
7. A pending compare or jump operand survives the vpop and re-push (lines 1051-1082).
8. A volatile, bit-field, member or reverse-storage-order operand is read correctly.

**Checked by.**
1. op.c: gen_op_impl converts operands of different sizes; line 991 handles complex int. NOTHING for the long double flag (report).
2. complex_const_components; NOTHING for single rounding of integers (report).
3. NOTHING (report).
4. NOTHING here (open reports: select, post-increment, division result).
5. op.c: gen_op_impl for float elements; NOTHING for complex int (open report complex-int-with-floating-operand-not-converted).
6. NOTHING: operands are popped before line 1058. By reading, a reused slot writes the real part below any unread imaginary part.
7. NOTHING.
8. NOTHING.

**Tried.**
- 4: call results, assignment value, comma, cast, __builtin_complex, unary - and ~, `+=` value, statement expression (out/rv.c): same.
- 6: nested expressions, struct-return members, array element updated from itself (out/mem.c, out/rv.c): same.
- 7: `z + (a<b)`, `z - (a&&b)`, `z + !a`, `z + (a||b)` (out/cmp.c): same.
- 8: volatile operand and members through a pointer (out/mem.c): same. Bit-field and reverse storage order not run.
- 2: unsigned, long long, signed char, _Bool, complex int constants (out/mix.c): same.

**Open.**  x87 long double path (lines 1032-1036) not run. Reverse-storage-order complex members not tested. `*` and `/` not checked for the long double flag.

## `complex_const_components`

- hash: e0a5810aff
- status: draft
- report: complex-const-integer-operand-double-rounds-to-float.md, complex-narrow-const-parts-zero-extended-in-compare.md, complex-int-arith-narrow-const-part-zero-extended.md, complex-int-with-floating-operand-not-converted.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Splits a constant operand of complex arithmetic into real/imag parts of element type `bt` (scalar: imag 0; complex int: unpack c.i; complex float: cplx_const_get).

**Needs.**
1. A non-complex const has imag 0, and its value is read by its own base type (int/unsigned/float/double/ldouble).
2. An unsigned 32/64-bit integer const is read zero-extended, a signed one sign-extended.
3. A complex-int const is unpacked at the element width, signed parts sign-extended from that width.
4. Integer to element type conversion rounds once.
5. Complex float/double const is read with the layout it was packed with.
6. The caller passes only operands of the kinds the unpack matches (an int-complex operand of `*` `/` is handled as int-complex).

**Checked by.**
1. 554-564 (is_complex false -> no imag).
2. 557, 572-587.
3. 568-587 (shift = btype_size*8).
4. NOTHING (CCC_CVT_I goes through double: known report).
5. 590 cplx_const_get.
6. NOTHING (caller).

**Tried.**
- 4: z + 4000000000u, z - 0x123456789abcdefLL, 18446744073709551615ULL, uchar/schar/_Bool consts (out/a1.c): same except known double rounding.
- 3: narrow complex consts not reached by a1 (568-575, 579-586 not run in a1); a2 g4-g8 (int complex consts +,*, float and double): `+` correct.
- 6: out/a2.c g6, out/b1.c, out/b2.c: `double _Complex * (2+3i)` and `* 3i`, `/ (-2+3i)`, `z*w` give wrong values at every level: second way of complex-int-with-floating-operand-not-converted.md (complex-float-times-complex-int-wrong.md; the fault is gen_complex_float_mul and the op.c conversion, not this function).
- 5: float/double complex consts with float/double bt (a2 g1-g3): same.

**Open.**  x87 long double paths (LDOUBLE_SIZE 8 on ARM, so 560-561 and 600-601 not run); `_Complex long long` (shift 64, imag always 0) not tried; the multiply/divide code after the call was not read.

## `gen_complex_int_cmp`

- hash: b31aedc3c6
- status: draft
- report: complex-eq-real-operand-no-imag.md, complex-narrow-const-parts-zero-extended-in-compare.md, complex-narrow-int-argument-size-differs-caller-callee.md, complex-llong-const-cast-temp-slot-not-held.md, complex-int-cmp-ternary-operand.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Rewrites complex integer ==/!= as (real==real) &&/|| (imag==imag) on the vstack and leaves one int.

**Needs.**
1. Each operand is either a constant whose parts can be recovered, or an lvalue in memory with parts at 0 and elem.
2. Constant parts are extended per the element's signedness/width.
3. 8-byte elements: constant parts representable.
4. A real operand is given imag 0 (caller op.c ~993).
5. Operand with side effects/address is evaluated once.
6. Mixed element sizes use each side's own elem for the imag offset.

**Checked by.**
1. NOTHING (lines 87, 125-140 assume memory; non-lvalue operands and narrow by-value params break)
2. NOTHING (lines 59-67 mask only: known report)
3. NOTHING (line 57-60 shift>=64 gives imag 0)
4. op.c:993-1004 masks real constants only; non-const real operand known report
5. line 87/99 vdup of an lvalue whose address is already computed (a3.c t1/t2 passed)
6. lines 43-44, 127, 140 use l_elem and r_elem separately

**Tried.**
- a1.c: calls returning _Complex int, params, ternary operand: ternary wrong (new report complex-int-cmp-ternary-operand.md; IR shows the selected value + 4 dereferenced).
- a2.c, b2.c: long long constants wrong; int vs long long vars ok. Verified 12-11: `5LL+7LL*1i` is already wrong before the compare (`_Complex long long y = 5LL+7LL*1i;` prints garbage, both operand casts share one temp slot): docs/bugs complex-llong-const-cast-temp-slot-not-held.md, not this function. a2 t4 and b2 t2 are the narrow-argument ABI bug below.
- a3.c: *g(p)==*g(q), *p++ != *q++, real int operand, unsigned const: ok at -O0 except t5 (short params, the ABI bug below).
- b1.c, c1.c: narrow by-value params wrong, via pointers right. Verified 12-11: a narrow complex as the only parameter, compared with a local, is right at -O0/-O1; the second parameter is read one register off: docs/bugs complex-narrow-int-argument-size-differs-caller-callee.md, not this function.

**Open.**  Only -O0 verdicts seen (all o0); root causes unverified by reading; levels above -O0 not compared.

## `gen_complex_float_cmp`

- hash: d9fbc3752d
- status: draft
- report: complex-eq-real-operand-no-imag.md, complex-int-cmp-ternary-operand.md, complex-select-value-used-as-address.md, complex-narrow-const-parts-zero-extended-in-compare.md, complex-cmp-int-const-operand-imag-dropped.md, complex-int-with-floating-operand-not-converted.md, complex-ll-times-imag-unit-garbage.md, complex-float-cmp-int-complex-const-operand-misread.md, complex-llong-const-op-const-lowered-as-scalar.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Rewrites complex floating `==`/`!=` into component-wise scalar compares of the real and imaginary parts, joined by `&` (==) or `|` (!=).

**Needs.**
1. Both operands are complex of the right element type; a real or integer operand is first made a (value, imag) pair.
2. A constant operand yields the correct real and imaginary constants (float packed in c.i, double/ld in c, integer: both parts).
3. A non-constant operand is an lvalue in memory so that the `+elem_size` offset reaches the imaginary part; call results/ternaries must be spilled first.
4. Each operand's own element size is used for the imaginary offset (mixed float/double/ll).
5. Scalar gen_op compares promote mixed element types correctly; NaN gives false for ==, true for !=.
6. The first compare's result does not stay a pending flag that the second compare clobbers; the stack ends with one int.
7. Operand side effects/addresses are evaluated once.

**Checked by.**
1. op.c:1047 sets VT_COMPLEX on a real operand only (no imag materialised): NOTHING (known report complex-eq-real-operand-no-imag).
2. complex.c:186-191, 219-223: NOTHING for integer-complex constants: the packed c.i is converted as one value for the real part and the imaginary part is 0 (new bug complex-cmp-int-const-operand-imag-dropped); float/double constants 199-202, 213-214: tried, same.
3. NOTHING; a call result is an lvalue (sret slot) and compares right (verified with `mk` built from `1.0i`); ternary/select operands are known reports (complex-int-cmp-ternary-operand, complex-select-value-used-as-address).
4. complex.c:169-170, 298, 311.
5. complex.c:283, 315 (gen_op); NaN tried.
6. complex.c:285-286 (vswap), 318.
7. NOTHING beyond vdup/vpushv copying the lvalue; tried.

**Tried.**
- a1.c: float/double/mixed variable and constant (either side) compares, NaN in each part, const-vs-const: same (a1 only missed int-const lines 189-190, 221-222).
- a2.c: `*nxt(p)==*nxt(q)`, array elements, loops, && / || / nested compares: same; its O0 differences: t8 is `mk`'s `i*1i` (complex-int-with-floating-operand-not-converted), t10/t11 the `(5LL<<35)*1i` constant (complex-ll-times-imag-unit-garbage).
- a3.c/b1.c: int-complex const vs float/double: wrong (complex-cmp-int-const-operand-imag-dropped). b4.c and a3 e7: their constants (`3LL+4LL*1i`, `(5LL<<35)*1i`) are `_Complex long long` and already garbage (complex-ll-times-imag-unit-garbage).
- c1/b2: function-call results: wrong only because `mk` builds `r+i*1i` (double * _Complex int, complex-int-with-floating-operand-not-converted); with `1.0i` right (opus check). The call-result report is a duplicate of that.
- c2/f1/g1/g2/b3: ll complex vs float/double complex: the o0/hit differences come from `7+(5LL<<35)*1i` (constant op constant with a `_Complex long long` result, garbage at every level; complex-ll-times-imag-unit-garbage). h1.c builds L by parts: same.
- d*, e*, f2, h1: ll vs float/double variable compares: same.

**Open.**  Not examined: long double complex (LDOUBLE_SIZE==16 branch is x86 only), hard-float ABI, g2's -O1 second-call difference attributed to the garbage L by inference (h1 is same), narrow-int constants (known report). About 28 programs used.

## `gen_complex_from_parts`

- hash: 819d4ae4b4
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Packs `vtop[-1]` (real) and `vtop` (imag) into a `_Complex` `VT_CONST` when both are non-symbolic constants, else stores them into a fresh temporary local and pushes it.

**Needs.**
1. Both operands have the same real floating type (`float`, `double`, or `long double`, no `VT_COMPLEX`).
2. `CValue` packing matches target `LDOUBLE_SIZE` (`8` on ARM: `VT_DOUBLE | VT_LONG` stored in `.d` / `cv.cplx[]`).
3. On the non-constant path, `res_loc` does not alias `vtop[-1]` or `vtop`, and `vstore` pops nothing extra when storing `k = 1` then `k = 0`.
4. Result type preserves `VT_LONG` (`long double _Complex`) and drops qualifiers.

**Checked by.**
1. `source/frontend/gen/expr/primary.c`:1085-1090 checks `!is_float`, `VT_COMPLEX`, and `(t1 & (VT_BTYPE | VT_LONG)) != (t2 & (VT_BTYPE | VT_LONG))`.
2. `complex.c`:651-669 handles `VT_FLOAT`, `TYPE_IS_X87_LDOUBLE`, and 8-byte `double`/`long double`.
3. `complex.c`:675 allocates via `get_temp_local_var` while both operands are on `vstack`, then stores `k = 1` then `k = 0`.
4. `complex.c`:642-645 masks `elem.t &= VT_BTYPE | VT_LONG` and sets `VT_COMPLEX`.

**Tried.**  `out/cplx_parts_cov.c` (`same`, 38 of 38 lines ran) and `out/cplx_neg_int_edge2.c` (`same`, 36 of 38 lines ran): constant and runtime `float`/`double`/`long double` parts with `-0.0`, call returns, and packed/volatile consumers match hosts.

**Open.**  Nothing.

## `gen_complex_conjugate`

- hash: 8295dbcca8
- status: draft
- report: complex-select-stores-dropped.md, cond-complex-double-loses-imaginary-part.md, complex-llong-const-cast-temp-slot-not-held.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Delegates complex conjugation (`~z`, `__builtin_conj*`) to `gen_complex_negate_parts(0)` to negate the imaginary part while keeping the real part.

**Needs.**
1. `vtop` has `VT_COMPLEX` set.
2. In `gen_complex_negate_parts(0)`, non-lvalue non-const operands (calls, `?:` results) are valid whole-object sources for `vstore` and keep `is_complex` across SSA phis; `res_loc` and `mat_loc` do not clobber unread data.
3. For constant integer complex, `shift = elem_size * 8` does not shift by 64 (`VT_LLONG`).

**Checked by.**
1. `unary.c`:1421 and `primary.c`:318, 1102 check `vtop->type.t & VT_COMPLEX`.
2. NOTHING (`cond-complex-double-loses-imaginary-part.md`, `complex-select-stores-dropped.md`, `complex-llong-const-cast-temp-slot-not-held.md`).
3. NOTHING (`complex.c`:721 shifts by `elem_size * 8` when `is_int_complex` and `VT_CONST`, though `_Complex long long` constants are materialized in `cast.c`:769-808 or hold `imag = 0`).

**Tried.**  `out/cplx_parts_cov.c` and `out/cplx_int_clean2.c` (`same`, 3 of 3 lines ran): local, global, pointer, packed-member, call-return, and constant float/double/ldouble/int/uint/short/schar/llong conjugates match hosts. `out/cplx_tern_clean.c` (`hit` at `-O1/-O2/-Os`, `complex-select-stores-dropped.md`); `out/cplx_int_isol.c` (`o0` crash on `~(sel ? ci : *pci)`, `cond-complex-double-loses-imaginary-part.md`).

**Open.**  `gen_complex_negate_parts`:750 allocates `res_loc` before pushing it onto `vstack`, so line 769 allocates the same slot as `mat_loc` (benign today because real at `+0` is copied before imag at `+elem_size` is read).

## `gen_complex_negate`

- hash: 72c1edf519
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Delegates unary complex negation (`-z`) to `gen_complex_negate_parts(1)` to negate both real and imaginary parts.

**Needs.**
1. `vtop` has `VT_COMPLEX` set and floating base type (for integer `_Complex`, `unary.c` takes another path: `complex-narrow-int-unary-plus-minus-promotes-to-complex-int.md`).
2. Same `gen_complex_negate_parts` materialization and SSA pair invariants as `gen_complex_conjugate`.

**Checked by.**
1. `unary.c`:1400 checks `is_float(vtop->type.t) && (vtop->type.t & VT_COMPLEX)`.
2. `complex.c`:697-970 (shares `gen_complex_negate_parts` with `gen_complex_conjugate`).

**Tried.**  `out/cplx_parts_cov.c` and `out/cplx_neg_int_edge2.c` (`same`, 3 of 3 lines ran): constant, local, global, call-return, volatile, and packed-member `-z` on `float`/`double`/`long double` `_Complex` match hosts.

**Open.**  Nothing beyond `gen_complex_negate_parts` items tracked on `gen_complex_conjugate`.
