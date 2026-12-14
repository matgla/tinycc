# `if (z)` on a wide or constant `_Complex` tests only the real part

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of tcc_ir_codegen_test_gen) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `_Complex` value used directly as a condition (`if`, `?:`, `&&`, loop conditions) reaches
`tcc_ir_codegen_test_gen`, which tests it as a scalar. With real part 0 and imaginary part nonzero the condition is
false for runtime `double _Complex` and `_Complex long long`, and for a constant `double _Complex`. C says true.

Related to `docs/bugs/complex-to-bool-cast-tests-real-part-only.md`, which names `if (z)` as a symptom but puts the
cause and the fix in `gen_cast_complex_runtime`. Conditions do not cast: at -O0 both `if (z)` and `z ? 1 : 0` of out/cx2.c are `TEST_ZERO StackLoc[-16]` (the real
part's first word slot of the 16-byte value) straight from this function, so that fix would not reach them; the
`z ? 1 : 0` symptom listed in that report belongs here. Constants and integer complex
are not in that report.

## Reproducer
Runtime, `out/cx2.c`:
```c
__attribute__((noinline)) int g(double re, double im)
{
  double _Complex z = __builtin_complex(re, im);
  if (z) return 1;
  return 0;
}
/* printf g(0.0, 1.0): hosts 1, tcc -O0 0 */
```
Constant, `out/cc.c`: `if (__builtin_complex(0.0, 1.0)) r |= 2048;` is not taken. Hosts print `2305`, tcc -O0 `257`.

Integer, `out/ci.c`: `__complex__ long long w` = 0+1i, `if (w)`, `w || x` are false. The file prints `15 11 5` on the
hosts and `13 1 0` on tcc -O0 (the last line also has `(_Bool)z`, the cast report).

Also `out/cx.c` (`if (z)` and `while (z)` on `double _Complex` 0+1i: hosts `3`, tcc `0` on its 4th line) and the third
line of `out/cb.c` (constant `__builtin_complex(0.0, 1.0) ? 1 : 0`). Judge verdict for all of them: `o0`. The other levels were not compared separately; the test is emitted by the front end.

`float _Complex` and `_Complex int` (8 bytes) passed with these values: both parts are inside the tested 64 bits.
(A `float _Complex` with a -0.0 part is presumably affected as in `float-truth-test-negative-zero.md`; not run.)

## Root cause
source/ir/codegen.c, `tcc_ir_codegen_test_gen`: line 1108 reads `vtop->c.i` of a constant (the real part of a double
complex), line 1136 emits `TEST_ZERO` on the whole complex lvalue (only the first part is tested). Neither looks at
`VT_COMPLEX`. No pass is involved.

Missing condition: a `VT_COMPLEX` operand must be turned into `z != 0` (both parts) before the constant test or
TEST_ZERO.

## Regression lock
none

## Likely fix
At the top of the function, for a non-VT_CMP/VT_JMP operand with `VT_COMPLEX`, call `gen_test_zero(TOK_NE)` and
continue with its result (`!z`, which goes through `gen_test_zero(TOK_EQ)`, gave right answers in these programs).
The same step for floating types would also close the -0.0 report.

**Fix complexity:** S
