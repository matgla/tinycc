# A typedef'd flexible array member's size from the dry-run leaks into a compound literal of that typedef

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer_alloc`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a struct whose last member is a flexible array, `decl_initializer_alloc` takes the member's array Sym as
`flex_array_ref` (init/alloc.c:693) without unsharing it, and runs a size-only dry-run of the initializer
(init/alloc.c:729-756) that stores the element count into that Sym. When the member's type is a typedef `typedef int
A[]`, that Sym is the typedef's own. During the second (real) parse the typedef is complete (`c == 4` here), so
`(A){1}` inside the same initializer is sized 16 instead of 4. The top-level array case unshares the Sym
(init/alloc.c:676-681); the struct member case does not.

## Reproducer
```c
#include <stdio.h>
typedef int A[];
struct S { int n; A a; };
struct T { int n; int a[]; };
static struct S g = { sizeof((A){1}), {5,6,7,8} };
static struct T h = { sizeof((int[]){1}), {5,6,7,8} };
int main(void){ printf("%d %d %d\n", g.n, h.n, (int)sizeof((A){1})); return 0; }
```

| | output |
|---|---|
| gcc, clang | `4 4 4` |
| tcc -O0, -O1 | `16 4 4` |

The pack's out/m.c (judge verdict `o0`: hosts `4 8`, tcc -O0 `16 8`) is the `g` line alone. The `int a[]` member
(`h`) and the use after the declaration are right, so only the typedef-shared Sym during the initializer is affected.
out/e.c (`{ (A){1,2,3,4}, {5} }`) fails to compile at -O0 with "too many initializers", the same shared Sym seen from
the other side (inferred).

## Root cause
Pass: none (front end).
- init/alloc.c:683-695: `p.flex_array_ref = field->type.ref` is the member's (here the typedef's) array Sym.
- init/alloc.c:753 dry-run sets its size; the real parse at 1321 sees `A` as `int[4]`.
Missing condition: the flexible member's array Sym must be private to this declaration while its initializer is parsed
(as at 676-681 for a top-level array), so a typedef sharing it stays incomplete. The cause is inferred from the source;
the `int a[]` control shows it needs the shared typedef Sym.

## Regression lock
none

## Likely fix
Unshare the member's array Sym for the duration of the declaration (push a copy, point a copy of the field at it), or
save and restore `field->type.ref->c` around each parse pass.

**Fix complexity:** M
