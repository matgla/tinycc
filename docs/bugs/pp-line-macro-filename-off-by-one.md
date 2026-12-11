# `#line` whose last token comes from a macro numbers the following lines one too low

**Status:** open · **Severity:** correctness (wrong output at every level) · **Found:** 2026-12-08 (Sonnet review of `preprocess`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When the last token of a `#line` directive (the file name, or the whole operand list) comes out of a macro
expansion, every later `__LINE__` (and diagnostic and debug line) of the file is one lower than the directive says.

## Reproducer
`out/linemac.c`:

```c
#include <stdio.h>
#define S "s.c"
int main(void)
{
#line 100 "lit.c"
  printf("%d\n", __LINE__);
#line 300 S
  printf("%d\n", __LINE__);
  printf("%d\n", __LINE__);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `100` `300` `301` |
| tcc -O0 (judge `o0`), -O1 | `100` `299` `300` |

`out/lines.c` shows it for `#define L 100 "m.c"` / `#line L` too (hosts `100`, tcc `99`); `#line N` with a macro
number and no file name is right (`200`). Runs on QEMU (mps2-an505, the judge's `tcc_run`).

## Root cause
Pass: none (preprocessor).
- source/frontend/tccpp.c:5448-5453 (`preprocess`, `_line_num`): after the file name, `if (tok != TOK_LINEFEED) n--;`
  (the directive's line feed is still to come), and when the name was the last token of a macro
  (`macro_ptr && *macro_ptr == 0`), `macro_stack->save_line_num = n`.
- tccpp.c:2936 (`end_macro`): `file->line_num = str->save_line_num`. By reading the code, the macro is popped after the
  directive's line feed was counted, so the line number is set back to N-1 instead of N (inferred from the source;
  the outputs show the off-by-one only for a macro-supplied last token).

Missing condition: the line number restored by `end_macro` after the directive's line feed must be N, not N-1.

## Regression lock
none

## Likely fix
Store the value the line number must have after the line feed (`n + 1` when `n` was decremented) in
`save_line_num`, or pop the exhausted macro before assigning `file->line_num`.

**Fix complexity:** S
