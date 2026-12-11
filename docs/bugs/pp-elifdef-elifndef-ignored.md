# C23 `#elifdef` / `#elifndef` are not implemented: the wrong group is compiled

**Status:** open · **Severity:** correctness (wrong output at every level) · **Found:** 2026-12-08 (Sonnet review of `preprocess`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Neither directive is known to the preprocessor. In a skipped group `preprocess_skip` does not stop at them, so their
group is skipped too and a following `#else` is taken instead. In an active group they draw "Ignoring unknown
preprocessing directive" and do not end the group, so the code after them is compiled as part of the taken group.

## Reproducer
`out/elifdef.c`:

```c
#include <stdio.h>
#define B 1
int main(void)
{
  int r = 0;
#ifdef A
  r = 1;
#elifdef B
  r = 2;
#else
  r = 3;
#endif
  printf("%d\n", r);
#if 0
  r = 4;
#elifndef A
  r = 5;
#endif
  printf("%d\n", r);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `2` `5` |
| tcc -O0 (judge `o0`), -O2 | `3` `3` |

`out/elifndef.c` (`#if 0 ... #elifndef A r = 2; #endif`): hosts `2`, tcc -O0 and -O1 `0`. Runs on QEMU (mps2-an505,
the judge's `tcc_run`); the preprocessor does not depend on the -O level.

## Root cause
Pass: none (preprocessor).
- source/frontend/tccpp.c: `preprocess` (5290-5516) has no case for either directive; they reach `default` (5501),
  which warns and skips the line (5508-5510).
- tccpp.c:2204 (`preprocess_skip`) stops a skipped group only at `TOK_ELSE`, `TOK_ELIF`, `TOK_ENDIF`; no
  `elifdef` / `elifndef` token exists (tcctok.h).

Missing condition: `#elifdef X` / `#elifndef X` must end the current group like `#elif defined X` /
`#elif !defined X`.

## Regression lock
none

## Likely fix
Add the two tokens to tcctok.h, handle them next to `TOK_ELIF` in `preprocess` (same conditional-stack states, the
`#ifdef` test for the condition, clear `ifndef_macro`), and add them to the stop list in `preprocess_skip`.

**Fix complexity:** M
