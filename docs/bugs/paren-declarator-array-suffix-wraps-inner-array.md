# `int (a[2])[3]` is built as `int a[3][2]`: the outer suffix wraps the parenthesised array

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `type_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When a parenthesised declarator derives an array (or function) without a `*`, `type_decl` gets the declarator's
type itself back as the place for the outer suffix, so the outer `[3]` is applied outside the inner `[2]` instead of
inside it. `int (a[2])[3]` (which is `int a[2][3]`) becomes `int a[3][2]`. Layout, `sizeof`, indexing and
initializers are all wrong; the form is common through macros (`#define NAME(x) (x)`).

## Reproducer
```c
#include <stdio.h>
int (a[2])[3];
int *(b[2])[3];
int (*(c[2])[3]);
int main(void){
  printf("%d %d\n", (int)(sizeof a / sizeof a[0]), (int)(sizeof a[0] / sizeof(int)));
  printf("%d %d\n", (int)(sizeof b / sizeof b[0]), (int)(sizeof b[0] / sizeof b[0][0]));
  printf("%d %d\n", (int)(sizeof c / sizeof c[0]), (int)(sizeof c[0] / sizeof c[0][0]));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `2 3` x3 |
| tcc -O0, -O1, -O2, -Os | `3 2` x3 |

`out/g.c`: `static int NAME(tab[2])[3] = {{1,2,3},{4,5,6}};` with `#define NAME(x) (x)` is rejected by tcc ("too many
initializers"); the hosts accept it.

## Root cause
Pass: none (front end).
source/frontend/gen/decl/declarator.c:1807 (`type_decl`, nested declarator): `post = type_decl(type, ad, v, td |
TYPE_NESTDECL)` returns the place where the outer derivation goes. With a `*` inside it is the pointed-to type
(1726-1729, 1784); with only an array/function suffix inside it is `type` itself, so `post_type(post, ...)` at 1862
wraps the inner array instead of its element. (Read from the source; not traced in a debugger.)
Missing condition: an inner declarator that derived an array or function without a `*` must hand back its innermost
element type as the place for the outer suffix.

## Regression lock
none

## Likely fix
Have `post_type` (or the nested branch) return the innermost element `CType` of the array/function chain it built,
and use it as `post` when the inner declarator had no pointer.

**Fix complexity:** M
