**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-16 (function review) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

# Universal character names in identifiers are rejected (`stray '\'`)

## Summary
C99/C11 allow `\uXXXX` / `\UXXXXXXXX` in identifiers. tcc reads the backslash as a stray.

## Reproducer
`out/ucn.c`:

```c
#include <stdio.h>
int main(void)
{
  int é = 41;
  int aéb = 1;
  printf("%d\n", é + aéb);
  return 0;
}
```
Hosts print 42. tcc -O0: `ucn.c:5: error: stray '\' in program`, `ucn.c:6: error: stray '\' in program` (judge verdict
`error`; a front-end refusal, so no level gets further).

## Root cause
`source/frontend/tccpp.c:next_nomacro_raw`: the identifier loop (lines 6718, 6760) stops at `\`, and `case '\\'`
(lines 6536-6598) knows only a line splice or a stray. Line 6771 likewise treats `L\` as a possible splice only.

Missing condition: a `\u` / `\U` sequence that names an identifier character must be read as part of the identifier,
and name the same identifier as its UTF-8 spelling.

## Regression lock
none

## Likely fix
On `\` followed by `u`/`U` (at the start of a token and inside the identifier slow path) decode the hex digits and
append the UTF-8 bytes to `tokcstr`.

**Fix complexity:** M
