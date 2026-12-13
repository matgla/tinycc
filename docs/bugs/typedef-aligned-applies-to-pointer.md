# A pointer to an `aligned(N)` typedef is itself aligned to N

**Status:** open · **Severity:** correctness (miscompile, struct layout / ABI) · **Found:** 2026-12-13 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The `aligned` attribute of a typedef belongs to the type it names. tcc copies it into the declaration's attributes, so
`A *p` and `A (*f)(void)` are placed as if the pointer had that alignment. Layout differs from GCC-built objects.

## Reproducer
`out/td_ptr_align.c`:
```c
#include <stdio.h>
#include <stddef.h>
typedef int A __attribute__((aligned(16)));
struct P { char c; A *p; };
struct F { char c; A (*f)(void); };
static __attribute__((noinline)) void f(void)
{
  printf("%d %d\n", (int)sizeof(struct P), (int)offsetof(struct P, p));
  printf("%d %d\n", (int)sizeof(struct F), (int)offsetof(struct F, f));
}
int main(void) { f(); return 0; }
```
| | output |
|---|---|
| gcc, clang | `8 4` / `8 4` |
| tcc -O0, -O1, -O2, -Os (judge verdict `o0`) | `32 16` / `32 16` |

## Root cause
Pass: none (front end). source/frontend/gen/decl/btype.c, `parse_btype_body` line 892: `sym_to_attr(ad, s)` merges the
typedef's `a.aligned` into the `AttributeDef` of the whole declaration, which every declarator then uses.
Missing condition: the typedef's alignment applies only while the declared type is that type (or an array of it), not
a pointer to it or a function returning it.

## Regression lock
none

## Likely fix
Keep the typedef's alignment apart from the declaration's own `aligned`, and drop it when `type_decl` derives a
pointer or function type.

**Fix complexity:** M
