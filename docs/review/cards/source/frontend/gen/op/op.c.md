# source/frontend/gen/op/op.c

## `gen_op_impl`

- hash: 3f19649375
- status: draft
- report: complex-int-const-division-not-folded.md, static-init-pointer-negative-offset-not-constant.md, bitfield-trunc-mask-on-float-result.md, complex-add-result-drops-long-double-type.md, complex-div-result-used-as-address.md, complex-eq-real-operand-no-imag.md, complex-int-arith-result-takes-unsigned-from-either-operand.md, complex-int-with-floating-operand-not-converted.md, complex-llong-const-op-const-lowered-as-scalar.md, complex-double-division-static-initializer-not-constant.md, const-real-times-complex-folds-to-nan.md, complex-narrow-int-arith-wrong.md, bitint-unsigned-narrower-than-int-outranks-int.md, complex-narrow-int-argument-size-differs-caller-callee.md, cond-complex-double-loses-imaginary-part.md, load-cse-slot-write-keeps-indexed-loads.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: reports

**Says.**  It replaces the two top values of the value stack with the result of `op`, converting the operands and choosing
the lowering by their types (complex, vector, pointer, float, integer, bit-field, bit-precise).

**Needs.**
1. A function designator operand becomes a pointer before the operands are typed.
2. The result type and signedness are those of the usual arithmetic conversions (shifts: the promoted left operand).
3. A real operand of a complex `==`/`!=` takes part as (value, 0).
4. Complex floating operands of different element sizes are brought to one size before the parts are read.
5. A scalar operand of a complex floating `/` is converted to the complex type.
6. A complex result, or a constant operand wider than a register pair, is a memory object for whoever reads it next.
7. The "both operands constant" shortcut is taken only for operators and types that are then really folded.
8. An integer complex operand meeting a floating one is converted to the floating complex type.
9. A wide unsigned bit-field width truncates only an integer result of that width.
10. Pointer minus pointer is the signed byte difference divided exactly by the element size, run-time sizes included.
11. A pointer offset keeps its sign and value (64-bit index, negative constant next to a symbol).
12. `/ % >> < > <= >=` use the unsigned forms exactly when the converted type is unsigned.
13. A bit-precise result that can leave its N bits is reduced.
14. A comparison has type `int`.

**Checked by.**
1. op.c 1215-1229.
2. op.c 1231 (`combine_types`; narrow unsigned `_BitInt`: bitint-unsigned-narrower-than-int-outranks-int.md). NOTHING for the
   complex integer branch, which types its own result (complex.c: `gen_complex_int_arith`, report).
3. NOTHING (op.c 988-1003 and 1045-1048 only set the flag; report).
4. op.c 1015-1038. The long double flag: NOTHING (report).
5. op.c 1092-1109.
6. Constant divisor: op.c 1111-1144 (not in a static initializer: report). Result of `/`: NOTHING (report).
7. NOTHING: op.c 1155 relies on `gen_opic`, which has no complex `/` or `TOK_UDIV` (new report) and cannot
   fold `_Complex long long` (report).
8. NOTHING (report).
9. op.c 1181-1206 for the width; a floating result: NOTHING (report).
10. op.c 1250-1256.
11. 64-bit index: op.c 1271-1273. Negative constant next to a symbol: NOTHING (new report).
12. op.c 1318-1334.
13. op.c 1369-1370.
14. op.c 1352-1355.

**Tried.**
- 7: `d.c` `(10+4i)/(1+1i)`, `a.c` `/(2+0i)`, `f.c` unsigned: o0, a HardFault at every level; `e.c` static: error (new). `+ - *` of constant int, float and double complex: same.
- 11: `&a[3] + -1` and four variants in static initializers (`v1.c`, `v2.c`, `w1.c`-`w4.c`): error (new). The same at run time, and `ll + p`, `p - ll`,
  `p + u`, `_BitInt` indices: same.
- 2: `u1.c`, `u2.c`, `u3.c` o0: complex-int-arith-result-takes-unsigned-from-either-operand.md. `i.c`, `k.c` o0:
  bitint-unsigned-narrower-than-int-outranks-int.md (also `unsigned _BitInt(40)` against `long long`).
- 3: `p.c` o0 (`(3.0 + 0.0i) == d`): complex-eq-real-operand-no-imag.md.
- 6: `l1.c` (a quotient converted to `_Complex float`), `l2.c`, `l3.c`, `l.c` o0: complex-div-result-used-as-address.md; `l.c` also has
  `c ? z / 2.0i : 4.0i / z`: cond-complex-double-loses-imaginary-part.md.
- `q4.c`, `r1.c`, `r2.c`, `r4.c`, `o.c` o0: not this function. The `_Complex short` parameter before `x` shifts `x` by a register
  (complex-narrow-int-argument-size-differs-caller-callee.md); with `_Complex int` in its place -O0 is right.
- `o_int.c` (`o.c` with that change, verifier): hit, `-a * -1` has imaginary part 12 for 4 at -O1 up. Not this function: a LOAD_INDEXED of the
  complex slot survives a SUB that writes it (load-cse-slot-write-keeps-indexed-loads.md).
- 1: `*p == f1`, `*p == *q`: same.
- 5: int and float scalars over and under a complex, constant `_Complex float` divisors at run time and static: same.
- 10: 12-byte struct, VLA rows, negative differences: same.
- 12, 13: shifts by `long long`, mixed signed/unsigned compare and divide, `_BitInt(8)`, `_BitInt(37)`: same.
- Vectors (dispatch at 1209): multiply, shift, divide, compare: same. This does not review `gen_op_vector`.

**Open.**
- The 40-program limit was exceeded: 44 were run.
- Lines no `same` program ran: 991, 995-996, 1000-1003 (a real operand of complex integer `==`), 1045-1051 (complex floating `==`; `p.c` ran
  it), 1126-1140 (constant complex double divisor; `l.c` ran it), 1203, 1233-1234, 1249, 1262, 1308 (the operand errors), 1244, 1283-1289, 1331.
- Wide bit-field `/` and comparisons with a negative value: gcc and clang disagree (`j.c` unclean), not judged.
- SHL on a signed `_BitInt` was not run.
- `_Float16`/`bf16`/half operands, `long double _Complex` beyond one division, `-fbounds-check` (op.c 1278-1292, not
  built by the judge) and the x86_64 path were not attacked.
- Seen and not judged: op.c 1062, 1077, 1092 and 1150 test `is_float`, which excludes half, so `_Complex int` with `_Float16`
  takes the integer branch.

## `fe_check_sign_compare`

- hash: d09a1e2b48
- status: draft
- report: wsign-compare-narrow-sub-and-neg-taken-nonneg.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Warns when a comparison of two integers converts a signed operand to unsigned, unless the signed one is known nonnegative or an ==/!= constant fits as signed.

**Needs.**  1. The width/signedness after promotion (fe_promoted_bits) is the type the comparison converts to.
2. `fe_known_nonneg(sgn)` is true only for a value that cannot be negative.
3. For ==/!= with a constant, the constant has the same value as signed (v >= 0, not big, and v <= INT32_MAX when both sides are 32 bits).

**Checked by.**  1. line 328-331 (fe_promoted_bits; a wider signed operand returns at 331).
2. line 334 -> fe_known_nonneg 306-321: constants, VT_CMP/JMP, unsigned narrower than int are right; `fe_narrow_nonneg` (741) is wrong for `-`: NOTHING (see report).
3. line 337-341.

**Tried.**  Narrow-unsigned `a - b`, `1 - a`, `-a` under -Wconversion: judged o0 (p4.c, p5.c), reported. `_BitInt` widths read against C23 conversion rules only, not run. `i == 0xFFFFFFFFull` quiet, `i < 0u` warns, as gcc. p3.c (`int < int` with an expect-warning) judged o0: the program's own expectation is wrong (gcc is quiet too), not a bug.

**Open.**  The -Wconversion record is only consulted via fe_known_nonneg.

## `fe_self_compare_simple`

- hash: c6cf9d5fca
- status: draft
- report: stmt-expr-value-read-after-cleanup.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when vtop[-1] and vtop are the same non-float, non-volatile lvalue of a local, parameter or global symbol.

**Needs.**  1. The two SValues name the same object (r, vr, c.i, type, sym).
2. Reading it twice gives the same value: not volatile, float, complex, vector, struct.
3. Nothing between the two reads wrote the object (caller: infix.c check_same_operands for fe_check_same_operands; gen_op_checks for the other path).

**Checked by.**  1. line 354-356.
2. line 358-360.
3. NOTHING in this function: fe_check_self_compare runs for every comparison in gen_op_checks, not only token-identical ones. A statement expression's value stays the lvalue of its last expression, so `({ g++; g; }) == ({ g++; g; })` and `({ g++; g; }) == g` match here (verification: the warning of p7.c comes from this path; second way of stmt-expr-value-read-after-cleanup.md, see report).

**Tried.**  `++x == x`, `(x = y) == x`, `x == (x = 3)`: no warning (the result is not an lvalue); `_Atomic int at == at` quiet. `(x & 0) == 0` then `0 == 5` (stale-slot): no warning. cov1.c (`x == x`) warns as gcc, judged same. p7.c / p6.c line 9 false warning, and se_lval.c / se_lval2.c (tcc reads the stmt expression's `g` after the other operand ran: `100`, hosts `1`; `1`, hosts `0`) judged o0: report same-operands-stmt-expr-effects.md.

**Open.**  Operands that are the same lvalue not by tokens (`*(&x) == x`) not probed; `x == (g(), x)` order not probed.

## `fe_check_self_compare`

- hash: ceb8bea0f2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits 'self-comparison always true/false' when fe_self_compare_simple says both sides are the same lvalue.

**Needs.**  1. The message value matches the op: true for ==, <=, >=; false for !=, <, >.

**Checked by.**  1. line 371-372.

**Tried.**  none: trivial

**Open.**  nothing

## `fe_check_same_operands`

- hash: e4bceea0b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Warns 'self-comparison always evaluates to ...' for two operands the parser says read identical tokens with no side effect, unless float, volatile, complex, vector, struct, two constants or truth values.

**Needs.**  1. The operands read the same tokens with no side effect (caller infix.c: check_same_operands, via uv_effects).
2. Not float/volatile/complex/vector/struct, not both constant, not a comparison/logical result: lines 383-387.
3. Not already said by fe_check_self_compare: line 388.
4. Nothing in the operands changes between the two evaluations.

**Checked by.**  1. infix.c 408-413 via uv_effects; a statement expression counts as an effect (unary.c 377), so p7.c's warning is not from here but from fe_check_self_compare (see fe_self_compare_simple and the report).
2. 383-387.
3. 388.
4. same as 1.

**Tried.**  rand()==rand(), va_arg twice, `*p++ == *p++`, next()==next(), `(g=x)==(g=x)`, `x?g++:g--` twice, sizeof twice: quiet (p6.c). Two statement expressions with `g++`: false warning (p7.c, reported; the path is fe_check_self_compare, not this function). `(*p, g) == (*p, g)` warns (p6.c line 12, judged o0 with line 9; gcc is quiet): the comparison is true, a gcc difference only, not reported.

**Open.**  `_Atomic` and alloca-like builtins as operands: not probed beyond p6.

## `fe_check_type_limits`

- hash: 7610b207f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Warns for an unsigned value against 0 with < or >=, or a char/short/narrow value against a constant outside its range.

**Needs.**  1. var/K are identified and the operator is mirrored for K op x.
2. The comparison type (signed or unsigned, by promoted width) decides which range of var is compared with c.
3. c is the value the comparison sees: unsigned 32-bit constants zero-extended.
4. Bit-fields and big constants are left out.

**Checked by.**  1. 401-416.
2. 420-422, 432-437.
3. 436.
4. 430.

**Tried.**  Read for sign/width errors in lines 432-451: none found. Unsigned bit-field `< 0` gets no warning (promoted to int, line 430; gcc warns): a missing warning only, not pursued. `sc == 200u` quiet (gcc warns), not pursued.

**Open.**  cov1.c (verification) ran 29 of 40 lines (`u < 0`, `uc > 300`, `200 > sc`), judged same; 64-bit and bit-field operands not probed.

## `fe_bitop_reset`

- hash: c7f6696aac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears the bitop, array-pointer, flexible-member and narrow records at a function's start.

**Needs.**  none beyond the types

**Checked by.**  none: trivial

**Tried.**  none

**Open.**  nothing

## `fe_bitop_find`

- hash: 39b1b41f88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the fe_bitop record that describes sv, or -1.

**Needs.**  1. The record is for this value: same slot and same r, vr, c.i, type, sym.

**Checked by.**  1. line 481-482; a stale record at the same slot needs an identical vreg, so a fresh value does not match (t2.c).

**Tried.**  A folded `(x & 0)` (constant) left as a record, then `0 == 5` at the same depth: no warning (t2.c, by hand; the judge rejects t2.c, no main). cov1.c ran all 6 lines, judged same.

**Open.**  nothing

## `fe_check_bitwise_compare`

- hash: 86a995cbde
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Warns that `(x & c1) ==/!= c2` or `(x | c1) ==/!= c2` is always false/true when c2 has a bit that & can never set (or | always sets).

**Needs.**  1. The record is the compared value and the other side is a constant.
2. For `&`: c2 has a bit outside c1 (compared in 32 or 64 bits, the width of the result).
3. For `|`: c1 has a bit outside c2.
4. The width mask matches the compare type.

**Checked by.**  1. 494-499.
2-3. 503.
4. 502: the mask is of the bitop's type; for a 32-bit result against a 64-bit constant bits above 32 are masked off, so it only misses warnings.

**Tried.**  Read for sign extension and width: no false warning found; t2.c (`(x & 0u) != 7` true, by hand; judge rejected, no main). cov1.c (`(x & 1) == 2`, `(x | 4) != 1`, `(x & 3) == 2`) judged same, 12 of 13 lines.

**Open.**  No program with -Wtautological-compare exercised a 64-bit mask.

## `fe_check_compare`

- hash: 1d58bdea20
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the tautological, sign-compare and type-limits checks for one comparison.

**Needs.**  1. Self/bitwise checks only under -Wtautological-compare; sign and limits only for integer non-complex non-vector operands.

**Checked by.**  1. 513-524.

**Tried.**  none beyond the types: dispatcher

**Open.**  nothing

## `fe_check_neg`

- hash: d2ee430a33
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Warns when unary minus is applied to the most negative int or long long constant.

**Needs.**  1. The operand is an evaluated integer constant of the minimum value of its promoted width, signed.

**Checked by.**  1. 533-538.

**Tried.**  Read only. `_BitInt(8)` -128 is not warned (w is 8, v != INT32_MIN): a missing warning, not probed. cov2.c (`-(-2147483647 - 1)`, verification) warns as gcc, judged same, 9 of 9 lines.

**Open.**  64-bit INT64_MIN not probed.

## `fe_narrow_find_at`

- hash: 443c2b9078
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the fe_narrow record kept for the value sv at stack slot at, or NULL.

**Needs.**  1. The record belongs to this value: same slot and r, vr, c.i, type, sym.

**Checked by.**  1. 572-573. A record that outlives its value could match a new one at the same slot only when all fields coincide; results are fresh vregs or VT_CMP (also 0/1).

**Tried.**  Read; the nonneg claims of p4/p5 come from the record's content, not from a wrong match.

**Open.**  nothing

## `fe_narrow_find`

- hash: c468d60ad1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  fe_narrow_find_at with the value at its own address.

**Needs.**  none beyond the types

**Checked by.**  none: trivial

**Tried.**  none

**Open.**  nothing

## `fe_narrow_operand_at`

- hash: 2d8f81a20c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds one operand's contribution (constant range, unsigned/signed bit width, comparison 0/1, or a previous record) to N; returns 0 when the operand is a full int.

**Needs.**  1. A returned 1 means the operand is within the classes ubits/sbits/kmin/kmax recorded.
2. A 32-bit or wider operand returns 0.
3. The recorded classes are valid for the operator (the caller's duty).

**Checked by.**  1. 591-637 (bit-fields of 32+ bits excepted at 627).
2. 627-628.
3. fe_narrow_begin: NOTHING for `-` (see report).

**Tried.**  Read for the classes of a bit-field and a BitInt: none found.

**Open.**  No program reached this function under -Wconversion in the judge runs.

## `fe_narrow_operand`

- hash: 275d2eaa0e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  fe_narrow_operand_at with the value at its own address.

**Needs.**  none beyond the types

**Checked by.**  none: trivial

**Tried.**  none

**Open.**  nothing

## `fe_narrow_begin`

- hash: 92bf8c5a81
- status: draft
- report: wsign-compare-narrow-sub-and-neg-taken-nonneg.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes the classes of the result of `op` on vtop[-1], vtop: a comparison is 0/1, + - * & | ^ combine the operands' classes, any other operator is unknown.

**Needs.**  1. The recorded classes must bound the actual result: ubits/sbits/kmin of the operands for `+ * | ^ &`.
2. For `-` of unsigned operands the result may be negative, so it must not be recorded as never negative.
3. `x & C` with C >= 0 is nonneg (has_and).

**Checked by.**  1. 670 and fe_narrow_operand_at.
2. NOTHING: `-` is in the set at 654 with no negative flag.
3. 656-669.

**Tried.**  `a - b`, `1 - a`, `-a`, `a - 255` of unsigned char: -Wsign-compare silent, judged o0 (p4.c, p5.c), reported.

**Open.**  Overflow of `*` of 16-bit operands is signed overflow (UB), left.

## `fe_eval_checks_wanted`

- hash: 8f69d40305
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the frontend checks may speak: code is evaluated and not inside a preprocessor expression.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `fe_int_const`

- hash: 50f344ce6f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a plain integer constant: no lvalue, symbol or folder-made flag, integer base type, not complex or vector.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `fe_int_bits`

- hash: dd91a8125b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bit width of an integer type: _BitInt width, bit-field size, 1 for _Bool, else base size times 8.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `fe_int_unsigned`

- hash: 35c22018d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for an unsigned type or _Bool.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `fe_promoted_bits`

- hash: fe6e6028c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Width (32/64, or the _BitInt width) after integer promotion and whether it is unsigned; anything below int, or a 32-bit non-int/long long, promotes to signed 32. Probed with bit-fields of 31/32/40 bits in shifts: right.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `fe_const_value`

- hash: 1702b1e1d6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The constant normalised for its type as int64_t, *big set for an unsigned 64-bit value at or above 2^63.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `fe_type_str`

- hash: 0a85156da6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Name of type t without storage, qualifier and struct bits, for a message.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  out/d2.c (verifier) reaches it through the -Wsign-compare message ('unsigned int' and 'int'); judged o0 for another reason (see fe_known_nonneg).

**Open.**  nothing

## `fe_check_shift`

- hash: b4b2928ad2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Warns for a constant shift count that is negative or >= the promoted width of the left operand, and (-Wshift-overflow) for a positive constant shifted past the sign bit.

**Needs.**
1. count is an integer constant, left is an integer type.
2. width is the promoted width (bit-fields, _BitInt, narrow types).
3. a count of unsigned 64-bit >= 2^63 is 'big', not negative.
4. signed left shift: prec + n <= width means no warning (into the sign bit allowed).

**Checked by.**  1. line 111. 2. fe_promoted_bits (line 113). 3. fe_const_value big flag, lines 115-117. 4. lines 126-133.

**Tried.**  Programs p2.c (judge: same; bit-field 40/31/32 left operands, 1<<31, 1LL<<63, 1u<<32, a>>63, a>>64) and direct probes with armv8m-tcc: negative, unsigned char 200, int8_t -5, (short)5<<27/<<29, 0x7fffffff<<1, 3ll<<62: all as gcc.

**Open.**  The -Wshift-overflow branch (lines 123-135) did not run under the judge's diag flags; checked only by hand with armv8m-tcc -Wshift-overflow ('2 << 31' warns, 0x7fffffff<<1 does not).

## `fe_check_div`

- hash: 30b926e639
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Warns 'division by zero' when the divisor is an integer constant 0.

**Needs.**
1. divisor is an integer constant equal to 0 (after normalisation).
2. the dividend being floating does not matter to gcc: `d / 0` warns there too.

**Checked by.**  1. line 143. 2. matches gcc.

**Tried.**  out/d1.c (verifier, `i / 0` with expect-warning: same, all 4 lines). Direct probes: d/0, fl/0, i/0, i%0u, ll/0ull, i/(1-1) warn; d/0.0 does not: same as gcc (checked against gcc -Wall).

**Open.**  nothing

## `fe_sv_is`

- hash: 06bcdfaa20
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when SV sits at slot AT and equals the record REC in r, vr, c.i, type.t, type.ref and sym (a stack-slot identity test). Stale-record false match tried: type.ref of a fresh pointer type differs per expression, so no match found.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `fe_note_flex_member`

- hash: f54385ef35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the trailing flexible-like array member on vtop so fe_array_arith skips it.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  out/d1.c (verifier: `struct F { int n; int tail[1]; }`, `*(f->tail + 3)` not warned): same, all 4 lines.

**Open.**  nothing

## `fe_array_ptr_bounds`

- hash: db8af8c114
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the array size, k and type name if SV is the recorded `a + k` (by fe_sv_is), else -1.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `fe_check_deref_bounds`

- hash: a36d7d1d23
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Warns when `*vtop` or `->` goes through a recorded `a + k` whose k is below 0 or above n (== n unless the operand of &).

**Needs.**
1. the record describes this very value (slot, contents).
2. checks are wanted and code is on.
3. a trailing flexible array was excluded when the record was made.

**Checked by.**  1. fe_sv_is via fe_array_ptr_bounds (line 245). 2. line 258. 3. fe_array_arith line 283.

**Tried.**  p1.c (judge: same; four local layouts with a stale `a - 1` / `a + 5` record then `*&x`) and q2/q3/q4 by hand: a stale match needs the same type.ref, which a fresh pointer type never has; flexible [0]/[1] trailing arrays as gcc.

**Open.**  Lines 260-261 ran in out/d1.c (verifier: `*(a + 5)`, `*(g->arr + 6)` warned as expected, same). A stale match where the pointer type is shared was not constructed.

## `fe_array_arith`

- hash: 1c94a2b2fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For + / - of an array of known size (or of `a + k`) and a constant: does the op and records `a + k` with the array size and type name for later deref/subscript checks.

**Needs.**
1. the constant operand is a plain integer constant, not big.
2. the array is not a VLA, not unsized, not a union member, not a flexible tail.
3. the new record's k is base +/- kv.
4. the record is only matched by the value it was made for.

**Checked by.**  1. lines 274-278. 2. line 282-284. 3. line 293. 4. fe_sv_is.

**Tried.**  p1.c and q-probes: `a - 1`, `a + 5`, k + a swap, matrix rows, zero-length and one-element trailing members: no wrong warning found.

**Open.**  Pointer-diff `p - a` and `1 - a` go to plain; not exercised beyond reading.

## `fe_known_nonneg`

- hash: 2e0b7cb876
- status: draft
- report: sign-compare-mask-nonneg-needs-wconversion.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the value can never be negative: non-negative constant, a comparison result, a narrow unsigned, or a narrow record.

**Needs.**
1. 'yes' is never wrong (a wrong yes hides a real sign comparison or type-limit warning).
2. a constant at or above 2^63 unsigned counts as non-negative.
3. narrow unsigned promotes to signed int so is non-negative.
4. `x & C` (C >= 0) is known non-negative under every flag set that asks (a 'no' gives a false -Wsign-compare warning).

**Checked by.**  1. lines 309-320. 2. big flag line 312. 3. line 318. 4. (`x & C` is non-negative) NOTHING without -Wconversion: line 320 asks fe_narrow_nonneg, whose record gen_op_checked (line 813) makes only under -Wconversion/-Wsign-conversion.

**Tried.**  q1.c cmp(): c<0, c>=0, (c+1)<0, (c&0x7f)<0, (i&0x7f)<0, (c<<24)<0, c*0x1000000<0, c*c*c*c<0: only the two correct always-true/false warnings, no false claim. Verifier: out/d2.c (`// diag: -Wsign-compare`, `u < (c & 0x7f)`, `u < (i & 0xff)`): judged o0, tcc warns 'different signedness' where gcc and clang are quiet; quiet with -Wconversion. See sign-compare-mask-nonneg-needs-wconversion.md. out/d1.c (same) ran 6 of 10 lines.

**Open.**  fe_narrow_nonneg internals are not in this group.

## `fe_narrow_end`

- hash: 3f88c4ec54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the record N for the value at vtop (reusing the slot already describing it, else the next of 4 in a ring) keyed by stack place and contents.

**Needs.**  1. vtop is the value the record describes, already in its final form (after gen_op).
2. N's ranges hold for every run of that value (the claim is a bound, not a guess).
3. A stale record never matches a different value at the same place.

**Checked by.**  1. callers (gen_op_checked_narrow, note_bool, note_type, pend_end) call it right after the value is made.
2. NOTHING here: the caller's record decides; fe_narrow_begin/fe_narrow_operand_at give N the operand width of a nested `+ - *` result unchanged (narrow-nested-sum-keeps-operand-width.md); `-` is not marked (narrow-sub-result-taken-nonneg.md).
3. fe_narrow_find_at compares at, r, vr, c.i, type, sym; fe_narrow_reset per function.

**Tried.**  Item 2: out/nested_sum.c, out/sub_nonneg.c (both `o0`, new bugs).

**Open.**  Eviction in the ring only loses records (more warnings, safe). Same-vr reuse for constants not examined.

## `fe_narrow_note_bool`

- hash: d2684845a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the comparison result just put in a register as 0 or 1.

**Needs.**  1. vtop is the 0/1 value (VT_CMP / VT_JMP turned into a vreg).

**Checked by.**  1. caller codegen.c: tcc_ir_codegen_cmp_jmp_set at 932 sets vtop->vr before the call.

**Tried.**  nothing needed.

**Open.**  Only the VT_CMP branch calls it; the VT_JMP branch (line 934 on) was not read.

## `fe_narrow_note_type`

- hash: 5590596c52
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a call result of a narrow integer type RET as fitting that type's width and signedness.

**Needs.**  1. RET is the callee's real return type, narrower than 32 bits.
2. vtop is the call result.

**Checked by.**  1. line 704-705 (integer, not complex/vector, bits < 32).
2. call.c: 3548 calls it after the call is on the stack.

**Tried.**  nothing needed beyond the p2.c probe (`gc() + 1`, `gs()` match gcc).

**Open.**  Calls through a function pointer or a returned struct member not tried.

## `fe_narrow_pend_begin`

- hash: 6c78c421b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Starts the record for `-x` / `c ? a : b`: collects the class of vtop (and of the other arm) before the operator runs.

**Needs.**  1. Both arms contribute (narrow only if both are narrow operands).
2. The saved state is not clobbered by a nested `?:` or `-` inside the other arm.
3. Unary minus of a narrow value: result may need one more bit.

**Checked by.**  1. line 728 (&& of both).
2. NOTHING: one global fe_narrow_pend, pend_begin of a nested conditional in the arm is evaluated before this call at cond.c 237 (begin is after both arms are parsed); not broken.
3. NOTHING: `-uc` is deliberately quiet as gcc (matches gcc, p1 L19).

**Tried.**  p1/p2: `r_uc = -uc1`, `a ? uc1 : uc2`, `a ? uc1 : 300`, `a ? (a&0xff) : uc1`: all agree with gcc except gcc-only quirks.

**Open.**  Nested `?:` inside an arm, with a call between begin and end.

## `fe_narrow_pend_end`

- hash: 72dfc4e48a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Commits the pending record for the value now at vtop and clears the flag.

**Needs.**  1. pend_begin was called for this same operator and vtop is its result.

**Checked by.**  1. unary.c 1397-1402 and cond.c 237..436 pair them.

**Tried.**  nothing needed.

**Open.**  Early exits (goto/error) between begin and end not examined.

## `fe_narrow_nonneg`

- hash: c1839d5b3e
- status: draft
- report: wsign-compare-narrow-sub-and-neg-taken-nonneg.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether the recorded value is never negative (an `x & C`, or a narrow result of unsigned operands and nonnegative constants).

**Needs.**  1. has_and: C >= 0 (so the result is in [0, C]).
2. narrow with no sbits and constants >= 0: the result of the operator cannot be negative -- false for `-`.
3. ubits < 31.

**Checked by.**  1. fe_narrow_begin 666 clears has_and for a negative signed constant.
2. NOTHING: `uc1 - uc2` has the record ubits 8 and is called nonneg.
3. line 748.

**Tried.**  Item 2: out/sub_nonneg.c: `(a - b) < u` gets no -Wsign-compare warning at -O0, gcc warns (o0).

**Open.**  `uc - 1` is the same bug on the constant path; not run separately.

## `fe_narrow_fits`

- hash: 636d8dddba
- status: draft
- report: wconversion-nested-narrow-sum-keeps-operand-width.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether the recorded range of SV fits the integer type DTT, so -Wconversion stays quiet.

**Needs.**  1. A record exists for exactly this value.
2. has_and: the mask fits DTT (signed and unsigned, or unsigned and <= hi).
3. narrow: ubits/sbits fit DTT's width and sign.
4. constants in [lo,hi] and in the narrow operand type.
5. the record's bits are true for the value (no growth through nested operators).

**Checked by.**  1. fe_narrow_find (at, r, vr, c.i, type, sym).
2. line 765.
3. lines 770-773.
4. lines 774-786.
5. NOTHING: `(a+b)+c` records ubits 8 for a sum of up to 765 (fe_narrow_operand_at 609).

**Tried.**  Item 5: out/nested_sum.c: three nested sums to `unsigned char`, gcc warns on all, tcc none (o0). Probes p1-p3 against gcc: other kinds (`uc+200`, `|`, `&` masks, comparisons) give gcc's lines.

**Open.**  `1<<(n-1)` with n=1 (_Bool) is fine; 64-bit targets return 0 (warn).

## `fe_narrow_reset`

- hash: bc8e9509df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears the whole record ring (a function starts).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/cov.c ran it (`same`; opus verification).

**Open.**  nothing

## `gen_op_checked_narrow`

- hash: f469123041
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Brackets gen_op_checked_1 with the begin/end of the -Wconversion record of operator OP.

**Needs.**  1. begin looks at the operands before gen_op consumes them.
2. end records at the result's place after gen_op.

**Checked by.**  1. line 803 before 804.
2. line 806.

**Tried.**  nothing needed; its record content (not the bracket) is where the two bugs are.

**Open.**  Result left as a different SValue than the one gen_op produced (e.g. a no-op `x + 0` leaving an old lvalue): not found by p-probes.

## `gen_op_checked`

- hash: 3996f12c36
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Entry point for a source operator: nullptr pair for yasc, then -Wconversion record or plain checks.

**Needs.**  1. Only an evaluated operand of the source is recorded.

**Checked by.**  1. line 813 fe_eval_checks_wanted.

**Tried.**  out/cov.c ran it (`same`; opus verification).

**Open.**  nothing

## `gen_op_checks`

- hash: 1ff30785fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the diagnostics of OP before it is generated; returns 1 if it generated it, 2+I for a recorded `&`/`|`, else 0.

**Needs.**  1. The return code matches what happened (1 only when the op is on the stack).
2. Each check sees both operands.
3. fe_bitop slot I is not overwritten before use.

**Checked by.**  1. lines 832, 871 returned only after gen_op ran inside fe_array_arith / ubsan_gen_op.
2. vtop-1, vtop untouched before.
3. two slots toggled (841) and keyed by position and contents.

**Tried.**  nothing needed beyond reading; no diag mismatch found in `& |` probes.

**Open.**  -Wtautological-compare slot eviction with three live `x & C` values not tried.

## `gen_op_checked_1`

- hash: f26c0a8f8c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the checks, then gen_op unless they generated the op, and finishes the bitop record.

**Needs.**  1. k == 1: nothing left to generate.
2. k >= 2: vtop is the `&`/`|` result.

**Checked by.**  1. line 878.
2. line 880-884.

**Tried.**  out/cov.c ran it (`same`; opus verification).

**Open.**  nothing

## `gen_op`

- hash: cfeaeff6f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper of gen_op_impl that keeps the underaligned/sso_reversed marks over `+`/`-` and applies the yasc misuse checks.

**Needs.**  1. Marks are the OR of both operands for `+`/`-` only.
2. A byte-reversed lvalue operand is loaded first.
3. packed_addr cleared on the result.

**Checked by.**  1. lines 922-926, 944-946.
2. 914-921.
3. line 943.

**Tried.**  out/cov.c (opus verification: runtime program under -Wconversion -Wsign-compare -Wpointer-arith, `same`, 24 of 34 lines; no packed/sso/yasc operand).

**Open.**  packed/sso marks at O1+ not tried.

## `pointer_arith_check`

- hash: dbb7e47a5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns once for arithmetic on a pointer to void or to a function.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/cov.c ran it (`same`; opus verification).

**Open.**  nothing

## `fe_check_overflow`

- hash: 03f899d34e
- status: draft
- report: overflow-bitint-const-arith-unchecked.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Checks whether constant `+`, `-`, `*`, or `/` on two integer constants in a signed promoted type overflows its width and emits a `-Woverflow` warning.

**Needs.**
1. Only checks evaluated expressions where both operands are plain integer constants (`fe_int_const`).
2. Computes the common promoted/bit-precise arithmetic width and signedness (`fe_promoted_bits`), returning silently when the common type is unsigned.
3. For signed `+`, `-`, `*`, and `MIN / -1` at the exact common width `w` (32, 64, or `_BitInt(N)` width `2..64`), detects signed overflow without UB in the host compiler and emits `-Woverflow` with the result type and wrapped value.

**Checked by.**
1. `op.c:154-155` and callers `gen_op_checks` (`op.c:826,845`) checking `fe_eval_checks_wanted()`.
2. `op.c:156-160`.
3. `op.c:163-214`; NOTHING for `w != 32 && w != 64` (signed `_BitInt(N)` with `N != 32, 64` falls into the 64-bit `else` branch and is never checked at width `N`; `overflow-bitint-const-arith-unchecked.md`).

**Tried.**  `out/fe_check_overflow_clean.c` (`same`, 51/53 lines ran; untested lines are 191 non-overflowing 64-bit `+` and 210 `default: return;` for `%`).

**Open.**  `INT_MIN % -1` (`op == '%'` hits `default: return;` at 177/210: GCC warns `-Woverflow`, Clang is silent); `long + int` on 32-bit targets formats the warning type as `'int'` instead of `'long int'` (`op.c:213`).
