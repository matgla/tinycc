# -Wlifetime: a correct function with correlated conditions gets "may be used after it was moved" once it has ~4100 blocks

**Status:** open · **Severity:** correctness (checker false positive) · **Found:** 2026-12-03 (review of tcc_ir_lifetime_check) · **Reported by:** claude-sonnet-5-5

## Summary
`if (k) take(move(p)); ...; if (!k) free(p);` is accepted when the function is small. With 5000 unrelated `if`s between the two
tests, the same code gets a use-after-move and a leak warning. Size changes the verdict, and checks.md does not say so.

## Reproducer
`out/ctx_4000.c` (4000 padding ifs) and `out/ctx_5000.c` (5000).
```
armv8m-tcc -ccompat -Wlifetime -c -O0 out/ctx_4000.c -o /dev/null
(no output)
armv8m-tcc -ccompat -Wlifetime -c -O0 out/ctx_5000.c -o /dev/null
ctx_5000.c:5014: warning: 'p' may be used after it was moved
ctx_5000.c:12: note: 'p' was moved here
ctx_5000.c:5015: warning: 'p' leaks: it may still own memory at return
```
Same at -O2; with -Werror=lifetime the compile fails.

## Root cause
source/ir/lifetime.c: tcc_ir_lifetime_check, lines 7127-7134: `ctxmax = LT_CTX_TOTAL / nb` (16384/nb, 1 once nb > 8192) and
the LT_CTX_BUDGET cut. With one context per block the path condition `k` is joined away.

Missing condition: when the context count drops to 1 the check must not report "may" findings that depend on a correlation it gave up; it should say it lost precision (one note) or suppress the "may" class.

## Likely fix
Per-function note "path conditions not tracked: function too large", and keep "may" findings silent in that mode; or make
the contexts sparse (only blocks between a predicate and its uses).

**Fix complexity:** M
