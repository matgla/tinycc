# In a skipped group, a `/*` on a `#error` / `#warning` line does not open a comment: commented-out directives take effect

**Status:** open · **Severity:** correctness (wrong output at every level; rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `preprocess`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Comments are replaced (translation phase 3) before directives run, in skipped groups too. `preprocess_skip` stops
recognising comments (and quotes) for the rest of a skipped `#error` / `#warning` line, so a `/* ... */` that starts
there and spans lines is scanned as source: a `#else` inside it activates code, an `#endif` inside it closes the group.

## Reproducer
`out/skipcom2.c`:

```c
#include <stdio.h>
int main(void)
{
  int r = 1;
#if 0
#error no /*
#else
  r = 2;
#endif
#if 0
*/
#endif
  printf("%d\n", r);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1` |
| tcc -O0 (judge `o0`), -O2 | `2` |

`out/skipcom.c` (the comment opened on a skipped `#error` line holds `#else`, `r = 2;` and an `#endif`, closed on the
`#endif` line before the real `#endif`) is valid C that the hosts run (`1`); tcc refuses it at -O0 (judge `error`):
`skipcom.c:10: error: #endif without matching #if`. Runs on QEMU (mps2-an505, the judge's `tcc_run`).

## Root cause
Pass: none (preprocessor).
- source/frontend/tccpp.c:2183-2186 (`preprocess_skip`, case `'/'`): `if (in_warn_or_error) goto _default;`, set at
  2210-2211 after a skipped `#error` / `#warning`.

Missing condition: comments must be recognised on a skipped `#error` / `#warning` line.

Related, not judged (clang agrees with tcc, the judge rejects the program): an active `#warning` / `#error` line is
read raw up to the newline by `preprocess` (tccpp.c:5468-5474), so `out/warncom.c` (a comment opened on an active
`#warning` line) prints `2` with tcc and `1` with gcc.

## Regression lock
none

## Likely fix
Drop the `in_warn_or_error` test in the `'/'` case of `preprocess_skip` (the quote case can keep it, an apostrophe in
the message is common). For active lines, have the loop at 5469 skip comments as gcc does.

**Fix complexity:** S
