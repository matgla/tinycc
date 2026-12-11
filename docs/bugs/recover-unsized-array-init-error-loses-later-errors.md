# An error in an unsized local array's initializer loses the errors that follow (at -O0 also the next function's)

**Status:** open · **Severity:** diagnostics (missing errors after a first error; differs between -O0 and -O1) · **Found:** 2026-12-10 (Sonnet review of `tcc_recover_jump`, rework) · **Reported by:** Sonnet 5.5 (Claude Code) (programs), claude-opus-5-5 (verification, judged in diag mode)

## Summary
After an error inside the initializer of a local `int a[] = {...}` (an unsized array: its initializer is parsed from
a token copy that stays on the macro stack, `alloc < 2`, which recover.c:352 lets stay), the next statement's error is
not reported at any level, and at -O0 the next function's error is lost too. The same program with `int a[3]`
reports every error; at file scope (out/ei3.c) all errors are reported.

## Reproducer
```c
// diag:
int f(void)
{
  int a[] = { 1, 2, nosuch }; // expect-error: 'nosuch' undeclared
  bad2; // expect-error: 'bad2' undeclared
  return a[0];
}
int g(void) { bad3; return 0; } // expect-error: 'bad3' undeclared
```

| | diagnostics |
|---|---|
| expected (clang reports all three) | `4: 'nosuch' undeclared`, `5: 'bad2' undeclared`, `8: 'bad3' undeclared` |
| tcc -O0 | `4: 'nosuch' undeclared` only |
| tcc -O1, -O2, -Os | `4: 'nosuch' undeclared`, `8: 'bad3' undeclared` |

Judge verdict: `o0` (out/rw_ei1.c). The pack's out/ei1.c, ei2.c, ei4.c, ctl_comma.c show the same; out/ctl_sized.c
(`int a[3]`) reports all three errors.

## Root cause
Pass: none (front end, error recovery). source/frontend/gen/core/recover.c: `tcc_recover_jump` keeps the initializer's
token copy on the stack (352: only `alloc >= 2` replays are unwound) and `recover_leave_replay` handles that copy only
when `tok == TOK_EOF` at the head of a skip loop. Inference, not traced: the statement skip after the recovery reads
the replay's end (EOF) or its `}` as the end of the block, so the parse resumes past `bad2;`, and at -O0 (bodies
compiled as they are parsed) it runs on into or over `g`.

Missing condition: the skip after a recovery inside a staying replay (alloc < 2) does not take the replay's end or its
`}` for the end of the statement or the body.

## Regression lock
none

## Likely fix
Leave the staying replay before the skip starts (end the macro and resume at the token after the initializer in the
stream), or make the statement/body skip ignore an EOF/`}` that belongs to a replay above the recovery point's
`mstack`.

**Fix complexity:** M
