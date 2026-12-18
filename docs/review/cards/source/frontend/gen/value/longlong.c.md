# source/frontend/gen/value/longlong.c

## `gen_opl`

- hash: 7e698f8bb5
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Emits the IR for one 64-bit binary operation on the two top vstack values (+ - & | ^ shifts, compares as CMP, * via widening
UMULL/SMULL or lexpand/lbuild, / % by constant inline or by helper call) and leaves the 64-bit result (or VT_CMP) on the stack.

**Needs.**
1. Result type: dest type is llong with the signedness of the operand that decides it (right operand for + - ^ & |, left for shifts).
2. Widening multiply: both operands really are 32->64 extensions of the same kind, and the 32-bit source vregs still hold the same value at the multiply.
3. Constant unsigned division/modulo: magic number and add/shift fix-up correct for every d (incl. d >= 2^63, d = 1, d >= 2^32).
4. Constant signed division/modulo by +-2^n: bias and negation correct, INT64_MIN divisor and +-1 excluded.
5. Shift: count (const or variable, any integer type) is materialised before use; 64-bit result also when the count is llong; -Os helper path gets a value.
6. Compare: GT/LE swap gives the right condition for signed and unsigned; flags are consumed before another compare clobbers them (SETIF now).
7. Code-suppressed contexts (nocode_wanted) do not touch the vstack beyond its operands and do not emit division sequences.
8. The vstack ends with exactly one value for the operands consumed.

**Checked by.**
1. longlong.c:746, 917 (dest_type), unsigned part taken from `t`; NOTHING for the helper-call path (line 724 always VT_LLONG, signed) -- the caller restores the type, tested.
2. longlong.c:462-470 (provenance, single def TEMP, p1 == p2). The "same value at the multiply" half: NOTHING in this function. Fault found downstream, see report.
3. longlong.c:563-582, 586-612 (construction); no check of its own, tested by sweep.
4. longlong.c:632-636 excludes INT64_MIN, 0, |d| < 2; unsigned dividends excluded at 629.
5. longlong.c:912-913 gv(RC_INT) for the IR path; the -Os branch (895-896) sends a non-constant count to gen_func without gv: NOTHING.
6. longlong.c:1054-1072 swap, 1084-1087 gv materialisation.
7. longlong.c:627, 553, 808 (nocode_wanted tests in the dividing and '*' paths); shifts and compares in nocode_wanted: NOTHING (tcc_ir_put is a no-op there).
8. NOTHING stated; every path ends with vtop-- / vtop -= 3 + push by inspection.

**Tried.**
- 2: a1.c (unsigned/signed widening multiplies with post-inc, narrow sources, squares, loops): same.  b2.c, c1.c, e1.c..e3.c, h1.c, h2.c: HIT, but the culprit is ssa:narrow narrow_mull_lo moving the MUL past a redefinition (new report).
- 3: a3.c sweeps 27 constant divisors (1, 2, 3, 2^32, 2^32+1, 2^63, 2^63+1, 2^64-1, ...) and 17 dividends for / and %, plus unsigned-int constants: same.
- 4: a4.c divisors +-2, +-4, +-2^32, +-2^62, INT64_MIN, 1, 3, 2^31 over 21 dividends: same.
- 5: a2.c, b1.c: int/char/short left operands with llong counts, counts 0..63, counts from comparisons (<, ==, &&, ||, !), constant left operands: same.
- 6: a4.c c1..c10, k1..k13 (all 10 compares, constant on either side, mixed widths, switch on long long, combined conditions, sizeof): same.
- 1: b1.c division/shift result used in further unsigned shifts/compares: same.

**Open.**  Only the code that ran under the judge was exercised; the non-IR (tcc_state->ir == NULL) lexpand branches at 797-888 and 944-1004 and the
__aeabi_lcmp path (1089-1148) are dead in IR mode and not reviewed. -Os variable-count helper path ran only if the judge's Os level reached it
(no `missed`, but coverage lines per branch not inspected). Pointer-sized x86_64 gen_opl (line 1158+) not reviewed.
- 2026-12-04 (Claude Opus 5.5): `narrow-mull-lo-moves-mul-past-var-redefinition.md` closed: fixed by 2d004673ea + 3b3bdea07e + 28127fd023; its test 991_narrow_mull_redefined_operand.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `lexpand`

- hash: f6159c7f47
- status: draft
- report: lexpand-coalesce-destroys-shared-vreg.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  It replaces the 64-bit value on top of the vstack with two 32-bit entries, the low word at `vtop[-1]` and the high word at `vtop[0]`, both typed `VT_INT` with the original type's signedness.

**Needs.**

1. On entry `vtop` is a 64-bit integer (`VT_LLONG`) in one of the three shapes the branches tell apart: a constant, an lvalue, or a value in a vreg or register.
2. On return the vstack holds exactly one entry more: the low word at `vtop[-1]`, the high word at `vtop[0]`.
3. Both entries have type `VT_INT` plus the signedness bits of the original type.
4. `vtop[-1]` is bits 0..31 of the value and `vtop[0]` is bits 32..63; the shift that extracts the high word must be a 64-bit one.
5. The value is read once, at the point `lexpand` is called: a volatile object, or an object a later store changes, must not be read again or later.
6. Both words are ordinary values, independent of what happens to the source object afterwards.
7. In IR mode the source vreg of the first ASSIGN has no other reader: nothing may take the value's definition away from the other vstack entries that still name it.
8. In IR mode the four instructions `lexpand` emits are really emitted, or nothing refers to their results.

**Checked by.**

1. Callers, not `lexpand`: `load.c:759` (`gv_dup` tests `(t & VT_BTYPE) == VT_LLONG`), `longlong.c:797` (`gen_opl`'s 64-bit path), `longlong.c:944` (its constant-shift path), `cast.c:978` (`gen_cast`, `ss == 8`; the float cases have already left at `cast.c:842-900`). `lexpand` itself only looks at the btype to mark the vreg (53, 134).
2. `vdup()` at 35, 75, 106 and 188, plus 218. The non-IR else branch (110-217) pushes nothing: NOTHING for that path.
3. Line 31 and line 218.
4. The truncating ASSIGNs at 66 and 157 (low word) and at 101 and 214 (high word); the shift at 92 and 205 reads `full`, whose type (50, 131) makes it 64-bit, and `put.c:295-299` gives the shift's dest the source's type. `prevent_coalescing` at 65-67, 100-102, 156-158 and 213-215 keeps an ASSIGN from retyping the shift's dest.
5. One ASSIGN into `full` (57, 137); both words are derived from `full`, never from the source again.
6. IR mode: both words are fresh temps (70-78, 183-191). Non-IR mode, line 106-107, leaves two lvalues four bytes apart: NOTHING there.
7. NOTHING.
8. NOTHING. `put.c:166-167` makes `tcc_ir_put` return -1 under `nocode_wanted`, and 140-148 then treats -1 as a coalesced position.

**Tried.**

2. Not reachable by a program that emits code: `tcc_state->ir` is NULL only once a function is finished (`function.c:791-796`, `948-954`) and while a predefined prototype is built (`predef_protos.c:357`). The IR branches ran in every program below and stayed "same".
5. `out/a3.c` (a volatile 64-bit global and a global changed between iterations) and `out/a1.c`, `out/b1.c` (locals and globals written through pointers and in the loop): "same".
6. `out/a1.c`, `out/b1.c`: "same".
7. See the report: `out/x2.c` and `out/y3.c` are hits; `out/p5.c`, `out/v1.c`, `out/v2.c`, `out/v3.c`, `out/v4.c`, `out/x1.c`, `out/x3.c` and `out/y1.c` are the same defect judged `o0`.
8. `out/z6.c` (`__builtin_object_size` parses its argument under `nocode_wanted`: a 64-bit local cast to `int` and a 64-bit product inside): "same". `gen_opl` guards the product (`longlong.c:808`), `cast.c:985` sends a TEMP vreg down its own path, and the lvalue branch has no `assign_pos` test, so no out-of-range `tcc_ir_get_dest(ir, -1)` was reached.

**Open.**

- `out/z1.c` (two 40-bit bit-fields multiplied) was rejected as "the hosts disagree": clang and gcc promote the operands differently. `out/z5.c`, with the same bit-fields cast to `unsigned long long` first, is "same", so the bit-field operand shape is only partly covered.
- `out/z4.c` is `o0` for a reason of its own: `__builtin_object_size` answers "unknown" as 32-bit `(size_t)-1` on this target and 64-bit on the hosts. `out/z6.c` removes that and is "same". Not a `lexpand` finding.
- I did not read the 64x64 expansion around the three calls (`longlong.c:797-888`) or `lbuild` beyond what the IR dumps of the programs showed.
- The judge reports this defect as `o0` whenever the operand values make the undefined vreg matter at `-O0`; only `x2.c` and `y3.c` are shaped so that `-O0` reads a harmless register.

## `lbuild`

- hash: ce07f40e24
- status: draft
- report: sccp-64bit-op-sign-extends-word-operand.md, lbuild-signed-low-word-sign-extended-by-folders.md, lbuild-without-ir-leaks-vstack-in-prototype-vla-bound.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces the two 32-bit entries `low` (vtop[-1]) and `high` (vtop[0]) with one 64-bit entry of type `t`
equal to `(high << 32) | (uint32_t)low`.

**Needs.**
1. The low word enters the result zero-extended, for every consumer of the IR (backend and folders).
2. The high word's shift by 32 is done in 64 bits.
3. An operand classed as a constant is a plain number: not an lvalue and not a symbol address.
4. Every operand is a vreg or a constant; otherwise the stack is still popped to one entry.
5. An operand marked VT_LOCAL without VT_LVAL really holds a value, not the address of the local.
6. The result vreg is marked 64-bit.
7. The operands' vregs are not redefined or coalesced away by the instructions emitted here or by earlier splits.
8. Both-constant folding forms the 64-bit value from the two low 32-bit halves.

**Checked by.**
1. Line 289 (ZEXT, high == 0 only). Line 320: NOTHING for a signed `low` (broken: both reports).
2. Lines 308-311 type only the destination 64-bit; the source `high` stays 32-bit. NOTHING on the operand itself.
3. NOTHING (lines 237-238 test only VT_VALMASK, not VT_LVAL or VT_SYM). Callers: `cast.c: gen_cast` runs `gv`,
   `load.c: gv_dup` and `longlong.c: gen_opl` pass `lexpand` temps, `fp2.c` passes a builtin result and `vpushi(0)`.
4. Line 243 tests it, but the else path leaves the stack unpopped (report for the no-IR case).
5. NOTHING (line 262 assumes it); lines 263 and 266 never ran.
6. Lines 271-272.
7. NOTHING here (see lexpand-coalesce-destroys-shared-vreg.md, a `lexpand` fault).
8. Line 248.

**Tried.**
- 1: `x++` on signed long long with low bit 31 set, constant-propagated (out/d.c, out/h.c, out/i.c, out/e.c): hits.
- 2: casts, `*`, `x++`/`x--`, `?:`, bit-field post-inc (out/a.c, out/b.c, out/c.c): no difference traced to the shift.
- 3: global operands in casts and `*=` (out/a.c, out/c.c): same.
- 5: pointer cast to long long (out/c.c): lines 263/266 not reached.
- 7: post-inc and `?:` through `gv_dup` (out/b.c, out/r2.c, out/j.c): same.

**Open.**  Lines 248-254, 263, 266 never ran; no caller seems able to reach them. Needs 2, 3, 5 and 7 are attacked,
not guarded. `ssa:fold` path seen only with sccp and known_bits disabled.

## `try_emit_widening_mul64`

- hash: 44f43fdd83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  If both 64-bit operands on the vstack are single-def TEMPs made by gen_cast's 32->64 ZEXT or SHL(SAR(low,31),32)|low pattern, with the same signedness, replaces them by their 32-bit sources and emits one UMULL/SMULL.

**Needs.**
1. Both operands are 64-bit, non-constant, IR-tracked.
2. The extension's source vreg still holds, at the multiply, the value it had at the extension (no redefinition between).
3. The ZEXT source is 32-bit (not a narrower or wider value); the OR/SHL/SAR pattern really is a sign extension of `low`.
4. Same signedness class on both sides (UMULL for zext, SMULL for sext).
5. The source operand is a plain vreg value, not a dereference.

**Checked by.**
1. lines 446-457.
2. NOTHING in this function; guaranteed only by C sequencing (a write to the same variable inside the other operand is UB), and the TEMP/single-def test in detect_ll_ext_provenance (l.352).
3. detect_ll_ext_provenance: irop_is_64bit (l.370, 426), shift counts 32 / 31 (l.401, 416), sar_src_vr == low_vr (l.423).
4. l.462-471.
5. gen_cast loads lvalues before ZEXT (w3.c: loads through pointers, globals, bitfields, volatile all agree).

**Tried.**  2: the only way to break it needs an unsequenced write, so no valid program found (w2.c with `a=7` after `u64 x=a` is stored in a VAR, so it is not matched). w1/w2/w3: signed/unsigned/char/short/bitfield/volatile/pointer/loop/?: operands at all levels: same. Narrow sources are the lbuild report's territory (sign-extended low word).

**Open.**  Operands whose low source is a VAR modified by a call through a pointer cannot be built without taking the address. Not examined: ZEXT sources produced by inlined or optimized-in-frontend code.

## `ll_div_const`

- hash: 976a1803a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds a constant SValue (no vreg) of the given type holding `value`.
**Needs.**  none beyond the types.
**Checked by.**  trivial.
**Tried.**  nothing needed.
**Open.**  nothing.

## `ll_div_emit`

- hash: 48f1036b4f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Emits one IR op `op a, b` into a fresh temp vreg of `type` (marked 64-bit when type is long long) and returns that temp.

**Needs.**
1. The op's operands are typed consistently with `type` (callers' business).
2. A fresh temp is single-def, so later folders can rely on it.
3. 64-bit result vregs are flagged 64-bit.

**Checked by.**
1. callers: ll_div_mulhi, try_emit_const_sdiv64_pow2, try_emit_const_udiv64 (types given explicitly).
2. tcc_ir_get_vreg_temp allocates a new vreg each call.
3. l.515-516.

**Tried.**  d1.c, d2.c, u1.c: all quotient/remainder paths ran every line, at all levels: same.
**Open.**  Operand `a`/`b` with the VT_LVAL flag (ASSIGN from memory) worked in tests (volatile, global array, pointer deref).

## `ll_div_high`

- hash: 8dcc90d6f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns `value >> 32` as an unsigned 64-bit temp (logical shift).
**Needs.**  none beyond the types.
**Checked by.**  SHR is logical: l.523.
**Tried.**  u1.c exercised it through ll_div_mulhi: same.
**Open.**  nothing.

## `ll_div_low`

- hash: 350414ccc9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the low 32 bits of a 64-bit value as an unsigned int temp (ASSIGN with a narrower dest type truncates).
**Needs.**  ASSIGN to a 32-bit dest takes the low word of a 64-bit source.
**Checked by.**  l.528 (relies on backend ASSIGN narrowing).
**Tried.**  u1.c: same at all levels.
**Open.**  nothing.

## `ll_div_mulhi`

- hash: bd65a3ba14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the high 64 bits of n * magic (unsigned 64x64) from four UMULL partial products with carry.

**Needs.**
1. p00, p01, p10, p11 are the 32x32->64 products of the limbs.
2. carry = hi(p00) + lo(p01) + lo(p10) fits in 64 bits (max 3*(2^32-1)).
3. result = p11 + hi(p01) + hi(p10) + hi(carry), no overflow in 64 bits (true product high word).
4. lo01/lo10 are zero-extended before the add.

**Checked by.**
1. l.537-540.
2. arithmetic: three terms < 2^32.
3. arithmetic: it is the exact high part of a 128-bit product.
4. l.542-543 explicit ZEXT.

**Tried.**  u1.c: divisors 3,5,7,10,641,1e9+7,2^36-1,2^63+1,2^64-1, 0x123456789abcdef, 2^32+1 on edge dividends: same at all levels.
**Open.**  nothing.

## `try_emit_const_sdiv64_pow2`

- hash: c252e0b1f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites signed 64-bit `x / +-2^n` and `x % +-2^n` (n>=1) into SAR/SHR/ADD/AND/SUB sequences, replacing the two vstack operands by the result; returns 1 if it did.

**Needs.**
1. Only at -O1+, not -Os, code actually generated, divisor a pure constant without vreg.
2. Both operands signed.
3. Divisor not 0, not INT64_MIN, magnitude a power of two >= 2.
4. Bias (x>>63)>>>(64-n) added before the arithmetic shift; negated for negative divisor; remainder = x - ((x+bias) & -2^n).
5. prevent_coalescing restored.

**Checked by.**
1. l.627-628.
2. l.629.
3. l.632-637.
4. l.644-658 (matches the comment's formulas).
5. l.642, 660.

**Tried.**  d1.c, d2.c: divisors 2, 4, -8, 2^10, 2^31, 2^32, 2^62, -2, -2^62, -2^32 for / and % on edge values (INT64_MIN, -1, +-max), compound assignment, volatile, global array, int-promoted operands, loops: same. Lines 633 and 637 (INT64_MIN divisor, non-power-of-two) were not reached, they only return 0.
**Open.**  nothing.

## `try_emit_const_udiv64`

- hash: ad5d105568
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For an optimised build, rewrites a 64-bit unsigned `/` or `%` by a nonzero constant into IR (shift/mask for powers of two, otherwise a 128-bit multiply-high by a reciprocal and a multiply-back for `%`) and returns 1; otherwise returns 0 and the libcall is used.

**Needs.**
1. Only applies when IR exists, -O>0, not -Os, code is really emitted, and the divisor is a plain constant (no lval, symbol or vreg).
2. Divisor d != 0 (no rewrite of division by zero).
3. shift = floor(log2 d) is right; the power-of-two test `d & (d-1)` is right, including d=1 and d=2^63.
4. The reciprocal loop yields floor(2^(64+shift)/d) with no overflow of `rem`; the "add" case test and the doubled magic (`twice` wrap) follow libdivide's u64 algorithm; `++magic` wraps correctly.
5. mulhi: the four 32x32 partial products are summed with no lost carry (carry <= 3*2^32 fits in 64 bits); lo parts are zero-extended.
6. add-case: (((n - q) >> 1) + q) >> shift is computed in 64 bits without overflow.
7. Remainder: n - q*d uses the low 64 bits of q*d (ql*dl full + (ql*dh + qh*dl) << 32); pow2 remainder is n & (d-1).
8. The divisor's c.i holds the full 64-bit zero-extended value of an unsigned constant (e.g. (u)-1, 0xffffffffu).
9. prevent_coalescing is restored and vstack left with one result (the dividend popped, divisor replaced) on all paths.
10. The dividend (vtop[-1]) may be any lvalue/const/register: it is copied once by the first ASSIGN so it is read once.

**Checked by.**
1. longlong.c:553-555.
2. longlong.c:558.
3. longlong.c:563-565, 599.
4. longlong.c:566-581 (read against libdivide; not proven beyond the test sweep).
5. ll_div_mulhi 534-548 (read; tests).
6. longlong.c:591-593 (read; tests).
7. longlong.c:600-611.
8. NOTHING in this function: relies on the caller's constant conversion (tested via (u)-1, -1LL, 0xffffffffu: same).
9. longlong.c:584-585, 614-616 (single exit after the guard).
10. longlong.c:586 (ASSIGN copy).

**Tried.**
- out/a1.c: 24 divisors (1, 2^k, 2^k+1, 2^63±1, UINT64_MAX, 1e12 ...) x 22 dividends, / and %: same, 55/56 lines.
- out/a2.c: (u)-1, -1LL, 0xffffffffu divisors; volatile/global/bitfield/struct dividends; chained and compound ops; zero-extended 32-bit dividends; comparisons: same.
- out/b0-b2.c: ~190 generated divisors (2^k-1, 2^k, 2^k+1, 2^k+2, random per bit-width) with edge dividends and the largest multiple of d (and minus 1): same.
- out/c1.c: static initialisers, dead branches, sizeof, register const divisor, switch/loop/array contexts: same (line 559, d==0, unreachable on valid code).

**Open.**  -Os path (line 553) not run (judge has no -Os level). Line 559 (d == 0) not reachable with a valid program. 64-bit divisors with the signed type go through other functions; not reviewed. No bug found: weak only on what random divisors can't prove (reciprocal correctness rests on reading against libdivide plus ~210 divisors).

## `detect_ll_ext_provenance`

- hash: 6291f2f6c5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `1` if `vr` is a single-definition `TEMP` produced directly by a 32->64 `TCCIR_OP_ZEXT`, `2` if produced directly by `OR(SHL(SAR(low, 31), 32), low)` on a 32-bit `low`, or `0` otherwise, writing the 32-bit source vreg to `*out_low_vr`.

**Needs.**
1. `vr` must be a valid single-definition `TEMP` vreg so its single textual def reaches `try_emit_widening_mul64` along all paths.
2. In the `ZEXT` path, `s1` must be a 32-bit value in a vreg (not 64-bit, not `is_lval`/memory dereference, not a `VAR`/`PARAM` modified before `*`).
3. In the `OR` path, `or_s1`, `or_s2`, `shl_s1`, and `sar_s1` must be 32-bit (for `low`/`sar_s1`) vreg values (not `is_lval`/memory dereferences), and `shifted_vr`, `high_vr`, and `low_vr` must keep their values from `sar_def` through `def` to `*` (`single_def` `TEMP` or provably unmodified).
4. `SHL` must shift by literal `32` and `SAR` by literal `31` of the exact `low_vr` operand.
5. Group agreement with caller `try_emit_widening_mul64` (`longlong.c:440-494`): replacing `(p1, p2)` with `UMULL`/`SMULL` on `(low1, low2)` must preserve both the 64-bit product bits and the C expression's signedness `t`.

**Checked by.**
1. `longlong.c:350-354` checks `ir`, `vr >= 0`, `TCCIR_VREG_TYPE_TEMP`, and `tcc_ir_vreg_has_single_def(ir, vr)`.
2. `longlong.c:370-374` checks `!irop_is_64bit(s1)` and `s_vr >= 0`; NOTHING checks `!s1.is_lval` or that `s_vr` is not a `VAR`/`PARAM` modified before `*` (protected in practice because `gen_cast` calls `gv(RC_INT)` first and `*` operands are unsequenced in valid C).
3. `longlong.c:383-427` checks `vreg >= 0`, `!irop_is_64bit`, `sar_src_vr == low_vr`; NOTHING checks `!is_lval` on `or_s1`/`or_s2`/`sar_s1` or `single_def`/`TEMP` on `shifted_vr`/`high_vr`/`low_vr`.
4. `longlong.c:398-402, 413-417` check immediate `32` and `31`, and `sar_src_vr == low_vr` (`line 423`).
5. `try_emit_widening_mul64` (`longlong.c:473-492`) sets `vtop->type.t = dest_t` (`VT_LLONG | VT_UNSIGNED` for `ZEXT`, `VT_LLONG` for `OR`) and ignores `t` (`(void)t;`), which disagrees with `t` on `(int64_t)(uint64_t)a * (int64_t)(uint64_t)b`; however, caller `op.c:1363` immediately overwrites `vtop->type.t = t`.

**Tried.**
- `out/p01_mul64_sign.c` (`(int64_t)(uint64_t)a * (int64_t)(uint64_t)b > -1LL` / `/ -2LL`, `(uint64_t)(int64_t)a * (uint64_t)(int64_t)b > 100ULL` / `>> 1`): `same`.
- `out/p02_mul64_cov.c` (`32x32`, `16x8`, mixed `u*s`, `?:` phi, `*p * *q`): `same`.
- `out/p07_mul64_edges.c` (signed `int8_t`/`int16_t` widened to `uint64_t`, bitfields, `_BitInt(5)`, `(x = a+3) * (y = b+4)`): `same` (`55/70` lines covered).
- `out/p13_mul64_or_mismatch.c` (non-matching `SHL`/`SAR` `OR` patterns): `same`.

**Open.**
Nothing open; `irop_is_64bit(s1)` in `ZEXT` and `irop_is_64bit` / `sar_src_vr` mismatches are defensive guards not triggered by valid C `gen_cast` sequences.
