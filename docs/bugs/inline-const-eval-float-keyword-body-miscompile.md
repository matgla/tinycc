# try_inline_const_eval's FP-body rejection does not know `_Float32` / `_Float64` / `_Float32x`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (fix session for [float32-float64-types-missing.md](float32-float64-types-missing.md)) · **Reported by:** qwen4-35b-iq4_xs

## Summary
A `static inline` body that mentions `_Float32`, `_Float64` or `_Float32x` (local declaration or cast) is not
rejected by the speculative const evaluator's "body contains FP type" scan, which only knows the `float` / `double`
tokens. The body is then folded under `nocode_wanted`, where the FP helper calls are suppressed, and the local gets
a wrong value: `static inline int f(int x) { _Float64 y = x * 1.5; return (int)y; }` called as `f(3)` gives 0 at
-O1/-O2/-Os (gcc and tcc -O0: 4).

## Reproducer
```c
#define __STDC_WANT_IEC_60559_TYPES_EXT__ 1
static inline int f(int x) { _Float64 y = x * 1.5; return (int)y; }
int main(void) { return f(3); }
```
gcc: 4. tcc -O0: 4; tcc -O1/-O2/-Os: 0 (verified on QEMU mps2-an385 via `tests/ir_tests/run.py`).
The same body with `double y = x * 1.5;` is correct at every level — the scan rejects it and the real codegen runs.
A `_Float32 z = x / 2.0f;` body happened to fold correctly (3 at every level), so only the binary64 keywords are
demonstrably wrong, but all three must be treated alike.

## Root cause
source/frontend/gen/inline/const_eval.c: try_inline_const_eval, the token scan at lines 291-309:
`if (tv2 == TOK_FLOAT || tv2 == TOK_DOUBLE)` rejects the body. Missing condition: the new C23 Annex X type tokens
`TOK_FLOAT32`, `TOK_FLOAT64`, `TOK_FLOAT32X` (added by the float32-float64-types-missing fix). The scan is a plain
token comparison, not a `case TOK_FLOAT:` switch, so the fix report's grep (`case TOK_FLOAT:`) did not reach it.

## Likely fix
Extend the comparison to the three new tokens (or factor a small `is_fp_type_token(t)` helper and use it here and
wherever the float/double keyword pair is tested in `source/frontend/gen/inline/`).

## Regression lock
None. Not covered by `tests/ir_tests/bug_float32_float64_types.c` (its FP functions are rejected earlier, by the
`is_float(rt->t)` return-type check at const_eval.c:280).

**Fix complexity:** S