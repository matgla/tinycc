# lib/armeabi_divmod.S

## `__aeabi_uldivmod`

- hash: a579f729a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns unsigned 64/64 quotient in r0:r1 and remainder in r2:r3 (AEABI), by a UDIV fast path or by calling the C helper with output slots on the stack.

**Needs.**
1. Both high words zero and divisor nonzero for the fast path (else the helper handles it, incl. divide by zero).
2. r0-r3 untouched when the helper is called, and the four result pointers pushed in order qlo,qhi,rlo,rhi (helper args 5-8).
3. sp stays 8-byte aligned at the bl: 16 (push) + 16 (slots) + 16 (pointers) = 48.
4. Fast path: r1 = 0 on exit (quotient high) and r3 = 0 (remainder high).

**Checked by.**
1. lines 35-38 (orrs/bne, cmp/beq).
2. lines 46-60 against armeabi.c: __tcc_aeabi_uldivmod_helper signature (n_lo,n_hi,d_lo,d_hi,*q_lo,*q_hi,*r_lo,*r_hi).
3. lines 46-47,52-58,69-70.
4. line 35-36 gives r1=0; line 42 sets r3.

**Tried.**  out/t1.c: 10x9 unsigned operand pairs around 2^31, 2^32, 2^63, 2^64-1; judged same, all 28 lines ran. Fast path itself depends on __ARM_ARCH_EXT_IDIV__ of the runtime build (not checked).

**Open.**  Whether the runtime is built with __ARM_ARCH_EXT_IDIV__ (fast path coverage).

## `__aeabi_ldivmod`

- hash: 2b48ab8f16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Signed 64/64 divide, quotient r0:r1, remainder r2:r3, same wrapper as the unsigned one with the signed helper.

**Needs.**
1. Fast path: hi words both zero means both operands non-negative, so UDIV is the right signed result (orrs on r1|r3).
2. Same register, pointer-order and alignment conditions as __aeabi_uldivmod.
3. Divisor zero goes to the helper.

**Checked by.**
1. lines 80-83: orrs ip,r1,r3 is zero only when both are non-negative 32-bit values.
2. lines 91-105, helper in armeabi.c:478 (negates via u64_neg, unsigned helper, negates back).
3. lines 82-83.

**Tried.**  out/t1.c: 13x13 signed pairs, incl. INT64_MIN/1, +-2^31, +-2^32, mixed signs; same. INT64_MIN/-1 skipped (UB in C); the helper wraps it to INT64_MIN.

**Open.**  Whether the runtime is built with __ARM_ARCH_EXT_IDIV__ (fast path coverage).

## `__aeabi_ulmod`

- hash: 13775bfb25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Unsigned 64-bit remainder returned in r0:r1 (non-AEABI name; value_tracking.c knows it).

**Needs.**
1. Fast path: r1 = 0 on exit as the high word of the remainder (the orrs guarantees it).
2. Helper pointer slots, alignment as for uldivmod.
3. Remainder is read from slots 2,3 (offsets 8,12).

**Checked by.**
1. line 125 (r1|r3 = 0, r1 unchanged).
2. lines 134-148, 155-156.
3. lines 152-153.

**Tried.**  out/t1.c: tcc does lower 64-bit unsigned % to __aeabi_ulmod (longlong.c:695 TOK___umoddi3, mapped by arm-thumb-defs.h:206; the .o calls __aeabi_ulmod), so t1.c's tcc runs went through it with output equal; the judge's line counts did not see it because its coverage build compiles the program with arm-none-eabi-gcc, which calls __aeabi_uldivmod. out/t2.c (verifier-added) calls __aeabi_ulmod directly: 24 of 24 lines ran, same.

**Open.**  The fast-path lines ran in the gcc-built coverage runtime (__ARM_ARCH_EXT_IDIV__ set there); whether the tcc-built libtcc1 defines it was not checked.

## `__aeabi_lmod`

- hash: adc87f5421
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Signed 64-bit remainder returned in r0:r1 (sign of the dividend).

**Needs.**
1. Fast path as in ldivmod (both non-negative).
2. Helper and slot conditions as for the other three.
3. Remainder taken from offsets 8,12; sign applied by the helper (r_neg from the dividend).

**Checked by.**
1. line 166.
2. lines 175-189.
3. lines 193-194; armeabi.c:478-501.

**Tried.**  out/t1.c: tcc lowers signed 64-bit % to __aeabi_lmod (longlong.c:690, arm-thumb-defs.h:204), so tcc runs went through it, output equal; the gcc coverage build does not call it. out/t2.c (verifier-added) calls __aeabi_lmod directly: 24 of 24 lines ran, same.

**Open.**  The fast-path lines ran in the gcc-built coverage runtime (__ARM_ARCH_EXT_IDIV__ set there); whether the tcc-built libtcc1 defines it was not checked.
