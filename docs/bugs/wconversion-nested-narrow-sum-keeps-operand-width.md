# -Wconversion: a nested `+ - *` of narrow operands is taken for a value as narrow as its operands, so `(a + b) + c` into `unsigned char` gets no warning

**Status:** open · **Severity:** wrong diagnostic (missing -Wconversion warning, front end) · **Found:** 2026-12-08 (Sonnet review of `fe_narrow_end` group, op.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`fe_narrow_begin` records for `+ - * | ^ &` of narrow operands "the result fits the widest operand type" (the gcc shortening
rule for one operator: `uc = uc1 + uc2` is quiet). The record of such a result is then read back as an operand by
`fe_narrow_operand_at` (line 609) with the same `ubits`/`sbits`, so an outer operator over it believes the inner result
is still an `unsigned char`. The width grows by a bit per operator, and gcc warns as soon as the expression has more
than one operator.

## Reproducer
`out/nested_sum.c` (judge: `// diag: -Wconversion`):
```c
unsigned char f1(unsigned char a, unsigned char b, unsigned char c) { return (a + b) + c; }
unsigned char f2(unsigned char a, unsigned char b) { unsigned char r; r = (a + 1) + b; return r; }
unsigned char f3(unsigned char a, unsigned char b, unsigned char c) { unsigned char r; r = a + b + c; return r; }
```
gcc -Wconversion: "conversion from 'int' to 'unsigned char' may change value" on all three lines (f1(200,200,200)
returns 88, not 600). gcc stays quiet for the single operator `unsigned char r = a + b;`, so only the nesting matters.

| compiler | warnings |
|---|---|
| gcc 15 -Wconversion | lines 5, 10, 16 |
| armv8m-tcc -O0/-O1/-O2/-Os -Wconversion | none |

(judge: `o0`, host `5, 10, 16: may change value`, tcc -O0 nothing.)

## Root cause
Pass: none (front end).
source/frontend/gen/op/op.c: `fe_narrow_operand_at` 609-623 (and `fe_narrow_end` 674, which stores the record):
a record made by an arithmetic operator is bounded by its operands' width only for the operator itself; used as an operand
it is accepted as narrow with unchanged bits. `fe_narrow_fits` (752) then finds ubits 8 <= 8 and returns 1. (From reading the code; the record
is the only thing that silences -Wconversion here, there is no disabling switch to show it.)

## Regression lock
none.

## Likely fix
Missing condition: a record made by `+ - *` (also `| ^` are fine, `&` fine) is not an operand that keeps its bits: in
`fe_narrow_operand_at` return 0 (a full int) for a record of an arithmetic operator, keeping the record only for
comparisons, calls, `&`/`|`/`^` of values of one width and constants. Needs a flag in FeNarrow set by `fe_narrow_begin`.

**Fix complexity:** S
