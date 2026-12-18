# yasc_const_define_c splits floating-point literals in constexpr aggregate initializers at '.' and exponent signs

**Status:** open · **Severity:** correctness (rejects valid code, every level) · **Found:** 2026-12-16 (review of `yasc_const_define_c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`yasc_const_define_c` tokenizes `c_text` when `c_text != spelling` (including braced aggregate `constexpr` initializers from `yasc_const_aggr_decl`). Its number loop (`while (isnum(*q) || isid(*q))`) stops at `'.'` and at `'+'`/`'-'` after an exponent `'e'`/`'E'`/`'p'`/`'P'`, and does not start a number at `'.'` followed by a digit. Floating-point literals such as `1.5`, `2.5e-1`, and `.5` in a `constexpr` struct or array initializer are split into separate tokens and fail to compile when expanded.

## Reproducer

`out/yasc_aggr_fp.c`:
```c
#pragma yasc
#include <stdio.h>

struct S {
  double x;
  double y;
};

constexpr struct S C = { 1.5, 2.5e-1 };

__attribute__((noinline)) double sum_s(void)
{
  struct S s = C;
  return s.x + s.y;
}

int main(void)
{
  printf("%.2f\n", sum_s());
  return 0;
}
// expect: 1.75
```

| | output / compile result |
|---|---|
| stated (`// expect: 1.75`) | `1.75` |
| tcc -O0 (judge verdict `error`) | `yasc_aggr_fp.c:13: error: lvalue expected` / `error: exponent digits expected` |
| tcc -O1 (frontend, without stdio.h) | `error: lvalue expected` / `error: exponent digits expected` |

Also `out/yasc_aggr_fp_dot.c` (`constexpr struct S C = { .5 };`): judge verdict `error` at `-O0` (`error: field name expected`, `.5` split into `'.'` and `TOK_PPNUM("5")`).

## Root cause

Pass: none (front end, preprocessor constexpr tokenization).
`source/frontend/tccpp.c:yasc_const_define_c`, lines 8704-8719, called from `source/frontend/gen/decl/decl.c:yasc_const_aggr_decl` (line 668).
In `yasc_const_define_c`, `if (isnum(*p))` consumes only `isnum(*q) || isid(*q)`, so `1.5` becomes `1`, `.`, `5`; `2.5e-1` becomes `2`, `.`, `5e`, `-`, `1`; and `.5` becomes `.`, `5`.

Missing condition: a numeric preprocessing token in `yasc_const_define_c` must also start at `'.'` followed by a digit and consume `'.'` and `'+'`/`'-'` immediately following `'e'`/`'E'`/`'p'`/`'P'`, matching C pp-number tokenization (`next_nomacro1`).

## Regression lock

None.

## Likely fix

In `yasc_const_define_c` (`source/frontend/tccpp.c:8704-8719`), handle `if (isnum(*p) || (*p == '.' && isnum(p[1])))` and scan while `isnum(*q) || isid(*q) || *q == '.' || ((*q == '+' || *q == '-') && q > p && strchr("eEpP", q[-1]))`.

**Fix complexity:** S
