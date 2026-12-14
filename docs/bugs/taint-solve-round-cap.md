# -Wtainted-format misses a flow through a long call chain: tu_solve stops after 64 rounds and reports from unconverged summaries

**Status:** open · **Severity:** correctness (false negative of -Wtainted-format, every level) · **Found:** 2026-12-09 (Sonnet review of `tu_solve`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
tu_solve iterates the unit's function summaries `round < 64` times. Functions are walked in file/line order, so
when callers are defined before their callees one round carries a summary up one call level only. A longer chain
does not converge within the cap, and the report pass then runs on the unfinished summaries: the tainted format is
silently not reported. At -O0 a chain of 65 functions (f0..f64) is reported and one of 66 is not; at -O1/-O2/-Os
a chain of 96 is reported and one of 101 is not (the higher limit there is presumably the inline expansions,
which shorten the chain: an inference, not shown).

## Reproducer
out/p5.c (missed at -O0) and out/p8.c (missed at every level). Generated: `f0..f(N-1)` each
`const char *fI(char **a) { return f(I+1)(a); }`, `fN` returns `a[1]`, all declared first, then defined callers
first:

```c
// diag: -Wtainted-format
#include <stdio.h>
const char *f0(char **a);
/* ... declarations of f1 .. f100 ... */
const char *f0(char **a) { return f1(a); }
/* ... f1 .. f99 the same ... */
const char *f100(char **a) { return a[1]; }
int main(int argc, char **argv)
{
  if (argc > 1)
    printf(f0(argv)); // expect-warning: untrusted
  return 0;
}
```

`armv8m-tcc -ccompat -Wtainted-format -O<n> -c p8.c -o /dev/null`

| program | expected | -O0 | -O1 | -O2 | -Os |
|---|---|---|---|---|---|
| chain of 65 (f0..f64) | warning at the printf | warning | warning | warning | warning |
| chain of 66 (f0..f65) | warning | none | warning | warning | warning |
| out/p5.c, chain of 71 (judge: o0) | warning | none | warning | warning | warning |
| chain of 96 (f0..f95) | warning | none | warning | warning | warning |
| out/p8.c, chain of 101 (judge: o0) | warning | none | none | none | none |

The warning is "the format of 'printf' comes from untrusted input: write printf("%s", ...)". The same chain of 101
defined callees first (f100 first, f0 last) is reported at -O0, and a chain of 31 (out/p7.c) is reported (judge:
same).

## Root cause
Pass: none (the taint check on the raw IR, source/ir/taint.c). tu_solve, line 1882:
`for (int round = 0; changed && round < 64; round++)`; when the loop leaves with `changed` still set, the reports
(lines 1895-1896, `tf_run(v[i], 1)`) are made from the unconverged summaries. The cap is shown by the threshold
(65 functions reported, 66 missed at -O0) and by the callee-first order fixing it; the source was not changed to
confirm.

Missing condition: the report pass must run on converged summaries (or on summaries made conservative when the
cap is hit), not on whatever the 64th round left.

## Regression lock
none

## Likely fix
Iterate to convergence (the summary masks only grow, so it terminates), or walk the functions callee-first
(reverse call-graph order) so a chain converges in one or two rounds; at the very least, when the cap is hit,
widen the unconverged summaries before the report pass.

**Fix complexity:** S
