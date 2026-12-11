# `__attribute__((mode(QI)))` after the declarator is ignored on struct members and parameters

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_attribute`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `mode` attribute that follows the declarator is applied only in `decl` (block / file-scope declarations). A struct
member or a function parameter written as `int x __attribute__((mode(QI)))` keeps type `int`: the struct layout and
the parameter size differ from GCC/Clang, so code shared with GCC-built objects disagrees on layout and ABI.

## Reproducer
```c
#include <stdio.h>
struct S { int x __attribute__((mode(QI))); };
__attribute__((noinline)) int f(int x __attribute__((mode(QI)))) { return (int)sizeof x * 1000 + x; }
int main(void) { printf("%d %d\n", (int)sizeof(struct S), f(5)); return 0; }
```
(`out/mode_m.c` and `out/md_param.c` are the two halves.)

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1 1005` |
| tcc -O0, -O1, -O2, -Os | `4 4005` |

The attribute before the type (`__attribute__((mode(DI))) int x`, `out/md_pre2.c`) works: that path is btype.c:504.

## Root cause
Pass: none (front end).
`ad->attr_mode` is set by source/frontend/gen/decl/attribute.c:833-847 and consumed only at
source/frontend/gen/decl/btype.c:504 (attribute in the specifiers) and source/frontend/gen/decl/decl.c:2551 (after the
declarator, in `decl` only). The struct member path (struct.c) and the parameter path do not look at it.
Missing condition: a post-declarator `mode` must rewrite the base type for members and parameters as decl.c:2551 does.

## Regression lock
none

## Likely fix
Move the decl.c:2551 rewrite into a helper and call it after the declarator of a struct member and of a parameter.

**Fix complexity:** S
