# source/frontend/gen/builtin/fp2.c

## `unary_builtin_fp2`

- hash: 7135c7f3fc
- status: draft
- report: fabs-keeps-operand-fp-type.md, copysignl-integer-operand-passed-unconverted.md, get-const-double-ignores-unsigned.md, isinf-sign-runtime-never-negative.md, fpclassify-runtime-always-zero.md, bswap16-float-operand-reinterpreted.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.**  Parses a fabs / copysignl / isfinite / isinf_sign / fmin / fmax / isnormal / fpclassify / bswap builtin and
replaces its arguments on the vstack with a folded constant, a libcall result or inline IR.

**Needs.**
1. Each operand is converted to the builtin's parameter type before folding or calling.
2. The result has the builtin's return type, the same when folded and when not.
3. The runtime helper returns what the builtin promises.
4. A folded operand really is constant there (an inlined parameter not modified in the body).
5. Folding reads the constant from the union member and with the signedness of its type.
6. Each argument is evaluated once (side effects, volatile reads).
7. Every builtin has a runtime path that computes its value.
8. bswap converts its operand to uintN before swapping.

**Checked by.**
1. fabs: 330 only for non-FP operands (wrong, report). fmin/fmax: 655-664, 711-755. copysignl: only float, 423-440;
   integers NOTHING. isfinitef: 516-522 on the runtime path only; constant path NOTHING.
2. fabs: NOTHING on the constant path (report). fmin/fmax: 688-705, 766 (the `l` forms give double, not long double).
3. isinf_sign: NOTHING (601 calls isinf; lib/builtin.c returns 0/1, never -1).
4. fold_math.c: inline_subst_const_arg (relies on what the inliner records).
5. 362, 495, 575. copysignl: fold_math.c: get_const_double reads VT_INT as signed, ignoring VT_UNSIGNED: NOTHING.
6. isnormal: NOTHING (848/863 use the lvalue twice).
7. fpclassify: NOTHING (988-990 warns and returns 0).
8. 159, 244, 230; the REV path for size 2 at 233-234 retypes without converting: NOTHING for a floating operand.

**Tried.**
- 1, copysignl(int, double) and (int, int) at run time (out/d.c, out/i.c): wrong at every level (garbage, nan). Verdict
  o0: copysignl-integer-operand-passed-unconverted.md (out/cs_int.c).
- 1, isfinitef(double constant): not judged (clang lacks the builtin).
- 3, isinf_sign(-inf) at run time (out/d.c): 1 instead of -1, every level. o0:
  isinf-sign-runtime-never-negative.md (out/isinfs.c).
- 5, copysignl(4000000000u, 1.0) (out/d.c): 2.94967e+08 instead of 4e+09. o0:
  get-const-double-ignores-unsigned.md (out/cs_uns.c).
- 6, isnormal(*volatile) and isnormal(*q++) (out/e.c): verdict missed (55 lines ran), so it proves nothing. The second
  read of a volatile is not observable from a host program.
- 7, fpclassify(1.0) at run time (out/d.c): 0 instead of 4, all levels. o0: fpclassify-runtime-always-zero.md
  (out/fpc.c).
- 8, bswap16(258.0f) (out/d.c): 0 instead of 513. o0: bswap16-float-operand-reinterpreted.md
  (out/bsw.c).
- 4, inlined parameter rewritten or stored through a pointer before the builtin (out/c.c f1, f2): values correct.
  Attacked, not guarded.

- 1/2, literals (out/g.c): `o0`; lines 1, 3, 4 are fabs-keeps-operand-fp-type.md; line 5
  (`sizeof(__builtin_fmaxl(1.0, 2.0))` 16 vs 8) is the host's 80-bit long double, not a bug (ARM long double is double).

**Open.** x87 branches (LDOUBLE_SIZE == 16) and gen_x87_* were not reviewed (not
built for ARM). The __bswapsi2 / __bswapdi3 fallbacks (no bit ops) were not run. NaN and signed-zero folding in
fmin/fmax was hardly attacked.

## `gen_bswap`

- hash: 1ea56023b2
- status: draft
- report: bswap16-narrow-operand-retyped-without-extension.md, bswap-pending-compare-reaches-rev.md, fold-rev64-imm32-zero-extended.md, bswap16-float-operand-reinterpreted.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces vtop with its value converted to uint16/32/64 and byte-reversed (folded if a symbol-free constant).

**Needs.**
1. A constant operand is converted to the parameter type before folding.
2. The folded result has the right bytes, width and type.
3. A runtime operand is converted by value before its bytes are used (bswap16 shortcut).
4. A pending compare/jump operand is materialised before REV/REV64/libcall.
5. bswap64 shortcut only for an operand whose value zero-extends from 32 bits.
6. The shortcut puts rev(x) in the high word and 0 in the low word.
7. bswap16 shortcut result is a zero-extended uint16.
8. REV64's operand is a full 64-bit value and dest is a 64-bit vreg.
9. Later passes evaluate REV/REV64 of constants as the hardware does.
10. The libcall branches (no bit ops) satisfy 3 and 4.

**Checked by.**
1. 159
2. 164-188
3. 230 for 64-bit only; otherwise NOTHING (233-234)
4. NOTHING for size 4 and the small bswap64 (208-210, 244/268); size 2 by 233 gv; signed-to-64 by the widening cast at 244
5. 199
6. 213-215
7. 236-239
8. 244, 285
9. NOTHING here; fold.c: fold_rev64 is wrong
10. NOTHING seen (branches did not run)

**Tried.**
- 3: `--`, `=`, `+=`, `++` on char, complex signed char: broke. Complex int/short/llong, bitfields: same.
- 4: `a&&b`, `a||b`, `(unsigned)(a>b)`: broke. `bswap32(a<b)` alone: same.
- 5/6: bool, ushort, uchar, unsigned bitfields, complex unsigned: attacked, not broken.
- 8: signed int, volatile, packed, loops, aliasing stores: attacked, not broken.
- 9: propagated negative int / signed char: broke.
- SSO big-endian members (out/m.c): same.

**Open.**  Libcall branches (212, 249-263, 270, 294) not run: this target has bit ops. The constant path did not
register as run in the later `same` verdicts; it was only exercised by out/b.c `cst()` (output matched).

## `x87_spill`

- hash: 68506115cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores vtop (a long double) into a fresh 16-byte aligned temp and leaves an lvalue of that temp on vtop; returns the offset and its vreg.

**Needs.**  1. the temp stays live (referenced by the pushed entry) so no later get_temp_local_var reuses it
2. vtop is a long double value (vstore converts nothing)
3. vr and loc describe the same temp for later vset users

**Checked by.**  1. line 42 pushes dst on the stack, and the callers keep it there (gen_x87_sign: [S M], exponent: popped only after the load was formed)
2. callers gen_cast(&ld) first (fp2.c:96/100) or test TYPE_IS_X87_LDOUBLE (fp2.c: isfinite/isnormal)
3. lines 32, 36-37 take both from one get_temp_local_var call

**Tried.**  Only x86_64 (LDOUBLE_SIZE==16) compiles it; the judge builds armv8m-tcc, where long double is 8 bytes and the whole group is compiled out (fp2.c:26), so the judge counts no line of it: its verdicts are o0 for a.c-e.c and g.c only because those programs depend on the 80-bit host long double (sizes, 1e4000L constants, 10-byte memcpy into an 8-byte long double, x86's negative default NaN), and missed for f.c; g.c also meets two known bugs on ARM: docs/bugs/isinf-sign-runtime-never-negative.md (`__builtin_isinf_sign(-inf)` gives 1) and docs/bugs/fpclassify-runtime-always-zero.md (fpclassify of a non-constant gives the FP_NAN argument), reduced in out/g2.c, which shows them with double too. Ran x86_64-tcc -O0 by hand on copysignl/fabsl/isfinite/isnormal with finite, zero, huge, subnormal values and calls between spills: output identical to gcc (verification 2026-12-10: b.c at -O0 with R.tcc_run_x86 byte-identical to gcc -O2). x86_64-tcc -O1/-O2 stops with 'x86_64 backend: aggregate operand not implemented yet' on long double parameters/returns (b.c line 10); g.c, whose long doubles stay in main, builds and runs at -O1/-O2, so only part of the IR levels can be exercised.

**Open.**  Behaviour at -O1+ on x86_64 not reachable.

## `x87_const_class`

- hash: 2a36ed71c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Classifies a host long double constant from its 80-bit pattern (0 NaN, 1 inf, 2 normal, 3 subnormal, 4 zero) and optionally returns its sign.

**Needs.**  1. host long double is the x87 80-bit format with bytes 0-7 mantissa, 8-9 sign+exponent
2. bytes above 10 are not read

**Checked by.**  1. none beyond the host: x86 only (callers are under LDOUBLE_SIZE==16 and the cross compiler's own long double is the host's)
2. line 53/54 zero b and copy only 10 bytes

**Tried.**  Pattern reading checked by hand: inf has man=0x8000..., man<<1==0 -> 1; NaN has a bit below the integer bit -> 0; exponent 0 with mantissa -> 3. Unnormals/pseudo-infinities cannot be written in source. Constant-folded classification outputs (isfinite/isinf_sign/isnormal of consts, g.c) matched gcc.

**Open.**  Ran only on x86_64-tcc at -O0 by hand; judge cannot reach it.

## `x87_const_operand`

- hash: 8c22a2b8e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Tells whether sv is a plain x87 long double constant (no lvalue, no symbol).

**Needs.**  none beyond the types.

**Checked by.**  n/a.

**Tried.**  n/a (trivial).

**Open.**  nothing.

## `gen_x87_exponent`

- hash: d6bcd7e35d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Replaces vtop (an x87 long double) with its 15-bit biased exponent as an int by spilling and reading the 16-bit word at +8 masked with 0x7FFF.

**Needs.**  1. vtop is an x87 long double (not constant-folded earlier; x87_const_operand callers check first)
2. the sign word is at offset +8 of the 16-byte temp
3. the temp survives until the load is generated

**Checked by.**  1. callers test TYPE_IS_X87_LDOUBLE (fp2.c:463, 786); a const operand is handled before at 456/537
2. x87 layout, little endian; vset at line 78 uses loc+8
3. line 80-81: the temp's dst entry is swapped under and popped only after the load entry exists, with vtop->vr = vr at 79

**Tried.**  isfinite/isnormal of finite, inf, nan, zero, subnormal operands, operand is a call result, a product, a parameter: x86_64-tcc -O0 equals gcc.

**Open.**  A pending VT_CMP value on vtop is not possible for a long double. -O1+ unreachable.

## `gen_x87_sign`

- hash: 61a84a97bb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Replaces the long double operand(s) with fabsl(x) or copysignl(mag, sign) computed by editing the 16-bit sign/exponent word in a spilled copy, folding when both are constants.

**Needs.**  1. both operands converted to long double before anything else
2. const folding only when both are constants without symbol
3. in copysign, the sign temp stays live until its word is read (line 126), and the stack order [S M] holds
4. the store at line 132 targets the first pushed lvalue (m) with the computed word, and the result is the M temp as long double
5. operands with side effects are evaluated once

**Checked by.**  1. lines 96, 100 gen_cast
2. lines 102, 112 is_const_for_folding (checks VT_SYM, LVAL)
3. x87_spill leaves dst on the stack at 109 and 117; vr set at 119/121/127
4. vstore of [.. m val] (118-132) then vpop; copysign extra vswap/vpop 136-137 removes S
5. each operand is spilled once

**Tried.**  copysignl/fabsl with a const+nonconst mix in both positions, calls evaluated for both, nested fabsl(copysignl()), inf/nan/zero/-0/subnormal operands, in a loop: x86_64-tcc -O0 identical to gcc (b.c; g.c too except lines 2-3, which are not this function: isnan/isinf return 65535/-1 where gcc gives 1, both a valid nonzero, and fpclassify of a non-constant gives 0, docs/bugs/fpclassify-runtime-always-zero.md). Known reports (copysignl integer operand, fabs...) are on other paths.

**Open.**  fabsl(NaN) sign and copysignl of NaN printed 'nan' in both; not distinguishable. -O1+ not reachable.
