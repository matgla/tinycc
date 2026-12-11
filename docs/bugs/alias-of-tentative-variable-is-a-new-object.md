# `alias` of a tentatively defined variable makes a second object

**Status:** open · **Severity:** correctness (wrong code at every level, -O0 included) · **Found:** 2026-12-03 (verifying the card of `tcc_ir_opt_global_sl_fwd__timed`) · **Reported by:** claude-opus-5-5

## Summary

With `int g;` the alias `a` is emitted as a common symbol of its own. With `int g = 3;` it names `g`.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
int g; extern int a __attribute__((alias("g")));
NI void f(int x){ a = x; }
int main(void){ f(5); printf("%d\n", g); return 0; }
```

gcc and clang (-O0 and -O2) print `5`; tcc prints `0` at -O0, -O1, -O2 and -Os. The symbol table of a similar file
(`int g; extern int a __attribute__((alias("g")));`, both used):

```
00000000     4 OBJECT  GLOBAL DEFAULT    4 g
00000004     4 OBJECT  GLOBAL DEFAULT  COM a
```

## Root cause

Not traced to a line. `apply_alias_attribute` / `resolve_alias_symbol` (`source/frontend/gen/sym/attr_merge.c`) read `st_shndx` of the
target while the target may still be a tentative definition; `a` ends in COMMON, with no diagnostic.

Missing condition: the alias is resolved after the target has its final section.

## Regression lock

None.

## Likely fix

Queue the alias while the target is tentative, and resolve it once the target is placed. Not verified.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: resolve_alias_symbol in attr_merge.c accepts a COMMON target; it must queue it and resolve_pending_aliases needs a way to give the tentative target a final section before copying it, which touches the tentative-definition path.)
