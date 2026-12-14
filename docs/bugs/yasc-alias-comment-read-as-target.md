# A comment after a yasc word or attribute alias that says `alias NAME` replaces the alias's target

**Status:** open · **Severity:** correctness (wrong code, rejects valid) · **Found:** 2026-12-13 (Sonnet review of `yasc_alias_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The target of `alias NAME = ...;` is re-read from the source text. `yasc_alias_source` takes the last `alias NAME`
that starts on the alias's line or above, comments included. A comment on the same line that names the old
definition becomes the definition.

## Reproducer
`out/cm.yc`:

```c
#pragma yasc
// expect: 8
module cm;
export public { int main(void); }
#include <stdio.h>
alias __al = __attribute__((__aligned__(8))); // before: alias __al = __attribute__((__aligned__(2)));
struct A { char c; __al char d; };
int main(void) { printf("%d\n", (int)__alignof__(struct A)); return 0; }
```

| program | result |
|---|---|
| `cm_ctl.yc` (comment removed) | 8 |
| `cm.yc`, tcc -O0, -O1, -O2, -Os | 2 (judge: o0) |
| `cm_rej.yc` (`/* alias __al was 2 */` instead) | error: `alias '__al' of a word: 'alias __al = KEYWORD;' (no type, no declarator)` |

## Root cause
`source/frontend/gen/decl/module.c:yasc_alias_source`, lines 1673-1687: `strstr(p, "alias")` over raw source
lines, with no comment or string skipping. Its callers are `yasc_alias_decl` (line 2769, word or attribute) and
`yasc_attr_alias` (line 1777, the macro's body); a third, line 1432, reads a word alias.

Missing condition: the `alias NAME` found in the text must be code, not part of a comment or string.

## Regression lock
None.

## Likely fix
Skip `//`, `/* */` and string literals while scanning for `alias` (track comment state from the start of the
window, or build the text from the tokens instead).

**Fix complexity:** S
