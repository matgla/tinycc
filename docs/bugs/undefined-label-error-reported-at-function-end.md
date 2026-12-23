# "label 'x' used but not defined" is reported at the function's closing brace, not at the `goto`

**Status:** closed (fixed 2026-12-23: `label_push` stores `file->line_num` in `s->vreg` for `LABEL_FORWARD` and `label_pop` reports the undefined label error at that line) · **Severity:** diagnostics (wrong line) · **Found:** 2026-12-11 (Sonnet review of `recover_resume`, judged in diag mode) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, report)

## Summary
A `goto` to a label the function never defines is diagnosed only when the function's labels are popped at its end, at
whatever line the parser is on then: the closing `}`. gcc and clang point at the `goto`.

## Reproducer
```c
// diag:
int g(int x)
{
  goto nolabel; // expect-error: label 'nolabel' used but not defined
  return 0;
}
int main(void) { return 0; }
```
(out/b1.c)

| | diagnostics |
|---|---|
| gcc | `b1.c:4:3: error: label 'nolabel' used but not defined` |
| tcc -O0, -O1, -O2 | `b1.c:6: error: label 'nolabel' used but not defined` |

Judge verdict `o0` (diag mode).

## Root cause
Pass: none (front end). source/frontend/gen/sym/symtab.c:1678-1681, `label_pop`: a LABEL_FORWARD symbol raises
`tcc_error` with the current position; it is called from gen_function_body's end (backend/generators/function.c:1817,
1995, 913, 757), after the body's `}`. The forward label symbol keeps no position of its first use.
Missing condition: the error names the line of the first `goto` (or `&&label`) that referenced the undefined label.

## Regression lock
none

## Likely fix
Record the file/line of the first reference when the LABEL_FORWARD symbol is created (the goto parse) and report the
error there (e.g. through the error-at-line helper used for other deferred diagnostics).

**Fix complexity:** S
