# source/frontend/gen/op/int.c

## `gen_opic`

- hash: f59949af36
- status: draft
- report: complex-llong-const-cast-temp-slot-not-held.md, complex-narrow-const-parts-zero-extended-in-compare.md, label-diff-static-const-read-folds-to-zero.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.**  Folds an integer (or constant complex-integer) operator on the two top values, simplifies identities, powers of two,
symbol/local + constant and label differences, and otherwise emits the IR operation.

**Needs.**
1. Constant operands are read and the result wrapped at the operation's width and signedness.
2. Complex fold: each part of each operand can be unpacked from the 64-bit c.i (element of at most 32 bits).
3. Complex fold: both operands have the same element type (shift and mask come from v1 alone).
4. Division by a constant zero is not folded.
5. Swapping or reversing operands keeps the meaning, and t1/t2 are not used wrongly after the swap.
6. An identity or absorbing constant holds at the operation's width (`| 0xFFFFFFFF`, `& 0xFFFFFFFF`, `% 1`, `0 << x`).
7. A discarded operand still performs its volatile read.
8. A kept operand (x+0, x*1) can stand as the result although it may still be an lvalue, with its qualifiers.
9. Strength reduction: constant is a power of two, and the shift equals the multiply / unsigned / exact division.
10. symbol/local + constant: addend fits 32 bits; the nocode_wanted VT_LVAL strip never reaches live code.
11. Same-symbol or label difference is only folded for one object or two labels, one pending pair at a time.
12. A value parked as label_diff_marker is never read as a plain constant before it is resolved.

**Checked by.**
1. int.c:86-87, 238 (value64), 88 (shift count)
2. NOTHING (line 96 gives shift 64 for long long; lines 99, 101, 131 shift by 64)
3. NOTHING in this function (comment at line 94 claims the caller does it)
4. int.c:166-171
5. int.c:246, 261-284; t2 at 295/315 relies on both operands having been cast to one type
6. int.c:286, 294-296, 311-315
7. int.c:290, 302 (absorbing forms; the identity at 318 keeps the operand, see 8)
8. NOTHING
9. int.c:332-341
10. int.c:347-348, 356
11. int.c:364-366, 69-74
12. NOTHING

**Tried.**
- 2 (o0): out/k.c `(_Complex long long)(3+4i) == (_Complex long long)(3+5i)` gives 1, hosts 0;
  out/d.c `(3+4i)+(5+6i)` in _Complex long long gives 10 12, hosts 8 10; out/a.c lines 3-4. Verification: NOT this function's fold
  (line 96's shift 64 is real but unreached here): gen_cast materialises both constants in one temp slot pushed with vr = -1
  (complex-llong-const-cast-temp-slot-not-held.md).
- 3 (o0): out/g.c `(_Complex short)-1 == -1` and `== (_Complex int)-1` give 0, hosts 1; the run-time `z == (_Complex short)-1`
  is wrong too. Verification: gen_complex_int_cmp (complex.c:55-68) zero-extends the constant's parts
  (complex-narrow-const-parts-zero-extended-in-compare.md); also out/d.c `sint`, out/a.c last line of cx.
- 12 (o0): out/l.c, out/e.c `static const int d = &&b - &&a;` then reading `d` gives 0; reading it through `volatile int *`
  or an array element gives the right value (label-diff-static-const-read-folds-to-zero.md; reader not traced). out/c.c:
  its last value line is this bug; its `8 7` vs `4 7` line is `sizeof(char *)` on the 64-bit hosts, not a bug.
- 8: out/h.c identities on `*p++`, statement expressions, comparison results: same. No valid program found that sees the
  deferred load. Not examined: `*p + 0;` on a volatile pointee, where the retyped lvalue could lose the read (not observable by the judge).
- 1: out/m.c all-constant operators on four integer types: same.
- 5, 6, 9: out/b.c, out/h.c: same (b.c with 64-bit, unsigned and _BitInt operands).
- 10, 11: out/n.c static and local address arithmetic: same.

**Open.**
- Complex fold lines 104-134 were only reached by the o0 programs (a.c, d.c, g.c, k.c).
- The nocode_wanted local-pointer path (348, 360-361) and the label-difference refusal paths were not attacked.
- _BitInt wrapping after the multiply-to-shift rewrite was run for a few widths only.
- The three wrong outputs differ already at -O0; each has a report in this pack (see Tried). Line 96's shift by 64 for a
  `_Complex long long` fold is still unproven: no program reached it with both operands constant.

## `value64`

- hash: 5780a90a96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Normalizes a folded constant to its type: bit-int by `bitint_value`, 64-bit/complex unchanged, unsigned 32-bit zero-extended, signed 32-bit sign-extended to 64.

**Needs.**
1. Narrow (char/short/bool) values are already in range in `c.i`; the function does not mask them.
2. A pointer constant (32-bit) is sign-extended unless typed unsigned; callers only order it with unsigned ops.

**Checked by.**
1. NOTHING in this function; casts (gen_cast) normalize before gen_opic.
2. int.c: gen_opic uses TOK_ULT etc. for pointers; sign-extension keeps unsigned order.

**Tried.**  Program a1.c: signed/unsigned 32-bit and 64-bit folds, narrow types, `_Bool`, pointer compares of 0x7fffffff/0x80000000/0x90000000: judge "same", no difference.

**Open.**  Complex and `_BitInt` paths not exercised.

## `gen_opic_sdiv`

- hash: bf43c23726
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Signed 64-bit division by absolute values and sign fix-up.

**Needs.**
1. b != 0.
2. The operands are sign-extended to 64 bits (32-bit operands too).
3. Overflow case MIN / -1 is UB, so any result is allowed.

**Checked by.**
1. int.c: gen_opic, `if (l2 == 0)` before the switch.
2. value64 sign-extends.
3. n/a (UB).

**Tried.**  a1.c: -7/2, -7%2, 7/-2, INT_MIN/2, 64-bit MIN/3, MIN%7, -MAX/-2: same on all levels.

**Open.**  Nothing.

## `gen_opic_lt`

- hash: 4ae5f762dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Signed 64-bit a < b by flipping the sign bits and comparing unsigned.

**Needs.**  none beyond the types (operands sign-extended 64-bit values).

**Checked by.**  The XOR with bit 63 makes it exact for all 64-bit inputs.

**Tried.**  a1.c: INT_MIN<0, MAX>-MAX, 64-bit MIN<5, MAX>-5: same.

**Open.**  nothing.

## `label_diff_operands_ok`

- hash: ff7c449871
- status: draft
- report: label-diff-static-const-read-folds-to-zero.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when both symbols are live labels (or anonymous string symbols) and no other label-difference marker is on the value stack, so `&&a - &&b` may be deferred.

**Needs.**
1. Both operands carry a symbol.
2. A named symbol is the current function's label of that name, not a data/other symbol.
3. No other pending label_diff_marker is on the vstack (only one pair parked).

**Checked by.**
1. line 65.
2. lines 69-70, label_find identity.
3. lines 72-74.

**Tried.**  b1.c: `&&b - &&a` and `&&c - &&a` in static array initializers: same. Line 74 (marker already live) not reached; the host rejects nested differences in constant expressions, so no valid program was found. Known open report label-diff-static-const-read-folds-to-zero concerns the caller, not this predicate.

**Open.**  Condition 3 path (line 74) and string-literal differences untested by the judge.
