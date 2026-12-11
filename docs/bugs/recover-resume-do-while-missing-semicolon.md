# After an error inside a `do { } while (x)` body, the resumed parse takes `while (x) stmt` as a loop: "expected ';'" is lost

**Status:** open · **Severity:** diagnostics (missing error) · **Found:** 2026-12-11 (Sonnet review of `recover_resume`, judged in diag mode) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`recover_resume` closes the `do` body's `}` (recover.c:1163) and goes on parsing statements. The `while (x)` that ends the
do-statement is then parsed as a new `while` statement whose body is the next statement, so a missing `;` is never seen.

## Reproducer
Program: out/a2.c (`// diag:` mode)
```c
int f(int x, int y)
{
  do {
    bad1; // expect-error: 'bad1' undeclared
  } while (x)
  y = 1; // expect-error: expected ';'
  return y;
}
```
| | diagnostics |
|---|---|
| clang, gcc | `5: bad1 undeclared`, `6: expected ';' after do/while statement` (gcc: `expected ';' before 'y'`; the program states line 7) |
| tcc -O0, -O1, -O2 | `5: 'bad1' undeclared` only |

Judge verdict `o0` (diag mode). Without the first error tcc reports `';' expected (got "y")` (an error before the `do`, outside its braces, also keeps it: the do body is then parsed by the normal parser).

## Root cause
Pass: none (front end, error recovery). source/frontend/gen/core/recover.c: recover_resume 1161-1174: after the `}` that closes a
resumed level (1163) only `else` is handled (1169); the `while (x)` tail of a `do` is then parsed by `block` as a new
`while` statement whose body is `y = 1;`. (Read from the source; the missing `;` error is the observed effect.)

Missing condition: the level opened by a `do` body is followed by `while ( expr ) ;` and nothing else.

## Regression lock
none

## Likely fix
Keep the level's kind (`sc[i].kind` / a flag in RecoverLevel) and, when the closed level was a do body, parse `while (expr)`
and require `;`.

**Fix complexity:** S
