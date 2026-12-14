# `_BitInt(N) unsigned` is rejected with "signed and unsigned modifier"

**Status:** open · **Severity:** rejects-valid · **Found:** 2026-12-13 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C23 lets type specifiers come in any order, so `_BitInt(12) unsigned` is `unsigned _BitInt(12)`. tcc refuses it.

## Reproducer
`out/bitint_after.c`:
```c
#include <stdio.h>
static __attribute__((noinline)) void f(int v)
{
  _BitInt(12) unsigned a = v;
  _BitInt(40) unsigned b = v;
  printf("%d %d\n", (int)a, (int)b);
}
int main(void) { f(5000); return 0; }
```
| | result |
|---|---|
| gcc, clang (-std=c23) | accept it |
| tcc, every level (judge verdict `error`) | `4: error: signed and unsigned modifier` |

## Root cause
Pass: none (front end). source/frontend/gen/decl/btype.c, `parse_btype_body`: the `TOK_BITINT` case ORs
`bitint_type()` into `t`, which sets `VT_DEFSIGN` (line 291). `TOK_UNSIGNED` (line 479) takes `VT_DEFSIGN` without
`VT_UNSIGNED` as a written `signed`. The comments at lines 289 and 919 say `unsigned` may come after the width.
Missing condition: the `signed and unsigned` test must see only a written `signed`, not the `VT_DEFSIGN` of a `_BitInt`.

## Regression lock
none

## Likely fix
Do not set `VT_DEFSIGN` in `t` until `the_end`, or keep a separate "signed was written" flag for lines 451 and 479.
`signed _BitInt(8) unsigned` must stay an error.

**Fix complexity:** S
