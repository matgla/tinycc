# After an error inside a `for (int i...)` body, error recovery keeps `i` declared after the loop: a missing "undeclared" error

**Status:** open · **Severity:** diagnostics (missing error) · **Found:** 2026-12-11 (Sonnet review of `recover_resume`, judged in diag mode) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`recover_resume` re-opens only the brace levels (`r->lev[]`). The scope a `for (int i = 0; ...)` opens before its `{` is no
brace level: when the body's `}` closes (recover.c:1163 `recover_close_level`) the pop goes to the brace's `lstk`, which is
above `i`. `i` stays declared for the rest of the function.

## Reproducer
Program: out/a1.c (`// diag:` mode)
```c
int g(int x)
{
  for (int i = 0; i < x; i++) {
    bad2; // expect-error: 'bad2' undeclared
  }
  return i; // expect-error: 'i' undeclared
}
```
| | diagnostics |
|---|---|
| clang, gcc | `13: bad2 undeclared`, `15: i undeclared` |
| tcc -O0, -O1, -O2 | `13: 'bad2' undeclared` only |

Judge verdict `o0` (diag mode; the pack's a1.c holds this function as `g`). An error before the loop (outside its braces) keeps
the `i undeclared` error: the loop is then parsed normally.

## Root cause
Pass: none (front end, error recovery). source/frontend/gen/core/recover.c: `tcc_recover_jump` records only SCOPE_BRACE /
SCOPE_STMT_EXPR scopes as levels (370-392); the SCOPE_FOR scope that `for` opens (stmt/block.c:1079-1090) holds the
init declaration below the brace's `lstk`. recover_close_level (1081-1090, called at 1163) pops only down to the brace's
`lstk`, so `i` survives to the end of the function (read from the source; the lost error is the observed effect).

Missing condition: when the statement that owns the closed brace (a `for`) has its own scope, that scope is closed with it.

## Regression lock
none

## Likely fix
Record the for's scope (lstk, level) as an extra level in `tcc_recover_jump` (recover.c ~389), or close it when the `}` of a
loop body ends in the resumed parse.

**Fix complexity:** M
