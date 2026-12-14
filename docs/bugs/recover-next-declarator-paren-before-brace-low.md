# Error inside parentheses within an initializer brace, with the ';' missing: recovery skips past the function's end (false "declaration expected", lost errors)

**Status:** open · **Severity:** diagnostics (false errors and lost errors after a first error; differs between -O0 and -O1) · **Found:** 2026-12-11 (Sonnet review of `recover_next_declarator`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, judged in diag mode)

## Summary
After an error inside `{1, (2 +) }` whose declaration lacks its ';', the recovery scan of `recover_next_declarator`
counts the `)` that closes the paren opened *before* the error as a depth drop. The initializer's own `}` then lands
at depth -2, the test at recover.c:734 (`depth >= -r->dr_braces`, dr_braces == 1) fails, the scan returns 0 and the
plain skip runs, which eats the function's closing `}`. Without the paren (`{1, 2 +* }`, out/i2.c) the same program
recovers correctly at every level.

## Reproducer
out/i1.c (out/h1.c is the same on one line; control out/i2.c):
```c
// diag: -Wall
int g(void) {
  int x[2] = {1, (2 +) }
  int z = 3, q = undefined_z; // expect-error: undefined_z
  return z + q + x[0];
}
int w = undefined_d; // expect-error: undefined_d
int main(void) { return 0; }
```

| | diagnostics |
|---|---|
| clang | `3: expected expression`, `4: undefined_z`, `5: 'z'` (its own cascade), `7: undefined_d` |
| gcc | `3: expected expression`, `5: 'z'`, `5: 'q'`, `7: undefined_d` |
| tcc -O0 | `3: expression expected`, `4: undefined_z`, **`5: declaration expected`**, **`6: declaration expected`**; `7: undefined_d` lost |
| tcc -O1, -O2, -Os | `3: expression expected`, `7: undefined_d`; `4: undefined_z` lost |
| tcc, every level, out/i2.c (`2 +*`, no paren) | `3`, `4: undefined_z`, `7: undefined_d` (correct) |

Judge verdict: `o0` (i1.c, h1.c).

## Root cause
Pass: none (front end, error recovery). source/frontend/gen/core/recover.c: recover_next_declarator, lines 744-747
and 734. `depth`/`min` count every bracket kind, `r->dr_braces` counts initializer braces only. The scan starts at the
`)` the error was raised at; that `)` lowers `min` to -1 without leaving any brace, so the `}` makes it -2 and
`brace_low` is tested with `depth == -2 < -dr_braces == -1`: no `end = 2`, the function returns 0 and the plain skip
consumes the block's `}`. (From reading the code; consistent with the i1/i2 pair, which differ only in the paren.)
The -O0/-O1 difference in what is lost afterwards is not traced.

Missing condition: a `)` or `]` closing a bracket opened before the error must not count toward leaving the
initializer's braces at line 734.

## Regression lock
none

## Likely fix
Keep the brace nesting apart from the paren/bracket depth (count the `}` seen below the starting level and compare
that with dr_braces at 734).

**Fix complexity:** S
