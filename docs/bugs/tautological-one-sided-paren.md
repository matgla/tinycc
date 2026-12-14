# -Wtautological-compare misses `p->a == (p->a)` when only one operand is parenthesised

**Status:** open · **Severity:** missing diagnostic · **Found:** 2026-12-09 (Sonnet review of `check_same_operands`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
check_same_operands requires both operands to have the same token count, so `E == (E)` and `(E) == E` read as different
expressions. gcc warns on all three lines below; clang warns on `p->a == (p->a)` only. The comment of the function names `(x+1) == (x+1)` (both parenthesised) only.

## Reproducer
out/p3.c, `// diag: -Wtautological-compare`, compiled -c at -O0 and each level:
```c
struct S { int a, b; };
int h1(struct S *p) { return p->a == (p->a); }            // expect-warning: self-comparison
int h2(struct S *p) { return (p->a + p->b) == p->a + p->b; } // expect-warning: self-comparison
int h3(int x, int y) { return x + y == (x + y); }         // expect-warning: self-comparison
```
| | diagnostics |
|---|---|
| expected (expect comments; gcc 4, 5, 6; clang 4) | `self-comparison` on lines 4, 5 and 6 |
| tcc -O0, -O1, -O2, -Os | none (verdict `o0`) |

`(x + y) == (x + y)` (both parenthesised) and `(x) == x` do warn.
(`(x) == x` is still caught, by the simple-symbol path fe_self_compare_simple, source/frontend/gen/op/op.c:350.)

## Root cause
Pass: none (front end, -Wtautological-compare).
source/frontend/gen/expr/infix.c: check_same_operands, line 409: `le->n - ls->n != re.n - rs->n` returns when the token counts
differ by the two parentheses; fe_span_same (line 390) already handles that case with fe_span_paren but this path does not use it.
Missing condition: the operands may differ by one enclosing pair of parentheses.

## Regression lock
none

## Likely fix
Accept `n_l == n_r + 2` or `n_r == n_l + 2` and compare the
longer span's hash with fe_span_paren of the shorter, as fe_span_same does (build FeSpans from tokfp_span).

**Fix complexity:** S
