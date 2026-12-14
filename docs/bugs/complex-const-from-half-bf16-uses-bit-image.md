# A constant conversion between `_Float16`/`__bf16` and a `_Complex` type uses the 16-bit image as a number

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of gen_cast) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The constant-complex paths of `gen_cast` run before the half/bf16 handling and know only float, double, long double and integers. A half or bf16 constant converted to `_Complex` is read as the integer of its bits (`(_Float16)1.5` = 0x3E00 gives 15872.0). A `_Complex float` constant converted to `_Float16` gives 0.

## Reproducer
`out/chalf.c` (gcc -m32 refuses `_Float16` without -msse2, so the output is stated in `// expect:` lines; x86-64 gcc and clang print exactly that):

```c
_Complex float a = (_Complex float)(_Float16)1.5;      /* expected 1.5, tcc 15872.0 */
_Complex double b = (_Float16)-2.0;                    /* expected -2.0, tcc 49152.0 */
_Float16 h = (_Float16)(1.5f + 2.0fi);                 /* expected 1.5, tcc 0.0 */
```

`out/chalf2.c`: `(_Complex int)(_Float16)3.0` gives 16896 and `(_Complex float)(__bf16)3.0f` gives 16448.0 (both expected 3). The same `_Float16` to `_Complex float` conversion of a runtime value prints 3.0.

tcc gives the values above at -O0, -O1, -O2 and -Os (judge verdict `o0`; the other levels run with `tcc_run`).

## Root cause
Pass: none (front end). `source/frontend/gen/type/cast.c` (`gen_cast`):
- 712-832: `!is_float(...)` is true for `VT_HALF`/`VT_BF16`, so they take the integer to `_Complex int` path;
- 839-932: a real half/bf16 source falls to `CPLX_CVT_I((int64_t)vtop->c.i)` (line 904); a half/bf16 destination falls to `vtop->c.ld = ...` (lines 920-921);
- the half/bf16 code at 936 and 963 comes after both.

Missing condition: a half or bf16 constant (source or destination) must be converted to or from its float value before a complex-constant path reads or writes the CValue.

Not the same as `complex-const-cast-to-integer-type-wrong.md`, which is about integer and `_Bool` destinations.

## Likely fix
Move the half/bf16 block above the complex-constant blocks, taking the real part first for a complex source.

**Fix complexity:** S
