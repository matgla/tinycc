# 7. binary128 `long double` (Linux aarch64)

[Plan index](README.md)

## Goal

Decided 2026-12-22: `long double` on Linux aarch64 is what glibc and gcc use,
IEEE 754 binary128 (113-bit significand, 15-bit exponent), 16 bytes, align 16,
passed in q registers.  `printf("%Lf")`, `strtold`, the `*l` functions of
libm and gcc-built objects agree with ours.  On macOS `long double` is
`double` (step 10): nothing here applies.

## Design

Follow the x87 path of x86_64 (2026-11-26) wherever it is about **storage**,
and the soft-float path of ARM wherever it is about **arithmetic**:

- Type: `LDOUBLE_SIZE 16`, `LDOUBLE_ALIGN 16`, `TYPE_IS_BINARY128_LDOUBLE`
  beside `TYPE_IS_X87_LDOUBLE`; step 0's `TCC_LDOUBLE_IN_MEMORY` covers both.
  `__LDBL_*` predefines from gcc's (`__LDBL_MANT_DIG__ 113`,
  `__LDBL_DIG__ 33`, `__LDBL_MIN_EXP__ (-16381)`, `__LDBL_MAX_EXP__ 16384`,
  `__LDBL_MAX__ 1.18973149535723176508575932662800702e+4932L`, ...).
- Values in memory: btype FLOAT64 with the operand's `ldbl` field set (as
  x87), `tcc_ir_restamp_ldouble`, 16-byte spill slots; `_Complex long double`
  32 bytes (`LS_REG_TYPE_COMPLEX_LDOUBLE`).
- Arithmetic: every op is a call to the libgcc-named helper, values passed in
  q0/q1, result in q0 (or w0 for compares):

| Op | Helper |
|---|---|
| `+ - * /` | `__addtf3`, `__subtf3`, `__multf3`, `__divtf3` |
| `-x` | inline: flip bit 127 (`eor` of the high half) |
| compares | `__eqtf2`, `__netf2`, `__lttf2`, `__letf2`, `__gttf2`, `__getf2`, `__unordtf2` |
| float/double -> | `__extendsftf2`, `__extenddftf2` |
| -> float/double | `__trunctfsf2`, `__trunctfdf2` |
| int <-> | `__floatsitf`, `__floatunsitf`, `__floatditf`, `__floatunditf`, `__fixtfsi`, `__fixunstfsi`, `__fixtfdi`, `__fixunstfdi`; `__int128`: `__floattitf`, `__floatuntitf`, `__fixtfti`, `__fixunstfti` |
| `_Complex long double` `*` `/` | `__multc3`, `__divtc3` |
| `fabsl`, `copysignl`, `signbit`, `isinf`, `isnan`, `isfinite` | inline on the high half |

- The FP branch-chain fold (`918_fp_compare_chains`) treats these helpers as
  it treats `__aeabi_[fd]cmp*`: one token convention.
- **Helpers are ours**: `lib/softquad.c`, a binary128 soft-float in plain C on
  `uint64_t` halves (round to nearest even; no FP exception flags; subnormals,
  infinities, NaNs exact), built into `aarch64-libtcc1.a` under the libgcc
  names.  Not linking the host libgcc keeps `aarch64-tcc` self-contained, as
  x86_64 does with `x86_64_libgcc.c`.  Its results are checked bit for bit
  against libgcc's on the Pi (random and edge operands, every helper).
- **Constant folding uses the same code**: `softquad.c` is also compiled
  into the compiler (`source/frontend/gen/op/float.c` calls it for binary128
  targets), so folding gives the runtime's bits on any host -- the x86_64
  dev box building the cross, gcc-built or tcc-built, and the Pi.  This
  replaces the "fold in the host's long double" rule
  (`frontend/gen/core/predicates.c:123`) for this target; the x87 rule stays.
- Parsing and printing constants: `strtold`-equivalent for binary128 in
  `softquad.c` (decimal -> binary128 correctly rounded; a big-integer
  algorithm, slow is fine: only literals), and printing for `-dump-ir` /
  diagnostics.

## ABI

- Scalar `long double`: a v register as q (NSRN), else the stack 16-aligned.
- HFA of `long double` (1-4 members): q registers.
- Varargs: from the FP save area (16 bytes a slot), as any FP argument.
- `_Complex long double`: an HFA of two -> q0, q1.

## TODO

- [ ] `lib/softquad.c`: add/sub/mul/div, compares, conversions with
      float/double/int32/int64/uint64 (int128 after step 6); host unit test
      against x86_64 gcc's `__float128` (libgcc implements binary128 there
      too) -- runs on the dev box, no Pi needed.
- [ ] Decimal <-> binary128 conversion in `softquad.c`, test against
      `strtof128`/`strfromf128` on the dev box.
- [ ] Type and predefines (`arm64-defs.h`), `TYPE_IS_BINARY128_LDOUBLE`,
      step 0's property; diff predefines with the Pi's gcc.
- [ ] Constants: `.rodata` 16-byte entries, folding through `softquad.c`
      (`float.c`), `-dump-ir` prints them.
- [ ] Lowering: each op to its helper call with q0/q1 arguments
      (`TCC_LDOUBLE_IN_MEMORY` load into q, call, store).
- [ ] Inline negation, `fabsl`, `copysignl`, classification builtins.
- [ ] ABI: scalar, HFA, varargs, complex; `test_aarch64_abi.py` `long double`
      cases (the x86_64 `ld.c`/`ldmain.c` programs, regenerated) both ways.
- [ ] `aarch64-libtcc1.a` includes `softquad.o`; bit-exact check against the
      Pi's libgcc (a gate test running on the rig).
- [ ] `printf("%Lf")`, `strtold`, `sqrtl`, `expl` from glibc used from tcc
      code: a test with a gcc-generated `.expect`.
- [ ] Torture tests using `long double` out of the aarch64 exclusions.

## Done when

The `long double` torture tests and `test_aarch64_abi.py`'s `long double`
cases pass on the Pi; folding a `long double` expression gives the same bits
on the dev-box cross and on the native compiler.
