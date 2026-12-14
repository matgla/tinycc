# source/frontend/gen/core/predicates.c

## `is_float`

- hash: 20542aa17c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns nonzero iff the base type is long double, double, float or the 128-bit QFLOAT.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  Trivial. VT_HALF/VT_BF16 are deliberately not float here (cast.c:381 says so). out/p1.c (added at verification) runs it: same.

**Open.**  nothing

## `is_integer_btype`

- hash: fd71ff8df2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns nonzero iff the base type is byte, bool, short, int or long long.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  Trivial; "no" for pointers, enums and half is the safe answer for its callers (objsize.c). out/p1.c (added at verification) runs it: same.

**Open.**  nothing

## `btype_size`

- hash: 61b53efb6c
- status: draft
- report: atomic-fetch-op-accepts-half-target.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the byte size of an integer, half, bf16 or pointer base type, and 0 for everything else, including float, double and long double.

**Needs.**  1. The 0 for float/double/ldouble/struct/void is only valid for callers that use it as "not an integer scalar".
2. A caller that reads nonzero as "integer" must exclude VT_HALF and VT_BF16 (size 2).

**Checked by.**  1. predicates.c:41-48 (explicit table).
2. NOTHING in atomic.c:463; objsize.c:478 and :1608 are guarded by is_integer_btype or compare against 1.

**Tried.**  atomic.c:463 with `_Float16 *` in __atomic_fetch_add: accepted silently (out/h2.c, judge o0; new bug atomic-fetch-op-accepts-half-target.md). Callers complex.c:43/358, primary.c:386 and alloc.c:373 read the code only; they take integer or fp-promoted types.

**Open.**  Whether a `__bf16 *` is also accepted (same cause, not run). Other callers in complex.c with half elements not run.

## `R_RET`

- hash: 7ac5f9a2f4
- status: draft
- report: atomic-aggregate-result-left-in-register.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns REG_IRET for a non-float type, else REG_FRET (REG_IRET for long double on RISC-V).

**Needs.**  1. is_float(t) matches the ABI: _Float16/__bf16 are not float here, so they return in the integer register.
2. Struct/complex returns do not come here.

**Checked by.**  1. NOTHING in R_RET itself; cast.c:381 documents that half is converted to a register value elsewhere.
2. call.c: callers choose the struct path before calling PUT_R_RET.

**Tried.**  Read only; no half-return program run. The only open report (atomic-aggregate-result-left-in-register.md) concerns the caller in atomic.c. out/p1.c (added at verification) runs it: same.

**Open.**  Half return path on the Thumb ABI not run.

## `PUT_R_RET`

- hash: fc29c32a4d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets sv->r to the return register of type t.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  Trivial wrapper of R_RET. out/p1.c (added at verification) runs it: same.

**Open.**  nothing

## `RC_RET`

- hash: c60370391f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the register class of the return register of t with the int/float flag stripped, or RC_FRET, or 0.

**Needs.**  1. R_RET gives a register index in range.
2. The multi-register caller (call.c:3424) shifts the class, so it must be a single-bit class.

**Checked by.**  1. predicates.c:76 range test.
2. NOTHING here; only struct calls go there, where the caller picks the type.

**Tried.**  Read only. out/p1.c (added at verification) runs it: same.

**Open.**  Class 0 result when reg_classes strips to nothing is not exercised.

## `RC_TYPE`

- hash: 17835a6d21
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns RC_FLOAT for a float type, else RC_INT.

**Needs.**  1. is_float agrees with what gv() can hold: half goes to RC_INT.

**Checked by.**  1. misc.c:239 and :373 callers; half values are widened before they reach here (cast.c:381).

**Tried.**  Read only. out/p1.c (added at verification) runs it: same.

**Open.**  nothing

## `ieee_finite`

- hash: fab25edfbe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 iff the double d is neither NaN nor infinity, by testing the exponent bits of the high word.

**Needs.**  1. int is 32-bit and the host is little-endian (p[1] is the high word).
2. Unsigned wrap: (hi | 0x800fffff) + 1 overflows to 0 exactly for exponent 0x7ff.

**Checked by.**  1. NOTHING (the XXX comment says so); the compiler is built little-endian only.
2. predicates.c:118, arithmetic checked by hand: exponent all ones gives 0xffffffff + 1 = 0, else bit 31 stays set.

**Tried.**  Hand check of the bit arithmetic; no program run on a big-endian host. out/p1.c (added at verification) runs it: same.

**Open.**  Big-endian host build.

## `test_lvalue`

- hash: 331364acf8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reports "lvalue expected" when vtop is not an lvalue.

**Needs.**  1. vstack non-empty.
2. VT_LVAL is the full lvalue test (bit-fields and register lvalues carry it).

**Checked by.**  1. NOTHING here; callers (inc, infix.c:640) have just parsed an operand.
2. predicates.c:128.

**Tried.**  Read only; a predicate whose failure is a diagnostic. out/p1.c (added at verification) runs it: same.

**Open.**  Whether a cast result keeping VT_LVAL is rejected by callers is not checked.

## `check_vstack`

- hash: e7559be959
- status: draft
- report: lbuild-without-ir-leaks-vstack-in-prototype-vla-bound.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Raises an internal error when the value stack is not empty at the end of a function.

**Needs.**  1. Called once vtop is at its resting position.

**Checked by.**  1. function.c:949 after the function body.

**Tried.**  Read only; the open report (lbuild-without-ir-leaks-vstack-in-prototype-vla-bound.md) is about a leak this check finds, not a fault of the check. out/p1.c (added at verification) runs it: same.

**Open.**  nothing
