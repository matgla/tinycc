# `_Complex _Float16` is missing

**Status:** open (follow-up to [half-float-storage-types.md](half-float-storage-types.md)) · **Severity:** rejects
valid C23 / gcc code · **Found:** 2026-12-04 (code-size corpus: `gcc.dg/torture/float16-complex.c`) · **Reported by:** qwen3.8-flash-next

## Summary

The imaginary `f16` literal suffix (`if16` / `F16i`) and `__builtin_inff16` / `__builtin_nanf16` /
`__builtin_fabsf16` are implemented. The remaining piece is:

- `_Complex _Float16` as a type (`floatn-complex.h` declares `_Complex TYPE fn (_Complex TYPE arg)`).

## Likely fix

`_Complex _Float16` needs the complex pair machinery to carry a storage-only type — several open `_Complex` reports
in this directory come first; the alternative is to keep it rejected and say so in the diagnostic.

**Fix complexity:** M
