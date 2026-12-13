# `__typeof__(A)` of an `aligned(N)` typedef loses the alignment

**Status:** open · **Severity:** correctness (miscompile, struct layout / ABI) · **Found:** 2026-12-13 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__typeof__(A) m;` must declare the same type as `A m;`. With `A` declared `aligned(16)`, the member is placed at
offset 4 instead of 16. Not the open `alignof-typedef-aligned-attribute-ignored.md`: no `_Alignof` here, the
declaration itself is laid out wrong.

## Reproducer
`out/typeof_align.c`:
```c
#include <stdio.h>
#include <stddef.h>
typedef int A __attribute__((aligned(16)));
struct S { char c; __typeof__(A) m; };
struct V { char c; A m; };
static __attribute__((noinline)) void f(void)
{
  printf("%d %d\n", (int)sizeof(struct S), (int)offsetof(struct S, m));
  printf("%d %d\n", (int)sizeof(struct V), (int)offsetof(struct V, m));
}
int main(void) { f(); return 0; }
```
| | output |
|---|---|
| gcc, clang | `32 16` / `32 16` |
| tcc -O0, -O1, -O2, -Os (judge verdict `o0`) | `8 4` / `32 16` |

`_Atomic(A)` takes the same path; gcc keeps the alignment there, clang does not, so it is not in the program.

## Root cause
Pass: none (front end). source/frontend/gen/decl/btype.c, `parse_btype_body` lines 544-552: `parse_expr_type`
(expr/indir.c) parses the type name into a local `AttributeDef` and drops it; `sym_to_attr(ad, type1.ref)` reads the
type's `ref` (null for `int`), not the typedef.
Missing condition: the alignment the type name's specifiers collected must reach the outer `ad`.

## Regression lock
none

## Likely fix
Let `parse_expr_type` hand back the type name's `aligned` (only when the abstract declarator adds no pointer) and merge
it into `ad`.

**Fix complexity:** M
