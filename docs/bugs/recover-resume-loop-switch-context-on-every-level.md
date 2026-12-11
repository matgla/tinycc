# After an error inside a loop or switch, error recovery treats every resumed level as inside it: lost `break`/`continue`/`case` errors, a false "too many 'default'"

**Status:** open · **Severity:** diagnostics (missing errors and a false error after a first error) · **Found:** 2026-12-10 (Sonnet review of `tcc_recover_jump`, rework) · **Reported by:** Sonnet 5.5 (Claude Code) (programs), claude-opus-5-5 (verification, judged in diag mode)

## Summary
When an error inside a body is recovered from, `tcc_recover_jump` records three facts about the place of the error
(recover.c:401-403: `in_loop`, `can_break`, `in_switch`), and `recover_resume` applies them to EVERY brace level it
re-opens (recover.c:1125-1126: `bsym`/`csym` on each `sc[i]`; 1140 and 1167-1168: `loop_scope` follows the current
level; 1129-1137: one stand-in switch for all levels). After the loop or switch the error was in has closed, the
resumed parse still thinks it is inside it: a `break;`, `continue;`, `case` or `default:` that the real parse would
refuse goes through silently, and two `default:` labels of two nested switches land on the one stand-in switch, which
then reports a false "too many 'default'" on a valid outer `default:`.

## Reproducer
Diag-mode programs (`// diag:`, judged at -O0 and each level against the `expect-error` comments; gcc/clang report
the same errors).

```c
// diag:
int f(int x)
{
  while (x) {
    bad1; // expect-error: 'bad1' undeclared
  }
  break; // expect-error: cannot break
  continue; // expect-error: cannot continue
  return 0;
}
```

| | diagnostics |
|---|---|
| expected (clang: also both stray statements) | `5: 'bad1' undeclared`, `7: cannot break`, `8: cannot continue` |
| tcc -O0, -O1, -O2, -Os | `5: 'bad1' undeclared` only |

```c
// diag:
int f(int x, int y)
{
  switch (x) {
  case 0:
    switch (y) {
    case 1:
      bad1; // expect-error: 'bad1' undeclared
    default:
      break;
    }
    break;
  default:
    return 1;
  }
  return 0;
}
```

| | diagnostics |
|---|---|
| expected (clang) | `8: 'bad1' undeclared` |
| tcc -O0, -O1, -O2, -Os | `8: 'bad1' undeclared`, `13: too many 'default'` (false: line 13 is the outer switch's only default) |

Judge verdicts: `o0` for both (out/rw_stray_break.c, out/rw_sw_default.c). The pack's out/stray_case.c (`case 3:
default:` after the closed switch) and out/se_break.c (`break` after a statement expression whose loop held the error)
lose their errors the same way (seen with direct compiles).

## Root cause
Pass: none (front end, error recovery). source/frontend/gen/core/recover.c:
- 401-403: `in_loop`/`can_break`/`in_switch` describe only the innermost place of the error;
- 1122-1126: `recover_resume` gives every re-opened level `bsym` (and `csym` when `in_loop`), whatever level the loop
  or switch actually was at; 1140 and 1167-1168 keep `loop_scope` on the current level after the loop's brace closed;
- 1129-1137: one `dummy_sw` stands for every switch between the recovery point and the error, and stays `cur_switch`
  until 1177, after the levels of the switches are closed.

Missing condition: the loop/switch context of each resumed level is the one that level had, not the one of the error's
place (a level outside the loop gets no `bsym`/`csym`, a closed switch's stand-in is ended with its level).

## Regression lock
none

## Likely fix
Record per level in `r->lev[]` (in the scan at 371-390) whether a loop or switch began inside that level (compare
`loop_scope` / `cur_switch` / `bsym` against each scope), set `bsym`/`csym` and `loop_scope` from that record in
`recover_resume`, and push one stand-in switch per switch level, ending it in `recover_close_level` when its level closes.

**Fix complexity:** M
