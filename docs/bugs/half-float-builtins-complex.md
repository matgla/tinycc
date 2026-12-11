# `__builtin_*f16` math builtins, the imaginary `f16` suffix and `_Complex _Float16` are missing

**Status:** open (follow-up to [half-float-storage-types.md](half-float-storage-types.md)) · **Severity:** rejects
valid C23 / gcc code · **Found:** 2026-12-04 (code-size corpus: `gcc.dg/torture/float16-builtin.c`,
`float16-complex.c`) · **Reported by:** qwen3.8-flash-next

## Summary

The `_Float16` / `__fp16` type itself exists now (binary16 storage, conversions, `f16` literal suffix). Three
neighbouring pieces do not:

- the `_Float16`-suffixed math builtins the `floatn-builtin.h` corpus tests reach through `FN (__builtin_inf)`,
  i.e. `__builtin_inf16` / `__builtin_inff16` / `__builtin_fabsf16` / `__builtin_nanf16` …;
- the imaginary forms of the literal suffix: `floatn-complex.h` writes `2.0f16 + 3.0if16` and `3.0F16i`, and
  `parse_number` stops at `invalid number`;
- `_Complex _Float16` as a type (the same file declares `_Complex TYPE fn (_Complex TYPE arg)`).

## Reproducer

```
$ T=tests/gcctestsuite/gcc-testsuite/gcc/testsuite/gcc.dg/torture
$ ./armv8m-tcc -ccompat -std=c23 -I$T -mcpu=cortex-m33 -c $T/float16-builtin.c
floatn-builtin.h:27: warning: implicit declaration of function '__builtin_inff16'   (then a link failure)
$ ./armv8m-tcc -ccompat -std=c23 -I$T -mcpu=cortex-m33 -c $T/float16-complex.c
floatn-complex.h:27: error: invalid number        /* the 3.0if16 literal */
```

`float16-basic.c`, `float16-convert.c` and the `arm-fp16-*.c` ACLE tests compile; these two do not.

## Likely fix

`parse_number` already accepts `f16` / `F16` (half-rounded float constant); extend the same two paths to the
imaginary forms `if16` / `if16`-with-uppercase and `F16i`, which is what the existing `if` / `i` imaginary suffix
handling needs to learn. The builtins are the float builtin plus a `__gnu_f2h_ieee` round at the use, or a call of
the `f16` math function; they belong in the builtin table with a `VT_HALF` return / argument type. `_Complex
_Float16` needs the complex pair machinery to carry a storage-only type — several open `_Complex` reports in this
directory come first; the alternative is to keep it rejected and say so in the diagnostic.

## Registered test

None. Corpus: `gcc.dg/torture/float16-builtin.c`, `float16-complex.c` (compile-only checks today).

**Fix complexity:** S for the suffix and the inf/nan/fabs builtins, M for `_Complex _Float16`
