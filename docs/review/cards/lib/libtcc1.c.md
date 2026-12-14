# lib/libtcc1.c

## `__udivmoddi4`

- hash: e48238b8a0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Unsigned 64/64 division from two 32-bit words (GCC libgcc2 algorithm): returns the quotient and, when rp != 0, stores the remainder through it. It is compiled only for i386 (lib/libtcc1.c:110 `#if !defined __x86_64__ && !defined __arm__ && !defined __riscv`, closed at 481).

**Needs.**
1. The function is compiled for the target at all (otherwise nothing here runs and the ARM/x86_64 targets use another implementation).
2. udiv_qrnnd, umul_ppmm, sub_ddmmss and count_leading_zeros are defined and have the n1 < d precondition (divl faults otherwise).
3. d1 == 0, d0 > n1: one divl is enough, q1 = 0, remainder n0.
4. d1 == 0, d0 <= n1: two-step divide with n1 reduced first; d0 == 0 divides by zero on purpose.
5. d1 != 0, d1 > n1: q = 0, remainder = n.
6. d1 != 0, d1 <= n1, top bit of d1 set (bm == 0): q0 is 0 or 1 and the subtraction gives the remainder.
7. d1 != 0, bm != 0: shifts by bm and b = 32 - bm are in 1..31; q0 is at most one too large and the correction fixes it; the remainder is un-normalized.
8. rp == 0 is never dereferenced.
9. q1, q0 are assigned on every path before line 359.
10. UDIV_NEEDS_NORMALIZATION is not defined for i386, so the branch at 198-272 is not used.

**Checked by.**
1. NOTHING for ARM/x86_64: the guard at 110 excludes them. The judge says "missed: not compiled for the target (preprocessor guard)".
2. libtcc1.c:113-141 (i386 only); the n1 < d precondition holds by the branches at 168, 276 and 336.
3. 168-176 (d0 > n1).
4. 181-185 (n1 reduced by the first udiv_qrnnd).
5. 276-289.
6. 306-321.
7. 328-354 (standard libgcc2 sequence; bm != 0 at 296 so b is 1..31).
8. 190, 284, 316, 348.
9. All four branches set q0 and q1 (173, 185, 280-281, 308-314, 345).
10. Not set anywhere in the file.

**Tried.**
- Condition 1: out/div1.c (64-bit /, % signed and unsigned over 64 operand pairs). Verdict "missed": no function reached a quarter of its lines. On the target, / and % compile to the runtime in armeabi.c / armeabi_divmod.S, not to this function. I could not run it, so conditions 2-9 are read only: I found no deviation from libgcc2 by reading.

**Open.**
- Weak: the code did not run. This function is dead on ARM and x86_64. Only an i386 build of libtcc1 would use it, and I had no i386 tcc to test with.
- armeabi.c:267 (the function actually used on ARM) is not reviewed here.

## `__divdi3`

- hash: 8fdb754d4c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Signed 64-bit division via unsigned __udivmoddi4 with sign fixup.

**Needs.**
1. u,v arbitrary (v==0 is intentional trap in __udivmoddi4)
2. __negdi2 correct, result of INT64_MIN negation wraps

**Checked by.**
Compiled only `#if !x86_64 && !arm && !riscv` (l.110): never built for ARM Thumb-2, ARM uses lib/armeabi.c. Sign flag c toggled for each negative operand (l.375-382), negated at l.384. Not run by the judge.

**Tried.**  Not built for ARM (lib/libtcc1.c l.110 excludes __arm__); no program can reach it with armv8m-tcc.

**Open.**  unreachable: compiled only under `#if !defined __x86_64__ && !defined __arm__ && !defined __riscv` (lib/libtcc1.c:110-481); armv8m-tcc defines `__arm__` (soft and hard float libtcc1), x86_64-tcc defines `__x86_64__`, so no judged target's libtcc1.a contains it (ARM 64-bit division/shifts go to lib/armeabi.c, x86_64 does them inline). Not executed on the target; v==0 and -2^63/-1 are not valid C anyway.

## `__moddi3`

- hash: 309d566d64
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Signed remainder; sign follows the dividend.

**Needs.**
1. same as __divdi3
2. remainder sign = dividend sign

**Checked by.**
c set only for u (l.398-401), v negated l.402; result negated l.406. Not built on ARM (l.110).

**Tried.**  Not built for ARM (lib/libtcc1.c l.110 excludes __arm__); no program can reach it with armv8m-tcc.

**Open.**  unreachable: compiled only under `#if !defined __x86_64__ && !defined __arm__ && !defined __riscv` (lib/libtcc1.c:110-481); armv8m-tcc defines `__arm__` (soft and hard float libtcc1), x86_64-tcc defines `__x86_64__`, so no judged target's libtcc1.a contains it (ARM 64-bit division/shifts go to lib/armeabi.c, x86_64 does them inline). not run on ARM

## `__udivdi3`

- hash: ce33a31377
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Unsigned quotient via __udivmoddi4.

**Needs.**
1. none beyond the types

**Checked by.**
1. -

**Tried.**  none (trivial).

**Open.**  unreachable: compiled only under `#if !defined __x86_64__ && !defined __arm__ && !defined __riscv` (lib/libtcc1.c:110-481); armv8m-tcc defines `__arm__` (soft and hard float libtcc1), x86_64-tcc defines `__x86_64__`, so no judged target's libtcc1.a contains it (ARM 64-bit division/shifts go to lib/armeabi.c, x86_64 does them inline). nothing

## `__umoddi3`

- hash: b455d16d86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Unsigned remainder via __udivmoddi4.

**Needs.**
1. none beyond the types

**Checked by.**
1. -

**Tried.**  none (trivial).

**Open.**  unreachable: compiled only under `#if !defined __x86_64__ && !defined __arm__ && !defined __riscv` (lib/libtcc1.c:110-481); armv8m-tcc defines `__arm__` (soft and hard float libtcc1), x86_64-tcc defines `__x86_64__`, so no judged target's libtcc1.a contains it (ARM 64-bit division/shifts go to lib/armeabi.c, x86_64 does them inline). nothing

## `__ashrdi3`

- hash: fb5e677f0c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Arithmetic shift right of a 64-bit pair.

**Needs.**
1. 0 <= b < 64 (caller/C guarantees)

**Checked by.**
b>=32 and b!=0 branches l.430-436; b==0 excluded to avoid shift by 32. Not built on ARM (l.110).

**Tried.**  Not built for ARM (lib/libtcc1.c l.110 excludes __arm__); no program can reach it with armv8m-tcc.

**Open.**  unreachable: compiled only under `#if !defined __x86_64__ && !defined __arm__ && !defined __riscv` (lib/libtcc1.c:110-481); armv8m-tcc defines `__arm__` (soft and hard float libtcc1), x86_64-tcc defines `__x86_64__`, so no judged target's libtcc1.a contains it (ARM 64-bit division/shifts go to lib/armeabi.c, x86_64 does them inline). Shift counts >= 64 are UB in C.

## `__lshrdi3`

- hash: 099704a0de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Logical shift right of a 64-bit pair.

**Needs.**
1. 0 <= b < 64

**Checked by.**
same structure as __ashrdi3; high<<(32-b) with b in 1..31 fine. Not built on ARM.

**Tried.**  Not built for ARM (lib/libtcc1.c l.110 excludes __arm__); no program can reach it with armv8m-tcc.

**Open.**  unreachable: compiled only under `#if !defined __x86_64__ && !defined __arm__ && !defined __riscv` (lib/libtcc1.c:110-481); armv8m-tcc defines `__arm__` (soft and hard float libtcc1), x86_64-tcc defines `__x86_64__`, so no judged target's libtcc1.a contains it (ARM 64-bit division/shifts go to lib/armeabi.c, x86_64 does them inline). UB for b>=64.

## `__ashldi3`

- hash: b06769ab60
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Shift left of a 64-bit pair.

**Needs.**
1. 0 <= b < 64

**Checked by.**
same structure; Not built on ARM.

**Tried.**  Not built for ARM (lib/libtcc1.c l.110 excludes __arm__); no program can reach it with armv8m-tcc.

**Open.**  unreachable: compiled only under `#if !defined __x86_64__ && !defined __arm__ && !defined __riscv` (lib/libtcc1.c:110-481); armv8m-tcc defines `__arm__` (soft and hard float libtcc1), x86_64-tcc defines `__x86_64__`, so no judged target's libtcc1.a contains it (ARM 64-bit division/shifts go to lib/armeabi.c, x86_64 does them inline). UB for b>=64.

## `__floatundisf`

- hash: 227337a045
- status: draft
- report: libtcc1-floatundisf-floatundidf-double-rounding.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts an unsigned 64-bit value to float; if the top bit is set it converts the signed reinterpretation to XFtype, adds 2^64, then narrows.

**Needs.**
1. For a >= 2^63, (XFtype)(signed)a + 2^64 equals a exactly (needs a 64-bit mantissa in XFtype).
2. The final narrowing is the only rounding.
3. The function is built for the target.

**Checked by.**  1. NOTHING in the code; true for x87 long double, false where long double is a double (ARM).
2. Follows from 1; where 1 fails it is the open report.
3. Built on every target: the `#if !defined __x86_64__ && !defined __arm__ && !defined __riscv` of line 110 ends at line 481 (`#endif /* !__x86_64__ */`), before the function (line 484); the ARM runtime (libtcc1.a) has it.

**Tried.**  Sonnet wrote no program (believed it unbuilt on ARM). Verifier: out/fu.c calls it directly with 0x8000008000000001: `o0`, tcc gives 0x1p+63 at every level, hosts 0x1.000002p+63: the known report libtcc1-floatundisf-floatundidf-double-rounding.md.

**Open.**  Nothing beyond the known report.

## `__floatundidf`

- hash: c2d386ef0e
- status: draft
- report: libtcc1-floatundisf-floatundidf-double-rounding.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Same as `__floatundisf` but narrowing to double.

**Needs.**
1. For a >= 2^63, (XFtype)(signed)a + 2^64 equals a exactly.
2. The narrowing is the only rounding.
3. The function is built for the target.

**Checked by.**  1. NOTHING in the code; true for x87 only.
2. Follows from 1; otherwise the open report.
3. Built on every target (line 110's #if ends at 481; the function is at 499).

**Tried.**  Verifier: out/fu.c with 0x8000000000000401: `o0`, tcc 0x1p+63, hosts 0x1.0000000000001p+63: the known report.

**Open.**  Nothing beyond the known report.

## `__floatundixf`

- hash: a5584a7ff9
- status: draft
- report: libtcc1-floatundisf-floatundidf-double-rounding.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts an unsigned 64-bit value to long double, via signed conversion plus 2^64 when the top bit is set.

**Needs.**
1. For a >= 2^63 the sum is exact: the result is below 2^64, so a 64-bit mantissa holds it.
2. Built for the target.

**Checked by.**  1. NOTHING: line 520 picks the path, and with a 64-bit mantissa (x87) the sum is exact; on ARM long double is the 53-bit double, so `(XFtype)uu.ll` already rounds and the add rounds again (the known report names __floatundixf too).
2. Built on every target (line 110's #if ends at 481; the function is at 514).

**Tried.**  Verifier: out/fu.c, `(double)__floatundixf(0x8000000000000401)`: `o0`, tcc 0x1p+63, hosts 0x1.0000000000001p+63: the known report.

**Open.**  Nothing beyond the known report.

## `__fixunssfdi`

- hash: 4baa43222a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Truncate a float to unsigned 64-bit by shifting the mantissa; 1<<63 on overflow, -l for negative input.

**Needs.**
1. exp>= overflow threshold returns saturated value
2. shifts stay in 0..63
3. zero/denormal return 0

**Checked by.**
1. l.543 / l.577 (exp>=41 / >=12, mantissa<2^24 / 2^53 so exp 40/11 still fits 64 bit).
2. exp in [0,40] / [0,11] for left shift, [-23,-1] / [-52,-1] for right shift.
3. zero l.537/571; denormals have exp<=-151/-1075 -> falls to return 0.

**Tried.**  out/fx.c (verifier) calls __floatundixf, __fixunssfdi, __fixsfdi, __fixunsdfdi and __fixdfdi directly (zero, -0, fractions, 2^24-1, 2^40, values just below 2^63 and 2^64, negatives down to -2^63, float/double subnormals): tcc -O0 and -O1 print the hosts' output (tcc_run); the judge says `missed` because it measures no lines of lib/.

**Open.**  Inputs outside the 64-bit range are UB in C; not run.

## `__fixsfdi`

- hash: 9a024b5a32
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Signed float->long long: converts |a| with __fixunssfdi, negates if a<0.

**Needs.**
1. |a| < 2^63 (C requirement)
2. -2^63 handled

**Checked by.**
1. caller (C semantics UB otherwise).
2. -2^63: |a|=2^63 gives exactly 1<<63 from __fixunssfdi, -ret = -2^63, correct.

**Tried.**  out/fx.c (verifier) calls __floatundixf, __fixunssfdi, __fixsfdi, __fixunsdfdi and __fixdfdi directly (zero, -0, fractions, 2^24-1, 2^40, values just below 2^63 and 2^64, negatives down to -2^63, float/double subnormals): tcc -O0 and -O1 print the hosts' output (tcc_run); the judge says `missed` because it measures no lines of lib/.

**Open.**  Not run on the judge; reasoning only.

## `__fixunsdfdi`

- hash: d9d5e0e773
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Truncate a double to unsigned 64-bit by shifting the mantissa; 1<<63 on overflow, -l for negative input.

**Needs.**
1. exp>= overflow threshold returns saturated value
2. shifts stay in 0..63
3. zero/denormal return 0

**Checked by.**
1. l.543 / l.577 (exp>=41 / >=12, mantissa<2^24 / 2^53 so exp 40/11 still fits 64 bit).
2. exp in [0,40] / [0,11] for left shift, [-23,-1] / [-52,-1] for right shift.
3. zero l.537/571; denormals have exp<=-151/-1075 -> falls to return 0.

**Tried.**  out/fx.c (verifier) calls __floatundixf, __fixunssfdi, __fixsfdi, __fixunsdfdi and __fixdfdi directly (zero, -0, fractions, 2^24-1, 2^40, values just below 2^63 and 2^64, negatives down to -2^63, float/double subnormals): tcc -O0 and -O1 print the hosts' output (tcc_run); the judge says `missed` because it measures no lines of lib/.

**Open.**  Inputs outside the 64-bit range are UB in C; not run.

## `__fixdfdi`

- hash: ab648319b0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Signed double->long long: converts |a| with __fixunsdfdi, negates if a<0.

**Needs.**
1. |a| < 2^63 (C requirement)
2. -2^63 handled

**Checked by.**
1. caller (C semantics UB otherwise).
2. -2^63: |a|=2^63 gives exactly 1<<63 from __fixunsdfdi, -ret = -2^63, correct.

**Tried.**  out/fx.c (verifier) calls __floatundixf, __fixunssfdi, __fixsfdi, __fixunsdfdi and __fixdfdi directly (zero, -0, fractions, 2^24-1, 2^40, values just below 2^63 and 2^64, negatives down to -2^63, float/double subnormals): tcc -O0 and -O1 print the hosts' output (tcc_run); the judge says `missed` because it measures no lines of lib/.

**Open.**  Not run on the judge; reasoning only.

## `__fixunsxfdi`

- hash: d0f8f33f6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Truncate long double (x87 80-bit layout) to unsigned 64-bit.

**Needs.**
1. 80-bit layout with explicit integer bit
2. exp<=0 else saturate
3. -64<=exp

**Checked by.**
1. NOTHING needed on ARM: compiled only `#ifndef __arm__` (l.597).
2. l.611
3. l.613

**Tried.**  Not built for ARM.

**Open.**  unreachable: built only `#ifndef __arm__` (lib/libtcc1.c:597), so absent from the armv8m soft/hard libtcc1; in x86_64-tcc's libtcc1.a it exists but nothing calls it: TOK___fixunsxfdi / TOK___fixxfdi are only declared (source/frontend/tcctok.h:562, 624), no generator emits them (x86_64 converts long double inline), and its only caller __fixxfdi (lib/libtcc1.c:624) is itself unreferenced; a program could reach it only by calling the reserved name directly, and this pack's judge is the ARM one.

## `__fixxfdi`

- hash: 9594e66989
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts a long double to long long, truncating toward zero, by negating the argument when negative and using `__fixunsxfdi`.

**Needs.**
1. The value is in long long range (else UB in C; here it saturates to 2^63 or LLONG_MIN).
2. `__fixunsxfdi` truncates correctly: exponent arithmetic with EXCESSLD=16382, so 2^63 gives exp 0 and no shift, and exp < -63 gives 0.
3. The negation is wraparound-safe: `-ret` on a long long from a value of 2^63 is LLONG_MIN in practice.
4. NaN: the comparison `a1 >= 0` is false, so it takes `-a1` and the NaN reaches the helper (the result is unspecified anyway).
5. Built only where not ARM (line 597).

**Checked by.**
1. NOTHING (range left to the caller; C leaves it undefined).
2. Lines 609-615 (hand-checked: 2^63 -> exp 0; 2^64 -> exp 1 -> 2^63; 0.5 -> 0).
3. NOTHING in the code; 2^63 as unsigned converted to long long is implementation-defined and works on two's-complement hosts.
4. NOTHING.
5. Line 597 `#ifndef __arm__`.

**Tried.**  I wrote a program that compares `__fixxfdi` against `(long long)x` on edge values. The judge rejected it because the host linkers lack `__fixxfdi`, so it was never run. Only hand-checking was done. Verifier: the function is under `#ifndef __arm__` (lines 597-627), so the ARM runtime the judge measures (review_rtcov.py) does not contain it; no program can run it under this judge.

**Open.**  Not executed under any judge. Denormals and unnormals only reasoned about (they give 0).

## `__faststorefence`

- hash: 4f33268230
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial: emits `lock; orl $0,(%rsp)` as a full memory fence, MSVC x64 intrinsic, built only under `_WIN64`.

**Needs.**  none beyond the types.

**Checked by.**  Line 635 `#if defined _WIN64`.

**Tried.**  Nothing; under `#if defined _WIN64` (line 635), not in any runtime the judge builds, so no program can run it.

**Open.**  nothing
