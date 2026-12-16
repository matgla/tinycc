# yasc: a variable named `inout` cannot be used at the start of a statement or after `(`

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-16 (review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
`inout` is a word only where a parameter starts or before a function's result type; elsewhere it is a name
(tcctok.h). `parse_btype_body` takes it as the result qualifier whenever no type specifier was seen and it is not in a
parameter list, without looking for a variable of that name.

## Reproducer
`out/e.c` (yasc):
```c
#pragma yasc
#include <stdio.h>
// expect: 5
int main(void)
{
  int inout = 0;
  inout = 5;
  printf("%d\n", inout);
  return 0;
}
```
Expected `5`. tcc -O0: `e.c:7: error: identifier expected` (the judge stops at -O0). `out/g.c`, `return (inout) + 1;`:
`error: inout before the type: only a function's view result is written through` (read as a cast).
`drop`, `out`, `in`, `literal`, `unused`, `takes` work as names (`out/n.c`: same).

## Root cause
`source/frontend/gen/decl/btype.c:780`, `parse_btype_body`.
Missing condition: `inout` is the qualifier only if no variable or function of that name is in scope (as `error` and
`alias` check with `sym_find`) / a type follows it.

## Regression lock
None.

## Likely fix
Add `&& !sym_find(TOK_inout)`, or take the word only when a type starts after it.

**Fix complexity:** S
